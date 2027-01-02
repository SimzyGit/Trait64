// SPDX-License-Identifier: AGPL-3.0-or-later
// La copie sur une clé USB : elle part d'elle-même quand la clé choisie est branchée et que la
// bibliothèque a changé depuis la dernière. Les cinq dernières copies restent sur la clé.
#include "controller.h"
#include "require.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStorageInfo>
#include <QtConcurrent>
#ifdef Q_OS_UNIX
#include <fcntl.h>
#include <unistd.h>
#endif
using t64::require;

namespace {
constexpr int keptCopies = 5;
const QString interrupted = "arrêtée"; // le logiciel se ferme : ce n'est pas une erreur

// Le dossier choisi sur la clé. Windows change parfois sa lettre, et Linux son point de
// montage : on retrouve alors la clé par son nom. Vide quand elle n'est pas branchée.
QString keyFolder(const QVariantMap &key) {
    const auto root = key["root"].toString(), inside = key["inside"].toString(), name = key["name"].toString();
    if (root.isEmpty())
        return {};
    const auto within = [&inside](const QStorageInfo &volume) {
        const auto folder = QDir(volume.rootPath()).filePath(inside);
        return volume.isReady() && !volume.isReadOnly() && QFileInfo(folder).isDir() ? QDir::cleanPath(folder) : QString();
    };
    // Là où elle était, d'abord : débranchée, ce chemin appartient au disque de l'ordinateur.
    if (const QStorageInfo usual(root); usual.rootPath() == root)
        if (const auto folder = within(usual); !folder.isEmpty())
            return folder;
    for (const auto &volume : QStorageInfo::mountedVolumes())
        if (!name.isEmpty() && volume.name() == name)
            if (const auto folder = within(volume); !folder.isEmpty())
                return folder;
    return {};
}

// Le système garde les écritures en mémoire un moment : on attend qu'elles soient sur la clé
// avant de dire qu'on peut la retirer. Windows écrit d'office sans attendre sur un support amovible.
void writeThrough([[maybe_unused]] const QString &path) {
#ifdef Q_OS_UNIX
    const int handle = ::open(QFile::encodeName(path).constData(), O_RDONLY | O_CLOEXEC);
    if (handle < 0)
        return;
    const bool written = ::fsync(handle) == 0 || errno == EINVAL; // EINVAL : un système de fichiers sans dossier synchronisable
    ::close(handle);
    require(written, "La copie sur la clé a échoué.");
#endif
}
} // namespace

QVariantMap Controller::usbBackup() const {
    auto key = settings_.value("usbBackup").toMap();
    if (!key.isEmpty())
        key.insert({{"present", usbPresent_}, {"running", usbWorker_.isRunning()}});
    return key;
}

void Controller::chooseUsbFolder(const QString &url) {
    try {
        if (url.isEmpty())
            settings_.remove("usbBackup");
        else {
            const QFileInfo folder(localPath(url));
            require(folder.isDir() && folder.isWritable(), "Ce dossier n’est pas accessible en écriture.");
            const QStorageInfo volume(folder.absoluteFilePath());
            require(volume.rootPath() != QStorageInfo(dataPath_).rootPath(), "Ce dossier est sur le même disque que Trait64 : choisissez celui d’une clé USB ou d’un disque externe.");
            settings_.setValue("usbBackup", QVariantMap{{"root", volume.rootPath()}, {"name", volume.name()}, {"folder", folder.absoluteFilePath()},
                                                        {"inside", QDir(volume.rootPath()).relativeFilePath(folder.absoluteFilePath())}});
        }
        usbPresent_ = false;
        watchUsb();
        emit usbBackupChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Lancé toutes les vingt secondes, seulement si une clé a été choisie.
void Controller::watchUsb() {
    const auto key = settings_.value("usbBackup").toMap();
    if (key.isEmpty()) {
        usbTimer_.stop();
        return;
    }
    if (!usbTimer_.isActive()) {
        usbTimer_.setInterval(20 * 1000);
        usbTimer_.setTimerType(Qt::VeryCoarseTimer);
        connect(&usbTimer_, &QTimer::timeout, this, &Controller::watchUsb, Qt::UniqueConnection);
        connect(&usbWorker_, &QFutureWatcherBase::finished, this, &Controller::usbCopied, Qt::UniqueConnection);
        usbTimer_.start();
    }
    const auto folder = keyFolder(key);
    if (usbPresent_ == folder.isEmpty()) {
        usbPresent_ = !folder.isEmpty();
        emit usbBackupChanged();
    }
    const auto last = key["last"].toDateTime();
    const auto source = db_->path();
    const auto changed = std::max(QFileInfo(source).lastModified(), QFileInfo(source + "-wal").lastModified());
    // Au plus une copie par heure : la clé ne doit pas chauffer à chaque coup joué.
    if (!folder.isEmpty() && (!last.isValid() || (changed > last && last.secsTo(QDateTime::currentDateTimeUtc()) > 3600)))
        copyToUsb();
}

void Controller::copyToUsb() {
    const auto folder = keyFolder(settings_.value("usbBackup").toMap());
    if (folder.isEmpty() || busy_ || usbWorker_.isRunning() || backupWorker_.isRunning())
        return;
    usbWorker_.setFuture(QtConcurrent::run([folder, source = db_->path(), data = dataPath_, stop = backupStop_]() -> QString {
        const auto name = "trait64-" + QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss") + ".sqlite";
        // Un autre nom jusqu'au bout : une clé arrachée ne laisse pas une fausse sauvegarde.
        const auto unfinished = folder + "/trait64-copie.tmp", target = folder + "/" + name;
        try {
            require(QStorageInfo(folder).bytesAvailable() > QFileInfo(source).size() * 11 / 10, "Il n’y a plus assez de place sur la clé.");
            QFile::remove(unfinished);
            t64::Database db(source);
            completeBackup(db, unfinished, data, stop.get());
            writeThrough(unfinished);
            QFile::remove(target); // deux copies dans la même seconde
            require(QFile::rename(unfinished, target), "La copie sur la clé a échoué.");
            writeThrough(folder);
            const auto old = QDir(folder).entryList({"trait64-????????-??????.sqlite"}, QDir::Files, QDir::Name | QDir::Reversed);
            for (const auto &copy : old.mid(keptCopies))
                QFile::remove(folder + "/" + copy);
            return {};
        } catch (const std::exception &e) {
            QFile::remove(unfinished);
            return stop->load() ? interrupted : QString::fromUtf8(e.what());
        }
    }));
    emit usbBackupChanged();
}

void Controller::usbCopied() {
    const auto error = usbWorker_.result();
    auto key = settings_.value("usbBackup").toMap();
    if (!key.isEmpty() && error != interrupted) {
        // Même en cas d'échec : sans cela, le même message reviendrait toutes les vingt secondes.
        key["last"] = QDateTime::currentDateTimeUtc();
        key["error"] = error;
        settings_.setValue("usbBackup", key);
        emit message(error.isEmpty() ? tr("Bibliothèque copiée sur la clé : vous pouvez la retirer.") : uiText(error), !error.isEmpty());
    }
    emit usbBackupChanged();
}

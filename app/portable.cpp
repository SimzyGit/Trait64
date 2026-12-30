// SPDX-License-Identifier: AGPL-3.0-or-later
#include "portable.h"
#include "controller.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QSettings>
#include <QtConcurrent>

namespace t64 {
namespace {
const QString dataFolder = "Trait64-donnees";

// Remplace un début de chemin partout où il se trouve : textes, listes, profils de moteurs.
QVariant moved(const QVariant &value, const QString &from, const QString &to) {
    switch (value.typeId()) {
    case QMetaType::QString: {
        const auto text = value.toString();
        return text == from || text.startsWith(from + "/") ? to + text.mid(from.size()) : text;
    }
    case QMetaType::QStringList: {
        QStringList out;
        for (const auto &text : value.toStringList())
            out << moved(text, from, to).toString();
        return out;
    }
    case QMetaType::QVariantList: {
        QVariantList out;
        for (const auto &item : value.toList())
            out << moved(item, from, to);
        return out;
    }
    case QMetaType::QVariantMap: {
        auto out = value.toMap();
        for (auto &item : out)
            item = moved(item, from, to);
        return out;
    }
    default:
        return value;
    }
}
void moveSettings(QSettings &settings, const QString &from, const QString &to) {
    if (from.isEmpty() || from == to)
        return;
    for (const auto &key : settings.allKeys())
        if (const auto value = settings.value(key), now = moved(value, from, to); now != value)
            settings.setValue(key, now);
}
void copyTree(const QString &from, const QString &to) {
    const auto copy = [](const QString &source, const QString &target) {
        QFile::remove(target);
        if (!QFile::copy(source, target))
            throw std::runtime_error(QObject::tr("Copie impossible : %1").arg(target).toStdString());
    };
    if (QFileInfo(from).isFile())
        return copy(from, to);
    const QDir source(from);
    QDir().mkpath(to);
    for (QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); it.hasNext();) {
        const auto file = it.next();
        const auto target = to + "/" + source.relativeFilePath(file);
        QDir().mkpath(QFileInfo(target).path());
        copy(file, target);
    }
}
} // namespace

QString movableProgram() {
#if defined(Q_OS_ANDROID)
    return {};
#elif defined(Q_OS_WIN)
    // Installé dans Program Files, il ne se déplace pas ; dézippé, si.
    return QCoreApplication::applicationDirPath();
#elif defined(Q_OS_MACOS)
    QDir folder(QCoreApplication::applicationDirPath()); // Trait64.app/Contents/MacOS
    return folder.cdUp() && folder.cdUp() ? folder.path() : QString();
#else
    return qEnvironmentVariable("APPIMAGE");
#endif
}

QString portableData() {
    const auto program = movableProgram();
    if (program.isEmpty())
        return {};
#ifdef Q_OS_WIN
    const QString folder = program + "/" + dataFolder;
#else
    const QString folder = QFileInfo(program).path() + "/" + dataFolder;
#endif
    return QFileInfo(folder).isDir() ? QDir(folder).absolutePath() : QString();
}

void usePortableData(const QString &folder) {
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, folder + "/reglages");
    QSettings settings;
    moveSettings(settings, settings.value("portableFolder").toString(), folder);
    settings.setValue("portableFolder", folder);
}

void copySettings(const QString &config, const QString &oldData, const QString &newData) {
    const QSettings here;
    QSettings there(config + "/Trait64/Trait64.ini", QSettings::IniFormat);
    // Une clé se perd : aucun jeton, code ou mot de passe ne part dessus.
    static const QRegularExpression secret("token|secret|password|passphrase|motdepasse|syncCode|syncKey|credential",
                                           QRegularExpression::CaseInsensitiveOption);
    for (const auto &key : here.allKeys())
        if (!key.contains(secret))
            there.setValue(key, here.value(key));
    moveSettings(there, oldData, newData);
    there.setValue("portableFolder", newData);
    there.sync();
    if (there.status() != QSettings::NoError)
        throw std::runtime_error(QObject::tr("Impossible d’écrire les réglages sur la clé.").toStdString());
}
} // namespace t64

void Controller::setBusy(bool busy) {
    busy_ = busy;
    emit busyChanged();
}

bool Controller::canMakePortable() const {
    return !t64::movableProgram().isEmpty();
}

// Copie le programme et, si on le veut, les bases et réglages, vers un dossier de la clé.
void Controller::makePortable(const QString &folderUrl, bool withData) {
    try {
        const auto program = t64::movableProgram();
        if (program.isEmpty())
            throw std::runtime_error(tr("Cette version est installée par le système : téléchargez l’AppImage, l’archive "
                                        "Windows ou l’application macOS pour en faire une clé.").toStdString());
        const QDir folder(localPath(folderUrl));
        if (!folder.exists())
            throw std::runtime_error(tr("Ce dossier n’existe pas.").toStdString());
        const auto target = folder.filePath("Trait64");
        if (QFileInfo::exists(target))
            throw std::runtime_error(tr("Un dossier Trait64 existe déjà à cet endroit : choisissez-en un autre.").toStdString());
        if ((target + "/").startsWith(QFileInfo(program).absoluteFilePath() + "/"))
            throw std::runtime_error(tr("Choisissez un dossier hors de celui du programme.").toStdString());
        setBusy(true);
        auto *watcher = new QFutureWatcher<QString>(this);
        connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, target] {
            watcher->deleteLater();
            setBusy(false);
            const auto error = watcher->result();
            emit message(error.isEmpty() ? tr("Trait64 est prêt dans « %1 » : lancez-le depuis la clé, tout y restera.")
                                               .arg(QDir::toNativeSeparators(target))
                                         : error,
                         !error.isEmpty());
        });
        watcher->setFuture(QtConcurrent::run([=, data = dataPath_, library = db_->path()]() -> QString {
            try {
                QDir().mkpath(target);
#ifdef Q_OS_WIN
                const QString place = target;
                t64::copyTree(program, target);
#else
                const QString place = target + "/" + QFileInfo(program).fileName();
                t64::copyTree(program, place);
                QFile::setPermissions(place, QFile::permissions(program));
#endif
                const auto kept = target + "/" + t64::dataFolder;
                QDir().mkpath(kept);
                if (!withData)
                    return {};
                // La base par une copie de SQLite, sûre même pendant qu'on s'en sert ; puis le
                // reste du dossier, sans les sauvegardes, les téléchargements ni le verrou.
                t64::Database(library).backup(kept + "/library.sqlite");
                for (const char *part : {"annotations", "avatars", "books", "content", "pieces", "study-images", "syzygy", "voice"})
                    if (QFileInfo::exists(data + "/" + part))
                        t64::copyTree(data + "/" + part, kept + "/" + part);
                t64::copySettings(kept + "/reglages", data, kept);
                return {};
            } catch (const std::exception &e) {
                return QString::fromUtf8(e.what());
            }
        }));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "annotations.h"
#include "hardware.h"
#include "require.h"
#include <QUrlQuery>
#include <QRegularExpression>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSysInfo>
#include <QUrl>
#include <QUuid>
#include <QtConcurrent>
#include <thread>
using t64::require;
namespace {
void copy(const QString &src, const QString &dst) {
    if (QFile::exists(src))
        t64::copyFile(src, dst);
}
constexpr qint64 gigabyte = 1024LL * 1024 * 1024;
qint64 librarySize(const QString &path) {
    return QFileInfo(path).size() + QFileInfo(path + "-wal").size();
}
// Une base de dix gigaoctets recopiée toutes les six heures, quatorze fois, remplissait le
// disque : plus elle est grosse, plus les copies s'espacent et moins on en garde.
int backupHours(qint64 size) {
    return size < gigabyte ? 6 : size < 5 * gigabyte ? 24 : 7 * 24;
}
void pruneBackups(const QString &root) {
    qint64 total = 0;
    int kept = 0;
    for (const auto &name :
         QDir(root).entryList({"auto-*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed)) {
        const QString folder = root + "/" + name;
        const QFileInfo library(folder + "/library.sqlite");
        total += library.size();
        // Sans bibliothèque, c'est une copie interrompue par une coupure.
        if (!library.isFile() || (kept >= 2 && (kept >= 14 || total > 4 * gigabyte)))
            QDir(folder).removeRecursively();
        else
            ++kept;
    }
    // Celles d'avant les mises à jour s'ajoutaient sans fin : les trois dernières suffisent.
    const auto updates = QDir(root).entryList({"pre-update-*"}, QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::Reversed);
    for (const auto &name : updates.mid(3))
        QDir(root + "/" + name).removeRecursively();
}
} // namespace
void Controller::completeBackup(t64::Database &db, const QString &file, const QString &data, const std::atomic_bool *stop) {
    db.backup(file, stop);
    t64::Annotations::enclose(file, data);
}
void Controller::initReliability() {
    updater_ = std::make_unique<t64::Updater>(dataPath_, this);
    updater_->beforeInstall = [this] {
        if (busy_ || backupWorker_.isRunning() || clockRunning_)
            throw std::runtime_error("Terminez l’import, la sauvegarde ou la partie avant la mise à jour.");
        if (trainingActive())
            finishTraining();
        writeSession();
        const QString dir = dataPath_ + "/backups/pre-update-" +
                            QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmsszzz");
        if (!QDir().mkpath(dir))
            throw std::runtime_error("Impossible de créer la sauvegarde avant mise à jour.");
        // Une grande base se copie en minutes : la fenêtre continue de se dessiner, clics retenus.
        busy_ = true;
        emit busyChanged();
        QFutureWatcher<QString> copied;
        QEventLoop wait;
        connect(&copied, &QFutureWatcherBase::finished, &wait, &QEventLoop::quit);
        copied.setFuture(QtConcurrent::run([path = db_->path(), target = dir + "/library.sqlite", data = dataPath_] {
            try {
                t64::Database db(path);
                completeBackup(db, target, data);
                return QString();
            } catch (const std::exception &e) {
                return QString::fromUtf8(e.what());
            }
        }));
        wait.exec(QEventLoop::ExcludeUserInputEvents);
        busy_ = false;
        emit busyChanged();
        if (const auto error = copied.result(); !error.isEmpty())
            throw std::runtime_error(error.toStdString());
        copy(sessionPath_, dir + "/session.json");
        QJsonObject prefs = QJsonObject::fromVariantMap(preferences());
        QSaveFile file(dir + "/preferences.json");
        const auto bytes = QJsonDocument(prefs).toJson();
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
            throw std::runtime_error("Impossible de sauvegarder les préférences.");
        return dir;
    };
    connect(&backupWorker_, &QFutureWatcher<QString>::finished, this, [this] {
        const auto error = backupWorker_.result();
        if (!error.isEmpty())
            emit message(error, true);
        else {
            settings_.setValue("backup/last", QDateTime::currentDateTimeUtc());
            emit preferencesChanged();
        }
    });
    connect(&statisticsWorker_, &QFutureWatcher<bool>::finished, this, [this] {
        try {
            if (statisticsWorker_.result())
                db_->reloadStatistics();
        } catch (const std::exception &) {
            // Les connexions suivantes les liront d'elles-mêmes.
        }
    });
    backupTimer_.setInterval(30 * 60 * 1000);
    connect(&backupTimer_, &QTimer::timeout, this, [this] { automaticBackup(false); });
}
void Controller::updateStatistics() {
    if (statisticsWorker_.isRunning())
        return;
    statisticsWorker_.setFuture(QtConcurrent::run([path = db_->path()] {
        try {
            t64::Database db(path);
            if (!db.needsStatistics())
                return false;
            db.updateStatistics();
            return true;
        } catch (const std::exception &e) {
            qWarning("updateStatistics : %s", e.what());
            return false; // base occupée : ce sera pour le prochain lancement
        }
    }));
}
void Controller::startBackgroundServices() {
    backupTimer_.start();
    updateStatistics();
    QTimer::singleShot(1200, this, [this] { automaticBackup(false); });
    QTimer::singleShot(2000, this, &Controller::arrangeLeftovers);
    QTimer::singleShot(15000, this, &Controller::watchUsb);
    connect(&gamepad_, &t64::Gamepad::pressed, this, &Controller::gamepadPressed);
    connect(&gamepad_, &t64::Gamepad::connectedChanged, this, &Controller::gamepadChanged);
    gamepad_.setActive(settings_.value("gamepad").toBool());
    QTimer::singleShot(2500, this, &Controller::installPuzzlePack);
    QTimer::singleShot(6000, this, [this] { harvestMistakes(); });
    updater_->startAutomaticCheck();
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, &Controller::onApplicationState);
    qGuiApp->installEventFilter(this); // pour savoir si l'on travaille encore, rien d'autre
    auto *minute = new QTimer(this);
    connect(minute, &QTimer::timeout, this, &Controller::countWork);
    minute->start(60 * 1000);
    auto *theme = new QTimer(this);
    connect(theme, &QTimer::timeout, this, &Controller::followTheme);
    theme->start(5 * 60 * 1000);
    followTheme();
}
void Controller::automaticBackup(bool force) {
    if (busy_ || backupWorker_.isRunning() || trainingActive() || clockRunning_)
        return;
    const QString source = db_->path(), root = dataPath_ + "/backups";
    if (!force) {
        const auto last = settings_.value("backup/last").toDateTime();
        const auto changed = std::max(QFileInfo(source).lastModified(), QFileInfo(source + "-wal").lastModified());
        if (!settings_.value("autoBackup", true).toBool() ||
            (last.isValid() && (last.secsTo(QDateTime::currentDateTimeUtc()) < backupHours(librarySize(source)) * 3600 ||
                                changed <= last)))
            return;
    }
    try {
        writeSession();
        backupWorker_.setFuture(QtConcurrent::run([source, root, data = dataPath_, session = sessionPath_, stop = backupStop_] {
            const QString folder =
                root + "/auto-" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmsszzz");
            try {
                pruneBackups(root); // avant aussi : c'est peut-être ce qui rend la place
                if (!QDir().mkpath(folder))
                    throw std::runtime_error("Dossier de sauvegarde inaccessible.");
                copy(session, folder + "/session.json");
                t64::Database db(source);
                completeBackup(db, folder + "/library.sqlite", data, stop.get());
                pruneBackups(root);
                return QString();
            } catch (const std::exception &e) {
                QDir(folder).removeRecursively();
                return stop->load() ? QString() : QString::fromUtf8(e.what());
            }
        }));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::deleteBackup(const QString &file) {
    // Seulement une copie de la liste, et son dossier quand elle en a un à elle.
    const auto known = backups();
    if (backupWorker_.isRunning() ||
        !std::any_of(known.begin(), known.end(), [&](const QVariant &row) { return row.toMap()["file"] == file; }))
        return;
    const QFileInfo info(file);
    if (info.fileName() == "library.sqlite")
        QDir(info.absolutePath()).removeRecursively();
    else
        QFile::remove(file);
}

QVariantList Controller::backups() const {
    struct Found {
        QString file, kind;
        QDateTime when;
    };
    std::vector<Found> found;
    const QString root = dataPath_ + "/backups";
    const QList<QPair<QString, QString>> kinds{
        {"auto-", "auto"}, {"pre-update-", "update"}, {"before-restore-", "restore"}, {"before-repair-", "repair"}};
    for (const auto &folder : QDir(root).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QFileInfo library(folder.absoluteFilePath() + "/library.sqlite");
        if (!library.isFile())
            continue;
        for (const auto &[prefix, kind] : kinds)
            if (folder.fileName().startsWith(prefix))
                found.push_back({library.absoluteFilePath(), kind, library.lastModified()});
    }
    // Les copies faites avant une migration de schéma, posées à côté de la bibliothèque.
    const QFileInfo current(db_->path());
    for (const auto &file : current.dir().entryInfoList({current.fileName() + ".before-*"}, QDir::Files))
        if (!file.fileName().endsWith(".tmp"))
            found.push_back({file.absoluteFilePath(), "migration", file.lastModified()});
    std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) { return a.when > b.when; });
    QVariantList rows;
    for (const auto &item : found) {
        // Lue en lecture seule : ouvrir une ancienne sauvegarde avec la bibliothèque la
        // migrerait sur place, et elle ne serait plus ce qu'elle était.
        qint64 games = -1;
        const auto name = "backup-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
        {
            auto db = QSqlDatabase::addDatabase("QSQLITE", name);
            db.setDatabaseName(item.file);
            db.setConnectOptions("QSQLITE_OPEN_READONLY");
            if (db.open()) {
                QSqlQuery q(db);
                if (q.exec("SELECT COUNT(*) FROM games WHERE deleted=0") && q.next())
                    games = q.value(0).toLongLong();
            }
        }
        QSqlDatabase::removeDatabase(name);
        rows << QVariantMap{{"file", item.file},
                            {"kind", item.kind},
                            {"date", item.when.toLocalTime().toString("dd/MM/yyyy HH:mm")},
                            {"size", QFileInfo(item.file).size()},
                            {"games", games}};
    }
    return rows;
}

void Controller::restoreBackup(const QString &file) {
    try {
        require(!busy_ && !trainingActive() && !backupWorker_.isRunning() &&
                    !analysisQueue_.state()["running"].toBool() && !repertoireReadActive_,
                "Attendez la fin des traitements en cours avant de restaurer.");
        const auto known = backups();
        require(std::any_of(known.begin(), known.end(),
                            [&](const QVariant &row) { return row.toMap()["file"] == file; }),
                "Seules les sauvegardes de la liste peuvent être restaurées.");
        checkpoint();
        writeSession();
        const QString safety = dataPath_ + "/backups/before-restore-" +
                               QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmsszzz");
        require(QDir().mkpath(safety), "Dossier de sauvegarde inaccessible.");
        // La sauvegarde est copiée puis ouverte à côté : une ancienne version y est migrée
        // et vérifiée, sans toucher ni au fichier d'origine ni à la bibliothèque en place.
        runLibraryTask("restore", [file, safety, data = dataPath_, staged = db_->path() + ".restore.tmp", canceled = cancelTask_](
                                      t64::Database &db, ImportResult &r) {
            r.detail = staged;
            completeBackup(db, safety + "/library.sqlite", data, canceled.get());
            for (const char *suffix : {"", "-wal", "-shm"})
                QFile::remove(staged + suffix);
            t64::copyFile(file, staged, canceled.get());
            require(t64::Database(staged).integrity(canceled, true) == "ok",
                    "Cette sauvegarde est endommagée : rien n’a été changé.");
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

QString Controller::userGuide() const {
    // Le guide existe en français et en anglais ; les autres langues lisent l'anglais.
    QFile file(translator_->language() == "fr" ? ":/assets/guide/fr.md" : ":/assets/guide/en.md");
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}
bool Controller::firstLaunch() {
    if (settings_.value("guide/offered").toBool())
        return false;
    settings_.setValue("guide/offered", true);
    return true;
}
QString Controller::diagnosticReport() const {
    QStringList out;
    const auto line = [&](const QString &key, const QVariant &value) {
        out << key + " : " + value.toString();
    };
    out << "Journal de diagnostic de Trait64" << QString();
    line("Version", QCoreApplication::applicationVersion());
    line("Qt", QString::fromLatin1(qVersion()));
    line("Système", QSysInfo::prettyProductName() + " (" + QSysInfo::kernelType() + " " +
                        QSysInfo::kernelVersion() + ")");
    line("Processeur", QSysInfo::currentCpuArchitecture() + ", " +
                           QString::number(std::thread::hardware_concurrency()) + " cœurs");
    line("Mémoire", QString::number(t64::installedMemoryMb()) + " Mo");
    line("Affichage", QGuiApplication::platformName());
    line("Bibliothèque",
         QString::number(QFileInfo(db_->path()).size() / 1024 / 1024) + " Mo");
    const auto stats = db_->stats();
    for (auto it = stats.cbegin(); it != stats.cend(); ++it)
        if (it.value().canConvert<qlonglong>() || it.value().typeId() == QMetaType::QString)
            line("  " + it.key(), it.value());
    line("Analyses en attente", db_->pendingAnalyses());
    line("Moteur", QFileInfo(settings_.value("enginePath").toString()).fileName());
    line("  fils et mémoire",
         QString::number(engineThreads()) + " fils, " + QString::number(engineHashMb()) + " Mo");
    QStringList accounts;
    for (const auto &value : onlineAccounts())
        accounts << value.toMap()["site"].toString() +
                        (value.toMap()["connected"].toBool() ? " (connecté)" : "");
    line("Comptes", accounts.join(", "));
    out << QString() << "Réglages" << QString();
    // Les réglages, sauf ceux qui pourraient être secrets ou longs.
    const auto prefs = preferences();
    for (auto it = prefs.cbegin(); it != prefs.cend(); ++it) {
        if (it.key().contains("token", Qt::CaseInsensitive) ||
            it.key().contains("password", Qt::CaseInsensitive))
            continue;
        const auto &value = it.value();
        if (value.typeId() == QMetaType::QVariantList || value.typeId() == QMetaType::QVariantMap)
            continue;
        line("  " + it.key(), value.toString().left(200));
    }
    out << QString() << "Derniers messages" << QString();
    for (const auto &text : recentMessages_)
        out << "  " + text;
    return out.join('\n') + '\n';
}
// Ce qui désigne une personne : son dossier, son compte sur la machine, ses noms de joueur.
QString Controller::problemReport(const QString &story) const {
    auto text = diagnosticReport();
    if (QFile before(dataPath_ + "/journal-precedent.txt"); before.open(QIODevice::ReadOnly)) {
        before.seek(std::max<qint64>(0, before.size() - 20000));
        const auto tail = QString::fromUtf8(before.readAll());
        if (const auto at = tail.lastIndexOf("Arret brutal"); at >= 0)
            text += "\nArrêt du lancement précédent\n\n" + tail.mid(std::max<qsizetype>(0, at - 1500)).left(6000) + '\n';
    }
    text.replace(QDir::homePath(), "~");
    static const QRegularExpression mail("[\\w.+-]+@[\\w-]+\\.[\\w.]+");
    text.replace(mail, "…");
    QStringList names = ownNames();
    for (const auto &value : onlineAccounts())
        names << value.toMap()["user"].toString();
    names << QDir::home().dirName();
    for (const auto &name : std::as_const(names))
        if (name.size() > 2)
            text.replace(QRegularExpression("(?<![\\w])" + QRegularExpression::escape(name) + "(?![\\w])",
                                            QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption), "…");
    return (story.trimmed().isEmpty() ? QString() : story.trimmed() + "\n\n") + text;
}
// Une adresse trop longue est refusée par les navigateurs : le rapport entier est alors à coller.
QUrl Controller::problemUrl(const QString &report) {
    QUrl url("https://github.com/SimzyGit/Trait64/issues/new");
    QUrlQuery query;
    query.addQueryItem("labels", "bug");
    query.addQueryItem("body", QString::fromLatin1(QUrl::toPercentEncoding("```\n" + report.left(1800) + "\n```")));
    url.setQuery(query);
    return url;
}
void Controller::exportDiagnostic(const QString &url, const QString &report) {
    try {
        const auto path = localPath(url);
        QSaveFile file(path);
        const auto data = report.toUtf8();
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit())
            throw std::runtime_error(file.errorString().toStdString());
        emit message(
            tr("Journal de diagnostic enregistré. Relisez-le avant de le joindre à un signalement."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

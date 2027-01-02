// SPDX-License-Identifier: AGPL-3.0-or-later
// Synchronisation entre appareils sans serveur : un paquet chiffré, « trait64-sync.t64z »,
// dans un dossier que l'utilisateur synchronise lui-même. Chaque passage fusionne d'abord
// ce qu'un autre appareil y a déposé (répertoires et études ajoutés sans doublon, profils,
// comptes et dispositions réunis par nom, réglages repris), puis réécrit le paquet avec le
// tout. Rien de la bibliothèque n'est jamais retiré par une synchronisation.
#include "controller.h"
#include "direct_sync.h"
#include "remotefolder.h"
#include "syncbundle.h"
#include "sync_data.h"
#include <QDir>
#include <QTemporaryDir>
#include <QUuid>
#include <QtConcurrent>

namespace {
const char *bundleName = "trait64-sync.t64z";
} // namespace

QVariantMap Controller::syncState() const {
    const auto folder = settings_.value("sync/folder").toString();
    return {{"folder", folder},
            {"remote", t64::RemoteFolder::isRemote(folder)},
            {"user", settings_.value("sync/user").toString()},
            {"ready", !settings_.value("sync/folder").toString().isEmpty() &&
                          !settings_.value("sync/passphrase").toString().isEmpty()},
            {"last", settings_.value("sync/last", 0)},
            {"atStartup", settings_.value("sync/atStartup", false)},
            {"running", syncWorker_.isRunning()},
            {"status", syncStatus_}};
}

void Controller::configureSync(const QString &folderUrl, const QString &passphrase, bool atStartup, const QString &user,
                               const QString &password) {
    const bool remote = t64::RemoteFolder::isRemote(folderUrl);
    QString folder, problem;
    if (remote) {
        folder = t64::RemoteFolder::checked(folderUrl, &problem).toString();
        if (folder.isEmpty()) {
            emit message(tr(problem.toUtf8().constData()), true);
            return;
        }
    } else
        folder = checkedPath(folderUrl);
    if (folder.isEmpty())
        return;
    if (!remote && !QFileInfo(folder).isDir()) {
        emit message(tr("Choisissez un dossier existant."), true);
        return;
    }
    if (passphrase.size() < 8) {
        emit message(tr("La phrase de passe doit compter au moins huit caractères."), true);
        return;
    }
    settings_.setValue("sync/folder", folder);
    // Gardée sur cet appareil seulement : c'est le dossier partagé qu'elle protège.
    settings_.setValue("sync/passphrase", passphrase);
    settings_.setValue("sync/atStartup", atStartup);
    if (remote) {
        settings_.setValue("sync/user", user.trimmed());
        // Laissé vide, le mot de passe déjà enregistré reste.
        if (!password.isEmpty())
            settings_.setValue("sync/password", password);
    } else {
        settings_.remove("sync/user");
        settings_.remove("sync/password");
    }
    if (settings_.value("sync/device").toString().isEmpty())
        settings_.setValue("sync/device", QUuid::createUuid().toString(QUuid::WithoutBraces));
    emit syncChanged();
}

void Controller::forgetSync() {
    for (const auto *key :
         {"sync/folder", "sync/passphrase", "sync/atStartup", "sync/lastApplied", "sync/last", "sync/user",
          "sync/password"})
        settings_.remove(key);
    syncStatus_.clear();
    emit syncChanged();
}

QObject *Controller::directSync() {
    if (!directSync_)
        directSync_ = new t64::DirectSync(*this);
    return directSync_;
}
QString Controller::databasePath() const { return db_->path(); }

void Controller::syncNow() {
    if (syncWorker_.isRunning() || busy())
        return;
    const auto state = syncState();
    if (!state["ready"].toBool()) {
        emit message(tr("Réglez d’abord le dossier et la phrase de passe."), true);
        return;
    }
    try {
        checkpoint();
    } catch (const std::exception &e) {
        fail(e);
        return;
    }
    const auto local = localSyncSettings();
    const auto data = dataPath_;
    const auto path = db_->path(), folder = state["folder"].toString(),
               passphrase = settings_.value("sync/passphrase").toString(),
               device = settings_.value("sync/device").toString(), user = settings_.value("sync/user").toString(),
               password = settings_.value("sync/password").toString();
    const bool remote = state["remote"].toBool();
    const qint64 lastApplied = settings_.value("sync/lastApplied", 0).toLongLong();
    runSync([=]() -> QVariantMap {
        try {
            t64::Database db(path);
            // Un serveur : le paquet se reprend dans un dossier temporaire, puis y retourne.
            QTemporaryDir transit;
            const auto bundle = QDir(remote ? transit.path() : folder).filePath(bundleName);
            t64::RemoteFolder server(QUrl(folder), user, password);
            if (bool found = false; remote)
                if (const auto error = server.download(bundleName, bundle, &found); !error.isEmpty())
                    return {{"error", error}};
            QVariantMap out{{"applied", false}};
            if (QFileInfo::exists(bundle)) {
                QMap<QString, QByteArray> files;
                if (const auto error = t64::readSyncBundle(bundle, passphrase, &files); !error.isEmpty())
                    return {{"error", error}}; // jamais réécrire un paquet qu'on n'a pas su lire
                QString author;
                const qint64 stamp = t64::syncStamp(files, &author);
                if (author != device && stamp > lastApplied) {
                    out = t64::mergeSync(db, data, files);
                    out["remoteStamp"] = stamp;
                }
            }
            // Le paquet réécrit : tout ce que cet appareil a maintenant, réunions comprises.
            const auto files = t64::gatherSync(db, data, device, local, out["remote"].toMap());
            if (const auto error = t64::writeSyncBundle(bundle, files, passphrase); !error.isEmpty())
                return {{"error", error}};
            if (remote)
                if (const auto error = server.upload(bundle, bundleName); !error.isEmpty())
                    return {{"error", error}};
            return out;
        } catch (const std::exception &e) {
            return {{"error", QString::fromUtf8(e.what())}};
        }
    }, {});
}

// Ce que l'on enverra de cet appareil, lu ici : les réglages ne se lisent pas d'un autre fil.
QVariantMap Controller::localSyncSettings() const {
    QVariantMap local;
    for (const auto &key : t64::syncedPreferences())
        if (settings_.contains(key))
            local[key] = settings_.value(key);
    QVariantList accounts;
    for (const auto &row : settings_.value("onlineAccounts").toList()) {
        auto account = row.toMap();
        account.remove("token"); // un jeton ne quitte jamais l'appareil
        account.remove("puzzleToken");
        account.remove("syncing");
        accounts << account;
    }
    local["onlineAccounts"] = accounts;
    local["profiles"] = settings_.value("profiles").toList();
    local["layouts"] = settings_.value("layouts").toList();
    return local;
}

// Un échange à la fois, hors du fil de l'interface ; `after` reçoit le résultat une fois la
// bibliothèque à jour.
void Controller::runSync(const std::function<QVariantMap()> &work, const std::function<void(const QVariantMap &)> &after) {
    syncStatus_ = tr("Synchronisation…");
    busy_ = true;
    emit busyChanged();
    emit syncChanged();
    connect(&syncWorker_, &QFutureWatcher<QVariantMap>::finished, this, [this, after] {
        const auto r = syncWorker_.result();
        busy_ = false;
        emit busyChanged();
        if (r.contains("error")) {
            syncStatus_ = tr(r["error"].toString().toUtf8().constData());
            emit message(syncStatus_, true);
        } else if (!r.contains("quiet")) {
            if (r["applied"].toBool()) {
                if (r.contains("remoteStamp"))
                    settings_.setValue("sync/lastApplied", r["remoteStamp"]);
                applySyncSettings(r["remote"].toMap());
                if (r["annotated"].toInt() > 0)
                    reader_->reloadAnnotations();
            }
            settings_.setValue("sync/last", QDateTime::currentMSecsSinceEpoch());
            syncStatus_ = r["applied"].toBool()
                              ? counted(tr("Synchronisé : %1 répertoire(s) et %2 recueil(s) reçus de l’autre appareil.")
                                            .arg(r["repertoires"].toInt())
                                            .arg(r["studies"].toInt()))
                              : tr("Synchronisé : rien de nouveau à recevoir ; le paquet de cet appareil est "
                                   "déposé.");
        }
        refreshLibrary();
        refreshRepertoires();
        emit syncChanged();
        if (after)
            after(r);
    }, Qt::SingleShotConnection);
    syncWorker_.setFuture(QtConcurrent::run(work));
}

void Controller::applySyncSettings(const QVariantMap &remote) {
    for (const auto &key : t64::syncedPreferences())
        if (remote.contains(key))
            setPreference(key, remote[key]);
    QVariantMap lists;
    for (const auto *key : {"profiles", "layouts", "onlineAccounts"})
        lists[key] = settings_.value(key).toList();
    lists = t64::uniteSettings(lists, {{"profiles", remote["profiles"]}, {"layouts", remote["layouts"]}, {"onlineAccounts", remote["onlineAccounts"]}});
    for (auto it = lists.cbegin(); it != lists.cend(); ++it)
        settings_.setValue(it.key(), it.value());
    emit profilesChanged();
    emit accountsChanged();
    emit layoutsChanged();
}

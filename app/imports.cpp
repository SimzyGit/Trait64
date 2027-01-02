// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "hardware.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QtConcurrent>
#include <utility>

QVariantMap Controller::importProgress() const {
    std::lock_guard guard(importView_->mutex);
    const auto &p = importView_->progress;
    const double rate =
        importView_->elapsed > 0 ? 1000.0 * (p.bytes - importView_->startBytes) / importView_->elapsed : 0;
    return {{"job", p.job},
            {"bytes", p.bytes},
            {"total", p.total},
            {"processed", p.processed},
            {"committed", p.committed},
            {"added", p.added},
            {"verifying", p.verifying},
            {"arranging", p.arranging},
            {"arranged", p.arranged},
            {"toArrange", p.toArrange},
            {"rate", rate},
            {"remaining", rate > 0 ? (p.total - p.bytes) / rate : 0}};
}

QString Controller::taskStatus() const {
    if (verifying_)
        return "Vérification de la bibliothèque…";
    {
        std::lock_guard guard(importView_->mutex);
        if (const auto &p = importView_->progress; p.arranging && p.toArrange > 0)
            return tr("Classement des positions · %1 %").arg(100 * p.arranged / p.toArrange);
    }
    if (libraryTask_ == "arrange")
        return tr("Préparation des tris et des recherches…");
    return QString("Traitement en cours · %1 parties lues").arg(taskProgress());
}

void Controller::arrangeLeftovers() {
    try {
        if (!db_->incomingGames() && db_->hasFacts())
            return;
        if (busy_) {
            QTimer::singleShot(30000, this, &Controller::arrangeLeftovers);
            return;
        }
    } catch (const std::exception &e) {
        qWarning("arrangeLeftovers : %s", e.what());
        return;
    }
    runLibraryTask("arrange", [view = importView_, canceled = cancelTask_](t64::Database &db, ImportResult &) {
        if (db.arrange([&](qint64 done, qint64 total) {
                std::lock_guard guard(view->mutex);
                view->progress.arranging = true;
                view->progress.arranged = done;
                view->progress.toArrange = total;
                return !canceled->load();
            }))
            db.prepareFacts(canceled);
    });
}

void Controller::importResumable(const QString &url) {
    try {
        startLargeImport(localPath(url), {});
    } catch (const std::exception &e) {
        fail(e);
    }
}

qint64 Controller::largeImport() {
    return qEnvironmentVariable("T64_LARGE_IMPORT", "33554432").toLongLong();
}
void Controller::startLargeImport(const QString &path, const QVariantMap &source) {
    try {
        if (busy_)
            throw std::runtime_error("Un traitement est déjà en cours.");
        resumeImport(db_->createImportJob(path, source));
    } catch (const std::exception &e) {
        fail(e);
    }
}
QVariantList Controller::receivedArchives() const {
    QVariantList found;
    const QDir folder(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    for (const auto &file : folder.entryInfoList({"*gigabase*.7z", "*gigabase*.zip", "*gigabase*.pgn"},
                                                 QDir::Files | QDir::Readable, QDir::Time))
        found << QVariantMap{{"name", file.fileName()},
                             {"url", QUrl::fromLocalFile(file.absoluteFilePath()).toString()}};
    return found.mid(0, 4);
}
QString Controller::skippedNote(int skipped) const {
    return skipped > 0 ? " " + counted(tr("%1 partie(s) de variantes non prises en charge (Crazyhouse, Atomic…) ou "
                                  "illisibles mises de côté.")
                                   .arg(skipped))
                       : QString();
}
// Un import est allé au bout : le PGN tiré d'une archive s'efface, et une base du catalogue
// retient sa version, d'où repartira la prochaine mise à jour. Son PGN, s'il est gros,
// s'efface aussi : la bibliothèque contient déjà tout.
void Controller::finishDownloadedBase(const ImportResult &r) {
    if (!r.error.isEmpty() || (r.operation == "resumable" && r.job["status"] != "completed"))
        return;
    QString slug = r.job["id"].toString(), file;
    if (r.operation == "resumable") {
        slug.clear();
        file = r.job["file"].toString();
        for (const auto &base : std::as_const(sources_))
            if (base.toMap()["id"] == r.job["sourceId"])
                slug = base.toMap()["slug"].toString();
        if (QFileInfo(file).absolutePath() == QFileInfo(importFolder()).absoluteFilePath())
            QFile::remove(file);
    } else if (r.operation != "source")
        return;
    if (!content_ || slug.isEmpty())
        return;
    for (const auto &value : content_->catalog()) {
        const auto item = value.toMap();
        if (item["id"] != slug || item["kind"] != "database" || !item["installed"].toBool())
            continue;
        content_->markImported(slug, item["installedVersion"].toString());
        if (QFileInfo(item["path"].toString()).size() >= largeImport())
            content_->remove(slug);
        content_->reportImport(counted(tr("Base importée : %1 nouvelle(s) partie(s), %2 déjà présente(s).")
                                           .arg(r.count)
                                           .arg(r.duplicates)));
    }
}

void Controller::resumeImport(qint64 id, const QString &replacement) {
    try {
        if (busy_)
            throw std::runtime_error("Un traitement est déjà en cours.");
        const auto job = db_->importJob(id);
        if (job["status"] == "completed")
            throw std::runtime_error("Cet import est déjà terminé.");
        const auto file = replacement.isEmpty() ? QString() : localPath(replacement);
        if (trainingActive())
            finishTraining();
        busy_ = resumableImport_ = true;
        cancelTask_->store(false);
        taskProgress_->store(job["processed"].toInt());
        {
            std::lock_guard guard(importView_->mutex);
            importView_->progress = {id,
                                     0,
                                     job["bytes"].toLongLong(),
                                     job["processed"].toLongLong(),
                                     job["added"].toLongLong(),
                                     job["processed"].toLongLong(),
                                     job["offset"].toLongLong(),
                                     true};
            importView_->elapsed = 0;
            importView_->startBytes = job["offset"].toLongLong();
        }
        const int workers =
            std::clamp(settings_.value("importWorkers", t64::recommendedImportWorkers()).toInt(), 1, 8);
        const auto databasePath = db_->path();
        const auto canceled = cancelTask_;
        const auto progress = taskProgress_;
        const auto view = importView_;
        const auto closing = closing_;
        taskPoll_.start();
        emit busyChanged();
        refreshLibrary();
        importer_.setFuture(QtConcurrent::run([=] {
            ImportResult r;
            r.operation = "resumable";
            QElapsedTimer elapsed;
            bool paused = false;
            try {
                t64::Database database(databasePath);
                r.job = database.runImportJob(
                    id,
                    [&](const t64::ImportProgress &p) {
                        std::lock_guard guard(view->mutex);
                        if (!p.verifying && !elapsed.isValid()) {
                            elapsed.start();
                            view->startBytes = p.bytes;
                        }
                        view->progress = p;
                        view->elapsed = elapsed.isValid() ? elapsed.elapsed() : 0;
                        progress->store(int(p.processed));
                        // Une pause arrête la lecture, puis les parties déjà lues se rangent ;
                        // un second clic, ou la fermeture, remet ce rangement à plus tard.
                        if (p.arranging && std::exchange(paused, false))
                            canceled->store(false);
                        const bool go = !canceled->load() && !closing->load();
                        paused = !go && !p.arranging;
                        return go;
                    },
                    file, 20000, workers);
                r.error = r.job["error"].toString();
                r.count = r.job["added"].toInt();
                r.duplicates = r.job["processed"].toInt() - r.count;
                r.skipped = r.job["skipped"].toInt();
            } catch (const std::exception &e) {
                r.error = QString::fromUtf8(e.what());
            }
            return r;
        }));
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::forgetImport(qint64 id) {
    try {
        if (busy_)
            throw std::runtime_error("Attendez la fin du traitement.");
        const auto file = db_->importJob(id)["file"].toString();
        db_->forgetImportJob(id);
        if (QFileInfo(file).absolutePath() == QFileInfo(importFolder()).absoluteFilePath())
            QFile::remove(file);
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}

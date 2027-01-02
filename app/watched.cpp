// SPDX-License-Identifier: AGPL-3.0-or-later
// Le dossier surveillé : un PGN qu'on y dépose s'importe tout seul, une fois sa copie finie.
// Et de quoi revenir sur le dernier import.
#include "controller.h"
#include "helpers.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFileSystemWatcher>

namespace {
constexpr qint64 settled = 3000; // un fichier qui a bougé depuis moins longtemps s'écrit encore
QString stamp(const QFileInfo &file) {
    return QString("%1:%2").arg(file.size()).arg(file.lastModified().toMSecsSinceEpoch());
}
} // namespace

QString Controller::watchedFolder() const {
    return settings_.value("watchedFolder").toString();
}

void Controller::setWatchedFolder(const QString &url) {
    const auto path = url.isEmpty() ? QString() : checkedPath(url);
    if (!url.isEmpty() && !QFileInfo(path).isDir()) {
        emit message(tr("Ce dossier n’existe pas."), true);
        return;
    }
    settings_.setValue("watchedFolder", path);
    settings_.remove("watchedFiles");
    emit preferencesChanged();
    watchFolder();
    emit message(path.isEmpty() ? tr("Plus aucun dossier n’est surveillé.") : tr("Les PGN déposés dans « %1 » s’importeront tout seuls.").arg(QFileInfo(path).fileName()));
}

void Controller::watchFolder() {
    if (folderWatcher_)
        folderWatcher_->deleteLater();
    folderWatcher_ = nullptr;
    const auto folder = watchedFolder();
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        return;
    folderWatcher_ = new QFileSystemWatcher({folder}, this);
    folderTimer_.setSingleShot(true);
    folderTimer_.disconnect(this);
    connect(&folderTimer_, &QTimer::timeout, this, &Controller::readWatchedFolder);
    connect(folderWatcher_, &QFileSystemWatcher::directoryChanged, this, [this] { folderTimer_.start(1000); });
    folderTimer_.start(5000); // ce qui est arrivé pendant que le logiciel était fermé
}

void Controller::readWatchedFolder() {
    const QDir folder(watchedFolder());
    if (watchedFolder().isEmpty() || !folder.exists())
        return;
    if (busy_ || trainingActive() || playing_) { // plus tard : un import ne coupe rien
        folderTimer_.start(15000);
        return;
    }
    auto known = settings_.value("watchedFiles").toMap();
    const auto files = folder.entryInfoList({"*.pgn", "*.PGN"}, QDir::Files | QDir::Readable, QDir::Time | QDir::Reversed);
    // Un fichier parti n'a plus à être retenu.
    for (auto it = known.begin(); it != known.end();)
        it = QFileInfo::exists(folder.filePath(it.key())) ? std::next(it) : known.erase(it);
    bool waiting = false;
    for (const auto &file : files) {
        if (known.value(file.fileName()).toString() == stamp(file) || !file.size())
            continue;
        if (file.lastModified().msecsTo(QDateTime::currentDateTime()) < settled) {
            waiting = true;
            continue;
        }
        known[file.fileName()] = stamp(file);
        settings_.setValue("watchedFiles", known);
        importFile(QUrl::fromLocalFile(file.absoluteFilePath()).toString());
        folderTimer_.start(2000); // le suivant, une fois celui-ci rangé
        return;
    }
    settings_.setValue("watchedFiles", known);
    if (waiting)
        folderTimer_.start(settled);
}

// Ce que le dernier import a ajouté se reconnaît à ses numéros, toujours plus grands que ceux d'avant.
void Controller::rememberImport(int added) {
    try {
        const auto now = db_->importMark();
        if (added > 0 && now.first > importBefore_.first)
            lastImport_ = {importBefore_, now, added};
        else
            lastImport_ = {};
        emit importUndoable(lastImport_.added);
    } catch (const std::exception &e) {
        qWarning("rememberImport : %s", e.what());
    }
}

void Controller::undoImport() {
    if (!lastImport_.added)
        return;
    const auto last = std::exchange(lastImport_, {});
    emit importUndoable(0);
    runLibraryTask("library", [last](t64::Database &db, ImportResult &r) {
        r.detail = counted(tr("Import annulé : %n partie(s) mise(s) à la corbeille.", nullptr, db.undoImport(last.before, last.after)));
    });
}

// ---- Nettoyage et statistiques d'une base ----

void Controller::requestOddities() {
    readSheet(13, [](t64::Database &db) { return db.oddities(200); }, [this](const QVariantMap &found) { emit odditiesReady(found); });
}

void Controller::fixSwappedDates() {
    runLibraryTask("library", [](t64::Database &db, ImportResult &r) { r.detail = counted(tr("%n date(s) corrigée(s).", nullptr, db.fixSwappedDates())); });
}

void Controller::requestBaseReport(qint64 source) {
    readSheet(14, [source](t64::Database &db) {
        auto report = db.baseReport(source);
        report["source"] = source;
        return report;
    }, [this](const QVariantMap &report) { emit baseReportReady(report); });
}

// ---- Recherches enchaînées ----

// Une recherche gardée par l'écran (numéro de résultat, cases cochées) devient celle que lit la base.
QVariantMap Controller::searchStep(const QVariantMap &saved) const {
    static const QStringList results{"", "1-0", "0-1", "1/2-1/2", "*"};
    auto filters = openingFilters(saved["filters"].toMap());
    filters.remove("chain");
    if (saved["pawns"].toBool())
        filters["pawnStructure"] = true;
    return {{"join", saved["join"]}, {"query", saved["text"].toString().trimmed()}, {"result", results.value(saved["result"].toInt())},
            {"favorite", saved["favorite"]}, {"trash", saved["trash"]}, {"filters", filters},
            {"position", saved["position"].toBool() ? QString::fromStdString(game_.nodes[size_t(node_)].fen) : QString()}};
}

// Le nombre de parties restantes après chaque étape, sans toucher à la liste affichée.
void Controller::countChain(const QVariantList &steps) {
    QVariantList chain;
    for (const auto &step : steps)
        chain << searchStep(step.toMap());
    readSheet(15, [chain](t64::Database &db) {
        QVariantList counts;
        for (const auto count : db.chainSearch(chain))
            counts << count;
        return QVariantMap{{"counts", counts}};
    }, [this](const QVariantMap &out) { emit chainCounted(out["counts"].toList()); });
}

void Controller::countSavedSearches() {
    QVariantList steps;
    for (const auto &saved : savedSearches()) {
        const auto one = saved.toMap();
        auto step = searchStep(one);
        if (const auto chain = one["filters"].toMap()["chain"].toList(); !chain.isEmpty()) {
            QVariantList inner;
            for (const auto &each : chain)
                inner << searchStep(each.toMap());
            auto filters = step["filters"].toMap();
            filters["chain"] = inner;
            step["filters"] = filters;
        }
        steps << step;
    }
    readSheet(16, [steps](t64::Database &db) {
        QVariantList counts;
        for (const auto &step : steps)
            try {
                counts << db.countSearch(step.toMap());
            } catch (const std::exception &) { // un filtre d'une autre version : sa recherche reste lisible
                counts << -1;
            }
        return QVariantMap{{"counts", counts}};
    }, [this](const QVariantMap &out) { emit searchCounts(out["counts"].toList()); });
}

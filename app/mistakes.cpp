// SPDX-License-Identifier: AGPL-3.0-or-later
// S'exercer sur ses propres fautes : le lot de problèmes livré avec le logiciel, et les
// positions tirées des bilans de ses parties Lichess, Chess.com ou à la pendule.
#include "controller.h"
#include "puzzles.h"
#include <QFile>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QtConcurrentRun>

QStringList Controller::ownNames() const {
    QStringList names;
    for (int i = 0; i < profiles().size(); ++i)
        for (const auto &name : profileNames(i))
            if (!name.isEmpty() && !names.contains(name, Qt::CaseInsensitive))
                names << name;
    return names;
}

static constexpr int packVersion = 1;

void Controller::initMistakes() {
    // Un bilan de profil finit une partie toutes les quelques secondes : on relève par lots.
    mistakeTimer_.setSingleShot(true);
    // Les coups appris se suivent vite : les listes se relisent une fois, à la fin.
    learnedTimer_.setSingleShot(true);
    learnedTimer_.setInterval(600);
    connect(&learnedTimer_, &QTimer::timeout, this, [this] { refreshRepertoires(); });
    connect(&mistakeTimer_, &QTimer::timeout, this, [this] { harvestMistakes(mistakesAnnounced_); });
    connect(&analysisQueue_, &t64::AnalysisQueue::completed, this, [this] {
        if (!mistakeTimer_.isActive())
            mistakeTimer_.start(8000);
    });
    connect(&mistakeWorker_, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const auto r = mistakeWorker_.result();
        if (r.contains("pack"))
            settings_.setValue("puzzlePack", packVersion);
        if (const auto error = r["error"].toString(); !error.isEmpty()) {
            if (mistakesAnnounced_)
                emit message(error, true);
        } else if (r["pack"].toInt() > 0 || r["found"].toInt() > 0 || r["again"].toInt() > 0) {
            puzzleOpenings_.clear();
            refreshPuzzleStats();
            if (r["found"].toInt() > 0)
                emit message(counted(tr("%n exercice(s) de plus, tiré(s) de vos propres parties.", nullptr, r["found"].toInt())));
        } else if (mistakesAnnounced_ && r.contains("games"))
            emit message(tr("Aucune nouvelle faute à travailler dans vos bilans."));
        mistakesAnnounced_ = false;
        emit puzzlesChanged();
        // Il reste des bilans à relever : la suite, sans tenir la bibliothèque d'un trait.
        if (r["games"].toInt() >= 200)
            mistakeTimer_.start(200);
    });
}

void Controller::installPuzzlePack() {
    // Noté une fois le lot en place : une fermeture en cours de route le fait reprendre.
    if (settings_.value("puzzlePack").toInt() >= packVersion)
        return;
    if (mistakeWorker_.isRunning()) {
        QTimer::singleShot(1000, this, &Controller::installPuzzlePack);
        return;
    }
    mistakeWorker_.setFuture(QtConcurrent::run([path = db_->path()] {
        QVariantMap out;
        try {
            QTemporaryDir folder;
            const auto file = folder.filePath("puzzles.csv.zst");
            if (!QFile::copy(":/assets/content/problemes.csv.zst", file))
                throw std::runtime_error("Lot de problèmes illisible.");
            t64::Database database(path);
            int added = 0;
            t64::readLichessPuzzles(file, 50000, 0, 0, [&](std::vector<t64::PuzzleRecord> &&batch) {
                std::vector<t64::Puzzle> rows;
                rows.reserve(batch.size());
                for (auto &p : batch)
                    rows.push_back({p.ref, p.fen, p.solution, p.themes, "lichess", p.rating, p.popularity, p.openings});
                added += database.addPuzzles(rows);
            });
            out["pack"] = added;
        } catch (const std::exception &e) {
            out["error"] = QString::fromUtf8(e.what());
        }
        return out;
    }));
    emit puzzlesChanged();
}

void Controller::harvestMistakes(bool announce) {
    const auto names = ownNames();
    if (names.isEmpty())
        return;
    mistakesAnnounced_ |= announce;
    if (mistakeWorker_.isRunning()) {
        mistakeTimer_.start(1000);
        return;
    }
    mistakeWorker_.setFuture(QtConcurrent::run([path = db_->path(), names, chosen = settings_.value("humanElo", 0).toInt(), closing = closing_] {
        try {
            t64::Database db(path);
            const auto found = db.harvestMistakes(names);
            // Ce que trouve plus d'un joueur sur deux de ce niveau se travaille d'abord.
            const int elo = chosen > 0 ? chosen : levelFor(db.recentRating(names));
            db.labelPeers([elo](const QString &fen, const QString &uci) {
                return t64::Maia::instance().look(fen, elo, elo).share(uci) >= .5;
            }, *closing);
            return found;
        } catch (const std::exception &e) {
            return QVariantMap{{"error", QString::fromUtf8(e.what())}};
        }
    }));
    emit puzzlesChanged();
}

int Controller::queueRecentReviews(int count) {
    constexpr int depth = 14; // assez pour voir une faute, quelques secondes par partie
    auto config = analysisConfig(1500, depth);
    config["multiPV"] = 1;
    if (!QFileInfo(config["enginePath"].toString()).isExecutable())
        throw std::runtime_error("Choisissez un moteur UCI dans les paramètres.");
    const auto ids = db_->gamesToReviewFor(ownNames(), depth, count);
    for (const auto &value : ids)
        analysisQueue_.enqueue(QString::fromStdString(db_->load(value.toLongLong()).pgn()), config, false,
                               value.toLongLong());
    return int(ids.size());
}

void Controller::practiseMistakes(bool review) {
    try {
        if (ownNames().isEmpty())
            throw std::runtime_error("Créez d’abord votre profil (page Profils) avec votre compte Lichess ou Chess.com.");
        if (review) {
            const int queued = queueRecentReviews(30);
            emit message(queued ? counted(tr("%n partie(s) relue(s) en arrière-plan : vos fautes arriveront ici une à une.",
                                     nullptr, queued))
                                : tr("Vos dernières parties sont déjà toutes relues."));
        }
        harvestMistakes(!review);
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::exportMistakes(const QString &url) {
    try {
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        const auto bytes = db_->mistakesPgn();
        QSaveFile output(path);
        if (!output.open(QIODevice::WriteOnly) || output.write(bytes) != bytes.size() || !output.commit())
            throw std::runtime_error(output.errorString().toStdString());
        emit message(tr("Vos fautes sont exportées en PGN."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

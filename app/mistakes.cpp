// SPDX-License-Identifier: AGPL-3.0-or-later
// S'exercer sur ses propres fautes : le lot de problèmes livré avec le logiciel, et les
// positions tirées des bilans de ses parties Lichess, Chess.com ou à la pendule.
#include "controller.h"
#include "puzzles.h"
#include <QFile>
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

void Controller::initMistakes() {
    // Un bilan de profil finit une partie toutes les quelques secondes : on relève par lots.
    mistakeTimer_.setSingleShot(true);
    connect(&mistakeTimer_, &QTimer::timeout, this, [this] { harvestMistakes(mistakesAnnounced_); });
    connect(&analysisQueue_, &t64::AnalysisQueue::completed, this, [this] {
        if (!mistakeTimer_.isActive())
            mistakeTimer_.start(8000);
    });
    connect(&mistakeWorker_, &QFutureWatcher<QVariantMap>::finished, this, [this] {
        const auto r = mistakeWorker_.result();
        if (const auto error = r["error"].toString(); !error.isEmpty()) {
            if (mistakesAnnounced_)
                emit message(error, true);
        } else if (r["pack"].toInt() > 0 || r["found"].toInt() > 0 || r["again"].toInt() > 0) {
            puzzleOpenings_.clear();
            refreshPuzzleStats();
            if (r["found"].toInt() > 0)
                emit message(tr("%n exercice(s) de plus, tiré(s) de vos propres parties.", nullptr, r["found"].toInt()));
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
    constexpr int packVersion = 1;
    if (settings_.value("puzzlePack").toInt() >= packVersion)
        return;
    if (mistakeWorker_.isRunning()) {
        QTimer::singleShot(1000, this, &Controller::installPuzzlePack);
        return;
    }
    settings_.setValue("puzzlePack", packVersion);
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
    mistakeWorker_.setFuture(QtConcurrent::run([path = db_->path(), names] {
        try {
            return t64::Database(path).harvestMistakes(names);
        } catch (const std::exception &e) {
            return QVariantMap{{"error", QString::fromUtf8(e.what())}};
        }
    }));
    emit puzzlesChanged();
}

int Controller::queueRecentReviews(int count) {
    constexpr int depth = 14; // assez pour voir une faute, quelques secondes par partie
    auto config = analysisConfig(1500, -1, depth);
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
            emit message(queued ? tr("%n partie(s) relue(s) en arrière-plan : vos fautes arriveront ici une à une.",
                                     nullptr, queued)
                                : tr("Vos dernières parties sont déjà toutes relues."));
        }
        harvestMistakes(!review);
    } catch (const std::exception &e) {
        fail(e);
    }
}

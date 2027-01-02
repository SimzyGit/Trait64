// SPDX-License-Identifier: AGPL-3.0-or-later
// Puzzle training: bank import, selection near the player's rating, solving and rating.
#include "puzzles.h"
#include "controller.h"
#include "device.h"
#include "tactics.h"
#include "require.h"
#include <QCryptographicHash>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#ifdef Q_OS_ANDROID
#include <QtCore/qcoreapplication_platform.h>
#include <QJniObject>
#endif
#include <QtConcurrent>
#include <cmath>
using t64::require;

namespace {
QString qs(const std::string &text) {
    return QString::fromStdString(text);
}
int squareIndex(const QString &sq) {
    return sq.size() == 2 && sq[0] >= 'a' && sq[0] <= 'h' && sq[1] >= '1' && sq[1] <= '8'
               ? (sq[1].unicode() - '1') * 8 + sq[0].unicode() - 'a'
               : -1;
}
} // namespace

QVariantMap Controller::puzzles() const {
    auto state = puzzleStats_;
    state["rating"] = settings_.value("puzzleRating", 1500).toInt();
    state["active"] = puzzleId_ != 0;
    state["current"] = puzzle_;
    state["harvesting"] = mistakeWorker_.isRunning();
    state["started"] = puzzleStarted_;
    auto rush = rush_;
    if (rushActive() && rush["seconds"].toInt() > 0)
        rush["remaining"] = std::max<qint64>(0, (rush["deadline"].toLongLong() - QDateTime::currentMSecsSinceEpoch() + 999) / 1000);
    rush["best"] = settings_.value("rushBest").toMap();
    rush["history"] = settings_.value("rushHistory").toList();
    state["rush"] = rush;
    auto daily = settings_.value("dailyPuzzle").toMap();
    const auto today = QDate::currentDate();
    const auto last = QDate::fromString(daily["date"].toString(), Qt::ISODate);
    // Une série dont le dernier jour n'est ni aujourd'hui ni hier est rompue.
    if (!(daily["success"].toBool() && last >= today.addDays(-1)))
        daily["streak"] = 0;
    daily["done"] = last == today;
    state["daily"] = daily;
    auto running = series_;
    running.remove("ids");
    if (seriesActive() && running["minutes"].toInt())
        running["remaining"] = std::max<qint64>(0, (running["deadline"].toLongLong() - QDateTime::currentMSecsSinceEpoch() + 999) / 1000);
    state["series"] = running;
    auto series = settings_.value("woodpecker").toMap();
    if (!series.isEmpty()) {
        series.remove("ids");
        series["count"] = settings_.value("woodpecker").toMap()["ids"].toList().size();
        series["active"] = woodpecker_ && puzzleId_ != 0;
        state["woodpecker"] = series;
    }
    return state;
}

void Controller::refreshPuzzleStats() {
    try {
        puzzleStats_ = db_->puzzleStats();
        puzzleStats_["mistakes"] = db_->mistakeThemes();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::startPuzzle(const QString &theme, const QString &source) {
    leaveSeries();
    woodpecker_ = daily_ = false;
    if (rushActive())
        endRush({});
    servePuzzle(theme, source);
}

void Controller::startWoodpecker(int count, const QString &theme, const QString &source) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        const auto ids = db_->pickPuzzles(std::clamp(count, 10, 1000),
                                          settings_.value("puzzleRating", 1500).toInt(), 200, theme, source);
        require(!ids.isEmpty(), "Aucun puzzle pour cette série : importez la base Lichess, ou élargissez le thème.");
        QVariantList list;
        for (auto id : ids)
            list << id;
        beginWoodpecker(list, theme, source);
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::beginWoodpecker(const QVariantList &ids, const QString &theme, const QString &source) {
    if (rushActive())
        endRush({});
    settings_.setValue("woodpecker", QVariantMap{{"ids", ids},
                                                 {"theme", theme},
                                                 {"source", source},
                                                 {"cycle", 1},
                                                 {"index", 0},
                                                 {"solved", 0},
                                                 {"seconds", 0.0},
                                                 {"cycles", QVariantList()}});
    continueWoodpecker();
}

void Controller::continueWoodpecker() {
    if (settings_.value("woodpecker").toMap().isEmpty())
        return;
    leaveSeries();
    woodpecker_ = true;
    daily_ = false;
    servePuzzle({}, {});
}

void Controller::stopWoodpecker() {
    woodpecker_ = false;
    settings_.remove("woodpecker");
    emit puzzlesChanged();
}

void Controller::servePuzzle(const QString &theme, const QString &source) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        if (trainingActive() && !puzzleId_)
            finishTraining();
        const int rating = settings_.value("puzzleRating", 1500).toInt();
        QVariantMap next;
        if (rushActive() && !rush_.value("ids").toList().isEmpty()) {
            const auto ids = rush_.value("ids").toList();
            if (rushSeen_.size() >= ids.size()) {
                endRush(tr("Plus de puzzles disponibles."));
                return;
            }
            next = db_->puzzle(ids[rushSeen_.size()].toLongLong());
            require(!next.isEmpty(), "Un puzzle du duel a disparu de la base.");
            rushSeen_ << next["id"].toLongLong();
        } else if (rushActive()) {
            // Chaque puzzle résolu monte la barre de 60 points, à partir de 600 ; jamais
            // deux fois le même puzzle dans une course.
            const int target = std::min(2900, 600 + 60 * rush_.value("score").toInt());
            for (const int spread : {80, 200, 500}) {
                for (const auto id : db_->pickPuzzles(12, target, spread, {}, "lichess"))
                    if (!rushSeen_.contains(id)) {
                        next = db_->puzzle(id);
                        break;
                    }
                if (!next.isEmpty())
                    break;
            }
            if (next.isEmpty()) {
                endRush(tr("Plus de puzzles disponibles."));
                return;
            }
            rushSeen_ << next["id"].toLongLong();
        } else if (seriesActive()) {
            const int index = series_.value("index").toInt();
            const auto ids = series_.value("ids").toList();
            if (index >= ids.size())
                return; // le bilan arrive
            next = db_->puzzle(ids[index].toLongLong());
            require(!next.isEmpty(), "Ce puzzle de la série a disparu de la base : recommencez une série.");
        } else if (daily_) {
            next = db_->dailyPuzzle(QDate::currentDate());
            require(!next.isEmpty(), "Le puzzle du jour demande la base de puzzles Lichess : importez-la d’abord.");
        } else if (woodpecker_) {
            const auto series = settings_.value("woodpecker").toMap();
            const auto ids = series["ids"].toList();
            require(!ids.isEmpty(), "Aucune série Woodpecker en cours.");
            next = db_->puzzle(ids.value(series["index"].toInt() % ids.size()).toLongLong());
            require(!next.isEmpty(), "Ce puzzle de la série a disparu de la base : recommencez une série.");
        } else {
            // Les puzzles manqués dont le délai est passé d'abord : c'est en les revoyant
            // qu'on progresse, pas en en découvrant toujours de nouveaux.
            next = db_->duePuzzle(theme, source);
            if (next.isEmpty())
                next = db_->nextPuzzle(rating, 150, theme, source);
        }
        require(!next.isEmpty(),
             source == "library"
                 ? "Aucun mat tiré de la bibliothèque : « Tirer des mats de la bibliothèque »."
             : source == "recent" ? "Aucun puzzle tiré des parties récentes : « Chercher dans les parties récentes »."
             : source == "mine" ? "Aucun puzzle tiré de vos parties : analysez une partie (Bilan), "
                                  "puis « Créer des puzzles depuis les erreurs »."
                                : "Aucun puzzle disponible : importez la base Lichess, ou élargissez "
                                  "le thème.");
        if (!puzzleId_) {
            beforeTraining_ = game_;
            beforeNode_ = node_;
            beforeId_ = gameId_;
            beforeDirty_ = dirty_;
            beforeFlipped_ = flipped_;
        }
        cancelReview();
        stopPlaying();
        puzzleTheme_ = theme;
        puzzleSource_ = source;
        puzzle_ = next;
        if (next["source"] == "mine")
            puzzle_["origin"] = db_->puzzleOrigin(next["id"].toLongLong());
        puzzleId_ = next["id"].toLongLong();
        if (const auto own = db_->puzzleNote(puzzleId_); !own.isEmpty())
            puzzle_["own"] = own;
        cardId_ = 0;
        repertoireExercise_.clear();
        solution_ = next["solution"].toString().split(' ', Qt::SkipEmptyParts);
        solutionIndex_ = 0;
        trainingComplete_ = trainingFailed_ = false;
        trainingMistake_.clear();
        game_ = t64::Game(next["fen"].toString().toStdString());
        node_ = 0;
        selected_ = -1;
        flipped_ = game_.boardAt(0).sideToMove() == chess::Color::BLACK;
        game_.tags["White"] = QString("Puzzle %1").arg(next["rating"].toInt()).toStdString();
        game_.tags["Black"] = next["source"] == "mine"      ? "Mes erreurs"
                              : next["source"] == "library" ? "Bibliothèque"
                              : next["source"] == "recent" ? "Parties récentes"
                                                            : "Lichess";
        forgetEngineLines();
        emit engineChanged();
        puzzleClock_.start();
        puzzleStarted_ = QDateTime::currentMSecsSinceEpoch();
        refresh();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::startDailyPuzzle() {
    leaveSeries();
    woodpecker_ = false;
    if (rushActive())
        endRush({});
    daily_ = true;
    servePuzzle({}, {});
    if (!puzzleId_)
        daily_ = false;
}

// Seule la première tentative du jour compte ; la série s'allonge d'un jour à l'autre tant
// que le puzzle est résolu sans aide.
void Controller::recordDaily(bool success) {
    daily_ = false;
    const auto today = QDate::currentDate();
    auto daily = settings_.value("dailyPuzzle").toMap();
    if (daily["date"].toString() == today.toString(Qt::ISODate))
        return;
    const bool chained = daily["success"].toBool() &&
                         QDate::fromString(daily["date"].toString(), Qt::ISODate) == today.addDays(-1);
    const int streak = success ? (chained ? daily["streak"].toInt() : 0) + 1 : 0;
    daily["date"] = today.toString(Qt::ISODate);
    daily["success"] = success;
    daily["streak"] = streak;
    daily["best"] = std::max(streak, daily["best"].toInt());
    settings_.setValue("dailyPuzzle", daily);
}

QVariantList Controller::puzzleOpenings() {
    if (puzzleOpenings_.isEmpty())
        try {
            puzzleOpenings_ = db_->puzzleOpenings();
        } catch (const std::exception &e) {
            fail(e);
        }
    return puzzleOpenings_;
}

void Controller::nextPuzzle() {
    servePuzzle(puzzleTheme_, puzzleSource_);
}

void Controller::puzzleHint() {
    if (!puzzleId_ || rushActive() || seriesStrict() || trainingComplete_ || solutionIndex_ >= solution_.size())
        return;
    // A hint shows which piece moves; like the solution, it makes the attempt a failure.
    trainingFailed_ = true;
    selected_ = squareIndex(solution_[solutionIndex_].left(2));
    refresh();
    emit message(tr("Indice : la pièce en %1 doit jouer.").arg(solution_[solutionIndex_].left(2)));
}

bool Controller::acceptPuzzleMate(const QString &uci) {
    // Lichess accepts any mate on the final move, not only the stored one.
    if (!puzzleId_ || solutionIndex_ + 1 != solution_.size())
        return false;
    try {
        auto board = game_.boardAt(node_);
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        for (const auto &move : legal)
            if (qs(chess::uci::moveToUci(move)) == uci) {
                board.makeMove(move);
                chess::Movelist replies;
                chess::movegen::legalmoves(replies, board);
                return replies.empty() && board.inCheck();
            }
    } catch (const std::exception &) {
    }
    return false;
}

void Controller::finishPuzzle() {
    if (rushActive()) {
        // En course, une erreur a déjà fait passer au suivant : ici, le puzzle est résolu.
        rush_["score"] = rush_.value("score").toInt() + 1;
        recordRushAttempt(true);
        emit puzzlesChanged();
        QTimer::singleShot(250, this, [this, id = puzzleId_] {
            if (rushActive() && puzzleId_ == id)
                nextPuzzle();
        });
        return;
    }
    const bool success = !trainingFailed_;
    if (seriesActive()) {
        scoreSeries(success);
        return;
    }
    const double seconds = puzzleClock_.elapsed() / 1000.0;
    const int before = settings_.value("puzzleRating", 1500).toInt();
    if (woodpecker_) {
        // Les mêmes puzzles reviennent à chaque cycle : le classement n'en tient pas compte,
        // seuls le score et le temps du cycle comptent.
        try {
            db_->recordPuzzle(puzzleId_, success, seconds, before);
        } catch (const std::exception &e) {
            fail(e);
        }
        auto series = settings_.value("woodpecker").toMap();
        const int size = series["ids"].toList().size();
        series["solved"] = series["solved"].toInt() + (success ? 1 : 0);
        series["seconds"] = series["seconds"].toDouble() + seconds;
        series["index"] = series["index"].toInt() + 1;
        QString done;
        if (series["index"].toInt() >= size) {
            auto cycles = series["cycles"].toList();
            cycles << QVariantMap{{"solved", series["solved"]}, {"seconds", qRound(series["seconds"].toDouble())}};
            done = tr("Cycle %1 terminé : %2/%3 en %4 min.")
                       .arg(series["cycle"].toInt())
                       .arg(series["solved"].toInt())
                       .arg(size)
                       .arg(qRound(series["seconds"].toDouble() / 60));
            series["cycles"] = cycles;
            series["cycle"] = series["cycle"].toInt() + 1;
            series["index"] = series["solved"] = 0;
            series["seconds"] = 0.0;
        }
        settings_.setValue("woodpecker", series);
        refreshPuzzleStats();
        emit message(!done.isEmpty() ? done
                     : success       ? tr("Résolu en %1 s · %2/%3 du cycle.")
                                     .arg(qRound(seconds))
                                     .arg(series["index"].toInt())
                                     .arg(size)
                                     : tr("Manqué · %1/%2 du cycle.").arg(series["index"].toInt()).arg(size));
        return;
    }
    const int difficulty = puzzle_.value("rating").toInt();
    const double expected = 1.0 / (1.0 + std::pow(10.0, (difficulty - before) / 400.0));
    const int after =
        std::clamp(int(std::lround(before + 32 * ((success ? 1.0 : 0.0) - expected))), 100, 3500);
    settings_.setValue("puzzleRating", after);
    try {
        db_->recordPuzzle(puzzleId_, success, seconds, after);
    } catch (const std::exception &e) {
        fail(e);
    }
    if (daily_)
        recordDaily(success);
    refreshPuzzleStats();
    // Fini après un indice ou une erreur, un puzzle vaut encore une étoile : il est mené au bout.
    if (childMode()) {
        giveStars(success ? 3 : 1);
        return;
    }
    const auto delta = QString("%1%2").arg(after >= before ? "+" : "").arg(after - before);
    emit message(success
                     ? tr("Résolu en %1 s ! Classement %2 (%3).").arg(qRound(seconds)).arg(after).arg(delta)
                     : tr("Puzzle terminé avec aide. Classement %1 (%2).").arg(after).arg(delta));
}

void Controller::importPuzzles(const QString &url, int max, int minRating, int maxRating) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        const auto path = localPath(url);
        require(QFileInfo(path).isFile(), "Fichier de puzzles introuvable.");
        busy_ = true;
        cancelTask_->store(false);
        taskProgress_->store(0);
        taskPoll_.start();
        emit busyChanged();
        const auto databasePath = db_->path();
        const auto canceled = cancelTask_;
        const auto progress = taskProgress_;
        max = std::clamp(max, 1, 6000000);
        importer_.setFuture(QtConcurrent::run([=] {
            ImportResult r;
            r.operation = "puzzles";
            try {
                t64::Database database(databasePath);
                int read = 0;
                t64::readLichessPuzzles(
                    path, max, minRating, maxRating,
                    [&](std::vector<t64::PuzzleRecord> &&batch) {
                        std::vector<t64::Puzzle> rows;
                        rows.reserve(batch.size());
                        for (auto &p : batch)
                            rows.push_back(
                                {p.ref, p.fen, p.solution, p.themes, "lichess", p.rating, p.popularity, p.openings});
                        r.count += database.addPuzzles(rows);
                        read += int(batch.size());
                        progress->store(read);
                    },
                    canceled);
                r.duplicates = read - r.count;
            } catch (const std::exception &e) {
                r.canceled = canceled->load();
                r.error = QString::fromUtf8(e.what());
            }
            return r;
        }));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Les mats qui terminent les parties de la bibliothèque, en un, deux ou trois coups. Chaque
// coup du vainqueur, sauf le dernier où tout mat est accepté, doit être le seul à forcer
// le mat : un puzzle à deux solutions refuserait la bonne. Le solveur le vérifie.
void Controller::harvestLibraryMates() {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        busy_ = true;
        cancelTask_->store(false);
        taskProgress_->store(0);
        taskPoll_.start();
        emit busyChanged();
        importer_.setFuture(QtConcurrent::run([databasePath = db_->path(), canceled = cancelTask_,
                                               progress = taskProgress_] {
            ImportResult r;
            r.operation = "puzzles";
            try {
                t64::Database database(databasePath);
                std::vector<t64::Puzzle> rows;
                int read = 0;
                for (const auto &game : database.gamesEndingInMate(20000)) {
                    if (canceled->load() || rows.size() >= 2000)
                        break;
                    progress->store(++read);
                    const auto line = game.mainline();
                    for (int moves = 1; moves <= 3; ++moves) {
                        const int plies = 2 * moves - 1, start = int(line.size()) - 1 - plies;
                        if (start < 0)
                            break;
                        bool unique = true;
                        for (int k = 0; k + 1 < plies && unique; k += 2) {
                            const auto found = t64::forcedMates(game.boardOf(line[start + k]), moves - k / 2);
                            unique = found && found->size() == 1 &&
                                     chess::uci::moveToUci(found->front(), false) ==
                                         game.nodes[line[start + k + 1]].uci;
                        }
                        if (!unique)
                            continue;
                        QStringList solution;
                        for (int i = 1; i <= plies; ++i)
                            solution << QString::fromStdString(game.nodes[line[start + i]].uci);
                        const auto fen = QString::fromStdString(game.nodes[line[start]].fen);
                        const auto ref =
                            "library:" + QCryptographicHash::hash((fen + ' ' + solution.join(' ')).toUtf8(),
                                                                  QCryptographicHash::Sha1)
                                             .toHex();
                        rows.push_back({ref, fen, solution.join(' '), QString("mate mateIn%1").arg(moves),
                                        "library", 900 + 400 * (moves - 1), 0, {}});
                    }
                }
                r.count = database.addPuzzles(rows);
                r.duplicates = int(rows.size()) - r.count;
                r.canceled = canceled->load();
            } catch (const std::exception &e) {
                r.error = QString::fromUtf8(e.what());
            }
            return r;
        }));
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::createMistakePuzzles() {
    try {
        require(!busy_, "Traitement en cours.");
        require(!game_.chess960, "Les puzzles sont limités aux échecs classiques.");
        require(!review_.isEmpty(), "Analysez d'abord la partie (Bilan).");
        std::vector<t64::Puzzle> rows;
        for (const auto &v : review_) {
            const auto row = v.toMap();
            if (row["loss"].toInt() < 100 || row["best"].toString().isEmpty())
                continue;
            auto line = row["best"].toString().split(' ', Qt::SkipEmptyParts);
            // The solver plays the first and the last move: keep an odd number of plies, at most five.
            while (line.size() > 5 || (line.size() > 1 && line.size() % 2 == 0))
                line.removeLast();
            const auto fen = row["fen"].toString();
            const auto ref = "mine:" + QCryptographicHash::hash((fen + ' ' + line.join(' ')).toUtf8(),
                                                                QCryptographicHash::Sha1)
                                           .toHex();
            // Rated by the size of the mistake: larger misses are usually easier to see.
            const int rating = row["loss"].toInt() >= 250 ? 1300 : 1600;
            rows.push_back({ref, fen, line.join(' '), row["label"].toString().toLower(), "mine", rating, 0, {}});
        }
        const int added = db_->addPuzzles(rows);
        refreshPuzzleStats();
        publish();
        emit message(counted(tr("%1 puzzle(s) créé(s) depuis les erreurs, %2 déjà présent(s).")
                         .arg(added)
                         .arg(int(rows.size()) - added)));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::startRush(int seconds) {
    launchRush(seconds, {});
}

// Le duel tire d'avance une suite de puzzles de plus en plus durs : les deux joueurs
// affrontent exactement les mêmes.
void Controller::startDuel(int seconds, const QString &first, const QString &second) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        QVariantList ids;
        for (int k = 0; k < 90; ++k) {
            const auto p = db_->nextPuzzle(std::min(2900, 600 + 60 * k), 60, {}, "lichess");
            if (!p.isEmpty() && !ids.contains(p["id"]))
                ids << p["id"];
        }
        require(!ids.isEmpty(), "Le duel demande la base de puzzles Lichess : importez-la d’abord.");
        const auto a = first.trimmed().isEmpty() ? tr("Joueur 1") : first.trimmed();
        const auto b = second.trimmed().isEmpty() ? tr("Joueur 2") : second.trimmed();
        launchRush(seconds, ids);
        if (rushActive()) {
            rush_["duel"] = QVariantMap{{"names", QStringList{a, b}}, {"scores", QVariantList()}, {"turn", 0}};
            emit puzzlesChanged();
            emit message(tr("Duel : à %1 de jouer.").arg(a));
        }
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::continueDuel() {
    auto duel = rush_.value("duel").toMap();
    if (rushActive() || duel.isEmpty() || duel["turn"].toInt() != 1)
        return;
    const auto ids = rush_.value("ids").toList();
    launchRush(rush_.value("seconds").toInt(), ids);
    if (rushActive()) {
        rush_["duel"] = duel;
        emit puzzlesChanged();
    }
}

void Controller::launchRush(int seconds, const QVariantList &ids) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        const bool stocked = !ids.isEmpty() || !db_->pickPuzzles(1, 1500, 3000, {}, "lichess").isEmpty();
        require(stocked, "La course demande la base de puzzles Lichess : importez-la d’abord.");
        leaveSeries();
        woodpecker_ = daily_ = false;
        if (rushActive())
            endRush({});
        if (trainingActive() && !puzzleId_)
            finishTraining(); // avant la course : sinon il l'arrêterait aussitôt
        seconds = seconds > 0 ? std::clamp(seconds, 60, 900) : 0;
        rushSeen_.clear();
        rush_ = {{"active", true},
                 {"seconds", seconds},
                 {"score", 0},
                 {"errors", 0},
                 {"ids", ids},
                 {"deadline", QDateTime::currentMSecsSinceEpoch() + qint64(seconds) * 1000}};
        rushTimer_.setInterval(250);
        connect(&rushTimer_, &QTimer::timeout, this, &Controller::tickRush, Qt::UniqueConnection);
        if (seconds > 0)
            rushTimer_.start();
        servePuzzle({}, {});
        if (!puzzleId_)
            endRush({});
    } catch (const std::exception &e) {
        rush_.clear();
        fail(e);
    }
}

void Controller::stopRush() {
    if (rushActive())
        endRush(tr("Course arrêtée."));
}

void Controller::tickRush() {
    if (!rushActive()) {
        rushTimer_.stop();
        return;
    }
    if (QDateTime::currentMSecsSinceEpoch() >= rush_.value("deadline").toLongLong())
        endRush(tr("Temps écoulé !"));
    else
        emit puzzlesChanged();
}

// Une erreur en course : le puzzle est perdu, le suivant arrive aussitôt ; à la troisième,
// la course s'arrête.
void Controller::rushMiss() {
    rush_["errors"] = rush_.value("errors").toInt() + 1;
    trainingComplete_ = true;
    recordRushAttempt(false);
    if (rush_.value("errors").toInt() >= 3) {
        endRush(tr("Trois erreurs."));
        return;
    }
    emit puzzlesChanged();
    QTimer::singleShot(600, this, [this, id = puzzleId_] {
        if (rushActive() && puzzleId_ == id)
            nextPuzzle();
    });
}

// La tentative compte dans les statistiques et les révisions (un puzzle raté revient plus
// tard), sans toucher au classement : la course a son propre score.
void Controller::recordRushAttempt(bool success) {
    try {
        db_->recordPuzzle(puzzleId_, success, puzzleClock_.elapsed() / 1000.0,
                          settings_.value("puzzleRating", 1500).toInt());
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::endRush(const QString &why) {
    rushTimer_.stop();
    const int score = rush_.value("score").toInt(), seconds = rush_.value("seconds").toInt();
    rush_["active"] = false;
    trainingComplete_ = true;
    auto duel = rush_.value("duel").toMap();
    if (!duel.isEmpty()) {
        // En duel, ni record ni historique : seul compte l'écart entre les deux joueurs.
        const auto names = duel["names"].toStringList();
        auto scores = duel["scores"].toList();
        scores << score;
        duel["scores"] = scores;
        duel["turn"] = scores.size();
        rush_["duel"] = duel;
        refresh();
        emit puzzlesChanged();
        if (scores.size() == 1)
            emit message(tr("%1 %2 marque %3. Au tour de %4 : mêmes puzzles, même temps.")
                             .arg(why, names.value(0))
                             .arg(score)
                             .arg(names.value(1)));
        else {
            const int a = scores[0].toInt(), b = scores[1].toInt();
            emit message(a == b ? tr("%1 Égalité, %2 partout.").arg(why).arg(a)
                                : tr("%1 %2 gagne le duel, %3 à %4.")
                                      .arg(why, names.value(a > b ? 0 : 1))
                                      .arg(std::max(a, b))
                                      .arg(std::min(a, b)));
        }
        return;
    }
    const auto key = seconds > 0 ? QString::number(seconds) : QStringLiteral("survival");
    auto best = settings_.value("rushBest").toMap();
    const bool record = score > best.value(key).toInt();
    if (record)
        best[key] = score;
    settings_.setValue("rushBest", best);
    auto history = settings_.value("rushHistory").toList();
    history.prepend(QVariantMap{{"mode", key}, {"score", score}, {"date", QDate::currentDate().toString(Qt::ISODate)}});
    while (history.size() > 30)
        history.removeLast();
    settings_.setValue("rushHistory", history);
    refresh();
    emit puzzlesChanged();
    if (!why.isEmpty())
        emit message(record ? tr("%1 Score : %2 — nouveau record !").arg(why).arg(score)
                            : tr("%1 Score : %2 (record %3).").arg(why).arg(score).arg(best.value(key).toInt()));
}

QString Controller::widgetSnapshot() const {
    try {
        const auto today = QDate::currentDate();
        const auto puzzle = db_->dailyPuzzle(today);
        const auto daily = puzzles()["daily"].toMap();
        const auto fen = puzzle["fen"].toString(); // déjà au trait du joueur : l'import a joué le coup adverse
        const int streak = daily["streak"].toInt();
        QString caption = fen.isEmpty() ? tr("Importez des puzzles dans Trait64")
                          : daily["done"].toBool() ? counted(tr("Puzzle du jour fait · série de %n jour(s)", nullptr, streak))
                                                   : tr("Puzzle du jour · %1").arg(puzzle["rating"].toInt());
        return QStringList{fen, puzzle["rating"].toString(), QString::number(streak), caption, today.toString(Qt::ISODate)}
            .join('\n');
    } catch (const std::exception &e) {
        qWarning("widgetSnapshot : %s", e.what());
        return {}; // base occupée : l'écran se remplira au prochain passage
    }
}

// Le rappel du soir ou du matin : le téléphone n'ouvre pas la base, il lit les phrases des
// trente jours à venir que l'on écrit ici. Un jour sans carte due ne dérange pas.
void Controller::updateReminder() const {
#ifdef Q_OS_ANDROID
    const int hour = settings_.value("reminderOn", false).toBool() ? settings_.value("reminderHour", 18).toInt() : -1;
    if (hour >= 0) {
        QStringList lines;
        auto day = QDate::currentDate();
        for (const auto &due : db_->dueForecast(30)) {
            if (due.toInt() > 0)
                lines << day.toString(Qt::ISODate) + "\t" + counted(tr("%1 carte(s) à réviser").arg(due.toInt()));
            day = day.addDays(1);
        }
        QSaveFile file(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/reminder.txt");
        if (!file.open(QIODevice::WriteOnly) || file.write(lines.join('\n').toUtf8()) < 0 || !file.commit())
            return;
    }
    t64::device::remindDaily(hour);
#endif
}

void Controller::updateWidget() const {
#ifdef Q_OS_ANDROID
    QSaveFile file(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/widget.txt");
    if (!file.open(QIODevice::WriteOnly) || file.write(widgetSnapshot().toUtf8()) < 0 || !file.commit())
        return;
    QSaveFile glance(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/glance.txt");
    if (glance.open(QIODevice::WriteOnly) && glance.write(glanceSnapshot().toUtf8()) >= 0)
        glance.commit();
    QSaveFile review(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/review.txt");
    if (review.open(QIODevice::WriteOnly) && review.write(reviewSnapshot().toUtf8()) >= 0)
        review.commit();
    QJniObject::callStaticMethod<void>("io/github/simzygit/trait64/PuzzleWidget", "refresh",
                                       "(Landroid/content/Context;)V",
                                       QNativeInterface::QAndroidApplication::context().object<jobject>());
#endif
}

bool Controller::takeWidgetRequest() const {
    return QFile::remove(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/widget-open");
}

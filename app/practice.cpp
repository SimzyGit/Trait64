// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que vaut une position devant l'échiquier plutôt que devant le moteur : des parties
// éclair jouées depuis elle, et les coups qui posent le plus de problèmes à l'adversaire.
#include "controller.h"
#include "opening_names.h"
#include "move_notation.h"
#include "playouts.h"
#include "uci.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QLocale>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>

namespace {
void need(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
constexpr int candidates = 5;     // coups examinés
constexpr double nearlyBest = .5; // perte admise, en pions, pour rester un bon coup

// La suite écrite comme dans un livre : « 12…Cf6 13.e5 ».
QString numbered(const QString &fen, const QStringList &sans, int notation, int most) {
    int number = fen.section(' ', 5, 5).toInt();
    bool white = fen.section(' ', 1, 1) == "w";
    QStringList out;
    for (int i = 0; i < sans.size() && i < most; ++i, white = !white) {
        const auto san = t64::displaySan(sans[i].toStdString(), notation);
        out << (white ? QString("%1.%2").arg(number).arg(san) : i == 0 ? QString("%1…%2").arg(number).arg(san) : san);
        number += !white;
    }
    return out.join(' ');
}
} // namespace

void Controller::startPlayouts(int games) {
    const auto path = settings_.value("enginePath").toString();
    if (!QFileInfo(path).isExecutable()) {
        emit message(tr("Cet exercice demande un moteur : installez-en un depuis Moteurs et bases."), true);
        return;
    }
    if (!playoutRunner_) {
        playoutRunner_ = new t64::Playouts(this);
        connect(playoutRunner_, &t64::Playouts::failed, this, [this](const QString &reason) {
            playouts_["running"] = false;
            emit playoutsChanged();
            emit message(reason, true);
        });
        connect(playoutRunner_, &t64::Playouts::changed, this, [this] {
            const auto &run = *playoutRunner_;
            const auto fen = playouts_["fen"].toString();
            const bool white = fen.section(' ', 1, 1) == "w";
            QVariantList moves;
            for (const auto &move : run.moves())
                if (move.games) {
                    const double own = white ? move.points : move.games - move.points;
                    moves << QVariantMap{{"uci", move.uci},
                                         {"san", t64::displaySan(move.san.toStdString(), frenchNotation())},
                                         {"games", move.games},
                                         {"score", int(std::lround(own * 100 / move.games))},
                                         {"line", numbered(fen, move.sample, frenchNotation(), 12)}};
                }
            std::stable_sort(moves.begin(), moves.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap()["games"].toInt() > b.toMap()["games"].toInt();
            });
            playouts_["white"] = run.white;
            playouts_["draws"] = run.draws;
            playouts_["black"] = run.black;
            playouts_["target"] = run.target();
            playouts_["moves"] = moves;
            playouts_["running"] = run.running();
            QVariantList games;
            for (const auto &game : run.games())
                games << QVariantMap{{"result", game.result},
                                     {"length", (game.uci.size() + 1) / 2},
                                     {"line", numbered(fen, game.san, frenchNotation(), 10)}};
            playouts_["games"] = games;
            emit playoutsChanged();
        });
    }
    if (analysis_)
        toggleAnalysis();
    playouts_ = {{"fen", QString::fromStdString(game_.nodes[size_t(node_)].fen)}, {"running", true}};
    const auto end = t64::gameResult(game_.boardAt(node_));
    if (end.second != chess::GameResult::NONE) {
        playouts_.clear();
        emit playoutsChanged();
        emit message(tr("La partie est finie dans cette position."));
        return;
    }
    playoutRunner_->start(path, playouts_["fen"].toString(), game_.chess960, games, std::max(1, QThread::idealThreadCount() - 1));
}

void Controller::stopPlayouts() {
    if (!playoutRunner_ || !playoutRunner_->running())
        return;
    playoutRunner_->stop();
    playouts_["running"] = false;
    emit playoutsChanged();
}

t64::Game Controller::playoutGame(int index) const {
    const auto &played = playoutRunner_->games()[size_t(index)];
    t64::Game game(playouts_["fen"].toString().toStdString(), playoutRunner_->chess960());
    const auto name = QFileInfo(settings_.value("enginePath").toString()).completeBaseName().toStdString();
    game.tags["Event"] = tr("Partie simulée").toStdString();
    game.tags["Round"] = std::to_string(index + 1);
    game.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
    game.tags["White"] = game.tags["Black"] = name;
    game.tags["Result"] = played.result.toStdString();
    int node = 0;
    for (const auto &uci : played.uci)
        node = game.play(node, uci.toStdString());
    return game;
}
void Controller::openPlayout(int index) {
    try {
        need(playoutRunner_ && index >= 0 && size_t(index) < playoutRunner_->games().size(), "Partie introuvable.");
        need(!trainingActive(), "Terminez l’entraînement.");
        auto game = playoutGame(index);
        replaceGame(std::move(game));
        dirty_ = true;
        refresh();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::savePlayouts() {
    try {
        need(playoutRunner_ && !playoutRunner_->running() && !playoutRunner_->games().empty(), "Aucune partie à enregistrer.");
        const auto path = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation)).filePath("trait64-simulees.pgn");
        QSaveFile file(path);
        need(file.open(QIODevice::WriteOnly), "Impossible d’écrire le fichier.");
        for (int i = 0; i < int(playoutRunner_->games().size()); ++i)
            file.write(QByteArray::fromStdString(playoutGame(i).pgn() + "\n\n"));
        need(file.commit(), "Impossible d’écrire le fichier.");
        importLabeled(QUrl::fromLocalFile(path).toString(),
                      tr("Parties simulées du %1").arg(QLocale().toString(QDateTime::currentDateTime(), "d MMM yyyy, HH:mm")), false);
    } catch (const std::exception &e) {
        fail(e);
    }
}

// D'abord les bons coups de la position, puis, pour chacun, les réponses de l'adversaire : un
// coup qui n'en laisse qu'une seule bonne est plus dur à parer qu'un coup un rien meilleur.
void Controller::findPractical() {
    const auto path = settings_.value("enginePath").toString();
    if (!QFileInfo(path).isExecutable()) {
        emit message(tr("Cet exercice demande un moteur : installez-en un depuis Moteurs et bases."), true);
        return;
    }
    if (practical_.value("running").toBool())
        return;
    if (analysis_)
        toggleAnalysis();
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    practical_ = {{"fen", fen}, {"running", true}, {"moves", QVariantList()}};
    emit practicalChanged();
    auto *engine = new t64::Uci(this);
    struct Search {
        QVariantList moves;
        int at = -1;
    };
    auto search = std::make_shared<Search>();
    const bool variant = game_.chess960;
    const auto close = [this, engine] {
        practical_["running"] = false;
        engine->shutdown();
        engine->deleteLater();
        emit practicalChanged();
    };
    connect(engine, &t64::Uci::failed, this, [this, close](const QString &reason) {
        close();
        emit message(reason, true);
    });
    connect(engine, &t64::Uci::completed, this, [this, engine, search, fen, variant, close](const QString &, const QVariantList &lines) {
        auto &[moves, at] = *search;
        const int side = fen.section(' ', 1, 1) == "w" ? 1 : -1;
        if (at < 0) {
            const double best = lines.isEmpty() ? 0 : side * lines[0].toMap()["score"].toDouble();
            auto board = t64::checkedBoard(fen.toStdString(), variant);
            for (const auto &each : lines) {
                const auto line = each.toMap();
                const double score = side * line["score"].toDouble();
                if (moves.size() >= candidates || best - score > nearlyBest)
                    break;
                const auto uci = line["uci"].toString().section(' ', 0, 0);
                const auto move = chess::uci::uciToMove(board, uci.toStdString());
                auto after = board;
                after.makeMove(move);
                moves << QVariantMap{{"uci", uci},
                                     {"san", t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation())},
                                     {"eval", line["eval"]},
                                     {"fen", QString::fromStdString(after.getFen())}};
            }
        } else {
            // Du point de vue de l'adversaire : combien de réponses tiennent, et combien coûte
            // en moyenne une réponse prise parmi les suivantes.
            auto entry = moves[at].toMap();
            int good = 0;
            double cost = 0;
            const double best = lines.isEmpty() ? 0 : -side * lines[0].toMap()["score"].toDouble();
            for (const auto &each : lines) {
                const double loss = std::clamp(best + side * each.toMap()["score"].toDouble(), 0., 5.);
                good += loss <= nearlyBest;
                cost += loss;
            }
            entry["replies"] = int(lines.size());
            entry["good"] = good;
            entry["cost"] = lines.size() > 1 ? cost / (lines.size() - 1) : 0.;
            if (!lines.isEmpty())
                entry["reply"] = t64::displaySan(lines[0].toMap()["san"].toString().section(' ', 0, 0).toStdString(), frenchNotation());
            moves[at] = entry;
        }
        if (++at < moves.size()) {
            // Les coups déjà mesurés se montrent sans attendre les autres.
            if (at) {
                practical_["moves"] = QVariantList(moves.cbegin(), moves.cbegin() + at);
                emit practicalChanged();
            }
            const auto next = moves[at].toMap()["fen"].toString();
            engine->analyseToDepth(next, "position fen " + next, 14, 1500, variant);
            return;
        }
        std::stable_sort(moves.begin(), moves.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap()["cost"].toDouble() > b.toMap()["cost"].toDouble();
        });
        practical_["moves"] = moves;
        close();
    });
    engine->start(path, engineThreads(), 128, 6);
    engine->analyseToDepth(fen, "position fen " + fen, 16, 2500, variant);
}

void Controller::comparePlayers(const QString &first, const QString &second) {
    if (duel_.value("running").toBool() || first.trimmed().isEmpty() || second.trimmed().isEmpty())
        return;
    duel_ = {{"running", true}};
    emit duelChanged();
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher] {
        watcher->deleteLater();
        duel_ = watcher->result();
        duel_["running"] = false;
        auto common = duel_["openings"].toList();
        for (auto &each : common) {
            auto opening = each.toMap();
            opening["name"] = t64::openingName(ecoName(opening["eco"].toString()), translator_->language());
            each = opening;
        }
        duel_["openings"] = common;
        emit duelChanged();
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), first = first.trimmed(), second = second.trimmed()]() -> QVariantMap {
        try {
            t64::Database db(path);
            return db.duel(first, second);
        } catch (const std::exception &e) {
            return {{"error", QString::fromUtf8(e.what())}};
        }
    }));
}

QVariantMap Controller::yearReview(int profileIndex, int year) const {
    try {
        auto review = db_->yearReview(profileNames(profileIndex), year);
        for (const auto *key : {"whiteOpening", "blackOpening"}) {
            auto opening = review[key].toMap();
            opening["name"] = t64::openingName(ecoName(opening["eco"].toString()), translator_->language());
            review[key] = opening;
        }
        return review;
    } catch (const std::exception &) {
        return {};
    }
}

// Deux coups, l'un gagne, l'autre a l'air bon : prises, échecs et coups de la même pièce
// d'abord, pour que l'œil hésite.
QVariantMap Controller::intuitionQuiz() const {
    try {
        const int rating = settings_.value("puzzleRating", 1500).toInt();
        auto *random = QRandomGenerator::global();
        for (const auto id : db_->pickPuzzles(5, rating, 500, {}, {})) {
            const auto puzzle = db_->puzzle(id);
            const auto line = puzzle["solution"].toString().split(' ', Qt::SkipEmptyParts);
            const auto board = t64::checkedBoard(puzzle["fen"].toString().toStdString());
            if (line.isEmpty())
                continue;
            const auto right = chess::uci::uciToMove(board, line[0].toStdString());
            chess::Movelist legal;
            chess::movegen::legalmoves(legal, board);
            std::vector<std::pair<int, chess::Move>> tempting;
            for (const auto &move : legal) {
                if (move == right || (move.typeOf() == chess::Move::PROMOTION && move.from() == right.from() && move.to() == right.to()))
                    continue;
                auto after = board;
                after.makeMove(move);
                // Un autre mat serait aussi une bonne réponse.
                if (t64::gameResult(after).second == chess::GameResult::LOSE)
                    continue;
                tempting.emplace_back(4 * after.inCheck() + 3 * board.isCapture(move) + 2 * (move.to() == right.to()) +
                                          (move.from() == right.from()) + random->bounded(2),
                                      move);
            }
            if (tempting.empty())
                continue;
            const auto wrong = std::max_element(tempting.begin(), tempting.end(), [](const auto &a, const auto &b) {
                                   return a.first < b.first;
                               })->second;
            const auto shown = [&](chess::Move move) {
                return QVariantMap{{"uci", QString::fromStdString(chess::uci::moveToUci(move))},
                                   {"san", t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation())}};
            };
            QVariantList choices{shown(right), shown(wrong)};
            if (random->bounded(2))
                choices.swapItemsAt(0, 1);
            QStringList sans;
            auto played = board;
            for (const auto &uci : line) {
                const auto move = chess::uci::uciToMove(played, uci.toStdString());
                sans << QString::fromStdString(chess::uci::moveToSan(played, move));
                played.makeMove(move);
            }
            return {{"fen", puzzle["fen"]},
                    {"flipped", board.sideToMove() == chess::Color::BLACK},
                    {"choices", choices},
                    {"answer", QString::fromStdString(chess::uci::moveToUci(right))},
                    {"line", numbered(puzzle["fen"].toString(), sans, frenchNotation(), 20)}};
        }
    } catch (const std::exception &) {
    }
    return {};
}

QVariantMap Controller::threatQuiz() const {
    try {
        const int rating = settings_.value("puzzleRating", 1500).toInt();
        for (const auto id : db_->pickPuzzles(12, rating, 500, {}, {})) {
            const auto puzzle = db_->puzzle(id);
            const auto line = puzzle["solution"].toString().split(' ', Qt::SkipEmptyParts);
            const auto board = t64::checkedBoard(puzzle["fen"].toString().toStdString());
            // Rendre le trait à l'autre camp n'a de sens que si personne n'est en échec.
            if (line.isEmpty() || board.inCheck())
                continue;
            auto waiting = board;
            waiting.makeNullMove();
            const auto threat = chess::uci::uciToMove(board, line[0].toStdString());
            QStringList sans;
            auto played = board;
            for (const auto &uci : line) {
                const auto move = chess::uci::uciToMove(played, uci.toStdString());
                sans << QString::fromStdString(chess::uci::moveToSan(played, move));
                played.makeMove(move);
            }
            return {{"fen", QString::fromStdString(waiting.getFen())},
                    // On regarde l'échiquier du côté de celui qui doit se défendre.
                    {"flipped", board.sideToMove() == chess::Color::WHITE},
                    {"answer", QString::fromStdString(chess::uci::moveToUci(threat))},
                    {"line", numbered(puzzle["fen"].toString(), sans, frenchNotation(), 20)}};
        }
    } catch (const std::exception &) {
    }
    return {};
}

QVariantMap Controller::blunderQuiz() {
    try {
        const auto names = ownNames();
        const bool blunder = QRandomGenerator::global()->bounded(2);
        QVariantMap quiz;
        // Ses parties d'abord ; à défaut, toute partie analysée de la bibliothèque.
        for (const auto &who : names.isEmpty() ? QList<QStringList>{{}} : QList<QStringList>{names, {}})
            for (const bool kind : {blunder, !blunder})
                if (quiz.isEmpty())
                    quiz = db_->moveToJudge(who, kind);
        if (quiz.isEmpty())
            throw std::runtime_error("Aucune partie analysée pour l’instant : lancez d’abord le bilan de vos parties.");
        for (const char *move : {"san", "best"})
            quiz[move] = t64::displaySan(quiz[move].toString().toStdString(), frenchNotation());
        return quiz;
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}

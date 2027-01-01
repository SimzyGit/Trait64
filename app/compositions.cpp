// SPDX-License-Identifier: AGPL-3.0-or-later
// Les problèmes de composition (mats directs, aidés, inverses) et les études artistiques, et
// deux exercices tirés des puzzles : le calcul progressif et la série à la pendule.
#include "composition.h"
#include "controller.h"
#include "move_notation.h"
#include "require.h"
#include <QFile>
#include <QRandomGenerator>
#include <algorithm>
using t64::require;

namespace {
struct Composition {
    QString stipulation, fen, source; // « h#2 », « + » ou « = » pour une étude ; source vide : composé par l'ordinateur
};
// Le recueil livré : énoncé, position, auteur et année, séparés par des tabulations.
const QList<Composition> &compositions() {
    static const auto all = [] {
        QList<Composition> out;
        QFile file(":/assets/content/compositions.tsv");
        if (file.open(QIODevice::ReadOnly))
            while (!file.atEnd()) {
                const auto fields = QString::fromUtf8(file.readLine()).chopped(1).split('\t');
                if (fields.size() == 3)
                    out << Composition{fields[0], fields[1], fields[2]};
            }
        return out;
    }();
    return all;
}
chess::Move legalMove(const chess::Board &board, const QString &uci) {
    chess::Movelist moves;
    chess::movegen::legalmoves(moves, board);
    for (const auto &move : moves)
        if (chess::uci::moveToUci(move) == uci.toStdString())
            return move;
    return chess::Move::NO_MOVE;
}
} // namespace

QVariantMap Controller::compositionQuiz(int level) {
    static const QStringList kinds{"#2", "#3", "h#2", "h#3", "s#2"};
    const auto wanted = kinds.value(std::clamp(level, 1, int(kinds.size())) - 1);
    QList<int> pool;
    for (int i = 0; i < compositions().size(); ++i)
        if (compositions()[i].stipulation == wanted && i != lastComposition_)
            pool << i;
    if (pool.isEmpty())
        return {};
    lastComposition_ = pool[QRandomGenerator::global()->bounded(pool.size())];
    const auto &chosen = compositions()[lastComposition_];
    return {{"fen", chosen.fen}, {"stipulation", chosen.stipulation}, {"moves", chosen.stipulation.right(1).toInt()}, {"source", chosen.source}};
}

QVariantMap Controller::compositionMove(const QString &fen, const QString &uci, const QString &stipulation, int left) const {
    try {
        t64::Stipulation kind;
        int moves;
        require(t64::readStipulation(stipulation.toStdString(), kind, moves) && left >= 1 && left <= moves, "Énoncé illisible.");
        auto board = t64::checkedBoard(fen.toStdString());
        const auto move = legalMove(board, uci);
        if (move == chess::Move::NO_MOVE)
            return {{"state", "illegal"}};
        const auto named = [&](const chess::Move &m) { return t64::displaySan(chess::uci::moveToSan(board, m), frenchNotation()); };
        const bool blackMoves = board.sideToMove() == chess::Color::BLACK;
        QVariantMap out{{"san", named(move)}};
        board.makeMove(move);
        const auto finished = [&] {
            chess::Movelist replies;
            chess::movegen::legalmoves(replies, board);
            return replies.empty();
        };
        const auto answer = [&](const char *state) {
            out["fen"] = QString::fromStdString(board.getFen());
            out["state"] = state;
            return out;
        };
        if (kind == t64::Stipulation::Help) {
            // Les deux camps sont au joueur ; seul compte le mat, au dernier coup blanc.
            if (!finished())
                return answer(blackMoves || left > 1 ? "going" : "failed");
            return answer(!blackMoves && left == 1 && board.inCheck() ? "solved" : "failed");
        }
        if (finished())
            return answer(kind == t64::Stipulation::Direct && board.inCheck() ? "solved" : "failed");
        const auto defence = t64::bestDefence(board, kind, left - 1);
        out["reply"] = named(defence.move);
        out["replyUci"] = QString::fromStdString(chess::uci::moveToUci(defence.move));
        board.makeMove(defence.move);
        return answer(defence.refutes ? "refuted" : finished() && board.inCheck() ? "solved" : "going");
    } catch (const std::exception &) {
        return {{"state", "illegal"}};
    }
}

QString Controller::compositionSolution(const QString &fen, const QString &stipulation) const {
    try {
        t64::Stipulation kind;
        int moves;
        require(t64::readStipulation(stipulation.toStdString(), kind, moves), "Énoncé illisible.");
        auto board = t64::checkedBoard(fen.toStdString());
        t64::MoveLine line;
        if (kind == t64::Stipulation::Help) {
            const auto found = t64::helpLines(board, moves, 1);
            if (!found.empty())
                line = found.front();
        } else {
            auto position = board;
            for (int left = moves; left > 0; --left) {
                const auto keys = t64::keyMoves(position, kind, left, 1);
                if (keys.empty())
                    break;
                line.push_back(keys.front());
                position.makeMove(keys.front());
                const auto defence = t64::bestDefence(position, kind, left - 1);
                if (defence.move == chess::Move::NO_MOVE)
                    break;
                line.push_back(defence.move);
                position.makeMove(defence.move);
            }
        }
        QStringList sans;
        auto position = board;
        for (const auto &move : line) {
            sans << QString::fromStdString(chess::uci::moveToSan(position, move));
            position.makeMove(move);
        }
        return t64::numberedLine(fen, sans, frenchNotation(), int(sans.size()));
    } catch (const std::exception &) {
        return {};
    }
}

QVariantList Controller::compositionStudies() const {
    QVariantList studies;
    for (const auto &each : compositions())
        if (each.stipulation == "+" || each.stipulation == "=")
            studies << QVariantMap{{"fen", each.fen}, {"goal", each.stipulation == "+" ? "win" : "draw"}, {"name", each.source},
                                   {"white", each.fen.section(' ', 1, 1) == "w"}, {"key", "study:" + each.fen.section(' ', 0, 0)}};
    return studies;
}

// La solution entière d'un puzzle d'au moins `own` coups du camp au trait.
QVariantMap Controller::ladderQuiz(int own) {
    own = std::clamp(own, 1, 5);
    const int plies = 2 * own - 1, rating = settings_.value("puzzleRating", 1500).toInt();
    const QString theme = own == 1 ? "oneMove" : own == 2 ? "short" : own == 3 ? "long" : "veryLong";
    try {
        for (const auto &wanted : {theme, QString()})
            for (const auto id : db_->pickPuzzles(60, rating, 700, wanted, {})) {
                const auto puzzle = db_->puzzle(id);
                const auto line = puzzle["solution"].toString().split(' ', Qt::SkipEmptyParts);
                if (line.size() != plies)
                    continue;
                auto board = t64::checkedBoard(puzzle["fen"].toString().toStdString());
                QStringList sans;
                for (const auto &uci : line) {
                    const auto move = legalMove(board, uci);
                    require(move != chess::Move::NO_MOVE, "Puzzle illisible.");
                    sans << t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation());
                    board.makeMove(move);
                }
                return {{"fen", puzzle["fen"]}, {"line", line}, {"sans", sans}, {"flipped", puzzle["fen"].toString().section(' ', 1, 1) == "b"}};
            }
        require(false, tr("Pas de puzzle assez long : importez la base Lichess, ou choisissez un niveau plus facile."));
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}

// Huit positions, des faciles et des dures mêlées : à soi de répartir le temps.
QVariantList Controller::clockSeries() {
    QVariantList series;
    try {
        const int rating = settings_.value("puzzleRating", 1500).toInt();
        QSet<qint64> seen;
        for (const int shift : {-600, -500, -350, -150, 0, 150, 300, 450})
            for (const auto id : db_->pickPuzzles(6, rating + shift, 120, {}, {})) {
                if (seen.contains(id))
                    continue;
                seen << id;
                const auto puzzle = db_->puzzle(id);
                const auto fen = puzzle["fen"].toString(), uci = puzzle["solution"].toString().section(' ', 0, 0);
                const auto board = t64::checkedBoard(fen.toStdString());
                const auto move = legalMove(board, uci);
                if (move == chess::Move::NO_MOVE)
                    continue;
                series << QVariantMap{{"fen", fen}, {"answer", uci}, {"rating", puzzle["rating"]},
                                      {"san", t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation())},
                                      {"flipped", fen.section(' ', 1, 1) == "b"}};
                break;
            }
        require(series.size() >= 5, tr("Pas assez de puzzles : importez la base Lichess."));
        std::shuffle(series.begin(), series.end(), *QRandomGenerator::global());
    } catch (const std::exception &e) {
        fail(e);
        return {};
    }
    return series;
}

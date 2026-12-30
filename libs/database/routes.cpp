// SPDX-License-Identifier: AGPL-3.0-or-later
// Où vont les pièces ? Dans les meilleures parties passées par la position, on suit chacune
// d'elles pendant les dix coups qui viennent ; le chemin le plus fréquent, étape par étape, est
// son trajet habituel.
#include "database.h"
#include "sharing.h"
#include "writing.h"
#include <QSet>
#include <array>
#include <map>

namespace t64 {
namespace {
// Les étapes déjà vues d'une pièce : combien de parties passent par chacune, et la suite.
struct Stage {
    int games = 0;
    double points = 0;
    std::map<int, Stage> next;
};
using Trips = std::array<std::vector<int>, 64>; // par case de départ, les cases d'arrivée

Trips follow(const Game &game, const std::vector<int> &line, size_t at, size_t plies) {
    Trips trips;
    std::array<int, 64> origin; // la case de départ de la pièce posée ici, -1 si aucune
    const auto start = game.boardAt(line[at]);
    for (int square = 0; square < 64; ++square)
        origin[size_t(square)] = start.at(chess::Square(square)) == chess::Piece::NONE ? -1 : square;
    const auto square = [](const std::string &uci, size_t i) { return (uci[i + 1] - '1') * 8 + (uci[i] - 'a'); };
    const auto shift = [&](int from, int to) {
        const int who = std::exchange(origin[size_t(from)], -1);
        origin[size_t(to)] = who;
        if (who >= 0)
            trips[size_t(who)].push_back(to);
    };
    for (size_t i = at + 1; i < line.size() && i <= at + plies; ++i) {
        const auto &node = game.nodes[size_t(line[i])];
        const int from = square(node.uci, 0), to = square(node.uci, 2);
        if (node.san.rfind("O-O", 0) == 0) {
            const int row = from & ~7;
            const bool shortSide = node.san.rfind("O-O-O", 0) != 0;
            const int king = std::exchange(origin[size_t(from)], -1);
            origin[size_t(row + (shortSide ? 6 : 2))] = king;
            if (king >= 0)
                trips[size_t(king)].push_back(row + (shortSide ? 6 : 2));
            // La tour du roque n'a pas voyagé d'elle-même : elle repart de sa nouvelle case.
            for (int corner = row + (shortSide ? 7 : 0); corner != from; corner += shortSide ? -1 : 1)
                if (const int who = origin[size_t(corner)]; who >= 0 && start.at(chess::Square(who)).type() == chess::PieceType::ROOK) {
                    origin[size_t(corner)] = -1;
                    origin[size_t(row + (shortSide ? 5 : 3))] = who;
                    break;
                }
        } else
            shift(from, to);
    }
    return trips;
}
} // namespace

QVariantMap Database::pieceRoutes(const std::string &fen, int limit,
                                  const std::shared_ptr<std::atomic_bool> &canceled) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT pgn,result FROM games WHERE id IN(SELECT g.id FROM games g" + facts() +
              " WHERE g.deleted=0 AND g.id IN(SELECT game_id FROM positions WHERE key=?) ORDER BY "
              "g.white_elo+g.black_elo DESC,g.id DESC LIMIT ?)");
    q.addBindValue(hashKey(fen));
    q.addBindValue(limit);
    run(q);
    struct Found {
        std::string pgn;
        double points; // pour les Blancs
        std::optional<Trips> trips;
    };
    std::vector<Found> found;
    while (q.next()) {
        const auto result = q.value(1).toString();
        found.push_back({q.value(0).toString().toStdString(), result == "1-0" ? 1. : result == "0-1" ? 0. : .5, {}});
    }
    const auto wanted = positionKey(fen);
    shareOut(found.size(), canceled, [&](size_t i) {
        try {
            const auto games = parsePgn(found[i].pgn);
            if (games.size() != 1)
                return;
            const auto line = games.front().mainline();
            for (size_t at = 0; at < line.size(); ++at)
                if (positionKey(games.front().nodes[size_t(line[at])].fen) == wanted) {
                    found[i].trips = follow(games.front(), line, at, 20);
                    return;
                }
        } catch (const std::exception &) {
            // Une partie illisible ne compte pas.
        }
    });
    std::array<Stage, 64> pieces;
    int games = 0;
    for (const auto &[pgn, points, trips] : found) {
        if (!trips)
            continue;
        ++games;
        for (size_t square = 0; square < 64; ++square) {
            auto *stage = &pieces[square];
            for (const int to : (*trips)[square]) {
                stage = &stage->next[to];
                ++stage->games;
                stage->points += points;
            }
        }
    }
    const chess::Board board(fen);
    const auto name = [](int square) { return QString(QChar('a' + (square & 7))) + QChar('1' + (square >> 3)); };
    QVariantList routes;
    for (int square = 0; square < 64 && games >= 3; ++square) {
        const auto piece = board.at(chess::Square(square));
        if (piece == chess::Piece::NONE || piece.type() == chess::PieceType::PAWN)
            continue;
        const bool white = piece.color() == chess::Color::WHITE;
        const auto *stage = &pieces[size_t(square)];
        QStringList squares{name(square)};
        int share = 0, score = 0;
        // Trois étapes au plus, et tant que l'une d'elles se détache.
        while (squares.size() < 4 && !stage->next.empty()) {
            const auto best = std::ranges::max_element(stage->next, {}, [](const auto &next) { return next.second.games; });
            const int percent = qRound(100. * best->second.games / games);
            if (percent < 15 || best->second.games < 2)
                break;
            stage = &best->second;
            squares << name(best->first);
            if (squares.size() == 2) {
                share = percent;
                score = qRound(100. * (white ? stage->points : stage->games - stage->points) / stage->games);
            }
        }
        if (squares.size() > 1)
            routes << QVariantMap{{"white", white},     {"piece", QString::fromStdString(static_cast<std::string>(piece)).toUpper()},
                                  {"squares", squares}, {"share", share},
                                  {"score", score}};
    }
    // Chaque pièce à part, pions compris : ses premières destinations, et si elles réussissent
    // mieux ou moins bien que la position elle-même.
    double total = 0;
    for (const auto &one : found)
        if (one.trips)
            total += one.points;
    QVariantMap each;
    for (int square = 0; square < 64 && games >= 3; ++square) {
        const auto piece = board.at(chess::Square(square));
        if (piece == chess::Piece::NONE)
            continue;
        const bool white = piece.color() == chess::Color::WHITE;
        const double usual = 100 * (white ? total : games - total) / games;
        QVariantList list;
        for (const auto &[to, stage] : pieces[size_t(square)].next) {
            const double score = 100 * (white ? stage.points : stage.games - stage.points) / stage.games;
            if (stage.games < 3 || 100 * stage.games < 3 * games)
                continue;
            list << QVariantMap{{"white", white},
                                {"to", name(to)},
                                {"share", qRound(100. * stage.games / games)},
                                {"score", qRound(score)},
                                {"trend", score > usual + 4 ? 1 : score < usual - 4 ? -1 : 0}};
        }
        std::ranges::stable_sort(list, [](const QVariant &a, const QVariant &b) {
            return a.toMap()["share"].toInt() > b.toMap()["share"].toInt();
        });
        if (!list.isEmpty())
            each[name(square)] = list.mid(0, 6);
    }
    std::ranges::stable_sort(routes, [](const QVariant &a, const QVariant &b) {
        return a.toMap()["share"].toInt() > b.toMap()["share"].toInt();
    });
    return {{"games", games}, {"routes", routes}, {"pieces", each}};
}
} // namespace t64

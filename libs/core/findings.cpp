// SPDX-License-Identifier: AGPL-3.0-or-later
#include "findings.h"
#include "tactics.h"
#include <optional>

namespace t64 {
namespace {
// Chances de gain du camp `side` à la position `i`, mats compris ; vide sans évaluation.
std::optional<double> chances(const std::vector<NodeScore> &scores, size_t i, int side) {
    const auto &s = scores[i];
    const double sign = side == 0 ? 1 : -1;
    if (s.mate)
        return s.mate * sign > 0 ? 100. : 0.;
    if (!s.known)
        return std::nullopt;
    return winPercent(s.centipawns * sign);
}

MistakeCause causeOf(const chess::Board &after, const NodeScore &score, int side) {
    // Un mat annoncé contre le camp, ou un mat en un coup sur l'échiquier.
    int gain = 0;
    bool mate = false;
    const auto reply = immediateRefutation(after, &gain, &mate);
    if (mate || score.mate * (side == 0 ? 1 : -1) < 0)
        return MistakeCause::Mate;
    if (reply.empty() || gain <= 0)
        return MistakeCause::Positional;
    // La pièce prise avait-elle un défenseur ? Sans défenseur, elle était laissée en prise.
    const auto target = chess::uci::uciToMove(after, reply).to();
    const auto own = side == 0 ? chess::Color::WHITE : chess::Color::BLACK;
    return after.isAttacked(target, own) ? MistakeCause::Tactic : MistakeCause::Undefended;
}
} // namespace

std::array<SideFindings, 2> gameFindings(const Game &game, const std::vector<int> &nodes,
                                         const std::vector<NodeScore> &scores) {
    std::array<SideFindings, 2> out;
    const auto count = std::min(nodes.size(), scores.size());
    if (count < 2)
        return out;
    const auto result = game.tags.count("Result") ? game.tags.at("Result") : std::string();
    const int loser = result == "1-0" ? 1 : result == "0-1" ? 0 : -1;
    for (size_t i = 1; i < count; ++i) {
        const auto &board = game.boardAt(nodes[i - 1]);
        const int side = board.sideToMove() == chess::Color::WHITE ? 0 : 1;
        const double sign = side == 0 ? 1 : -1;
        // Un mat forcé et proche, que le coup joué laisse échapper.
        const int had = scores[i - 1].mate * int(sign);
        const int kept = scores[i].mate * int(sign);
        if (had > 0 && had <= 5 && kept <= 0 &&
            game.boardAt(nodes[i]).isGameOver().second == chess::GameResult::NONE)
            ++out[size_t(side)].missedMates;
        if (side != loser)
            continue;
        const auto before = chances(scores, i - 1, side), after = chances(scores, i, side);
        if (!before || !after)
            continue;
        auto &f = out[size_t(side)];
        if (*before >= 40 && *after <= 20)
            f.decisive = int(i);
        else if (*after > 40)
            f.decisive = -1; // il s'en est sorti : la faute n'a rien décidé
    }
    if (loser >= 0) {
        auto &f = out[size_t(loser)];
        if (f.decisive > 0)
            f.cause = causeOf(game.boardAt(nodes[size_t(f.decisive)]), scores[size_t(f.decisive)], loser);
        // Un abandon (ni mat, ni temps) quand la dernière évaluation laisse encore 30 %.
        const auto &last = game.boardAt(nodes[count - 1]);
        const auto termination = game.tags.count("Termination") ? game.tags.at("Termination") : std::string();
        const bool timeout = termination.find("ime") != std::string::npos; // « Time forfeit »
        if (!timeout && last.isGameOver().second == chess::GameResult::NONE && count == nodes.size())
            if (const auto final = chances(scores, count - 1, loser); final && *final >= 30)
                f.resignedEarly = true;
    }
    return out;
}

namespace {
// La case d'arrivée écrite dans un coup UCI : « e2e4 » donne e4.
int arrival(const std::string &uci) {
    if (uci.size() < 4 || uci[2] < 'a' || uci[2] > 'h' || uci[3] < '1' || uci[3] > '8')
        return -1;
    return (uci[3] - '1') * 8 + (uci[2] - 'a');
}
} // namespace

SquareMarks gameSquares(const Game &game, const std::vector<int> &nodes, const std::vector<NodeScore> &scores) {
    SquareMarks out;
    const auto count = std::min(nodes.size(), scores.size());
    for (size_t i = 1; i < count; ++i) {
        const auto board = game.boardAt(nodes[i - 1]);
        const int side = board.sideToMove() == chess::Color::WHITE ? 0 : 1;
        const auto before = chances(scores, i - 1, side), after = chances(scores, i, side);
        if (!before || !after || *before - *after < 10)
            continue;
        if (const int to = arrival(game.nodes[size_t(nodes[i])].uci); to >= 0)
            out.errors[side].push_back(to);
        // La réponse jouée prend-elle une pièce du fautif ? C'est là qu'il l'a perdue.
        if (i + 1 < nodes.size())
            if (const int taken = arrival(game.nodes[size_t(nodes[i + 1])].uci); taken >= 0) {
                const auto piece = game.boardAt(nodes[i]).at(chess::Square(taken));
                const auto own = side == 0 ? chess::Color::WHITE : chess::Color::BLACK;
                if (piece != chess::Piece::NONE && piece.color() == own)
                    out.losses[side].push_back(taken);
            }
    }
    if (!nodes.empty()) {
        const auto last = game.boardAt(nodes.back());
        if (last.isGameOver().first == chess::GameResultReason::CHECKMATE) {
            out.matedSide = last.sideToMove() == chess::Color::WHITE ? 0 : 1;
            out.mated = last.kingSq(last.sideToMove()).index();
        }
    }
    return out;
}

} // namespace t64

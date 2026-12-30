// SPDX-License-Identifier: AGPL-3.0-or-later
#include "styles.h"
#include "tactics.h"
#include <algorithm>
#include <cstdlib>

namespace t64 {
namespace {
using chess::Color, chess::PieceType, chess::Square;

int distance(Square a, Square b) {
    return std::max(std::abs(a.index() % 8 - b.index() % 8), std::abs(a.index() / 8 - b.index() / 8));
}
int worth(PieceType type) {
    static constexpr int points[]{1, 3, 3, 5, 9, 0, 0};
    return points[int(type)];
}

double attacker(const chess::Board &board, const chess::Move &move, const chess::Board &after) {
    const auto me = board.sideToMove();
    const auto king = board.kingSq(~me);
    const auto type = board.at(move.from()).type();
    if (type != PieceType::PAWN && board.at(move.to()).type() == type)
        return -3; // il garde ses pièces
    double bonus = 0;
    if (after.inCheck())
        bonus += 4;
    if (type != PieceType::KING)
        bonus += std::clamp(distance(move.from(), king) - distance(move.to(), king), 0, 3);
    // Un pion lancé sur l'aile du roi adverse.
    if (type == PieceType::PAWN && std::abs(move.to().index() % 8 - king.index() % 8) <= 1 && king.index() % 8 != 3 && king.index() % 8 != 4)
        bonus += 1.5;
    if (offeredMaterial(board, move) > 0)
        bonus += 5; // un sacrifice que le moteur ne désapprouve pas
    return bonus;
}

// Un appât : une prise qui paraît gagner et que la réponse punit.
double trapper(const chess::Board &after) {
    chess::Movelist replies;
    chess::movegen::legalmoves(replies, after);
    int baits = 0;
    for (const auto &reply : replies) {
        const bool takes = after.at(reply.to()).type() != PieceType::NONE && reply.typeOf() != chess::Move::CASTLING;
        if (!takes || exchangeValue(after, reply.from(), reply.to()) <= 0)
            continue;
        const int gained = worth(after.at(reply.to()).type());
        auto next = after;
        next.makeMove(reply);
        int gain = 0;
        bool mate = false;
        bool refuted = !immediateRefutation(next, &gain, &mate).empty() && (mate || gain > gained);
        // Une grosse prise mérite qu'on regarde un coup plus loin : le mat de Légal est là.
        if (!refuted && gained >= 3)
            if (const auto mates = forcedMates(next, 2, 20000); mates && !mates->empty())
                refuted = mate = true;
        if (refuted)
            baits += mate ? 2 : 1;
    }
    // Moins l'adversaire a de coups sûrs, plus il se trompe.
    const double narrow = replies.size() < 6 && !after.inCheck() ? 2 : 0;
    return std::min(3, baits) * 4 + narrow;
}

double defender(const chess::Board &board, const chess::Move &move, const chess::Board &after) {
    const auto me = board.sideToMove();
    double bonus = 0;
    if (move.typeOf() == chess::Move::CASTLING)
        bonus += 5;
    const auto type = board.at(move.from()).type(), taken = board.at(move.to()).type();
    if (move.typeOf() != chess::Move::CASTLING && taken != PieceType::NONE && worth(taken) == worth(type) && type != PieceType::PAWN)
        return type == PieceType::QUEEN ? 5 : 3; // les échanges, les dames d'abord
    const int before = int(hangingPieces(board, me).size()), left = int(hangingPieces(after, me).size());
    bonus += 1.5 * std::clamp(before - left, -2, 2);
    // Près de son roi, une pièce le garde ; un pion qui le quitte l'expose.
    const auto king = after.kingSq(me);
    if (type == PieceType::PAWN && distance(move.from(), king) <= 1)
        bonus -= 2;
    else if (type != PieceType::PAWN && type != PieceType::KING)
        bonus += std::clamp(distance(move.from(), king) - distance(move.to(), king), 0, 2) * .7;
    return bonus;
}
} // namespace

double styleBonus(const chess::Board &board, const chess::Move &move, PlayStyle style) {
    if (style == PlayStyle::None)
        return 0;
    auto after = board;
    after.makeMove(move);
    const double bonus = style == PlayStyle::Attacker  ? attacker(board, move, after)
                         : style == PlayStyle::Trapper ? trapper(after)
                                                       : defender(board, move, after);
    return std::clamp(bonus, -4., 12.);
}
} // namespace t64

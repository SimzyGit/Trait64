// SPDX-License-Identifier: AGPL-3.0-or-later
#include "matepatterns.h"
#include <cstdlib>
#include <vector>

namespace t64 {
using namespace chess;
namespace {
struct Spot {
    int x, y;
    bool on() const { return x >= 0 && x < 8 && y >= 0 && y < 8; }
    Square square() const { return Square(y * 8 + x); }
};
Spot spot(Square square) {
    return {square.index() % 8, square.index() / 8};
}
} // namespace

MatePattern matePattern(const Board &board) {
    const auto them = board.sideToMove(), us = ~them;
    const auto king = board.kingSq(them);
    const auto k = spot(king);
    auto checkers = attacks::attackers(board, us, king);
    if (checkers.count() != 1)
        return MatePattern::None;
    const Square checker(checkers.lsb());
    const auto c = spot(checker);
    const auto type = board.at(checker).type();
    const bool heavy = type == PieceType::ROOK || type == PieceType::QUEEN;
    const auto own = [&](Spot at) { return at.on() && board.at(at.square()).color() == them; };
    const auto ours = [&](Spot at, PieceType kind) { return at.on() && board.at(at.square()) == Piece(kind, us); };
    // Le roi ne fait pas d'ombre : la case derrière lui reste tenue par la pièce qui l'attaque.
    const auto open = board.occ() & ~Bitboard::fromSquare(king);
    const auto guards = [&](Spot at) {
        const auto square = at.square();
        const auto queens = board.pieces(PieceType::QUEEN, us);
        return (attacks::pawn(them, square) & board.pieces(PieceType::PAWN, us)) |
               (attacks::knight(square) & board.pieces(PieceType::KNIGHT, us)) |
               (attacks::king(square) & board.pieces(PieceType::KING, us)) |
               (attacks::bishop(square, open) & (board.pieces(PieceType::BISHOP, us) | queens)) |
               (attacks::rook(square, open) & (board.pieces(PieceType::ROOK, us) | queens));
    };
    const auto guardedBy = [&](Spot at, PieceType kind) { return bool(guards(at) & board.pieces(kind, us)); };
    const bool edgeX = k.x == 0 || k.x == 7, edgeY = k.y == 0 || k.y == 7, corner = edgeX && edgeY;
    const int dx = c.x - k.x, dy = c.y - k.y;
    const bool touching = std::abs(dx) <= 1 && std::abs(dy) <= 1, straight = dx == 0 || dy == 0;
    std::vector<Spot> around;
    for (int x = -1; x <= 1; ++x)
        for (int y = -1; y <= 1; ++y)
            if (const Spot at{k.x + x, k.y + y}; (x || y) && at.on())
                around.push_back(at);
    const auto every = [&](const auto &test) {
        for (const auto &at : around)
            if (!test(at))
                return false;
        return true;
    };

    if (type == PieceType::KNIGHT) {
        if (every(own))
            return MatePattern::Smothered;
        if (corner) {
            bool heavyGuard = false, other = false;
            for (const auto &at : around)
                if (!own(at)) {
                    const bool rook = guardedBy(at, PieceType::ROOK) || guardedBy(at, PieceType::QUEEN);
                    heavyGuard |= rook;
                    other |= !rook;
                }
            if (heavyGuard && !other)
                return MatePattern::Corner;
        }
    }
    if (type == PieceType::KNIGHT || type == PieceType::BISHOP) {
        const auto count = [&](PieceType kind) { return board.pieces(kind, us).count(); };
        // Le roi au centre ou presque, et rien que des pièces mineures autour de lui.
        bool minors = true, knight = type == PieceType::KNIGHT, bishop = type == PieceType::BISHOP;
        bool left = false, right = false;
        const auto side = [&](Bitboard bishops) {
            while (bishops) {
                const auto b = spot(Square(bishops.pop()));
                (b.x < k.x ? left : right) = true;
            }
        };
        if (bishop)
            side(checkers);
        for (const auto &at : around) {
            if (own(at))
                continue;
            const auto by = guards(at);
            const auto bishops = by & board.pieces(PieceType::BISHOP, us), knights = by & board.pieces(PieceType::KNIGHT, us);
            if (!bishops && !knights)
                minors = false;
            bishop |= bool(bishops);
            knight |= bool(knights);
            side(bishops);
        }
        if (minors && bishop && !knight && count(PieceType::BISHOP) >= 2)
            return left && right ? MatePattern::Boden : MatePattern::DoubleBishop;
        if (minors && bishop && knight && !edgeY && count(PieceType::KNIGHT) >= 2)
            return MatePattern::Legal;
    }
    if (type == PieceType::ROOK && touching && straight && corner) {
        const Spot n{k.x == 0 ? 2 : 5, k.y == 0 ? 2 : 5};
        if (ours(n, PieceType::KNIGHT))
            return MatePattern::Arabian;
    }
    if (type == PieceType::ROOK && touching && straight) {
        auto knights = guards(c) & board.pieces(PieceType::KNIGHT, us);
        while (knights) {
            const auto n = spot(Square(knights.pop()));
            if (std::abs(n.x - k.x) <= 1 && std::abs(n.y - k.y) <= 1 && guardedBy(n, PieceType::PAWN))
                return MatePattern::Hook;
        }
        // La tour pousse le roi contre la bande, le cavalier juste derrière elle.
        const bool wall = (dy && edgeY) || (dx && edgeX);
        if (wall && ours({k.x + 2 * dx, k.y + 2 * dy}, PieceType::KNIGHT) && guards(c))
            return MatePattern::Vukovic;
        const bool along = (dx && edgeY) || (dy && edgeX);
        if (along && guardedBy(c, PieceType::BISHOP))
            return MatePattern::Opera;
        // Deux tours sur la même avant-dernière rangée, le roi contre la bande.
        if (wall && guardedBy(c, PieceType::ROOK)) {
            auto rooks = guards(c) & board.pieces(PieceType::ROOK, us);
            const auto r = spot(Square(rooks.lsb()));
            if ((dy && r.y == c.y) || (dx && r.x == c.x))
                return MatePattern::BlindSwine;
        }
    }
    if (heavy && straight) {
        // Le long de la bande où se tient le roi, `inward` vers le centre.
        const bool alongRank = dy == 0 && edgeY, alongFile = dx == 0 && edgeX;
        if (alongRank || alongFile) {
            const int ix = alongFile ? (k.x == 0 ? 1 : -1) : 0, iy = alongRank ? (k.y == 0 ? 1 : -1) : 0;
            const Spot front{k.x + ix, k.y + iy};
            const Spot sides[2]{{front.x + (alongRank ? 1 : 0), front.y + (alongFile ? 1 : 0)},
                                {front.x - (alongRank ? 1 : 0), front.y - (alongFile ? 1 : 0)}};
            if (alongRank && own(front) && (!sides[0].on() || own(sides[0])) && (!sides[1].on() || own(sides[1])))
                return MatePattern::BackRank;
            if (alongFile && own(front) && ours({k.x + 3 * ix, k.y}, PieceType::KNIGHT) && !corner)
                return MatePattern::Anastasia;
            if (alongFile && corner) {
                const Spot up{k.x + ix, k.y == 0 ? 1 : 6}, beside{k.x + ix, k.y};
                if (own(up) && !own(beside) && guardedBy(beside, PieceType::BISHOP))
                    return MatePattern::Greco;
            }
            // L'échelle : la rangée voisine tout entière tenue par une autre pièce lourde.
            auto others = (board.pieces(PieceType::ROOK, us) | board.pieces(PieceType::QUEEN, us)) & ~checkers;
            while (others) {
                const auto o = spot(Square(others.pop()));
                if ((alongRank && o.y == front.y) || (alongFile && o.x == front.x))
                    return MatePattern::Ladder;
            }
        }
        const bool facing = (dx == 0 && edgeY) || (dy == 0 && edgeX);
        const Spot shoulders[2]{{k.x + (dx == 0), k.y + (dy == 0)}, {k.x - (dx == 0), k.y - (dy == 0)}};
        if (type == PieceType::QUEEN && facing && !touching && own(shoulders[0]) && own(shoulders[1]))
            return MatePattern::Epaulette;
    }
    if (type == PieceType::QUEEN && touching) {
        if (!edgeX && !edgeY) {
            if (!straight) {
                bool alone = true;
                for (const auto &at : around)
                    if (at.square() != checker && !own(at) && guards(at) != checkers)
                        alone = false;
                if (alone)
                    return MatePattern::Dovetail;
            }
        }
        const Spot back[2]{{k.x - dx + (dx == 0), k.y - dy + (dy == 0)}, {k.x - dx - (dx == 0), k.y - dy - (dy == 0)}};
        if (straight && back[0].on() && back[1].on() && own(back[0]) && own(back[1]))
            return MatePattern::SwallowTail;
        if ((edgeX || edgeY) && guardedBy(c, PieceType::PAWN))
            return dx == 0 && edgeY && !corner ? MatePattern::Lolli : MatePattern::Damiano;
    }
    return MatePattern::None;
}
} // namespace t64

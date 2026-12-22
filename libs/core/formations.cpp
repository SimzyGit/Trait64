// SPDX-License-Identifier: AGPL-3.0-or-later
#include "formations.h"
#include <bit>

namespace t64 {
namespace {
constexpr int b = 1, c = 2, d = 3, e = 4;
struct Pawns {
    uint64_t own, other;
    static constexpr uint64_t file(int f) { return 0x0101010101010101ULL << f; }
    static constexpr uint64_t bit(int f, int rank) { return 1ULL << ((rank - 1) * 8 + f); }
    bool has(int f, int rank) const { return own & bit(f, rank); }
    bool faces(int f, int rank) const { return other & bit(f, rank); }
    bool none(int f) const { return !(own & file(f)); }
    bool noneFacing(int f) const { return !(other & file(f)); }
};
// Vu du camp qui porte la structure, toujours comme s'il avait les Blancs. Pour celles que
// les Noirs portent dans les livres (hérisson, Scheveningen…), les rangées sont renversées.
bool holds(const Pawns &p, Formation formation) {
    switch (formation) {
    case Formation::Isolani:
        return p.has(d, 4) && std::popcount(p.own & Pawns::file(d)) == 1 && p.none(c) && p.none(e);
    case Formation::HangingPawns:
        return p.has(c, 4) && p.has(d, 4) && p.none(b) && p.none(e);
    case Formation::Carlsbad:
        return p.has(d, 4) && p.none(c) && !p.none(e) && p.faces(c, 6) && p.faces(d, 5) && p.noneFacing(e);
    case Formation::Maroczy:
        return p.has(c, 4) && p.has(e, 4) && p.none(d) && (p.faces(d, 6) || p.faces(d, 7)) && p.noneFacing(c);
    case Formation::Stonewall:
        return p.has(d, 4) && p.has(e, 3) && p.has(5, 4);
    case Formation::FrenchChain:
        return p.has(d, 4) && p.has(e, 5) && p.faces(d, 5) && p.faces(e, 6);
    case Formation::KingsIndian:
        return p.has(d, 5) && p.has(e, 4) && p.faces(d, 6) && p.faces(e, 5);
    case Formation::Benoni:
        return p.has(d, 5) && p.has(e, 4) && p.none(c) && p.faces(c, 5) && p.faces(d, 6) && p.noneFacing(e);
    case Formation::Hedgehog:
        return p.has(0, 3) && p.has(b, 3) && p.has(d, 3) && p.has(e, 3) && p.none(c) && p.faces(c, 5) &&
               p.faces(e, 5) && p.noneFacing(d);
    case Formation::Scheveningen:
        return p.has(d, 3) && p.has(e, 3) && p.none(c) && p.faces(e, 5) && p.noneFacing(d) && !p.faces(c, 5);
    case Formation::Najdorf:
        return p.has(d, 3) && p.has(e, 4) && p.none(c) && p.faces(e, 5) && p.noneFacing(d);
    case Formation::Dragon:
        return p.has(d, 3) && p.has(e, 2) && p.has(6, 3) && p.none(c) && p.faces(e, 5) && p.noneFacing(d);
    case Formation::CaroSlav:
        return p.has(c, 3) && p.has(e, 3) && p.none(d) && p.faces(d, 5) && p.noneFacing(e);
    case Formation::ExchangeFrench:
        return p.has(d, 4) && p.faces(d, 5) && p.none(e) && p.noneFacing(e) && !p.none(c) && !p.noneFacing(c);
    case Formation::DoubledC:
        return p.has(c, 3) && p.has(c, 4) && p.none(b);
    case Formation::OpenCentre:
        return p.none(d) && p.none(e) && p.noneFacing(d) && p.noneFacing(e);
    }
    return false;
}
} // namespace

std::string_view formationKey(int index) {
    static constexpr std::string_view keys[formationCount] = {
        "isolani",  "hangingPawns", "carlsbad", "maroczy", "stonewall", "frenchChain",    "kingsIndian", "benoni",
        "hedgehog", "scheveningen", "najdorf",  "dragon",  "caroSlav",  "exchangeFrench", "doubledC",    "openCentre"};
    return index >= 0 && index < formationCount ? keys[index] : std::string_view();
}

int formationSides(const chess::Board &board, Formation formation) {
    const uint64_t white = board.pieces(chess::PieceType::PAWN, chess::Color::WHITE).getBits();
    const uint64_t black = board.pieces(chess::PieceType::PAWN, chess::Color::BLACK).getBits();
    return (holds({white, black}, formation) ? 1 : 0) |
           (holds({std::byteswap(black), std::byteswap(white)}, formation) ? 2 : 0);
}

FormationSpan findFormation(const Game &game, Formation formation, int least) {
    const auto line = game.mainline();
    FormationSpan best;
    for (const int side : {1, 2}) {
        int start = 0;
        // Avant le douzième demi-coup, une ouverture traverse bien des structures.
        for (size_t ply = 12; ply <= line.size(); ++ply) {
            const bool here = ply < line.size() &&
                              (formationSides(chess::Board(game.nodes[size_t(line[ply])].fen), formation) & side);
            if (here && !start)
                start = int(ply);
            if (!here && start) {
                if (const int length = int(ply) - start; length >= least && length > best.plies)
                    best = {start, length, side == 1};
                start = 0;
            }
        }
    }
    return best;
}
} // namespace t64

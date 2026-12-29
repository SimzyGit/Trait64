// SPDX-License-Identifier: AGPL-3.0-or-later
#include "terrains.h"
#include <array>
#include <bit>

namespace t64 {
namespace {
constexpr uint64_t fileA = 0x0101010101010101ULL;
constexpr uint64_t file(int f) { return f < 0 || f > 7 ? 0 : fileA << f; }

int isolated(uint64_t pawns) {
    int count = 0;
    for (int f = 0; f < 8; ++f)
        if ((pawns & file(f)) && !(pawns & (file(f - 1) | file(f + 1))))
            count += std::popcount(pawns & file(f));
    return count;
}
int doubled(uint64_t pawns) {
    int count = 0;
    for (int f = 0; f < 8; ++f)
        count += std::max(0, std::popcount(pawns & file(f)) - 1);
    return count;
}
// Vu des Blancs ; pour les Noirs, les rangées sont renversées.
bool passed(uint64_t own, uint64_t other) {
    for (uint64_t left = own; left; left &= left - 1) {
        const int square = std::countr_zero(left), f = square % 8, rank = square / 8;
        const uint64_t ahead = rank >= 7 ? 0 : ~0ULL << ((rank + 1) * 8);
        if (!(other & ahead & (file(f - 1) | file(f) | file(f + 1))))
            return true;
    }
    return false;
}
constexpr uint64_t lightSquares = 0x55AA55AA55AA55AAULL;

// Pour chaque terrain, qui le porte : 1 les Blancs, 2 les Noirs, 3 les deux.
using Sides = std::array<uint8_t, terrainCount>;

// La part qui ne dépend que des pions : elle ne change que tous les trois ou quatre coups.
void pawnTerrains(const chess::Board &board, uint64_t white, uint64_t black, Sides &out) {
    for (int i = 0; i < formationCount; ++i)
        out[size_t(i)] = uint8_t(formationSides(board, Formation(i)));
    const auto more = [](int a, int b) { return uint8_t(a > b ? 1 : b > a ? 2 : 0); };
    out[IsolatedPawns] = more(isolated(white), isolated(black));
    out[DoubledPawnsSide] = more(doubled(white), doubled(black));
    out[PassedPawn] = more(passed(white, black), passed(std::byteswap(black), std::byteswap(white)));
    const uint64_t rammed = (white << 8) & black & (file(2) | file(3) | file(4));
    out[BlockedCentre] = std::popcount(rammed) >= 2 ? 3 : 0;
}

void pieceTerrains(const chess::Board &board, Sides &out) {
    using chess::Color, chess::PieceType;
    const auto count = [&](PieceType type, Color color) { return std::popcount(board.pieces(type, color).getBits()); };
    const auto both = [&](PieceType type) { return count(type, Color::WHITE) + count(type, Color::BLACK); };
    const uint64_t whiteBishops = board.pieces(PieceType::BISHOP, Color::WHITE).getBits();
    const uint64_t blackBishops = board.pieces(PieceType::BISHOP, Color::BLACK).getBits();
    const auto pair = [](uint64_t b) { return (b & lightSquares) && (b & ~lightSquares); };
    out[BishopPairSide] = uint8_t(pair(whiteBishops) == pair(blackBishops) ? 0 : pair(whiteBishops) ? 1 : 2);
    out[OppositeBishopsPlay] = std::popcount(whiteBishops) == 1 && std::popcount(blackBishops) == 1 &&
                                       !(whiteBishops & lightSquares) != !(blackBishops & lightSquares)
                                   ? 3
                                   : 0;
    const int queens = both(PieceType::QUEEN), rooks = both(PieceType::ROOK);
    const int minors = both(PieceType::KNIGHT) + both(PieceType::BISHOP);
    out[PawnEnding] = !queens && !rooks && !minors ? 3 : 0;
    out[RookEnding] = !queens && !minors && rooks ? 3 : 0;
    out[MinorEnding] = !queens && !rooks && minors ? 3 : 0;
    out[QueenEnding] = queens && !rooks && !minors ? 3 : 0;
}
} // namespace

std::string_view terrainKey(int index) {
    static constexpr std::string_view keys[terrainCount - formationCount] = {
        "oppositeCastling", "kingInCentre",  "earlyQueenTrade", "isolatedPawns", "doubledPawns",
        "passedPawn",       "bishopPair",    "blockedCentre",   "oppositeBishops", "pawnEnding",
        "rookEnding",       "minorEnding",   "queenEnding"};
    return index < formationCount   ? formationKey(index)
           : index < terrainCount ? keys[index - formationCount]
                                  : std::string_view();
}

std::vector<TerrainSpan> gameTerrains(const Game &game) {
    constexpr int first = 12, least = 8;
    std::vector<TerrainSpan> found;
    const auto line = game.mainline();
    if (int(line.size()) <= first)
        return found;
    // Pour chaque terrain et chaque camp : le début de la suite en cours et la plus longue.
    struct Run {
        int start = 0, best = 0, from = 0;
    };
    std::array<std::array<Run, 2>, terrainCount> runs{};
    Sides sides{};
    uint64_t white = 0, black = 0;
    int castled[2]{}; // 1 petit roque, 2 grand roque
    int queensOff = 0;
    for (size_t ply = 1; ply < line.size(); ++ply) {
        const auto &node = game.nodes[size_t(line[ply])];
        if (node.san.starts_with("O-O"))
            castled[node.fen[node.fen.find(' ') + 1] == 'b' ? 0 : 1] = node.san.starts_with("O-O-O") ? 2 : 1;
        if (int(ply) < first)
            continue;
        const chess::Board board(node.fen);
        const uint64_t whitePawns = board.pieces(chess::PieceType::PAWN, chess::Color::WHITE).getBits();
        const uint64_t blackPawns = board.pieces(chess::PieceType::PAWN, chess::Color::BLACK).getBits();
        if (whitePawns != white || blackPawns != black || int(ply) == first) {
            white = whitePawns;
            black = blackPawns;
            pawnTerrains(board, white, black, sides);
        }
        pieceTerrains(board, sides);
        if (!queensOff && !board.pieces(chess::PieceType::QUEEN).getBits())
            queensOff = int(ply);
        for (size_t t = 0; t < runs.size(); ++t)
            for (int side = 0; side < 2; ++side) {
                auto &run = runs[t][size_t(side)];
                if (!(sides[t] >> side & 1)) {
                    run.start = 0;
                    continue;
                }
                if (!run.start)
                    run.start = int(ply);
                if (const int length = int(ply) - run.start + 1; length > run.best)
                    run.best = length, run.from = run.start;
            }
    }
    for (int t = 0; t < terrainCount; ++t) {
        const auto &[w, b] = runs[size_t(t)];
        const bool ownWhite = w.best >= least, ownBlack = b.best >= least;
        if (ownWhite && ownBlack && w.from == b.from)
            found.push_back({t, w.from, 2});
        else if (ownWhite || ownBlack)
            // Les deux camps l'ont eu l'un après l'autre : on garde le plus durable.
            found.push_back(ownWhite && (!ownBlack || w.best >= b.best) ? TerrainSpan{t, w.from, 0}
                                                                        : TerrainSpan{t, b.from, 1});
    }
    const int last = int(line.size()) - 1;
    if (castled[0] && castled[1] && castled[0] != castled[1])
        found.push_back({OppositeCastling, std::min(first, last), 2});
    if (last >= 40 && !castled[0] != !castled[1])
        found.push_back({KingInCentre, 40, castled[0] ? 1 : 0});
    if (queensOff && queensOff <= 40 && last - queensOff >= least)
        found.push_back({EarlyQueenTrade, queensOff, 2});
    return found;
}
} // namespace t64

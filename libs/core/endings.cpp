// SPDX-License-Identifier: AGPL-3.0-or-later
#include "endings.h"
#include <cstdlib>
#include <optional>

namespace t64 {
namespace {
constexpr int lasting = 8; // demi-coups
struct Pieces {
    int count[2][5]{}; // pion, cavalier, fou, tour, dame
    int bishopShade[2]{};
};
Pieces read(std::string_view fen) {
    Pieces found;
    int square = 0;
    for (const char c : fen) {
        if (c == ' ')
            break;
        if (c == '/')
            continue;
        if (c >= '1' && c <= '8') {
            square += c - '0';
            continue;
        }
        const bool black = c >= 'a';
        const auto kind = std::string_view("PNBRQ").find(char(black ? c - 32 : c));
        if (kind != std::string_view::npos)
            ++found.count[black][kind];
        if (kind == 2)
            found.bishopShade[black] = (square / 8 + square % 8) % 2;
        ++square;
    }
    return found;
}
std::optional<Ending> typeOf(const Pieces &p) {
    const auto both = [&](int kind) { return p.count[0][kind] + p.count[1][kind]; };
    const int minors = both(1) + both(2), rooks = both(3), queens = both(4);
    if (queens)
        return rooks || minors ? std::nullopt : std::optional(Ending::Queens);
    if (rooks) {
        if (!minors)
            return Ending::Rooks;
        // Au plus une tour et une pièce légère par camp : au-delà, c'est encore un milieu de jeu.
        for (int side = 0; side < 2; ++side)
            if (p.count[side][3] > 1 || p.count[side][1] + p.count[side][2] > 1)
                return std::nullopt;
        return Ending::RookAndMinor;
    }
    if (!minors)
        return Ending::Pawns;
    return !both(1) && p.count[0][2] == 1 && p.count[1][2] == 1 && p.bishopShade[0] != p.bishopShade[1]
               ? Ending::OppositeBishops
               : Ending::Minors;
}
double balance(const Node &node, const Pieces &p) {
    if (const auto at = node.comment.find("[%eval "); at != std::string::npos) {
        const char *text = node.comment.c_str() + at + 7;
        if (*text == '#')
            return text[1] == '-' ? -100 : 100;
        return std::strtod(text, nullptr);
    }
    constexpr double worth[]{1, 3, 3, 5, 9};
    double sum = 0;
    for (int kind = 0; kind < 5; ++kind)
        sum += worth[kind] * (p.count[0][kind] - p.count[1][kind]);
    return sum;
}
} // namespace

std::string_view endingKey(Ending ending) {
    static constexpr std::string_view keys[]{"pawns", "rooks", "rookMinor", "minors", "oppositeBishops", "queens"};
    return keys[size_t(ending)];
}

std::vector<EndingSpan> gameEndings(const Game &game) {
    std::vector<EndingSpan> found;
    std::optional<EndingSpan> open;
    bool seen[endingCount]{};
    const auto line = game.mainline();
    const auto close = [&](int ply) {
        if (open && ply - open->ply >= lasting && !seen[size_t(open->type)]) {
            seen[size_t(open->type)] = true;
            found.push_back(*open);
        }
        open.reset();
    };
    for (int ply = 0; ply < int(line.size()); ++ply) {
        const auto &node = game.nodes[size_t(line[size_t(ply)])];
        const auto pieces = read(node.fen);
        const auto type = typeOf(pieces);
        if (type && open && open->type == *type)
            continue;
        close(ply);
        if (type)
            open = EndingSpan{*type, ply, balance(node, pieces)};
    }
    close(int(line.size()));
    return found;
}
} // namespace t64

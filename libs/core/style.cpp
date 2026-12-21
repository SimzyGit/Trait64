// SPDX-License-Identifier: AGPL-3.0-or-later
#include "style.h"

namespace t64 {
namespace {
// Les pièces de la FEN, rois et pions exceptés, et la présence de chaque dame.
struct Material {
    int pieces = 0;
    bool whiteQueen = false, blackQueen = false;
};
Material material(const std::string &fen) {
    Material m;
    for (const char c : fen) {
        if (c == ' ')
            break;
        if (c == 'Q')
            m.whiteQueen = true;
        else if (c == 'q')
            m.blackQueen = true;
        if (std::string_view("NBRQnbrq").find(c) != std::string_view::npos)
            ++m.pieces;
    }
    return m;
}
} // namespace

void StyleCounts::add(const Game &game, bool white) {
    const auto line = game.mainline();
    if (line.size() < 2)
        return;
    ++games;
    plies += int(line.size()) - 1;
    char castled[2] = {0, 0}; // 's' petit roque, 'l' grand roque, par couleur
    bool endgame = false, queens = false;
    // La couleur du premier coup se lit dans la FEN de départ.
    bool whiteMoves = game.nodes[size_t(line[0])].fen.find(" w ") != std::string::npos;
    for (size_t i = 1; i < line.size(); ++i, whiteMoves = !whiteMoves) {
        const auto &node = game.nodes[size_t(line[i])];
        const auto &san = node.san;
        const int side = whiteMoves ? 0 : 1;
        const int moveNumber = int(i + 1) / 2;
        if (san.rfind("O-O-O", 0) == 0)
            castled[side] = 'l';
        else if (san.rfind("O-O", 0) == 0)
            castled[side] = 's';
        const auto m = material(node.fen);
        endgame = endgame || m.pieces <= 6;
        if (moveNumber <= 25 && !m.whiteQueen && !m.blackQueen)
            queens = true;
        if (whiteMoves != white)
            continue;
        ++moves;
        checks += san.find_first_of("+#") != std::string::npos;
        captures += san.find('x') != std::string::npos;
        // Un coup de pion commence par sa colonne ; la rangée d'arrivée suit la prise éventuelle.
        if (moveNumber <= 25 && !san.empty() && san[0] >= 'a' && san[0] <= 'h') {
            const auto to = san.find_first_of("12345678");
            if (to != std::string::npos) {
                const int rank = san[to] - '0';
                pawnPushes += white ? rank >= 5 : rank <= 4;
            }
        }
    }
    const int me = white ? 0 : 1;
    shortCastle += castled[me] == 's';
    longCastle += castled[me] == 'l';
    oppositeCastle += castled[0] && castled[1] && castled[0] != castled[1];
    queensOff += queens;
    endgames += endgame;
    const auto result = game.tags.find("Result");
    if (result != game.tags.end() && (result->second == "1-0" || result->second == "0-1")) {
        ++decisive;
        wins += (result->second == "1-0") == white;
    }
}
} // namespace t64

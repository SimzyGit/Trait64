// SPDX-License-Identifier: AGPL-3.0-or-later
#include "composition.h"
#include <algorithm>

namespace t64 {
namespace {
using namespace chess;
Movelist legal(const Board &board) {
    Movelist moves;
    movegen::legalmoves(moves, board);
    return moves;
}
bool mated(const Board &board) {
    return board.inCheck() && legal(board).empty();
}
void help(Board &board, int plies, size_t limit, MoveLine &line, std::vector<MoveLine> &found) {
    for (const auto &move : legal(board)) {
        // Le dernier coup mate : inutile de jouer ceux qui ne donnent pas échec.
        if (plies == 1 && board.givesCheck(move) == CheckType::NO_CHECK)
            continue;
        board.makeMove(move);
        line.push_back(move);
        if (plies == 1) {
            if (mated(board))
                found.push_back(line);
        } else {
            help(board, plies - 1, limit, line, found);
        }
        line.pop_back();
        board.unmakeMove(move);
        if (found.size() >= limit)
            return;
    }
}
bool whiteForces(Board &board, Stipulation kind, int moves);
// Les Noirs au trait : n'importe quel coup mène-t-il à la fin voulue ?
bool blackCannotAvoid(Board &board, Stipulation kind, int left) {
    const auto replies = legal(board);
    if (replies.empty())
        return kind == Stipulation::Direct && board.inCheck();
    if (kind == Stipulation::Direct && left <= 0)
        return false;
    return std::ranges::all_of(replies, [&](const Move &reply) {
        board.makeMove(reply);
        const bool forced = kind == Stipulation::Self && mated(board) ? true : left > 0 && whiteForces(board, kind, left);
        board.unmakeMove(reply);
        return forced;
    });
}
bool whiteForces(Board &board, Stipulation kind, int moves) {
    return std::ranges::any_of(legal(board), [&](const Move &move) {
        if (kind == Stipulation::Direct && moves == 1 && board.givesCheck(move) == CheckType::NO_CHECK)
            return false;
        board.makeMove(move);
        const bool forced = blackCannotAvoid(board, kind, moves - 1);
        board.unmakeMove(move);
        return forced;
    });
}
} // namespace

bool readStipulation(const std::string &text, Stipulation &kind, int &moves) {
    const auto mark = text.find('#');
    if (mark == std::string::npos || mark > 1 || text.size() != mark + 2)
        return false;
    const char letter = mark ? text[0] : ' ';
    if (letter != ' ' && letter != 'h' && letter != 's')
        return false;
    kind = letter == 'h' ? Stipulation::Help : letter == 's' ? Stipulation::Self : Stipulation::Direct;
    moves = text[mark + 1] - '0';
    return moves >= 1 && moves <= 5;
}
std::vector<MoveLine> helpLines(Board board, int moves, size_t limit) {
    std::vector<MoveLine> found;
    MoveLine line;
    if (moves > 0 && limit)
        help(board, 2 * moves - (board.sideToMove() == Color::WHITE ? 1 : 0), limit, line, found);
    return found;
}
std::vector<Move> keyMoves(Board board, Stipulation kind, int moves, size_t limit) {
    std::vector<Move> keys;
    for (const auto &move : legal(board)) {
        board.makeMove(move);
        if (blackCannotAvoid(board, kind, moves - 1))
            keys.push_back(move);
        board.unmakeMove(move);
        if (keys.size() >= limit)
            break;
    }
    return keys;
}
Defence bestDefence(Board board, Stipulation kind, int left) {
    Defence best;
    int longest = -1;
    for (const auto &reply : legal(board)) {
        board.makeMove(reply);
        int needed = kind == Stipulation::Self && mated(board) ? 0 : -1;
        for (int n = 1; needed < 0 && n <= left; ++n)
            if (whiteForces(board, kind, n))
                needed = n;
        board.unmakeMove(reply);
        if (needed < 0)
            return {reply, true};
        if (needed > longest)
            longest = needed, best.move = reply;
    }
    return best;
}
} // namespace t64

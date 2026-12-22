// SPDX-License-Identifier: AGPL-3.0-or-later
#include "drills.h"
#include <algorithm>
#include <utility>

namespace t64 {
namespace {
using namespace chess;
std::vector<int> squares(Bitboard set) {
    std::vector<int> list;
    while (set)
        list.push_back(int(set.pop()));
    return list;
}
// Les pièces en notation FEN, celle de `from` posée sur la case vide `to`.
std::string placementMoving(const Board &board, int from, int to) {
    std::string text;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const int at = 8 * rank + file;
            const auto piece = at == from ? Piece(Piece::NONE) : board.at(Square(at == to ? from : at));
            if (piece == Piece::NONE) {
                ++empty;
                continue;
            }
            if (empty)
                text += char('0' + std::exchange(empty, 0));
            text += std::string(piece);
        }
        if (empty)
            text += char('0' + empty);
        if (rank)
            text += '/';
    }
    return text;
}
} // namespace

std::vector<int> undefendedPieces(const Board &board, Color side) {
    auto list = squares(board.us(side) & ~board.pieces(PieceType::KING));
    std::erase_if(list, [&](int at) { return bool(attacks::attackers(board, side, Square(at))); });
    return list;
}
std::vector<int> guards(const Board &board, Color side, int square) {
    return squares(attacks::attackers(board, side, Square(square)));
}

Approach approachTo(const std::string &target, int plies, std::mt19937 &random) {
    const Board goal(target);
    // Une prise en passant possible dit quel était le dernier coup : rien à inventer.
    if (goal.enpassantSq() != Square::NO_SQ || goal.inCheck())
        return {};
    const auto placement = target.substr(0, target.find(' '));
    const auto castling = goal.getCastleString();
    const std::string rights = castling.empty() ? "-" : castling;
    for (int attempt = 0; attempt < 40; ++attempt) {
        Board board = goal;
        std::vector<std::string> moves;
        int last[2]{-1, -1}, came[2]{-1, -1}; // une pièce ne fait pas la navette entre deux cases
        while (int(moves.size()) < plies) {
            const auto mover = ~board.sideToMove();
            // Reculer d'un coup : la pièce quitte sa case pour une case vide d'où elle y venait.
            std::vector<std::pair<int, int>> backs;
            for (const int to : squares(board.us(mover) & ~board.pieces(PieceType::PAWN))) {
                const auto type = board.at(Square(to)).type();
                if ((type == PieceType::KING || type == PieceType::ROOK) && rights != "-")
                    continue;
                const auto occupied = board.occ();
                const auto reach = type == PieceType::KNIGHT   ? attacks::knight(Square(to))
                                   : type == PieceType::BISHOP ? attacks::bishop(Square(to), occupied)
                                   : type == PieceType::ROOK   ? attacks::rook(Square(to), occupied)
                                   : type == PieceType::QUEEN  ? attacks::queen(Square(to), occupied)
                                                               : attacks::king(Square(to));
                for (const int from : squares(reach & ~occupied))
                    if (to != last[int(mover)] || from != came[int(mover)])
                        backs.emplace_back(from, to);
            }
            std::shuffle(backs.begin(), backs.end(), random);
            bool found = false;
            for (const auto &[from, to] : backs) {
                const Board before(placementMoving(board, to, from) + (mover == Color::WHITE ? " w " : " b ") +
                                   rights + " - 0 1");
                // Position légale, sans échec : ni le camp qui attend, ni celui qui joue.
                if (before.inCheck() || before.isAttacked(before.kingSq(~mover), mover))
                    continue;
                moves.insert(moves.begin(), uci::moveToUci(Move::make(Square(from), Square(to))));
                last[int(mover)] = from;
                came[int(mover)] = to;
                board = before;
                found = true;
                break;
            }
            if (!found)
                break;
        }
        if (int(moves.size()) != plies)
            continue;
        // La preuve par l'aller : chaque coup est légal et l'arrivée est la bonne.
        Board walk = board;
        bool sound = true;
        for (const auto &text : moves) {
            const auto move = uci::uciToMove(walk, text);
            Movelist legal;
            movegen::legalmoves(legal, walk);
            if (std::find(legal.begin(), legal.end(), move) == legal.end()) {
                sound = false;
                break;
            }
            walk.makeMove(move);
        }
        const auto end = walk.getFen(false);
        if (sound && end.substr(0, end.find(' ')) == placement && walk.sideToMove() == goal.sideToMove())
            return {board.getFen(), moves};
    }
    return {};
}
} // namespace t64

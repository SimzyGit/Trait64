// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que la lecture et l'écriture des bases SCID partagent.
#pragma once
#include "game.h"
#include "scid.h"
#include <array>
#include <stdexcept>

namespace t64::scid::detail {
// La position telle que SCID la tient : en plus de l'échiquier, une liste des pièces de
// chaque camp, le roi toujours en tête. Un coup désigne sa pièce par son rang dans cette
// liste ; une prise retire la pièce prise en mettant la dernière de la liste à sa place.
struct Lists {
    std::array<std::array<int, 16>, 2> list{};
    std::array<int, 2> count{};
    std::array<int, 64> rank{};

    explicit Lists(const chess::Board &board) {
        rank.fill(-1);
        // La position de départ a son ordre à elle : le roi, puis les pièces de a à h sans
        // lui, puis les pions de a à h.
        if (board.getFen() == chess::constants::STARTPOS) {
            static constexpr int order[] = {4, 0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
            for (int side = 0; side < 2; ++side) {
                for (int i = 0; i < 16; ++i)
                    place(side, i, side == 0 ? order[i] : (order[i] < 8 ? 56 + order[i] : 48 + order[i] - 8));
                count[side] = 16;
            }
            return;
        }
        // Le même ordre que SCID : la FEN se lit de la huitième rangée à la première, de
        // a à h, et un roi rencontré prend la tête en repoussant la pièce qui y était.
        for (int row = 7; row >= 0; --row)
            for (int file = 0; file < 8; ++file) {
                const int square = row * 8 + file;
                const auto piece = board.at(chess::Square(square));
                if (piece == chess::Piece::NONE)
                    continue;
                const int side = piece.color() == chess::Color::WHITE ? 0 : 1;
                if (count[side] >= 16)
                    throw std::runtime_error("Trop de pièces.");
                if (piece.type() == chess::PieceType::KING && count[side] > 0) {
                    const int moved = list[side][0];
                    list[side][count[side]] = moved;
                    rank[moved] = count[side];
                    list[side][0] = square;
                    rank[square] = 0;
                } else {
                    list[side][count[side]] = square;
                    rank[square] = count[side];
                }
                ++count[side];
            }
    }
    void place(int side, int index, int square) {
        list[side][index] = square;
        rank[square] = index;
    }
    void remove(int side, int square) {
        const int index = rank[square];
        const int last = list[side][--count[side]];
        list[side][index] = last;
        rank[last] = index;
        rank[square] = -1;
    }
};

// Met la liste de SCID à jour pour un coup, avant qu'il soit joué sur l'échiquier.
inline void follow(Lists &lists, const chess::Board &board, const chess::Move &move) {
    const int side = board.sideToMove() == chess::Color::WHITE ? 0 : 1, other = 1 - side;
    const int from = move.from().index(), to = move.to().index();
    if (move.typeOf() == chess::Move::CASTLING) {
        // chess.hpp note le roque du roi vers sa tour : roi en g ou c, tour en f ou d.
        const bool king = to > from;
        const int base = side == 0 ? 0 : 56;
        const int rookIndex = lists.rank[to];
        lists.rank[from] = lists.rank[to] = -1;
        lists.place(side, 0, base + (king ? 6 : 2));
        lists.place(side, rookIndex, base + (king ? 5 : 3));
        return;
    }
    int taken = to;
    if (move.typeOf() == chess::Move::ENPASSANT)
        taken = side == 0 ? to - 8 : to + 8;
    if (board.at(chess::Square(taken)) != chess::Piece::NONE)
        lists.remove(other, taken);
    const int index = lists.rank[from];
    lists.rank[from] = -1;
    lists.place(side, index, to);
}
} // namespace t64::scid::detail

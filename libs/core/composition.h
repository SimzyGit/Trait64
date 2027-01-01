// SPDX-License-Identifier: AGPL-3.0-or-later
// Les problèmes de composition : mat direct, mat aidé (les deux camps collaborent pour mater
// les Noirs, qui commencent) et mat inverse (les Blancs forcent les Noirs à les mater).
#pragma once
#include "chess.hpp"
#include <string>
#include <vector>

namespace t64 {
enum class Stipulation { Direct, Help, Self };
// « #2 », « h#3 », « s#2 » ; faux si ce n'en est pas un, ou s'il dépasse cinq coups.
bool readStipulation(const std::string &text, Stipulation &kind, int &moves);

using MoveLine = std::vector<chess::Move>;
// Les façons d'atteindre le mat aidé, au plus `limit` ; chacune compte 2 × `moves` demi-coups,
// un de moins si les Blancs commencent.
std::vector<MoveLine> helpLines(chess::Board board, int moves, size_t limit);
// Les premiers coups blancs qui forcent la fin voulue en `moves` coups au plus, au plus `limit`.
std::vector<chess::Move> keyMoves(chess::Board board, Stipulation kind, int moves, size_t limit);
// La défense des Noirs après un coup blanc, `left` coups restant à jouer aux Blancs : celle qui
// échappe à la fin voulue s'il y en a une, sinon la plus longue. Sans coup, la partie est finie.
struct Defence {
    chess::Move move{chess::Move::NO_MOVE};
    bool refutes = false;
};
Defence bestDefence(chess::Board board, Stipulation kind, int left);
} // namespace t64

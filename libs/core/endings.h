// SPDX-License-Identifier: AGPL-3.0-or-later
// Les finales d'une partie : de quel type, à partir de quel coup, et qui y entrait mieux.
#pragma once
#include "game.h"
#include <string_view>
#include <vector>

namespace t64 {
enum class Ending { Pawns, Rooks, RookAndMinor, Minors, OppositeBishops, Queens };
inline constexpr int endingCount = 6;
std::string_view endingKey(Ending ending);

struct EndingSpan {
    Ending type;
    int ply;
    // L'avantage des Blancs en y entrant, en pions : l'évaluation écrite dans la partie
    // ([%eval …]) quand elle y est, sinon le matériel.
    double balance;
};
// Celles qui ont tenu au moins huit demi-coups de la ligne principale, dans l'ordre.
std::vector<EndingSpan> gameEndings(const Game &game);
} // namespace t64

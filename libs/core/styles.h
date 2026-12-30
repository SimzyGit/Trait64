// SPDX-License-Identifier: AGPL-3.0-or-later
// Un adversaire qui a du caractère : entre deux coups que le moteur juge proches, l'attaquant
// va vers le roi, le piégeur tend un appât, le défenseur échange et se met à l'abri.
#pragma once
#include "chess.hpp"

namespace t64 {
enum class PlayStyle { None, Attacker, Trapper, Defender };
// Ce que ce coup vaut en plus pour ce style, en points de chances de gain (de 0 à 12 environ) :
// de quoi départager des coups voisins, jamais de quoi jouer une bévue.
double styleBonus(const chess::Board &board, const chess::Move &move, PlayStyle style);
} // namespace t64

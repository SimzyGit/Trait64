// SPDX-License-Identifier: AGPL-3.0-or-later
// Le style d'un joueur, compté dans ses parties : échecs et prises, roques, poussées de
// pions, dames échangées tôt, finales atteintes, longueur et issue des parties. Comparé à
// la même mesure sur d'autres parties, il dit ce qui le distingue.
#pragma once
#include "game.h"

namespace t64 {
struct StyleCounts {
    int games = 0, moves = 0;      // coups du joueur
    int checks = 0, captures = 0;  // parmi ses coups
    int pawnPushes = 0;            // pions poussés sur la 5e rangée ou plus loin, avant le 25e coup
    int shortCastle = 0, longCastle = 0, oppositeCastle = 0;
    int queensOff = 0;   // les deux dames prises avant le 25e coup
    int endgames = 0;    // au plus six pièces (hors rois et pions) sur l'échiquier
    int decisive = 0, wins = 0, plies = 0;
    // `white` : le joueur a les Blancs. Une partie sans coup ne compte pas.
    void add(const Game &game, bool white);
    // Par partie (en %) ou par coup (pour 100 coups) ; 0 sans partie.
    double rate(int count) const { return games ? 100.0 * count / games : 0; }
    double perMove(int count) const { return moves ? 100.0 * count / moves : 0; }
};
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
// Les terrains d'une partie : les structures de pions (formations.h) et les types de position
// où elle s'est jouée. Croisés avec les résultats, ils disent où un joueur gagne et où il perd.
#pragma once
#include "formations.h"
#include <vector>

namespace t64 {
// Rangs après les structures : le même entier désigne les uns et les autres en base.
enum Terrain : int {
    OppositeCastling = formationCount, // les rois sur deux ailes
    KingInCentre,                      // un camp n'a pas roqué au vingtième coup
    EarlyQueenTrade,                   // plus de dames avant le vingtième coup
    IsolatedPawns,                     // un camp a plus de pions isolés que l'autre
    DoubledPawnsSide,                  // un camp a plus de pions doublés que l'autre
    PassedPawn,                        // un camp a un pion passé, l'autre non
    BishopPairSide,                    // la paire de fous d'un seul côté
    BlockedCentre,                     // deux paires de pions face à face au centre
    OppositeBishopsPlay,               // fous de couleurs opposées
    PawnEnding,
    RookEnding,
    MinorEnding, // cavaliers et fous
    QueenEnding,
    terrainCount
};
std::string_view terrainKey(int index);
struct TerrainSpan {
    int terrain, ply;
    int side; // qui le porte : 0 les Blancs, 1 les Noirs, 2 les deux
};
// Ce qui a tenu au moins huit demi-coups de la ligne principale, passé le douzième, et le
// demi-coup où chacun commence.
std::vector<TerrainSpan> gameTerrains(const Game &game);
} // namespace t64

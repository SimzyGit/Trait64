// SPDX-License-Identifier: AGPL-3.0-or-later
// Le nom d'un mat, quand il en a un : on regarde qui donne échec, qui garde les cases de
// fuite et ce qui les bouche, une fois le mat sur l'échiquier.
#pragma once
#include "chess.hpp"

namespace t64 {
enum class MatePattern {
    None,
    Smothered,    // cavalier, le roi enfermé par les siens
    Corner,       // cavalier, le roi au coin, une tour garde la colonne
    BackRank,     // tour ou dame sur la dernière rangée, trois pions devant le roi
    Ladder,       // deux pièces lourdes sur deux rangées voisines
    BlindSwine,   // deux tours sur la septième
    Arabian,      // tour soutenue par le cavalier, roi au coin
    Hook,         // tour, cavalier et pion en chaîne
    Anastasia,    // cavalier et pièce lourde sur la bande
    Vukovic,      // tour devant le roi sur la bande, cavalier derrière elle
    Opera,        // tour soutenue par le fou sur la dernière rangée
    Boden,        // deux fous qui se croisent
    DoubleBishop, // deux fous côte à côte
    Greco,        // pièce lourde sur la bande, un fou garde la seule fuite
    Epaulette,    // les deux épaules du roi sont prises par ses pièces
    Dovetail,     // la dame en diagonale, la queue du roi bouchée (mat de Cozio)
    SwallowTail,  // la dame en face, les deux cases arrière bouchées (guéridon)
    Lolli,        // la dame collée au roi, soutenue par un pion, en face de lui
    Damiano,      // la même sur le côté ou en diagonale
    Legal         // trois pièces mineures contre un roi sorti
};
// `board` : une position de mat, le camp maté au trait. None si le mat n'a pas de nom connu.
MatePattern matePattern(const chess::Board &board);
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
// Les grandes structures de pions, celles dont les livres donnent les plans. Chacune a un
// camp qui la porte (l'isolé, le centre Maróczy, la chaîne…) et un camp qui joue contre.
#pragma once
#include "game.h"
#include <string_view>

namespace t64 {
enum class Formation {
    Isolani,       // d4 sans pion c ni e
    HangingPawns,  // c4 et d4 sans pion b ni e
    Carlsbad,      // d4 sans pion c, contre c6 et d5 sans pion e : l'attaque de minorité
    Maroczy,       // c4 et e4 sans pion d, contre d6 sans pion c
    Stonewall,     // d4, e3 et f4
    FrenchChain,   // d4 et e5 contre d5 et e6
    KingsIndian,   // d5 et e4 contre d6 et e5
    Benoni,        // d5 et e4 sans pion c, contre c5 et d6 sans pion e
    Hedgehog,      // le hérisson a6, b6, d6, e6 sans pion c, contre c4 et e4
    Scheveningen,  // d6 et e6 sans pion c, contre e4 sans pion d
    Najdorf,       // d6 et e5 sans pion c, contre e4 sans pion d : la case d5
    Dragon,        // d6, e7 et g6 sans pion c, contre e4 sans pion d
    CaroSlav,      // c6 et e6 sans pion d, contre d4 sans pion e
    ExchangeFrench, // d4 et d5 face à face, plus de pion e
    DoubledC,      // c3 et c4 sans pion b : la Nimzo-indienne
    OpenCentre     // plus aucun pion d ni e
};
constexpr int formationCount = 16;
std::string_view formationKey(int index);
// Qui porte cette structure : 1 les Blancs, 2 les Noirs, 3 les deux, 0 personne.
int formationSides(const chess::Board &board, Formation formation);
// Le premier demi-coup de la ligne principale où la structure s'installe pour au moins
// `holds` demi-coups, et le camp qui la porte ; ply = 0 si elle n'y est jamais.
struct FormationSpan {
    int ply = 0, plies = 0;
    bool white = true;
};
FormationSpan findFormation(const Game &game, Formation formation, int holds = 8);
} // namespace t64

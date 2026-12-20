// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que révèle une partie déjà passée au moteur, à la manière de BlunderFind : la faute
// qui l'a décidée et sa cause, les mats laissés passer, un abandon prématuré. Tout se lit
// dans les évaluations et les règles du jeu ; rien n'est deviné.
#pragma once
#include "accuracy.h"
#include <array>

namespace t64 {

enum class MistakeCause {
    None = 0,
    Undefended = 1, // l'adversaire prend une pièce laissée sans défense
    Tactic = 2,     // il gagne du matériel par une prise défendue (échange, surcharge…)
    Mate = 3,       // le coup permet un mat
    Positional = 4, // la position se dégrade sans gain immédiat de matériel
};

struct SideFindings {
    int decisive = -1; // indice dans `nodes` du nœud atteint par la faute décisive
    MistakeCause cause = MistakeCause::None;
    int missedMates = 0;        // mats forcés (en 5 coups au plus) que le coup joué perd
    bool resignedEarly = false; // abandon alors que le moteur ne voyait pas la partie perdue
};

// Pour chaque camp (0 Blancs, 1 Noirs). La faute décisive ne concerne que le perdant :
// son coup qui fait passer ses chances d'au moins 40 % à 20 % ou moins, sans qu'il remonte
// ensuite au-dessus de 40 %. `nodes` est la ligne principale, `scores` une évaluation par
// nœud dans le même ordre.
std::array<SideFindings, 2> gameFindings(const Game &game, const std::vector<int> &nodes,
                                         const std::vector<NodeScore> &scores);

// Cases marquantes d'une partie, pour les cartes de chaleur (case 0 = a1, 63 = h8) :
// - `errors` : la case d'arrivée de chaque coup qui coûte au moins 10 % de chances ;
// - `losses` : la case où l'adversaire prend aussitôt une pièce après ce coup ;
// - `mated` : la case du roi maté en fin de partie, -1 sinon, côté `matedSide`.
struct SquareMarks {
    std::vector<int> errors[2], losses[2];
    int mated = -1, matedSide = -1;
};
SquareMarks gameSquares(const Game &game, const std::vector<int> &nodes, const std::vector<NodeScore> &scores);

} // namespace t64

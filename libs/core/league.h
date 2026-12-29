// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qu'il faut à une ligue fictive : le classement Glicko, qui bouge d'autant plus qu'il
// est incertain, et le calendrier où chacun rencontre tous les autres une fois.
#pragma once
#include <utility>
#include <vector>

namespace t64 {
struct Rating {
    double value = 1500, deviation = 350; // deux tiers des forces réelles sont à ± deviation
};
// Le score attendu contre `rival`, entre 0 et 1.
double expectedScore(const Rating &player, const Rating &rival);
// Le classement après une partie (score 1, ½ ou 0).
Rating afterGame(const Rating &player, const Rating &rival, double score);
// Un résultat plausible, tiré de `draw` (0 à 1) ; les nulles se font rares quand l'écart grandit.
double simulatedScore(const Rating &player, const Rating &rival, double draw);
// Les paires (Blancs, Noirs) d'une ronde, `players` pair, `round` à partir de 0.
std::vector<std::pair<int, int>> leagueRound(int players, int round);
} // namespace t64

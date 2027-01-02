// SPDX-License-Identifier: AGPL-3.0-or-later
// Le classement FIDE, d'après son règlement (Handbook B.02 et B.01, versions de 2024 et
// règle des 400 points d'octobre 2025) : variation Elo, performance et normes de titre.
#pragma once
#include <string>
#include <vector>

namespace t64 {
struct RatedGame {
    int opponent = 0;       // son Elo ; 0 : non classé
    double score = -1;      // 1, ½, 0 ; -1 : à jouer
    std::string title;      // GM, IM, FM, WGM, WIM, WFM, CM, WCM ou rien
    std::string federation; // trois lettres
};
// L'écart d'Elo que vaut un score de `points` sur `games` (table 8.1.1, ±800 aux extrêmes).
int ratingDifference(double points, int games);
// Le score attendu contre cet adversaire (table 8.1.2) ; au-delà de 400 points d'écart, on
// en compte 400, sauf pour les joueurs à 2650 et plus.
double expectedScore(int rating, int opponent);
// Le coefficient K : 40 avant trente parties ou avant 18 ans (sous 2300), 10 dès 2400
// atteints une fois, 20 sinon ; `games` parties dans le mois le plafonnent à 700 / games.
int developmentCoefficient(int rating, bool newcomer, bool junior, bool reached2400, int games);

// Le premier Elo d'un joueur non classé : au moins cinq parties contre des classés, plus deux
// nulles fictives contre 1800 ; 2200 au plus. 0 s'il manque des parties ou sous 1400.
int initialRating(const std::vector<RatedGame> &games);

// Ce qu'il faut marquer en `games` parties contre des adversaires à `opponent` pour passer de
// `rating` à `target` avec ce K : les points, au demi-point supérieur ; -1 si même un sans-faute
// n'y suffit pas.
double pointsToReach(int rating, int target, int opponent, int games, int k);

struct Performance {
    int games = 0, average = 0, rating = 0;
    double score = 0;
    // La fourchette à 95 %. Sans défaite ni nulle (ou sans point), une borne manque : 0.
    int low = 0, high = 0;
};
// La performance sur les parties terminées contre des adversaires classés.
Performance performance(const std::vector<RatedGame> &games);

struct NormCheck {
    std::string title;           // GM, IM, WGM, WIM
    int performance = 0;         // avec l'adversaire le plus faible relevé au plancher
    int average = 0;             // Ra, même règle
    bool enoughGames = false;    // au moins neuf parties, à jouer comprises
    bool titled = false;         // la moitié des adversaires titrés (hors CM et WCM)
    bool enoughMasters = false;  // un tiers, et trois au moins, du titre visé ou mieux
    bool enoughCountries = false; // deux fédérations étrangères, 3/5 de la sienne au plus, 2/3 d'une même
    bool strongOpponents = false; // Ra au-dessus du minimum
    bool enoughScore = false;    // 35 % des points, et la performance demandée
    // Les points à prendre dans les parties restantes ; -1 si c'est hors de portée.
    double needed = -1;
    bool achieved = false;
};
// Les quatre normes, telles que ces parties les laissent espérer.
std::vector<NormCheck> normChecks(const std::vector<RatedGame> &games, const std::string &federation);
} // namespace t64

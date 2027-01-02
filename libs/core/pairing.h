// SPDX-License-Identifier: AGPL-3.0-or-later
// Organiser un tournoi de club : appariements toutes-rondes (tables de Berger) ou au
// système suisse (score, puis Elo, sans revanche, couleurs équilibrées), et classement
// avec départages (Buchholz, Sonneborn-Berger, victoires).
#pragma once
#include <string>
#include <vector>

namespace t64 {
struct Entrant {
    std::string name;
    int rating = 0;
};
// Une partie d'une ronde. black == -1 : `white` ne joue pas et marque `result` (un point pour
// l'exempt, un demi-point pour une absence demandée).
// result : 1 gain des Blancs, 0,5 nulle, 0 gain des Noirs, -1 pas encore joué.
struct Pairing {
    int white = -1, black = -1;
    double result = -1;
    bool forfeit = false; // gagnée sans jouer : ni couleur, ni performance, et ils peuvent se retrouver
};
using Round = std::vector<Pairing>;

// Toutes les rondes d'un toutes-rondes à `players` joueurs (un exempt par ronde si impair).
std::vector<Round> roundRobin(int players);
// La ronde suivante d'un suisse, d'après les rondes jouées (toutes terminées).
// Ceux de `half` marquent un demi-point sans jouer ; ceux de `away` ne marquent rien.
Round swissRound(const std::vector<Entrant> &entrants, const std::vector<Round> &played,
                 const std::vector<int> &half = {}, const std::vector<int> &away = {});
// La ronde suivante d'un tournoi à élimination directe : têtes de série d'après l'Elo, les
// meilleurs exempts si le tableau n'est pas plein, puis les vainqueurs entre eux. Vide à la fin.
Round knockoutRound(const std::vector<Entrant> &entrants, const std::vector<Round> &played);

struct Standing {
    int player = 0, rank = 0, wins = 0, games = 0, performance = 0;
    double score = 0, buchholz = 0, sonneborn = 0;
};
// Le classement, du premier au dernier ; ex aequo complets au même rang.
std::vector<Standing> standings(const std::vector<Entrant> &entrants, const std::vector<Round> &rounds);

// Le classement interne d'un club : l'Elo de chacun, recalculé après chaque tournoi.
struct Member {
    std::string name;
    double rating = 0, change = 0; // `change` : celui du dernier tournoi joué
    int start = 0, games = 0, wins = 0, draws = 0, losses = 0, events = 0;
};
struct ClubEvent {
    std::vector<Entrant> entrants;
    std::vector<Round> rounds;
};
// `events` du plus ancien au plus récent. Un nouveau venu part de son Elo inscrit, ou de 1500.
std::vector<Member> clubLadder(const std::vector<ClubEvent> &events);
} // namespace t64

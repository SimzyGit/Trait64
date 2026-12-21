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
// Une partie d'une ronde. black == -1 : `white` est exempt et marque un point.
// result : 1 gain des Blancs, 0,5 nulle, 0 gain des Noirs, -1 pas encore joué.
struct Pairing {
    int white = -1, black = -1;
    double result = -1;
};
using Round = std::vector<Pairing>;

// Toutes les rondes d'un toutes-rondes à `players` joueurs (un exempt par ronde si impair).
std::vector<Round> roundRobin(int players);
// La ronde suivante d'un suisse, d'après les rondes jouées (toutes terminées).
Round swissRound(const std::vector<Entrant> &entrants, const std::vector<Round> &played);

struct Standing {
    int player = 0, rank = 0, wins = 0, games = 0, performance = 0;
    double score = 0, buchholz = 0, sonneborn = 0;
};
// Le classement, du premier au dernier ; ex aequo complets au même rang.
std::vector<Standing> standings(const std::vector<Entrant> &entrants, const std::vector<Round> &rounds);
} // namespace t64

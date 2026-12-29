// SPDX-License-Identifier: AGPL-3.0-or-later
#include "league.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace t64 {
namespace {
const double q = std::log(10.0) / 400;
// L'avis d'un adversaire au classement incertain pèse moins.
double weight(double deviation) {
    return 1 / std::sqrt(1 + 3 * q * q * deviation * deviation / (std::numbers::pi * std::numbers::pi));
}
} // namespace

double expectedScore(const Rating &player, const Rating &rival) {
    return 1 / (1 + std::pow(10, -weight(rival.deviation) * (player.value - rival.value) / 400));
}

Rating afterGame(const Rating &player, const Rating &rival, double score) {
    const double g = weight(rival.deviation), expected = expectedScore(player, rival);
    const double information = q * q * g * g * expected * (1 - expected);
    const double precision = 1 / (player.deviation * player.deviation) + information;
    // Un plancher : sans lui, un classement installé ne bougerait plus du tout.
    return {player.value + q / precision * g * (score - expected), std::max(45.0, std::sqrt(1 / precision))};
}

double simulatedScore(const Rating &player, const Rating &rival, double draw) {
    const double expected = expectedScore(player, rival);
    const double half = .5 * std::min(expected, 1 - expected) * 2 * .6; // probabilité de la nulle
    return draw < half ? .5 : draw < half + expected - half / 2 ? 1 : 0;
}

std::vector<std::pair<int, int>> leagueRound(int players, int round) {
    // Le tourniquet : le dernier reste assis, les autres avancent d'un siège par ronde.
    std::vector<std::pair<int, int>> pairs;
    const int turning = players - 1;
    for (int i = 0; i < players / 2; ++i) {
        const int a = (round + i) % turning, b = i ? (round + turning - i) % turning : players - 1;
        const bool swap = i ? i % 2 : round % 2;
        pairs.push_back(swap ? std::pair(b, a) : std::pair(a, b));
    }
    return pairs;
}
} // namespace t64

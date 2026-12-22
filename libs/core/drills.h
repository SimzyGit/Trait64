// SPDX-License-Identifier: AGPL-3.0-or-later
// De quoi fabriquer des exercices de vision : qui défend quoi, et comment une position a pu
// naître de quelques coups tranquilles.
#pragma once
#include <chess.hpp>
#include <random>
#include <string>
#include <vector>

namespace t64 {
// Les cases des pièces de ce camp, roi exclu, qu'aucune des siennes ne protège.
std::vector<int> undefendedPieces(const chess::Board &board, chess::Color side);
// Les cases des pièces de ce camp qui protègent (ou attaquent) cette case.
std::vector<int> guards(const chess::Board &board, chess::Color side, int square);

// Une suite de `plies` coups de pièces, ni prise ni échec, qui mène exactement à `target` :
// {position de départ, coups UCI}. Vide si l'on n'en trouve pas.
struct Approach {
    std::string fen;
    std::vector<std::string> moves;
};
Approach approachTo(const std::string &target, int plies, std::mt19937 &random);
} // namespace t64

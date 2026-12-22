// SPDX-License-Identifier: AGPL-3.0-or-later
// Déchiffrer une feuille de partie : on lit « C?6 », « Tad1 » ou « NfS », et l'on cherche la
// suite de coups légaux qui y ressemble le plus. Un coup mal lu se corrige par les suivants,
// qui ne seraient plus possibles s'il était faux.
#pragma once
#include "game.h"

namespace t64 {
struct SheetMove {
    std::string written, uci, san;
    double cost = 0; // 0 : lu tel quel ; au-delà de .5, à vérifier
    std::vector<std::pair<std::string, double>> others; // d'autres coups possibles ici, en SAN
};
struct Scoresheet {
    std::vector<SheetMove> moves;
    size_t unread = 0; // cases restantes quand plus aucun coup légal ne convient
};
// Les cases d'un texte : numéros, résultats et ponctuation ôtés.
std::vector<std::string> sheetCells(const std::string &text);
// Les pièces se lisent en français, anglais, allemand, espagnol, italien et néerlandais ; « ? »
// tient lieu d'un signe illisible, « ... » ou « ?? » d'un coup entier.
Scoresheet decodeScoresheet(const std::vector<std::string> &cells);
} // namespace t64

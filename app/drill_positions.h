// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "chess.hpp"
#include <functional>
#include <string>

namespace t64 {
class Database;
// Une position de milieu de partie prise au hasard dans la bibliothèque, à défaut dans les
// puzzles : la première que `accept` retient, vide si aucune.
std::string drillPosition(const Database &db, const std::function<bool(const chess::Board &)> &accept);
void requirePosition(const std::string &fen); // lève l'erreur à montrer si `fen` est vide
} // namespace t64

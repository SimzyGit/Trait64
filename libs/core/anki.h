// SPDX-License-Identifier: AGPL-3.0-or-later
// Un répertoire en cartes Anki : une position, le coup préparé au dos. Le fichier texte
// s'importe tel quel ; relancer l'export met les cartes à jour sans perdre leurs révisions.
#pragma once
#include "game.h"

namespace t64 {
std::string ankiCards(const Game &repertoire, bool white, const std::string &deck);
} // namespace t64

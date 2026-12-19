// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "game.h"
#include <functional>
namespace t64 {
// Une étude en une seule page HTML : échiquier, coups, variantes et commentaires, sans
// aucun fichier ni adresse extérieure. Elle s'ouvre dans n'importe quel navigateur, hors
// ligne, et se parcourt à la souris ou aux flèches.
// `translate` reçoit chaque phrase française de la page et rend sa traduction ;
// `language` est le code de la langue de la page.
using Translate = std::function<std::string(const std::string &)>;
// moveText affiche un coup (lettres françaises, figurines) ; le SAN du PGN reste anglais.
std::string studyHtml(const Game &game, const Translate &translate = {}, const std::string &language = "fr",
                      const Translate &moveText = {});
} // namespace t64

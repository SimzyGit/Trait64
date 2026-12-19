// SPDX-License-Identifier: AGPL-3.0-or-later
// Un livre d'échecs devient une base : chaque chapitre devient une partie dont l'arbre
// réunit les suites citées dans le texte, avec les phrases qui les entourent en
// commentaires. Seuls les coups que l'échiquier accepte sont retenus ; le reste du texte
// reste du texte. Aucune reconnaissance d'image : les diagrammes sans coups écrits
// ne donnent rien.
#pragma once
#include "game.h"
#include <string>
#include <vector>

namespace t64 {

struct BookSection {
    std::string title, text;
};

// Une partie par section qui contient au moins un coup. Le texte est découpé en
// paragraphes par des lignes vides. Notation anglaise, française (C F T D R) ou en
// figurines ; « 12. », « 12... » ou « 12… » situent une suite dans l'arbre du chapitre.
std::vector<Game> gamesFromBook(const std::vector<BookSection> &sections, const std::string &bookTitle);

// Les coups d'une feuille de partie recopiés tels quels (« 1.e4 c5 2.Cf3 d6… », notation
// anglaise, française ou figurines) : une partie, ou l'erreur qui nomme le premier coup
// refusé. Numéros, annotations (! ?) et résultat final sont ignorés.
Game gameFromMoves(const std::string &text, std::string &error);

} // namespace t64

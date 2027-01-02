// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "chess.hpp"
#include <string>
#include <vector>
namespace t64 {
// Ce qu'un coup change à la structure, constaté en comparant la position d'avant et celle
// d'après. Ce sont des faits de géométrie, pas des jugements : un pion isolé peut être
// fort, un roque ouvert sans danger. Le verdict reste celui des suites du moteur.
enum class StructureKind {
    IsolatedPawn,     // un pion du joueur n'a plus de pion ami sur les colonnes voisines
    DoubledPawns,     // deux pions du joueur sur la même colonne
    PassedPawn,       // un pion du joueur n'a plus de pion adverse devant lui ni à côté
    EnemyPassedPawn,  // le coup laisse un pion passé à l'adversaire
    WeakenedShield,   // moins de pions devant le roi du joueur
    OpenFileNearKing, // plus aucun pion du joueur sur une colonne du roi ou voisine
    OpenedFile,       // une colonne n'a plus aucun pion : elle s'ouvre aux tours
    WeakSquare,       // une case du camp du joueur (3e et 4e rangées, colonnes c à f) qu'aucun
                      // de ses pions ne pourra plus défendre : un avant-poste pour l'adversaire
    BackwardPawn,     // un pion du joueur que ses voisins ne peuvent plus soutenir
    MorePawnIslands   // les pions du joueur se divisent en plus de groupes (where : leur nombre)
};
struct StructureChange {
    StructureKind kind;
    std::string where; // une case ("d4") ou une colonne ("g")
    bool operator==(const StructureChange &) const = default;
};
// Ce qui se voit d'un coup d'œil quand on sait où regarder : cases faibles, colonnes,
// contrôle du centre, pression autour des rois. Des comptes, là encore, pas un verdict.
struct Radiography {
    struct Square {
        std::string name;
        int white = 0, black = 0; // combien de pièces de chaque camp la contrôlent
    };
    struct Side {
        std::vector<std::string> weak;     // les cases de son camp qu'aucun pion ne défendra plus
        std::vector<Square> kingZone;      // les cases autour du roi que l'adversaire attaque
        std::vector<std::string> halfOpen; // colonnes sans pion à lui, avec un pion adverse
        int shield = 0;                    // pions devant le roi
    } white, black;
    std::vector<Square> centre; // d4, e4, d5, e5
    std::vector<std::string> openFiles;
};
Radiography radiography(const chess::Board &board);
// D'où partirait la manœuvre « Bd3 », « O-O » ou « cxd5 » de ce camp : « f1d3 », la pièce la plus
// proche par ses propres coups ; vide si aucune ne peut y aller.
std::string routeTo(const chess::Board &board, bool white, const std::string &move);
std::vector<StructureChange> structureChanges(const chess::Board &before, const chess::Board &after);
} // namespace t64

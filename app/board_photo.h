// SPDX-License-Identifier: AGPL-3.0-or-later
// La photo d'un vrai échiquier. Reconnaître chaque pièce sur une photo n'est pas fiable ; dire
// quelles cases sont vides, claires ou sombres l'est bien plus. On cherche donc, parmi les
// positions possibles d'une partie, celle que la photo montre.
#pragma once
#include <QImage>
#include <QPolygonF>
#include <array>
#include <string>
#include <vector>

namespace t64 {
// Les quatre coins, dans l'ordre : haut gauche, haut droit, bas droit, bas gauche, en fractions
// de l'image. Rend l'échiquier redressé, vu de dessus ; nulle si les coins se croisent.
QImage straightBoard(const QImage &photo, const QPolygonF &corners, int side = 512);

// Le milieu de chaque case, rang par rang depuis le coin haut gauche.
struct SquareTone {
    float light = 0, grain = 0; // luminosité, puis contraste à l'intérieur
};
std::array<SquareTone, 64> squareTones(const QImage &board);

struct PhotoMatch {
    int candidate = -1; // rang dans la liste ; -1 si aucune ne convient nettement
    int turns = 0;      // quarts de tour entre la photo et l'échiquier vu des Blancs
};
PhotoMatch matchPhoto(const std::array<SquareTone, 64> &tones, const std::vector<std::string> &fens);

// Faute de partie : cases occupées et couleurs devinées, à corriger à la main. Les pièces y sont
// toutes des pions.
QString guessedOccupancy(const std::array<SquareTone, 64> &photo, int turns = 0);
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QString>
namespace t64 {
// « Sicilian Defense: Najdorf Variation » → « Défense sicilienne : variante Najdorf ».
// Les noms viennent en anglais de la liste de Lichess ; assets/openings/names.tsv porte les
// familles et les mots courants, le reste garde le nom propre. Pour l'affichage seulement :
// partout où un nom sert de clé, il reste en anglais.
QString openingName(const QString &english, const QString &language);
} // namespace t64

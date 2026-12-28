// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QStringList>

namespace t64 {
// La clé qui rapproche deux écritures d'un même nom : sans accents, sans casse ni
// ponctuation. Pour un joueur, le nom de famille et l'initiale du prénom, qu'il soit écrit
// « Nom, Prénom » ou « Prénom Nom ». Vide si le nom est vide.
QString nameKey(const QString &name, bool player);
// Sans accents ni majuscules, la ponctuation devenue espace : pour chercher en tapant.
QString foldedName(const QString &name);
// Un en-tête du PGN, « ? » compris ; vide s'il manque.
QString headerValue(const QString &pgn, const QString &tag);

// Les noms proposés pendant la saisie, les plus fréquents d'abord. Remplie une fois hors de
// l'interface, elle répond à chaque touche.
struct NameList {
    QStringList names, folded;
    void add(const QString &name);
    // Chaque mot tapé doit commencer un mot du nom ; ceux qui commencent par la saisie d'abord.
    QStringList matching(const QString &typed, int limit = 8) const;
};
} // namespace t64

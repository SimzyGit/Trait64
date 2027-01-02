// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QDate>
#include <QVariantList>
#include <QVariantMap>

// La saison d'un joueur hors du logiciel : son classement recopié d'un site, et sa fiche dans
// un tournoi en cours.
namespace t64 {
// Un classement mois par mois dans un texte collé, quelle que soit sa mise en page : chaque
// ligne portant une date (« 01/09/2025 », « 2025-09 », « sept. 2025 ») et un Elo. Rend
// [{month: « 2025-09 », rating}], du plus ancien au plus récent ; un mois ne compte qu'une fois.
QVariantList pastedRatings(const QString &text);
// L'adresse de la fiche d'un joueur sur chess-results.com, en anglais pour la lire ; vide si
// ce n'en est pas une.
QString playerSheetAddress(const QString &text);
// La dernière ronde appariée de cette fiche : {event, round, board, opponent, elo, colour
// (« white », « black » ou vide), done, when (date et heure si la page les donne)}. Vide s'il
// n'y en a pas encore.
QVariantMap lastPairing(const QByteArray &page);
} // namespace t64

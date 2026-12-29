// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QDate>
#include <QVariantList>
namespace t64 {
// Les tournois déclarés à la FIDE pour une fédération, tels que ratings.fide.com les liste :
// ceux qui ne sont pas finis au jour dit, du plus proche au plus lointain.
// [{id, name, city, from, to, days, team, cadence: "blitz"|"rapid"|""}]. Lève si la réponse n'est pas lisible.
// Un événement iCalendar sur les jours du tournoi, avec un rappel une semaine avant.
QByteArray tournamentEvent(const QVariantMap &tournament);
QVariantList upcomingTournaments(const QByteArray &answer, const QDate &today);
} // namespace t64

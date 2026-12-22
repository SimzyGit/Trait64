// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QString>
#include <QVariantMap>
#include <vector>

namespace t64 {
// Une partie d'un tournoi, telle que le tableau croisé en a besoin.
struct CrossGame {
    qint64 id = 0;
    QString white, black, result;
    int whiteElo = 0, blackElo = 0;
    int round = 0; // 0 : ronde inconnue
};

// Le tableau d'un tournoi : classement aux points, départagé par le Sonneborn-Berger puis
// le nombre de victoires, avec la performance (Ra + 400 × (V − D) / N, sur les seuls
// adversaires classés). Rend
//   players : [{rank, name, elo, score, games, sonneborn, wins, performance,
//               cells : un texte par adversaire (« 1 », « ½0 », « × » pour soi),
//               cellGames : les parties de chaque case,
//               rounds : par ronde « 12○1 » (rang de l'adversaire, ○ Blancs ● Noirs, résultat)}]
//   rounds : le nombre de rondes connues, 0 si aucune
//   matrix : vrai si le tableau carré se lit (au plus 20 joueurs, tous se sont rencontrés
//            au moins à moitié) ; sinon on montre les rondes, comme un open suisse.
QVariantMap crosstable(const std::vector<CrossGame> &games);

// Une partie de son propre carnet de tournois, vue de son côté.
struct LogGame {
    qint64 id = 0;
    QString event, date, round, opponent;
    double points = -1; // 1, ½, 0 ; -1 : pas terminée
    bool white = true;
    int myElo = 0, opponentElo = 0;
};
// Ses tournois, du plus récent au plus ancien : [{event, start, end, games, score, wins,
// draws, losses, elo, average (Elo moyen des adversaires classés), performance (FIDE),
// change (variation Elo estimée, K = 20, 10 dès 2400), rounds : [{round, white,
// opponent, opponentElo, points, id}]}]. Un événement s'entend par nom et par année.
QVariantList tournamentLog(const std::vector<LogGame> &games);
// Le même carnet lu comme une fiche de performances, `today` au format « 2026.12.31 » :
//   periods : [{key (12m, 6m, 3m, 1m, event, last10, last25, last50, all), games, wins, draws,
//               losses, average, performance, low, high (fourchette à 95 %, 0 : sans borne),
//               unrated, from}]
//   white, black : les mêmes chiffres par couleur
//   curve : [{date, event, elo, performance, games}], du plus ancien tournoi au plus récent
//   opponents : les plus rencontrés [{name, elo, games, wins, draws, losses, score, last}]
//   wins, upsets : ses victoires sur les mieux classés, et avec le plus grand écart
//                  [{id, opponent, opponentElo, elo, gap, event, date}]
QVariantMap performanceReport(const std::vector<LogGame> &games, const QString &today);
} // namespace t64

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
    int speed = 0;       // 0 classique, 1 rapide, 2 blitz
    bool colored = true; // faux : couleur inconnue
    // Une partie classée, relevée sur la fiche FIDE ; `id` vaut 0 si elle n'est pas dans la
    // bibliothèque. Le tournoi a son numéro, et `since` est son premier jour.
    bool official = false;
    QString group, since, title, federation;
    int k = 0;
    double change = 0;
};
// Complète ses parties par les tournois de sa fiche FIDE (voir fideSheet) : une partie des
// deux côtés n'en fait qu'une, et celles que personne n'a retransmises s'ajoutent.
std::vector<LogGame> withOfficialGames(std::vector<LogGame> games, const QVariantList &events);
// Ses tournois, du plus récent au plus ancien : [{event, start, end, games, score, wins,
// draws, losses, elo, average (Elo moyen des adversaires classés), performance (FIDE),
// change (publiée par la FIDE si `official`, sinon estimée avec le K de la fiche la plus
// proche), k, speed, rounds : [{round, white, colored, opponent, opponentElo, points, id,
// title, federation}], norms : les titres dont il remplit les conditions, pour un joueur de
// `federation`]. Un événement s'entend par numéro FIDE, ou par nom et par année.
QVariantList tournamentLog(const std::vector<LogGame> &games, const QString &federation = {});
// Le même carnet lu comme une fiche de performances, `today` au format « 2026.12.31 »,
// pour une cadence (à défaut, la première qui a des parties) :
//   speed, speeds : la cadence retenue et le nombre de parties de chacune
//   official, unseen : les parties relevées sur la fiche FIDE, et celles sans retransmission
//   periods : [{key (12m, 6m, 3m, 1m, event, last10, last25, last50, all), games, wins, draws,
//               losses, average, performance, low, high (fourchette à 95 %, 0 : sans borne),
//               unrated, from}]
//   white, black : les mêmes chiffres par couleur
//   curve : [{date, event, elo, performance, games, change, team}], du plus ancien tournoi au plus récent
//   seasons : les saisons de septembre à août, la plus récente d'abord, mêmes chiffres qu'une
//             période avec {season « 2026-2027 », change, tournaments}
//   team, solo : les matchs par équipes, reconnus au nom de l'épreuve, et le reste
//   best : ses cinq meilleurs tournois d'au moins quatre parties, comme `curve` avec {score}
//   volume : [{month « 2026-12 », games}]
//   opponents : les plus rencontrés [{name, elo, games, wins, draws, losses, score, last}]
//   wins, upsets : ses victoires sur les mieux classés, et avec le plus grand écart
//                  [{id, opponent, opponentElo, elo, gap, event, date}]
// Une épreuve par équipes, d'après son nom : interclubs, Nationale, Top 16, Bundesliga, olympiade…
bool teamEvent(const QString &name);
QVariantMap performanceReport(const std::vector<LogGame> &games, const QString &today, int speed = 0);
} // namespace t64

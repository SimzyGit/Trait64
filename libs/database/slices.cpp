// SPDX-License-Identifier: AGPL-3.0-or-later
// Une tranche des parties d'un joueur résumée en chiffres, pour en mettre deux côte à côte :
// ce mois et le précédent, l'échiquier et l'écran.
#include "database.h"
#include "rating.h"
#include "writing.h"
#include <QMap>
#include <QSet>
#include <QSqlQuery>
#include <algorithm>
#include <array>

namespace t64 {
namespace {
// Une moyenne qui dit « rien » plutôt que zéro quand elle ne repose sur rien.
struct Mean {
    double sum = 0, weight = 0;
    void add(const QVariant &value, double by = 1) {
        if (!value.isNull() && by > 0)
            sum += value.toDouble() * by, weight += by;
    }
    QVariant value(double least = 1, double scale = 1) const {
        return weight >= least ? QVariant(qRound(10 * scale * sum / weight) / 10.) : QVariant();
    }
};
} // namespace

QVariantMap Database::sliceReport(const QStringList &names, const GameSlice &slice) const {
    if (names.isEmpty())
        return {{"games", 0}};
    QString where;
    if (!slice.from.isEmpty())
        where += " AND +g.date>=? AND +g.date<':'";
    if (!slice.to.isEmpty())
        where += " AND +g.date<=?";
    const QString online = "(g.site LIKE '%lichess%' OR g.site LIKE '%chess.com%')";
    if (slice.place != GameSlice::Anywhere)
        where += (slice.place == GameSlice::Online ? " AND " : " AND g.event<>'Étude Trait64' AND NOT ") + online;
    // Chaque couleur par son index, avec les notes du moteur quand la partie en a.
    const auto half = [&](const QString &mine, const QString &theirs, int side) {
        return QString("SELECT %1,g.result,g.eco,g.date,g.%2_elo,g.%3_elo,g.%3,g.id,r.%2_all,r.%2_moves,r.%2_opening,"
                       "r.%2_middlegame,r.%2_endgame,r.%2_blunders,r.%2_mistakes,s.chances,s.punished,s.winning,s.losing,"
                       "s.endgame,s.pressure,s.clocked FROM games g LEFT JOIN game_reviews r ON r.game=g.id "
                       "LEFT JOIN review_skills s ON s.game=g.id AND s.side=%1 WHERE +g.deleted=0 AND g.%2 COLLATE NOCASE IN (")
                   .arg(side).arg(mine, theirs) + QStringList(names.size(), "?").join(',') + ")" + where;
    };
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare(half("white", "black", 0) + " UNION ALL " + half("black", "white", 1));
    for (int twice = 0; twice < 2; ++twice) {
        for (const auto &name : names)
            q.addBindValue(name);
        for (const auto &bound : {slice.from, slice.to})
            if (!bound.isEmpty())
                q.addBindValue(bound);
    }
    run(q);
    struct Opening {
        int games = 0;
        double points = 0;
    };
    std::array<QMap<QString, Opening>, 2> openings;
    std::array<Opening, 2> colours;
    std::vector<RatedGame> rated;
    QSet<QString> days;
    int games = 0, wins = 0, draws = 0, losses = 0, reviewed = 0, best = 0;
    QVariantMap bestWin;
    Mean elo, accuracy, opening, middlegame, endgame, blunders, mistakes, tactics, conversion, defense, endings, pressure;
    while (q.next()) {
        const int side = q.value(0).toInt();
        ++games;
        const auto date = q.value(3).toString();
        if (!date.contains(u'?'))
            days.insert(date.left(10));
        const int own = q.value(4).toInt(), other = q.value(5).toInt();
        if (own > 0)
            elo.add(own);
        if (const double moves = q.value(9).toDouble(); moves > 0) {
            ++reviewed;
            accuracy.add(q.value(8), moves);
            opening.add(q.value(10));
            middlegame.add(q.value(11));
            endgame.add(q.value(12));
            // Pour cent coups : une partie longue n'a pas à peser plus qu'une courte.
            blunders.sum += q.value(13).toDouble(), blunders.weight += moves;
            mistakes.sum += q.value(14).toDouble(), mistakes.weight += moves;
        }
        tactics.sum += q.value(16).toDouble(), tactics.weight += q.value(15).toDouble();
        pressure.sum += q.value(20).toDouble(), pressure.weight += q.value(21).toDouble();
        const auto result = q.value(1).toString();
        const double points = result == "1/2-1/2" ? .5 : result == "1-0" ? 1 - side : result == "0-1" ? side : -1;
        if (points < 0)
            continue;
        (points == 1 ? wins : points == 0 ? losses : draws)++;
        rated.push_back({other, points, {}, {}});
        if (points == 1 && other > best) {
            best = other;
            bestWin = {{"id", q.value(7)}, {"opponent", q.value(6)}, {"elo", other}, {"date", date}};
        }
        if (q.value(17).toBool())
            conversion.add(points == 1 ? 1 : 0);
        if (q.value(18).toBool())
            defense.add(points > 0 ? 1 : 0);
        if (q.value(19).toBool())
            endings.add(points);
        for (auto *tally : {&colours[size_t(side)], &openings[size_t(side)][q.value(2).toString().left(3)]})
            ++tally->games, tally->points += points;
    }
    const int finished = wins + draws + losses;
    const auto share = [](const Opening &o) { return o.games ? QVariant(qRound(100 * o.points / o.games)) : QVariant(); };
    std::vector<std::tuple<int, QString, int>> order; // −parties, ECO, couleur
    for (int side = 0; side < 2; ++side)
        for (auto it = openings[size_t(side)].cbegin(); it != openings[size_t(side)].cend(); ++it)
            if (it.key().size() == 3)
                order.emplace_back(-it->games, it.key(), side);
    std::ranges::sort(order);
    QVariantList played;
    for (const auto &[count, eco, side] : order) {
        played << QVariantMap{{"eco", eco}, {"white", side == 0}, {"games", -count}, {"score", share(openings[size_t(side)][eco])}};
        if (played.size() == 40)
            break;
    }
    // Une performance sur une ou deux parties ne dit rien.
    const auto level = performance(rated);
    return {{"games", games}, {"wins", wins}, {"draws", draws}, {"losses", losses}, {"days", days.size()},
            {"score", finished ? QVariant(qRound(100 * (wins + .5 * draws) / finished)) : QVariant()},
            {"whiteScore", share(colours[0])}, {"blackScore", share(colours[1])},
            {"elo", elo.weight > 0 ? QVariant(qRound(elo.sum / elo.weight)) : QVariant()},
            {"opponents", level.games ? QVariant(level.average) : QVariant()},
            {"performance", level.games >= 5 ? QVariant(level.rating) : QVariant()},
            {"bestWin", bestWin}, {"openings", played}, {"reviewed", reviewed},
            {"accuracy", accuracy.value()}, {"opening", opening.value()}, {"middlegame", middlegame.value()},
            {"endgame", endgame.value()}, {"blunders", blunders.value(40, 100)}, {"mistakes", mistakes.value(40, 100)},
            {"tactics", tactics.value(5, 100)}, {"conversion", conversion.value(3, 100)},
            {"defense", defense.value(3, 100)}, {"endings", endings.value(3, 100)}, {"pressure", pressure.value(20, 100)}};
}
} // namespace t64

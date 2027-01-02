// SPDX-License-Identifier: AGPL-3.0-or-later
// Deux joueurs face à face, et l'année d'un joueur en quelques chiffres.
#include "database.h"
#include "writing.h"
#include <QDate>
#include <QMap>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>
#include <array>
#include <stdexcept>

namespace t64 {
namespace {
QString marks(qsizetype count) {
    return QStringList(count, "?").join(',');
}
void read(QSqlQuery &q) {
    q.setForwardOnly(true);
    run(q);
}
// 1, ½ ou 0 pour ce joueur ; −1 quand la partie n'a pas de résultat.
double pointsOf(const QString &result, bool white) {
    return result == "1/2-1/2" ? .5 : result == "1-0" ? (white ? 1 : 0) : result == "0-1" ? (white ? 0 : 1) : -1;
}
struct Opening {
    int games = 0;
    double points = 0;
};
} // namespace

QVariantMap Database::duel(const QString &first, const QString &second) const {
    const std::array<QStringList, 2> names{playerSpellings(first), playerSpellings(second)};
    std::array<QVariantMap, 2> sides;
    std::array<QMap<QString, Opening>, 2> openings; // clé : couleur puis code ECO
    for (size_t i = 0; i < 2; ++i) {
        const auto &own = names[i];
        if (own.isEmpty())
            throw std::runtime_error("Indiquez deux noms de joueurs.");
        int games = 0, wins = 0, draws = 0, losses = 0, peak = 0;
        std::array<Opening, 2> colours;
        QString from, to;
        QSqlQuery q(db_);
        // Deux lectures indexées plutôt qu'un OU sur les deux colonnes.
        q.prepare("SELECT 1,result,eco,date,white_elo FROM games WHERE deleted=0 AND white IN (" + marks(own.size()) +
                  ") UNION ALL SELECT 0,result,eco,date,black_elo FROM games WHERE deleted=0 AND black IN (" + marks(own.size()) + ")");
        for (int twice = 0; twice < 2; ++twice)
            for (const auto &name : own)
                q.addBindValue(name);
        read(q);
        while (q.next()) {
            const bool white = q.value(0).toBool();
            ++games;
            peak = std::max(peak, q.value(4).toInt());
            if (const auto year = q.value(3).toString().left(4); year.toInt() > 0) {
                from = from.isEmpty() ? year : std::min(from, year);
                to = std::max(to, year);
            }
            const double points = pointsOf(q.value(1).toString(), white);
            if (points < 0)
                continue;
            (points == 1 ? wins : points == 0 ? losses : draws)++;
            ++colours[white].games;
            colours[white].points += points;
            if (const auto eco = q.value(2).toString().left(3); eco.size() == 3) {
                auto &opening = openings[i][(white ? "w" : "b") + eco];
                ++opening.games;
                opening.points += points;
            }
        }
        const auto percent = [](const Opening &o) { return o.games ? int(o.points * 100 / o.games + .5) : -1; };
        sides[i] = {{"name", i ? second : first}, {"games", games}, {"wins", wins}, {"draws", draws}, {"losses", losses},
                    {"peak", peak}, {"white", percent(colours[1])}, {"black", percent(colours[0])}, {"from", from}, {"to", to}};
    }
    // Leurs parties l'un contre l'autre, les plus récentes d'abord.
    QVariantList meetings;
    int wins = 0, draws = 0, losses = 0;
    QSqlQuery q(db_);
    const auto both = [&](size_t white) {
        return "SELECT id,white,black,result,date,event,eco FROM games WHERE deleted=0 AND white IN (" + marks(names[white].size()) +
               ") AND black IN (" + marks(names[1 - white].size()) + ")";
    };
    q.prepare(both(0) + " UNION ALL " + both(1) + " ORDER BY date DESC,id DESC");
    for (const auto &group : {names[0], names[1], names[1], names[0]})
        for (const auto &name : group)
            q.addBindValue(name);
    read(q);
    while (q.next()) {
        const double points = pointsOf(q.value(3).toString(), names[0].contains(q.value(1).toString(), Qt::CaseInsensitive));
        if (points >= 0)
            (points == 1 ? wins : points == 0 ? losses : draws)++;
        if (meetings.size() < 200)
            meetings << QVariantMap{{"id", q.value(0)}, {"white", q.value(1)}, {"black", q.value(2)}, {"result", q.value(3)},
                                    {"date", q.value(4).toString().replace(".??", "")}, {"event", q.value(5)}, {"eco", q.value(6)}};
    }
    // Où leurs répertoires se croisent : ce que l'un joue avec les Blancs et l'autre avec les Noirs.
    std::vector<std::pair<int, QVariantMap>> crossed;
    for (size_t i = 0; i < 2; ++i)
        for (auto it = openings[i].cbegin(); it != openings[i].cend(); ++it) {
            if (it.key()[0] != 'w')
                continue;
            const auto other = openings[1 - i].constFind("b" + it.key().mid(1));
            if (other == openings[1 - i].cend())
                continue;
            crossed.emplace_back(-std::min(it->games, other->games),
                                 QVariantMap{{"eco", it.key().mid(1)}, {"firstWhite", i == 0},
                                             {"whiteGames", it->games}, {"whiteScore", int(it->points * 100 / it->games + .5)},
                                             {"blackGames", other->games}, {"blackScore", int(other->points * 100 / other->games + .5)}});
        }
    std::stable_sort(crossed.begin(), crossed.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    QVariantList common;
    for (size_t i = 0; i < crossed.size() && i < 12; ++i)
        common << crossed[i].second;
    return {{"first", sides[0]}, {"second", sides[1]}, {"wins", wins}, {"draws", draws}, {"losses", losses},
            {"meetings", meetings}, {"openings", common}};
}

QVariantMap Database::yearReview(const QStringList &names, int year) const {
    if (names.isEmpty())
        return {};
    QSqlQuery q(db_);
    // Les « + » écartent l'index des dates : sans statistiques, SQLite lisait toute l'année de la base.
    const auto column = [&](const char *side, const char *other, int white) {
        return QString("SELECT %4,result,eco,date,%1_elo,%2_elo,%2,id FROM games WHERE +deleted=0 AND +date>=? AND +date<? AND "
                       "%1 COLLATE NOCASE IN (%3)").arg(side, other, marks(names.size())).arg(white);
    };
    q.prepare(column("white", "black", 1) + " UNION ALL " + column("black", "white", 0) + " ORDER BY date,id");
    for (int twice = 0; twice < 2; ++twice) {
        q.addBindValue(QString::number(year));
        q.addBindValue(QString::number(year + 1));
        for (const auto &name : names)
            q.addBindValue(name);
    }
    read(q);
    int games = 0, wins = 0, draws = 0, losses = 0, streak = 0, longest = 0, bestElo = 0, peak = 0;
    QVariantMap bestWin;
    std::array<int, 12> months{};
    std::array<QMap<QString, Opening>, 2> openings;
    QMap<QString, int> rivals;
    QSet<QString> days;
    while (q.next()) {
        const bool white = q.value(0).toBool();
        const auto date = q.value(3).toString();
        const auto opponent = q.value(6).toString();
        ++games;
        peak = std::max(peak, q.value(4).toInt());
        if (const int month = date.mid(5, 2).toInt(); month >= 1 && month <= 12)
            ++months[size_t(month - 1)];
        if (QDate::fromString(date.left(10), "yyyy.MM.dd").isValid())
            days.insert(date.left(10));
        ++rivals[opponent];
        const double points = pointsOf(q.value(1).toString(), white);
        if (points < 0)
            continue;
        (points == 1 ? wins : points == 0 ? losses : draws)++;
        streak = points == 1 ? streak + 1 : 0;
        longest = std::max(longest, streak);
        if (const int elo = q.value(5).toInt(); points == 1 && elo > bestElo) {
            bestElo = elo;
            bestWin = {{"id", q.value(7)}, {"opponent", opponent}, {"elo", elo}, {"date", date}};
        }
        if (const auto eco = q.value(2).toString().left(3); eco.size() == 3) {
            auto &opening = openings[white][eco];
            ++opening.games;
            opening.points += points;
        }
    }
    const auto favourite = [](const QMap<QString, Opening> &all) {
        const auto top = std::max_element(all.cbegin(), all.cend(), [](const Opening &a, const Opening &b) { return a.games < b.games; });
        return top == all.cend() ? QVariantMap()
                                 : QVariantMap{{"eco", top.key()}, {"games", top->games}, {"score", int(top->points * 100 / top->games + .5)}};
    };
    const auto rival = std::max_element(rivals.cbegin(), rivals.cend());
    QVariantList byMonth;
    for (const int count : months)
        byMonth << count;
    const int finished = wins + draws + losses;
    return {{"year", year}, {"games", games}, {"wins", wins}, {"draws", draws}, {"losses", losses},
            {"score", finished ? int((wins + draws * .5) * 100 / finished + .5) : 0},
            {"months", byMonth}, {"days", days.size()}, {"streak", longest}, {"peak", peak}, {"bestWin", bestWin},
            {"whiteOpening", favourite(openings[1])}, {"blackOpening", favourite(openings[0])},
            {"rival", rival == rivals.cend() ? QString() : rival.key()}, {"rivalGames", rival == rivals.cend() ? 0 : *rival}};
}
QVariantList Database::meetings(const QStringList &mine, const QStringList &his, int limit) const {
    QVariantList rows;
    for (const bool white : {true, false}) {
        if (mine.isEmpty() || his.isEmpty())
            break;
        const auto marks = [](const QStringList &names) { return " COLLATE NOCASE IN (" + QStringList(names.size(), "?").join(',') + ")"; };
        QSqlQuery q(db_);
        q.prepare("SELECT id,date,result FROM games WHERE +deleted=0 AND white" + marks(white ? mine : his) + " AND black" +
                  marks(white ? his : mine) + " ORDER BY date DESC,id DESC LIMIT ?");
        for (const auto *names : {white ? &mine : &his, white ? &his : &mine})
            for (const auto &name : *names)
                q.addBindValue(name);
        q.addBindValue(limit);
        run(q);
        while (q.next())
            rows << QVariantMap{{"id", q.value(0)}, {"date", q.value(1)}, {"white", white}, {"points", pointsOf(q.value(2).toString(), white)}};
    }
    std::ranges::stable_sort(rows, [](const QVariant &a, const QVariant &b) { return a.toMap()["date"].toString() > b.toMap()["date"].toString(); });
    return rows.mid(0, limit);
}
QVariantMap Database::latestDuel(const QStringList &mine, const QStringList &his, bool white, const QString &since) const {
    if (mine.isEmpty() || his.isEmpty())
        return {};
    const auto marks = [](const QStringList &names) { return " COLLATE NOCASE IN (" + QStringList(names.size(), "?").join(',') + ")"; };
    QSqlQuery q(db_);
    q.prepare("SELECT id,date,result FROM games WHERE +deleted=0 AND white" + marks(white ? mine : his) + " AND black" +
              marks(white ? his : mine) + " AND date>=? AND date<':' ORDER BY date DESC,id DESC LIMIT 1");
    for (const auto *names : {white ? &mine : &his, white ? &his : &mine})
        for (const auto &name : *names)
            q.addBindValue(name);
    q.addBindValue(since);
    run(q);
    if (!q.next())
        return {};
    const auto result = q.value(2).toString();
    return {{"id", q.value(0)}, {"date", q.value(1)},
            {"points", result == "1/2-1/2" ? .5 : result == "1-0" ? double(white) : result == "0-1" ? double(!white) : -1.}};
}
} // namespace t64

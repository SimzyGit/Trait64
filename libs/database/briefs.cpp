// SPDX-License-Identifier: AGPL-3.0-or-later
// Plusieurs parties vues ensemble : celles qui ressemblent à une autre par leur début, et le
// bilan d'un lot quelconque, qui tient sur une page.
#include "database.h"
#include "writing.h"
#include <QHash>
#include <QSqlQuery>
#include <algorithm>
#include <array>

namespace t64 {
namespace {
QString marks(qsizetype count) {
    return QStringList(count, "?").join(',');
}
// 1, ½ ou 0 pour les Blancs ; −1 sans résultat.
double whitePoints(const QString &result) {
    return result == "1-0" ? 1 : result == "0-1" ? 0 : result == "1/2-1/2" ? .5 : -1;
}
struct Tally {
    int games = 0, scored = 0;
    double points = 0;
    void add(double won) {
        ++games;
        if (won >= 0)
            ++scored, points += won;
    }
    QVariant score() const { return scored ? QVariant(qRound(100 * points / scored)) : QVariant(); }
};
struct Mean {
    double sum = 0;
    int count = 0;
    void add(const QVariant &value) {
        if (!value.isNull())
            sum += value.toDouble(), ++count;
    }
    QVariant value() const { return count ? QVariant(sum / count) : QVariant(); }
};
} // namespace

QVariantList Database::twinGames(qint64 id, const QStringList &names, int limit) const {
    if (names.isEmpty())
        return {};
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    // Avant le sixième demi-coup, toutes les parties se ressemblent.
    const auto in = " COLLATE NOCASE IN (" + marks(names.size()) + ")";
    q.prepare("SELECT g.id,g.white,g.black,g.date,g.result,g.event,g.white" + in + ",MAX(p.ply) FROM games g CROSS JOIN positions p ON p.game_id=g.id "
              "WHERE g.deleted=0 AND g.id<>? AND (g.white" + in + " OR g.black" + in + ") AND p.ply BETWEEN 6 AND 60 AND p.key IN "
              "(SELECT key FROM positions WHERE game_id=? AND ply BETWEEN 6 AND 60) GROUP BY g.id ORDER BY MAX(p.ply) DESC,g.date DESC LIMIT ?");
    const auto bind = [&] {
        for (const auto &name : names)
            q.addBindValue(name);
    };
    bind();
    q.addBindValue(id);
    bind();
    bind();
    q.addBindValue(id);
    q.addBindValue(limit);
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"id", q.value(0)}, {"white", q.value(1)}, {"black", q.value(2)}, {"date", q.value(3)}, {"result", q.value(4)},
                            {"event", q.value(5)}, {"mine", q.value(6).toBool()}, {"shared", q.value(7).toInt()}};
    return rows;
}

QVariantMap Database::batchReport(const QList<qint64> &ids, const QStringList &names) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT g.white,g.black,g.result,g.eco,g.date,g.plies,g.white_elo,g.black_elo,r.white_all,r.black_all,r.white_opening,r.black_opening,"
              "r.white_middlegame,r.black_middlegame,r.white_endgame,r.black_endgame,r.white_blunders,r.black_blunders,r.white_moves,r.black_moves "
              "FROM games g LEFT JOIN game_reviews r ON r.game=g.id WHERE g.id=? AND g.deleted=0");
    int games = 0, white = 0, draws = 0, black = 0, plies = 0, counted = 0, reviewed = 0, blunders = 0, moves = 0;
    Tally mine;
    Mean elo, accuracy, opening, middlegame, endgame;
    QString from, to;
    QHash<QString, Tally> openings, players;
    QVariantMap longest, shortest;
    for (const auto id : ids) {
        q.bindValue(0, id);
        run(q);
        if (!q.next())
            continue;
        ++games;
        const std::array sides{q.value(0).toString(), q.value(1).toString()};
        const double points = whitePoints(q.value(2).toString());
        white += points == 1;
        draws += points == .5;
        black += points == 0;
        if (const auto eco = q.value(3).toString().left(3); eco.size() == 3)
            openings[eco].add(points);
        if (const auto date = q.value(4).toString(); date.left(4).toInt() > 0) {
            from = from.isEmpty() ? date : std::min(from, date);
            to = std::max(to, date);
        }
        if (const int length = q.value(5).toInt(); length > 0) {
            plies += length;
            ++counted;
            const QVariantMap row{{"id", id}, {"white", sides[0]}, {"black", sides[1]}, {"result", q.value(2)}, {"moves", (length + 1) / 2}};
            if (longest.isEmpty() || length > longest["plies"].toInt())
                longest = row, longest["plies"] = length;
            if (points != .5 && points >= 0 && (shortest.isEmpty() || length < shortest["plies"].toInt()))
                shortest = row, shortest["plies"] = length;
        }
        reviewed += !q.value(8).isNull() || !q.value(9).isNull();
        for (int side = 0; side < 2; ++side) {
            const bool own = names.contains(sides[size_t(side)], Qt::CaseInsensitive);
            const double won = points < 0 ? -1 : side ? 1 - points : points;
            if (own)
                mine.add(won);
            else if (!sides[size_t(side)].isEmpty() && sides[size_t(side)] != "?")
                players[sides[size_t(side)]].add(won);
            if (const int rating = q.value(6 + side).toInt(); rating > 0 && !own)
                elo.add(rating);
            // Ses propres coups quand il y en a, sinon ceux de tout le monde.
            if (!names.isEmpty() && !own)
                continue;
            accuracy.add(q.value(8 + side));
            opening.add(q.value(10 + side));
            middlegame.add(q.value(12 + side));
            endgame.add(q.value(14 + side));
            blunders += q.value(16 + side).toInt();
            moves += q.value(18 + side).toInt();
        }
    }
    const auto ranked = [](const QHash<QString, Tally> &all, const char *field) {
        QVariantList rows;
        for (auto it = all.cbegin(); it != all.cend(); ++it)
            rows << QVariantMap{{field, it.key()}, {"games", it->games}, {"score", it->score()}};
        std::ranges::sort(rows, [field](const QVariant &a, const QVariant &b) {
            const auto x = a.toMap(), y = b.toMap();
            return x["games"].toInt() != y["games"].toInt() ? x["games"].toInt() > y["games"].toInt() : x[field].toString() < y[field].toString();
        });
        return rows.mid(0, 10);
    };
    return {{"games", games}, {"white", white}, {"draws", draws}, {"black", black}, {"from", from}, {"to", to},
            {"moves", counted ? QVariant(plies / 2. / counted) : QVariant()}, {"elo", elo.value()}, {"reviewed", reviewed},
            {"accuracy", accuracy.value()}, {"opening", opening.value()}, {"middlegame", middlegame.value()}, {"endgame", endgame.value()},
            {"blunders", moves ? QVariant(100. * blunders / moves) : QVariant()},
            {"mine", mine.games}, {"score", mine.score()}, {"openings", ranked(openings, "eco")}, {"players", ranked(players, "name")},
            {"longest", longest}, {"shortest", shortest}};
}
} // namespace t64

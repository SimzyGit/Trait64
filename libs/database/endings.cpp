// SPDX-License-Identifier: AGPL-3.0-or-later
// Le bilan des finales d'un joueur, type par type : ce qu'il gagne de ses avantages, ce qu'il
// sauve de ses positions difficiles, et l'Elo que valent ses résultats.
#include "endings.h"
#include "database.h"
#include "rating.h"
#include "sharing.h"
#include <QHash>
#include <QSqlError>
#include <array>

namespace t64 {
namespace {
constexpr double winning = 2; // pions d'avantage en entrant dans la finale
struct Entry {
    QString pgn, eco;
    QVariantMap sample;
    bool white = true;
    double score = .5;
    int opponent = 0;
    std::vector<EndingSpan> spans;
};
struct Tally {
    int games = 0, better = 0, converted = 0, worse = 0, saved = 0;
    double points = 0;
    std::vector<RatedGame> rated;
    QVariantList lost, samples; // avantages non gagnés ; dernières parties
};
QVariant percent(double part, int whole) {
    return whole ? QVariant(int(std::lround(100 * part / whole))) : QVariant();
}
} // namespace

QVariantMap Database::endingReport(const QStringList &names, const std::shared_ptr<std::atomic_bool> &canceled) const {
    if (names.isEmpty())
        return {{"games", 0}};
    const auto in = " COLLATE NOCASE IN (" + QStringList(names.size(), "?").join(',') + ")";
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT id,white" + in + ",result,white_elo,black_elo,white,black,date,pgn,eco FROM games WHERE +deleted=0 AND "
              "result IN ('1-0','0-1','1/2-1/2') AND (white" + in + " OR black" + in + ") ORDER BY date DESC,id DESC LIMIT 20000");
    for (int i = 0; i < 3; ++i)
        for (const auto &name : names)
            q.addBindValue(name);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());

    std::array<Tally, endingCount> tallies;
    // D'où l'on vient : par ouverture et par couleur, la dernière finale de chaque partie.
    struct Source {
        int games = 0, reached = 0;
        double points = 0;
        std::array<std::pair<int, double>, endingCount> types{};
    };
    QHash<QString, Source> sources;
    int games = 0, reached = 0;
    for (bool more = true; more;) {
        std::vector<Entry> page;
        while (page.size() < 1024 && (more = q.next())) {
            Entry one;
            one.white = q.value(1).toBool();
            const auto result = q.value(2).toString();
            one.score = result == "1/2-1/2" ? .5 : (result == "1-0") == one.white ? 1 : 0;
            one.opponent = q.value(one.white ? 4 : 3).toInt();
            one.sample = {{"id", q.value(0)}, {"white", q.value(5)}, {"black", q.value(6)}, {"date", q.value(7)}, {"result", result}};
            one.pgn = q.value(8).toString();
            one.eco = q.value(9).toString().left(3);
            page.push_back(std::move(one));
        }
        shareOut(page.size(), canceled, [&](size_t i) {
            try {
                if (const auto read = parsePgn(page[i].pgn.toStdString(), 1); !read.empty())
                    page[i].spans = gameEndings(read.front());
            } catch (const std::exception &) {
                // Illisible : elle ne compte dans aucune finale.
            }
        });
        for (const auto &one : page) {
            ++games;
            reached += !one.spans.empty();
            if (one.eco.size() == 3) {
                auto &source = sources[one.eco + (one.white ? 'w' : 'b')];
                ++source.games;
                if (!one.spans.empty()) {
                    ++source.reached;
                    source.points += one.score;
                    auto &[count, points] = source.types[size_t(one.spans.back().type)];
                    ++count;
                    points += one.score;
                }
            }
            for (const auto &span : one.spans) {
                auto &tally = tallies[size_t(span.type)];
                const double edge = one.white ? span.balance : -span.balance;
                ++tally.games;
                tally.points += one.score;
                tally.rated.push_back({one.opponent, one.score, {}, {}});
                auto sample = one.sample;
                sample["ply"] = span.ply;
                if (edge >= winning) {
                    ++tally.better;
                    tally.converted += one.score == 1;
                    if (one.score < 1 && tally.lost.size() < 10)
                        tally.lost << sample;
                } else if (edge <= -winning) {
                    ++tally.worse;
                    tally.saved += one.score > 0;
                }
                if (tally.samples.size() < 10)
                    tally.samples << sample;
            }
        }
    }
    QVariantList rows;
    for (int i = 0; i < endingCount; ++i) {
        const auto &tally = tallies[size_t(i)];
        if (!tally.games)
            continue;
        const auto level = performance(tally.rated);
        rows << QVariantMap{{"type", QString::fromLatin1(endingKey(Ending(i)).data())},
                            {"games", tally.games},
                            {"score", percent(tally.points, tally.games)},
                            {"better", tally.better},
                            {"conversion", percent(tally.converted, tally.better)},
                            {"worse", tally.worse},
                            {"saves", percent(tally.saved, tally.worse)},
                            // Un Elo sur trois parties ne veut rien dire.
                            {"elo", level.games >= 5 ? QVariant(level.rating) : QVariant()},
                            {"low", level.low},
                            {"high", level.high},
                            {"lost", tally.lost},
                            {"samples", tally.samples}};
    }
    std::ranges::sort(rows, std::greater{}, [](const QVariant &row) { return row.toMap()["games"].toInt(); });
    QVariantList openings;
    for (auto it = sources.cbegin(); it != sources.cend(); ++it) {
        if (it->reached < 3) // deux finales ne font pas une habitude
            continue;
        QVariantList types;
        for (int i = 0; i < endingCount; ++i)
            if (const auto [count, points] = it->types[size_t(i)]; count)
                types << QVariantMap{{"type", QString::fromLatin1(endingKey(Ending(i)).data())}, {"games", count}, {"score", percent(points, count)}};
        std::ranges::sort(types, std::greater{}, [](const QVariant &type) { return type.toMap()["games"].toInt(); });
        openings << QVariantMap{{"eco", it.key().left(3)}, {"white", it.key().endsWith('w')}, {"games", it->games}, {"reached", it->reached},
                                {"score", percent(it->points, it->reached)}, {"types", types}};
    }
    std::ranges::sort(openings, [](const QVariant &a, const QVariant &b) {
        const auto x = a.toMap(), y = b.toMap();
        return std::make_tuple(-x["reached"].toInt(), x["eco"].toString(), x["white"].toBool()) <
               std::make_tuple(-y["reached"].toInt(), y["eco"].toString(), y["white"].toBool());
    });
    return {{"games", games}, {"reached", reached}, {"rows", rows}, {"openings", openings.mid(0, 24)}};
}
} // namespace t64

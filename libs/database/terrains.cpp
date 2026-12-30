// SPDX-License-Identifier: AGPL-3.0-or-later
// Le bilan par terrain : ce que rapportent à un joueur ses structures de pions et ses types
// de position, comparé à ce que son niveau laissait attendre.
#include "database.h"
#include "hardware.h"
#include "terrains.h"
#include <QHash>
#include <QSqlError>
#include <algorithm>
#include <cmath>
#include <thread>

namespace t64 {
namespace {
struct Reading {
    qint64 id = 0;
    QString pgn;
    std::vector<TerrainSpan> spans;
};
struct Tally {
    int games = 0, rated = 0;
    double points = 0, surplus = 0, accuracy = 0;
    QHash<QString, int> openings;
    QVariantList samples;
};
int percent(double value) { return int(std::lround(100 * value)); }
} // namespace

QVariantMap Database::terrainReport(const QStringList &names, int budget, const std::atomic_bool *stop) {
    if (names.isEmpty())
        return {};
    const auto in = " COLLATE NOCASE IN (" + QStringList(names.size(), "?").join(',') + ")";
    const auto bind = [&](QSqlQuery &q, int times) {
        for (int i = 0; i < times; ++i)
            for (const auto &name : names)
                q.addBindValue(name);
    };
    const auto execute = [](QSqlQuery &q) {
        if (!q.exec())
            throw std::runtime_error(q.lastError().text().toStdString());
    };
    // Classer ce qui ne l'est pas : relire les coups prend tout le temps et se partage entre
    // les cœurs ; l'écriture se fait par paquets, pour qu'un arrêt garde le travail fait.
    while (budget > 0 && !(stop && stop->load())) {
        QSqlQuery pending(db_);
        pending.setForwardOnly(true);
        pending.prepare("SELECT id,pgn FROM games g WHERE +deleted=0 AND (white" + in + " OR black" + in +
                        ") AND NOT EXISTS(SELECT 1 FROM game_terrains t WHERE t.game=g.id AND t.terrain=-1) LIMIT ?");
        bind(pending, 2);
        pending.addBindValue(std::min(budget, 512));
        execute(pending);
        std::vector<Reading> batch;
        while (pending.next())
            batch.push_back({pending.value(0).toLongLong(), pending.value(1).toString(), {}});
        pending.finish();
        if (batch.empty())
            break;
        budget -= int(batch.size());
        std::atomic_size_t next = 0;
        const auto classify = [&] {
            for (size_t i; (i = next++) < batch.size();)
                try {
                    if (const auto games = parsePgn(batch[i].pgn.toStdString()); !games.empty())
                        batch[i].spans = gameTerrains(games.front());
                } catch (const std::exception &) {
                    // Illisible : elle compte comme lue, pour ne pas y revenir à chaque bilan.
                }
        };
        std::vector<std::thread> helpers;
        for (unsigned i = 1; i < unsigned(std::min(4, workShare())); ++i)
            helpers.emplace_back([&classify] {
                yieldToOthers();
                classify();
            });
        classify();
        for (auto &helper : helpers)
            helper.join();
        lockFor("terrains");
        try {
            QSqlQuery insert(db_);
            insert.prepare("INSERT OR REPLACE INTO game_terrains VALUES(?,?,?,?)");
            for (const auto &one : batch) {
                auto spans = one.spans;
                spans.push_back({-1, 0, 2});
                for (const auto &span : spans) {
                    insert.addBindValue(one.id);
                    insert.addBindValue(span.terrain);
                    insert.addBindValue(span.side);
                    insert.addBindValue(span.ply);
                    execute(insert);
                }
            }
            sql("RELEASE terrains");
        } catch (...) {
            sql("ROLLBACK TO terrains");
            sql("RELEASE terrains");
            throw;
        }
    }
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT g.id,g.white" + in + ",g.result,g.white_elo,g.black_elo,g.eco,g.date,g.white,g.black,t.terrain,"
              "t.side,t.ply,r.white_all,r.black_all FROM games g CROSS JOIN game_terrains t ON t.game=g.id "
              "LEFT JOIN game_reviews r ON r.game=g.id WHERE g.deleted=0 AND g.result IN ('1-0','0-1','1/2-1/2') AND "
              "(g.white" + in + " OR g.black" + in + ") ORDER BY g.date DESC,g.id DESC,t.terrain");
    bind(q, 3);
    execute(q);
    // Trois rôles par terrain : le joueur porte la structure, joue contre elle, ou la partage.
    std::array<std::array<Tally, 3>, terrainCount> tallies;
    Tally all;
    double points = 0, surplus = 0;
    while (q.next()) {
        const bool white = q.value(1).toBool();
        const int terrain = q.value(9).toInt();
        const QVariant accuracy = q.value(white ? 12 : 13);
        // La ligne -1 vient la première de chaque partie : elle porte le résultat.
        if (terrain < 0) {
            const auto result = q.value(2).toString();
            points = result == "1/2-1/2" ? .5 : (result == "1-0") == white ? 1 : 0;
            const int mine = q.value(white ? 3 : 4).toInt(), his = q.value(white ? 4 : 3).toInt();
            const double expected = mine > 0 && his > 0 ? 1 / (1 + std::pow(10., (his - mine) / 400.)) : .5;
            surplus = points - expected;
        } else if (terrain >= terrainCount)
            continue;
        const int side = q.value(10).toInt();
        auto &tally = terrain < 0 ? all : tallies[size_t(terrain)][side == 2 ? 2 : (side == 0) == white ? 0 : 1];
        ++tally.games;
        tally.points += points;
        tally.surplus += surplus;
        if (!accuracy.isNull()) {
            ++tally.rated;
            tally.accuracy += accuracy.toDouble();
        }
        if (terrain < 0)
            continue;
        if (const auto eco = q.value(5).toString(); eco.size() >= 3 && !eco.startsWith("A00"))
            ++tally.openings[eco.left(3)];
        // Les dix dernières parties, à ouvrir sur la position.
        if (tally.samples.size() < 10)
            tally.samples << QVariantMap{{"id", q.value(0)}, {"date", q.value(6)}, {"white", q.value(7)},
                                         {"black", q.value(8)}, {"result", q.value(2)}, {"ply", q.value(11)},
                                         {"points", points}};
    }
    if (!all.games)
        return {{"games", 0}};
    const double usual = all.surplus / all.games;
    static const char *const roles[]{"own", "against", "both"};
    QVariantList rows;
    for (int t = 0; t < terrainCount; ++t)
        for (int role = 0; role < 3; ++role) {
            const auto &tally = tallies[size_t(t)][size_t(role)];
            if (tally.games < 3) // trop peu pour en dire quoi que ce soit
                continue;
            const double gap = tally.surplus / tally.games - usual;
            // L'écart type d'un résultat est proche d'un demi-point : au-delà d'un écart et
            // demi, ce n'est sans doute plus le hasard.
            const double weight = gap * std::sqrt(double(tally.games)) / .45;
            QStringList openings = tally.openings.keys();
            std::ranges::sort(openings, [&](const QString &a, const QString &b) {
                const int x = tally.openings[a], y = tally.openings[b];
                return x != y ? x > y : a < b;
            });
            rows << QVariantMap{{"index", t},
                                {"key", QString::fromLatin1(terrainKey(t).data(), qsizetype(terrainKey(t).size()))},
                                {"role", roles[role]},
                                {"games", tally.games},
                                {"score", percent(tally.points / tally.games)},
                                {"gap", percent(gap)},
                                {"weight", weight},
                                {"sure", std::abs(weight) >= 1.5 && tally.games >= 8},
                                {"accuracy", tally.rated >= 3 ? QVariant(qRound(10 * tally.accuracy / tally.rated) / 10.)
                                                              : QVariant()},
                                {"openings", openings.mid(0, 3)},
                                {"samples", tally.samples}};
        }
    std::ranges::stable_sort(rows, {}, [](const QVariant &row) { return row.toMap()["weight"].toDouble(); });
    // Un pion passé avantage tout le monde : le dire n'apprend rien sur ce joueur.
    QVariantList weaknesses, strengths;
    const auto telling = [](const QVariantMap &row) {
        return row["index"].toInt() != PassedPawn && row["games"].toInt() >= 5;
    };
    for (const auto &row : rows)
        if (const auto map = row.toMap(); map["gap"].toInt() <= -4 && telling(map) && weaknesses.size() < 4)
            weaknesses << map;
    for (auto row = rows.crbegin(); row != rows.crend(); ++row)
        if (const auto map = row->toMap(); map["gap"].toInt() >= 4 && telling(map) && strengths.size() < 4)
            strengths << map;
    QSqlQuery left(db_);
    left.prepare("SELECT COUNT(*) FROM games g WHERE +deleted=0 AND (white" + in + " OR black" + in +
                 ") AND NOT EXISTS(SELECT 1 FROM game_terrains t WHERE t.game=g.id AND t.terrain=-1)");
    bind(left, 2);
    execute(left);
    return {{"games", all.games},
            {"unread", left.next() ? left.value(0).toInt() : 0},
            {"score", percent(all.points / all.games)},
            {"accuracy", all.rated >= 3 ? QVariant(qRound(10 * all.accuracy / all.rated) / 10.) : QVariant()},
            {"rows", rows},
            {"strengths", strengths},
            {"weaknesses", weaknesses}};
}
} // namespace t64

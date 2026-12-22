// SPDX-License-Identifier: AGPL-3.0-or-later
#include "crosstable.h"
#include "rating.h"
#include <QDate>
#include <QHash>
#include <QSet>
#include <QVariantList>
#include <algorithm>
#include <cmath>

namespace t64 {
namespace {
// Points du joueur dans une partie, -1 si elle n'est pas terminée.
double points(const QString &result, bool white) {
    if (result == "1-0")
        return white ? 1 : 0;
    if (result == "0-1")
        return white ? 0 : 1;
    if (result == "1/2-1/2")
        return 0.5;
    return -1;
}

QString symbol(double value) {
    return value == 1 ? "1" : value == 0 ? "0" : "½";
}

struct Player {
    QString name;
    int elo = 0;
    double score = 0, sonneborn = 0, buchholz = 0, expected = 0;
    int games = 0, wins = 0, losses = 0;
    qint64 ratedSum = 0;
    int rated = 0;
};
} // namespace

QVariantMap crosstable(const std::vector<CrossGame> &games) {
    QHash<QString, int> index;
    std::vector<Player> players;
    const auto at = [&](const QString &name, int elo) {
        auto found = index.find(name);
        if (found == index.end()) {
            found = index.insert(name, int(players.size()));
            players.push_back({name});
        }
        auto &player = players[size_t(*found)];
        player.elo = std::max(player.elo, elo); // l'Elo le plus récent manque souvent : le plus haut
        return *found;
    };
    struct Played {
        int white, black;
        double whitePoints;
        const CrossGame *game;
    };
    std::vector<Played> played;
    for (const auto &game : games) {
        if (game.white.trimmed().isEmpty() || game.black.trimmed().isEmpty() || game.white == game.black)
            continue;
        const int white = at(game.white, game.whiteElo), black = at(game.black, game.blackElo);
        played.push_back({white, black, points(game.result, true), &game});
    }
    for (const auto &p : played) {
        if (p.whitePoints < 0)
            continue;
        for (const bool white : {true, false}) {
            auto &me = players[size_t(white ? p.white : p.black)];
            const auto &them = players[size_t(white ? p.black : p.white)];
            const double mine = white ? p.whitePoints : 1 - p.whitePoints;
            me.score += mine;
            ++me.games;
            me.wins += mine == 1;
            me.losses += mine == 0;
            if (them.elo > 0) {
                me.ratedSum += them.elo;
                ++me.rated;
                if (me.elo > 0) // score attendu selon la formule Elo
                    me.expected += expectedScore(me.elo, them.elo);
            }
        }
    }
    // Le Sonneborn-Berger a besoin des totaux de tous : second passage.
    for (const auto &p : played) {
        if (p.whitePoints < 0)
            continue;
        players[size_t(p.white)].sonneborn += p.whitePoints * players[size_t(p.black)].score;
        players[size_t(p.black)].sonneborn += (1 - p.whitePoints) * players[size_t(p.white)].score;
        players[size_t(p.white)].buchholz += players[size_t(p.black)].score;
        players[size_t(p.black)].buchholz += players[size_t(p.white)].score;
    }
    std::vector<int> order(players.size());
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = int(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        const auto &x = players[size_t(a)], &y = players[size_t(b)];
        if (x.score != y.score)
            return x.score > y.score;
        if (x.sonneborn != y.sonneborn)
            return x.sonneborn > y.sonneborn;
        if (x.wins != y.wins)
            return x.wins > y.wins;
        return x.name < y.name;
    });
    std::vector<int> rank(players.size());
    for (size_t r = 0; r < order.size(); ++r)
        rank[size_t(order[r])] = int(r) + 1;

    const int n = int(players.size());
    int rounds = 0;
    QSet<qint64> pairs;
    for (const auto &p : played) {
        rounds = std::max(rounds, p.game->round);
        pairs.insert(qint64(std::min(p.white, p.black)) * n + std::max(p.white, p.black));
    }
    const bool matrix = n >= 2 && n <= 20 && pairs.size() * 2 >= n * (n - 1) / 2;

    // Cases du tableau carré, dans l'ordre du classement, et lignes par ronde.
    const auto side = size_t(n);
    std::vector<std::vector<QString>> cells(side, std::vector<QString>(side));
    std::vector<std::vector<QVariantList>> cellGames(side, std::vector<QVariantList>(side));
    std::vector<std::vector<QString>> byRound(side, std::vector<QString>(size_t(rounds)));
    for (const auto &p : played) {
        for (const bool white : {true, false}) {
            const int me = white ? p.white : p.black, them = white ? p.black : p.white;
            const auto mark =
                p.whitePoints < 0 ? QString("*") : symbol(white ? p.whitePoints : 1 - p.whitePoints);
            cells[size_t(me)][size_t(them)] += mark;
            cellGames[size_t(me)][size_t(them)] << p.game->id;
            if (p.game->round > 0) {
                auto &entry = byRound[size_t(me)][size_t(p.game->round - 1)];
                if (!entry.isEmpty())
                    entry += ' ';
                entry += QString::number(rank[size_t(them)]) + (white ? "○" : "●") + mark;
            }
        }
    }
    QVariantList rows;
    for (const int i : order) {
        const auto &player = players[size_t(i)];
        QVariantList line, lineGames, lineRounds;
        for (const int j : order) {
            line << (i == j ? QString("×") : cells[size_t(i)][size_t(j)]);
            lineGames << QVariant(cellGames[size_t(i)][size_t(j)]);
        }
        for (const auto &entry : byRound[size_t(i)])
            lineRounds << (entry.isEmpty() ? QString("–") : entry);
        int performance = 0;
        if (player.rated > 0 && player.rated == player.games)
            performance = int(std::lround(double(player.ratedSum) / player.rated)) +
                          ratingDifference(player.score, player.games);
        // Le gain d'Elo à la manière de la FIDE : K = 10 à partir de 2400, 20 en dessous,
        // sur les seules parties contre des adversaires classés.
        QVariant change;
        if (player.elo > 0 && player.rated == player.games && player.games > 0)
            change = std::round((player.elo >= 2400 ? 10 : 20) * (player.score - player.expected) * 10) / 10;
        rows << QVariantMap{
            {"rank", rank[size_t(i)]}, {"name", player.name},        {"elo", player.elo},
            {"score", player.score},   {"games", player.games},      {"sonneborn", player.sonneborn},
            {"wins", player.wins},     {"performance", performance}, {"cells", line},
            {"cellGames", lineGames},  {"rounds", lineRounds},       {"buchholz", player.buchholz},
            {"change", change}};
    }
    // Le tournoi d'un coup d'œil : moyenne Elo et catégorie FIDE (une par tranche de
    // 25 points à partir de 2251), puis la répartition des résultats.
    int whiteWins = 0, draws = 0, blackWins = 0, ratedPlayers = 0;
    qint64 eloSum = 0;
    for (const auto &p : played)
        whiteWins += p.whitePoints == 1, draws += p.whitePoints == 0.5, blackWins += p.whitePoints == 0;
    for (const auto &player : players)
        if (player.elo > 0)
            eloSum += player.elo, ++ratedPlayers;
    const int average = ratedPlayers ? int(eloSum / ratedPlayers) : 0;
    const int finished = whiteWins + draws + blackWins;
    const QVariantMap summary{{"games", finished},
                              {"whiteWins", whiteWins},
                              {"draws", draws},
                              {"blackWins", blackWins},
                              {"decisive", finished ? 100 * (whiteWins + blackWins) / finished : 0},
                              {"averageElo", average},
                              {"category", average >= 2251 ? (average - 2251) / 25 + 1 : 0}};
    return {{"players", rows}, {"rounds", rounds}, {"matrix", matrix}, {"summary", summary}};
}

QVariantList tournamentLog(const std::vector<LogGame> &games) {
    struct Event {
        QString name, start, end;
        int wins = 0, draws = 0, losses = 0, rated = 0, opponents = 0;
        double score = 0, ratedScore = 0;
        QList<int> elos;
        std::vector<const LogGame *> games;
    };
    QHash<QString, Event> events;
    for (const auto &g : games) {
        auto &event = events[g.event + '\x1f' + g.date.left(4)];
        event.name = g.event;
        event.games.push_back(&g);
        if (!g.date.contains('?') && !g.date.isEmpty()) {
            if (event.start.isEmpty() || g.date < event.start)
                event.start = g.date;
            if (g.date > event.end)
                event.end = g.date;
        }
        if (g.myElo > 0)
            event.elos << g.myElo;
        if (g.points < 0)
            continue;
        event.score += g.points;
        event.wins += g.points == 1, event.draws += g.points == .5, event.losses += g.points == 0;
        if (g.opponentElo > 0)
            ++event.rated, event.ratedScore += g.points, event.opponents += g.opponentElo;
    }
    QList<Event *> ordered;
    for (auto &event : events)
        ordered << &event;
    std::sort(ordered.begin(), ordered.end(), [](const Event *a, const Event *b) {
        return a->end != b->end ? a->end > b->end : a->name < b->name;
    });
    QVariantList out;
    for (auto *event : ordered) {
        // Son Elo d'avant le tournoi : la valeur la plus fréquente de ses parties.
        int elo = 0;
        if (!event->elos.isEmpty()) {
            std::sort(event->elos.begin(), event->elos.end());
            int best = 0;
            for (qsizetype i = 0, j = 0; i < event->elos.size(); i = j) {
                for (j = i; j < event->elos.size() && event->elos[j] == event->elos[i];)
                    ++j;
                if (j - i > best)
                    best = int(j - i), elo = event->elos[i];
            }
        }
        std::sort(event->games.begin(), event->games.end(), [](const LogGame *a, const LogGame *b) {
            const double ra = a->round.toDouble(), rb = b->round.toDouble();
            return ra != rb ? ra < rb : a->date != b->date ? a->date < b->date : a->id < b->id;
        });
        QVariantList rounds;
        double expected = 0;
        for (const auto *g : event->games) {
            rounds << QVariantMap{{"round", g->round}, {"white", g->white}, {"opponent", g->opponent},
                                  {"opponentElo", g->opponentElo}, {"points", g->points}, {"id", g->id},
                                  {"date", g->date}};
            if (elo > 0 && g->opponentElo > 0 && g->points >= 0)
                expected += expectedScore(elo, g->opponentElo);
        }
        const int average = event->rated ? event->opponents / event->rated : 0;
        out << QVariantMap{
            {"event", event->name},
            {"start", event->start},
            {"end", event->end},
            {"games", int(event->games.size())},
            {"score", event->score},
            {"wins", event->wins},
            {"draws", event->draws},
            {"losses", event->losses},
            {"elo", elo},
            {"average", average},
            {"performance", event->rated ? average + ratingDifference(event->ratedScore, event->rated) : 0},
            {"change", elo > 0 && event->rated
                           ? std::round((elo >= 2400 ? 10 : 20) * (event->ratedScore - expected) * 10) / 10
                           : 0.0},
            {"rounds", rounds}};
    }
    return out;
}

namespace {
// Bilan et performance d'un lot de parties.
QVariantMap summary(const std::vector<const LogGame *> &games) {
    int wins = 0, draws = 0, losses = 0, unrated = 0;
    std::vector<RatedGame> rated;
    QString from;
    for (const auto *g : games) {
        if (g->points < 0)
            continue;
        wins += g->points == 1, draws += g->points == .5, losses += g->points == 0;
        if (g->opponentElo > 0)
            rated.push_back({g->opponentElo, g->points, {}, {}});
        else
            ++unrated;
        if (!g->date.isEmpty() && (from.isEmpty() || g->date < from))
            from = g->date;
    }
    const auto p = performance(rated);
    return {{"games", wins + draws + losses}, {"wins", wins},         {"draws", draws},
            {"losses", losses},               {"unrated", unrated},   {"average", p.average},
            {"performance", p.rating},        {"low", p.low},         {"high", p.high},
            {"from", from}};
}
} // namespace

QVariantMap performanceReport(const std::vector<LogGame> &games, const QString &today) {
    // Les parties finies, la plus récente d'abord ; celles sans date ferment la marche.
    std::vector<const LogGame *> all;
    for (const auto &g : games)
        if (g.points >= 0)
            all.push_back(&g);
    std::ranges::stable_sort(all, [](const LogGame *a, const LogGame *b) {
        const double ra = a->round.toDouble(), rb = b->round.toDouble();
        return a->date != b->date ? a->date > b->date : ra != rb ? ra > rb : a->id > b->id;
    });
    if (all.empty())
        return {};
    const auto kept = [&](const auto &wanted) {
        std::vector<const LogGame *> out;
        std::ranges::copy_if(all, std::back_inserter(out), wanted);
        return out;
    };
    QVariantList periods;
    const auto add = [&](const char *key, const std::vector<const LogGame *> &chosen) {
        auto row = summary(chosen);
        row["key"] = key;
        periods << row;
    };
    const auto day = QDate::fromString(today, "yyyy.MM.dd");
    for (const auto &[key, months] : {std::pair{"12m", 12}, {"6m", 6}, {"3m", 3}, {"1m", 1}}) {
        const auto since = day.addMonths(-months).toString("yyyy.MM.dd");
        add(key, kept([&](const LogGame *g) { return g->date > since && !g->date.contains('?'); }));
    }
    const auto tournaments = tournamentLog(games);
    const auto *latest = all.front();
    add("event", kept([&](const LogGame *g) {
            return g->event == latest->event && g->date.left(4) == latest->date.left(4);
        }));
    for (const auto &[key, count] : {std::pair{"last10", 10}, {"last25", 25}, {"last50", 50}})
        if (all.size() >= size_t(count))
            add(key, {all.begin(), all.begin() + count});
    add("all", all);

    QVariantList curve;
    for (auto it = tournaments.crbegin(); it != tournaments.crend(); ++it) {
        const auto event = it->toMap();
        if (!event["end"].toString().isEmpty() && (event["elo"].toInt() > 0 || event["performance"].toInt() > 0))
            curve << QVariantMap{{"date", event["end"]},
                                 {"event", event["event"]},
                                 {"elo", event["elo"]},
                                 {"performance", event["performance"]},
                                 {"games", event["games"]}};
    }

    struct Rival {
        QString name, last;
        int elo = 0;
        std::vector<const LogGame *> games;
    };
    QHash<QString, Rival> rivals;
    std::vector<const LogGame *> won;
    for (const auto *g : all) {
        auto &rival = rivals[g->opponent.toLower()];
        if (rival.games.empty())
            rival.name = g->opponent, rival.last = g->date;
        if (!rival.elo)
            rival.elo = g->opponentElo;
        rival.games.push_back(g);
        if (g->points == 1 && g->opponentElo > 0)
            won.push_back(g);
    }
    QList<const Rival *> frequent;
    for (const auto &rival : std::as_const(rivals))
        frequent << &rival;
    std::ranges::sort(frequent, [](const Rival *a, const Rival *b) {
        return a->games.size() != b->games.size() ? a->games.size() > b->games.size()
               : a->last != b->last               ? a->last > b->last
                                                  : a->name < b->name;
    });
    QVariantList opponents;
    for (const auto *rival : frequent.mid(0, 12)) {
        auto row = summary(rival->games);
        row["name"] = rival->name;
        row["elo"] = rival->elo;
        row["last"] = rival->last;
        row["score"] = row["wins"].toInt() + row["draws"].toInt() / 2.0;
        opponents << row;
    }
    const auto victories = [&](const auto &value, bool positive) {
        std::ranges::stable_sort(won, [&](const LogGame *a, const LogGame *b) { return value(a) > value(b); });
        QVariantList rows;
        for (const auto *g : won) {
            if (rows.size() == 8 || (positive && value(g) <= 0))
                break;
            rows << QVariantMap{{"id", g->id},
                                {"opponent", g->opponent},
                                {"opponentElo", g->opponentElo},
                                {"elo", g->myElo},
                                {"gap", g->myElo > 0 ? g->opponentElo - g->myElo : 0},
                                {"event", g->event},
                                {"date", g->date}};
        }
        return rows;
    };
    return {{"periods", periods},
            {"white", summary(kept([](const LogGame *g) { return g->white; }))},
            {"black", summary(kept([](const LogGame *g) { return !g->white; }))},
            {"curve", curve},
            {"opponents", opponents},
            {"wins", victories([](const LogGame *g) { return g->opponentElo; }, false)},
            {"upsets", victories([](const LogGame *g) { return g->myElo > 0 ? g->opponentElo - g->myElo : 0; }, true)}};
}
} // namespace t64

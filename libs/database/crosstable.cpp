// SPDX-License-Identifier: AGPL-3.0-or-later
#include "crosstable.h"
#include "database.h"
#include "names.h"
#include "rating.h"
#include <QDate>
#include <QHash>
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QVariantList>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>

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

namespace {
// Ce qui fait un tournoi : son numéro FIDE, ou son nom et l'année.
QString eventKey(const LogGame &g) {
    return g.group.isEmpty() ? g.event + '\x1f' + g.date.left(4) : g.group;
}
qint64 dayNumber(const QString &date) {
    const auto day = QDate::fromString(date, "yyyy.MM.dd");
    return day.isValid() ? day.toJulianDay() : 0;
}
} // namespace

std::vector<LogGame> withOfficialGames(std::vector<LogGame> games, const QVariantList &events) {
    if (events.isEmpty())
        return games;
    QMultiHash<QString, size_t> byOpponent;
    for (size_t i = 0; i < games.size(); ++i)
        byOpponent.insert(nameKey(games[i].opponent, true), i);
    std::vector<bool> taken(games.size());
    QHash<QString, LogGame> renamed; // un tournoi de la bibliothèque → le même sur la fiche
    std::vector<LogGame> out;
    for (const auto &value : events) {
        const auto event = value.toMap();
        LogGame common;
        common.official = true;
        common.event = event["event"].toString();
        common.since = event["start"].toString();
        common.date = event["end"].toString();
        common.speed = event["speed"].toInt();
        common.myElo = event["elo"].toInt();
        common.group = "fide:" + event["id"].toString() + ':' + QString::number(common.speed);
        const auto first = dayNumber(common.since), last = dayNumber(common.date);
        for (const auto &each : event["games"].toList()) {
            const auto row = each.toMap();
            auto g = common;
            g.opponent = row["opponent"].toString();
            g.opponentElo = row["elo"].toInt();
            g.points = row["points"].toDouble();
            g.title = row["title"].toString();
            g.federation = row["federation"].toString();
            g.k = row["k"].toInt();
            g.change = row["change"].toDouble();
            g.colored = row.contains("white");
            g.white = row["white"].toBool();
            // La même partie dans la bibliothèque : même adversaire, même résultat, même
            // couleur, pendant le tournoi (à deux jours près : les dates saisies varient).
            auto it = byOpponent.constFind(nameKey(g.opponent, true));
            for (const auto key = nameKey(g.opponent, true); it != byOpponent.cend() && it.key() == key; ++it) {
                const auto &mine = games[*it];
                const auto day = dayNumber(mine.date);
                const bool during = day ? day >= first - 2 && day <= last + 2 : mine.date.left(4) == common.date.left(4);
                if (taken[*it] || mine.points != g.points || (g.colored && mine.white != g.white) || !during)
                    continue;
                taken[*it] = true;
                renamed.insert(eventKey(mine), common);
                g.id = mine.id;
                g.round = mine.round;
                g.white = mine.white;
                g.colored = true;
                if (day)
                    g.date = mine.date;
                break;
            }
            out.push_back(std::move(g));
        }
    }
    // Le reste, avec les parties non classées des mêmes tournois à leur place.
    for (size_t i = 0; i < games.size(); ++i) {
        if (taken[i])
            continue;
        if (const auto same = renamed.constFind(eventKey(games[i])); same != renamed.cend()) {
            games[i].event = same->event;
            games[i].group = same->group;
            games[i].speed = same->speed;
        }
        out.push_back(std::move(games[i]));
    }
    return out;
}

QVariantList tournamentLog(const std::vector<LogGame> &games, const QString &federation) {
    struct Event {
        QString name, start, end;
        int wins = 0, draws = 0, losses = 0, rated = 0, opponents = 0;
        double score = 0, ratedScore = 0, change = 0;
        int k = 0, speed = 0;
        bool official = false;
        QList<int> elos;
        std::vector<const LogGame *> games;
    };
    QHash<QString, Event> events;
    // Son coefficient dans le temps, d'après la fiche FIDE : il vaut pour les tournois voisins.
    std::array<QMap<QString, int>, 3> coefficients;
    for (const auto &g : games) {
        auto &event = events[eventKey(g)];
        event.name = g.event;
        event.speed = g.speed;
        if (g.official) {
            event.official = true;
            event.change += g.change;
            event.k = g.k;
            if (g.k > 0)
                coefficients[size_t(std::clamp(g.speed, 0, 2))].insert(g.date, g.k);
            if (!g.since.isEmpty() && (event.start.isEmpty() || g.since < event.start))
                event.start = g.since;
        }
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
                                  {"colored", g->colored}, {"title", g->title}, {"federation", g->federation},
                                  {"date", g->date}};
            if (elo > 0 && g->opponentElo > 0 && g->points >= 0)
                expected += expectedScore(elo, g->opponentElo);
        }
        const int average = event->rated ? event->opponents / event->rated : 0;
        double change = event->change;
        if (!event->official) {
            const auto &known = coefficients[size_t(std::clamp(event->speed, 0, 2))];
            auto near = known.upperBound(event->end); // le dernier d'avant, sinon le premier d'après
            if (near != known.begin() && !known.isEmpty())
                --near;
            event->k = developmentCoefficient(elo, false, false, false, event->rated);
            if (!known.isEmpty())
                event->k = event->rated * *near > 700 ? 700 / event->rated : *near;
            change = elo > 0 && event->rated ? event->k * (event->ratedScore - expected) : 0;
        }
        // Une norme se joue en classique, contre des adversaires dont la fiche dit le titre.
        QStringList norms;
        if (event->official && event->speed == 0 && event->rated >= 9) {
            std::vector<RatedGame> played;
            for (const auto *g : event->games)
                if (g->points >= 0)
                    played.push_back({g->opponentElo, g->points, g->title.toStdString(), g->federation.toStdString()});
            for (const auto &norm : normChecks(played, federation.toStdString()))
                if (norm.achieved)
                    norms << QString::fromStdString(norm.title);
        }
        out << QVariantMap{
            {"norms", norms},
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
            {"change", std::round(change * 10) / 10},
            {"k", event->k},
            {"speed", event->speed},
            {"official", event->official},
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

bool teamEvent(const QString &name) {
    static const QRegularExpression team(
        R"(\b(inter-?clubs?|par équipes?|équipes|nationale? ?[1-6i]{1,3}|n[1-4] groupe|r[eé]gionale|top ?1[026]|coupe de france|coupe \w+ (loubatière|2000)|loubatière|bundesliga|[234]\. ?liga|mannschaft\w*|teams?|4ncl|squadre|equipos|equipes|olympiads?|olympiade|olimp\w+|club cup|league|liga)\b)",
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return team.match(name).hasMatch();
}

QVariantMap performanceReport(const std::vector<LogGame> &everything, const QString &today, int speed) {
    std::array<int, 3> counts{};
    int official = 0, unseen = 0;
    for (const auto &g : everything)
        if (g.points >= 0) {
            ++counts[size_t(std::clamp(g.speed, 0, 2))];
            official += g.official;
            unseen += g.official && !g.id;
        }
    speed = std::clamp(speed, 0, 2);
    if (!counts[size_t(speed)])
        speed = int(std::ranges::find_if(counts, [](int n) { return n > 0; }) - counts.begin()) % 3;
    std::vector<LogGame> games;
    std::ranges::copy_if(everything, std::back_inserter(games), [&](const LogGame &g) { return g.speed == speed; });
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
    add("event", kept([&](const LogGame *g) { return eventKey(*g) == eventKey(*latest); }));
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
                                 {"games", event["games"]},
                                 {"score", event["score"]},
                                 {"change", event["change"]},
                                 {"team", teamEvent(event["event"].toString())}};
    }
    QVariantList best;
    for (const auto &event : std::as_const(curve))
        if (event.toMap()["games"].toInt() >= 4 && event.toMap()["performance"].toInt() > 0)
            best << event;
    std::ranges::stable_sort(best, [](const QVariant &a, const QVariant &b) {
        return a.toMap()["performance"].toInt() > b.toMap()["performance"].toInt();
    });

    // De septembre à août : la saison porte l'année où elle commence.
    const auto season = [](const QString &date) {
        const int year = date.left(4).toInt(), month = date.mid(5, 2).toInt();
        return year && month ? month >= 9 ? year : year - 1 : 0;
    };
    std::map<int, std::vector<const LogGame *>, std::greater<>> bySeason;
    std::map<QString, int> byMonth;
    std::vector<const LogGame *> team, solo;
    for (const auto *g : all) {
        if (const int year = season(g->date)) {
            bySeason[year].push_back(g);
            ++byMonth[g->date.left(7).replace('.', '-')];
        }
        (teamEvent(g->event) ? team : solo).push_back(g);
    }
    QMap<int, std::pair<double, int>> changes;
    for (const auto &value : tournaments) {
        const auto event = value.toMap();
        auto &[change, count] = changes[season(event["end"].toString())];
        change += event["change"].toDouble();
        ++count;
    }
    QVariantList seasons, volume;
    for (const auto &[year, chosen] : bySeason) {
        auto row = summary(chosen);
        row["season"] = QString("%1-%2").arg(year).arg(year + 1);
        row["change"] = changes[year].first;
        row["tournaments"] = changes[year].second;
        seasons << row;
    }
    for (const auto &[month, count] : byMonth)
        volume << QVariantMap{{"month", month}, {"games", count}};

    struct Rival {
        QString name, last;
        int elo = 0;
        std::vector<const LogGame *> games;
    };
    QHash<QString, Rival> rivals;
    std::vector<const LogGame *> won;
    for (const auto *g : all) {
        auto &rival = rivals[nameKey(g->opponent, true)];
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
    return {{"speed", speed},
            {"speeds", QVariantList{counts[0], counts[1], counts[2]}},
            {"official", official},
            {"unseen", unseen},
            {"periods", periods},
            {"white", summary(kept([](const LogGame *g) { return g->colored && g->white; }))},
            {"black", summary(kept([](const LogGame *g) { return g->colored && !g->white; }))},
            {"curve", curve},
            {"best", best.mid(0, 5)},
            {"seasons", seasons},
            {"team", summary(team)},
            {"solo", summary(solo)},
            {"volume", volume},
            {"opponents", opponents},
            {"wins", victories([](const LogGame *g) { return g->opponentElo; }, false)},
            {"upsets", victories([](const LogGame *g) { return g->myElo > 0 ? g->opponentElo - g->myElo : 0; }, true)}};
}
} // namespace t64

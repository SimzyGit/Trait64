// SPDX-License-Identifier: AGPL-3.0-or-later
// La ligue fictive : une poule de dix, neuf rivaux inventés et soi, une ronde quand on veut.
// Le moteur joue chaque rival à sa force ; pendant ce temps les autres parties se tirent au
// sort selon les classements. Les deux premiers montent, les deux derniers descendent.
#include "controller.h"
#include "league.h"
#include <QRandomGenerator>
#include <algorithm>

namespace {
constexpr int leagueSize = 10, moving = 2;

t64::Rating ratingOf(const QVariantMap &player) {
    return {player["elo"].toDouble(), player["deviation"].toDouble()};
}
void setRating(QVariantMap &player, const t64::Rating &rating) {
    player["elo"] = rating.value;
    player["deviation"] = rating.deviation;
}
// Des noms inventés, d'un peu partout.
const QStringList &rivalNames() {
    static const QStringList names{
        "Lina Okafor",     "Marius Vandal",   "Aïcha Benhaddou", "Tomas Hrubec",    "Irène Kostas",
        "Viktor Andriesh", "Sora Minegishi",  "Paulo Teixeira",  "Greta Lindqvist", "Omar Zeroual",
        "Nadia Petrescu",  "Jules Carpentier", "Hanna Virtala",  "Diego Morandé",   "Priya Raghunath",
        "Oskar Wendt",     "Leïla Farahani",  "Bastien Kerguen", "Yuna Seo",        "Milan Drobnik",
        "Chiara Bellanti", "Kwame Asante",    "Ingrid Solheim",  "Rafael Quiroga",  "Mei Tanaka",
        "Anton Belikov",   "Zoé Marchetti",   "Emre Yildirim",   "Siobhan Keane",   "Luka Perkovic"};
    return names;
}
} // namespace

QVariantMap Controller::league() const { return settings_.value("league").toMap(); }

void Controller::saveLeague(const QVariantMap &league) {
    settings_.setValue("league", league);
    emit leagueChanged();
}

void Controller::startLeague(int elo) {
    fillLeague({{"season", 0}}, QVariantMap{{"me", true}, {"elo", std::clamp(elo, 400, 2900)}, {"deviation", 200}}, elo);
}

// Une saison neuve autour de `centre`, avec les rivaux de la précédente qui ont encore le niveau.
void Controller::fillLeague(const QVariantMap &previous, QVariantMap me, int centre) {
    centre = std::clamp(centre, 500, 2700);
    auto *random = QRandomGenerator::global();
    QVariantList players;
    QStringList taken;
    const auto seat = [&](QVariantMap player) {
        player["points"] = 0.0;
        player["games"] = 0;
        players << player;
        taken << player["name"].toString();
    };
    seat(me);
    for (const auto &value : previous["players"].toList()) {
        const auto rival = value.toMap();
        if (!rival["me"].toBool() && players.size() < leagueSize / 2 && std::abs(rival["elo"].toDouble() - centre) < 250)
            seat(rival);
    }
    while (players.size() < leagueSize) {
        const auto &name = rivalNames()[random->bounded(int(rivalNames().size()))];
        if (taken.contains(name))
            continue;
        // De − 250 à + 250, bien répartis : toujours quelqu'un à battre, toujours quelqu'un à craindre.
        const double spread = -250 + 500.0 * double(players.size()) / (leagueSize - 1) + random->bounded(-30, 31);
        seat({{"name", name}, {"elo", std::max(400.0, centre + spread)}, {"deviation", 80}});
    }
    // Un rang tiré au sort : le calendrier ne commence pas toujours par les mêmes.
    for (int i = int(players.size()) - 1; i > 0; --i)
        players.swapItemsAt(i, random->bounded(i + 1));
    saveLeague({{"season", previous["season"].toInt() + 1},
                {"round", 0},
                {"rounds", leagueSize - 1},
                {"centre", centre},
                {"players", players},
                {"history", previous["history"]},
                {"last", QVariantList{}}});
}

// Les paires de la ronde à venir : [{white, black}] en rangs dans « players ».
QVariantList Controller::leaguePairs() const {
    const auto now = league();
    QVariantList out;
    if (now.isEmpty() || now["round"].toInt() >= now["rounds"].toInt())
        return out;
    for (const auto &[white, black] : t64::leagueRound(int(now["players"].toList().size()), now["round"].toInt()))
        out << QVariantMap{{"white", white}, {"black", black}};
    return out;
}

void Controller::playLeagueRound(int minutes, int increment) {
    try {
        if (trainingActive() || playing_ || localGame_)
            throw std::runtime_error("Terminez d’abord la partie en cours.");
        const auto now = league();
        const auto players = now["players"].toList();
        for (const auto &value : leaguePairs()) {
            const auto pair = value.toMap();
            const auto white = players[pair["white"].toInt()].toMap(), black = players[pair["black"].toInt()].toMap();
            if (!white["me"].toBool() && !black["me"].toBool())
                continue;
            const bool mine = white["me"].toBool();
            const auto &rival = mine ? black : white;
            t64::Game game;
            const auto label = [&](const QVariantMap &player) {
                return (player["me"].toBool() ? tr("Vous") : player["name"].toString()).toStdString();
            };
            game.tags["Event"] = tr("Ligue, saison %1").arg(now["season"].toInt()).toStdString();
            game.tags["Round"] = std::to_string(now["round"].toInt() + 1);
            game.tags["White"] = label(white);
            game.tags["Black"] = label(black);
            game.tags["WhiteElo"] = std::to_string(qRound(white["elo"].toDouble()));
            game.tags["BlackElo"] = std::to_string(qRound(black["elo"].toDouble()));
            game.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
            replaceGame(std::move(game));
            nextLeague_ = {qRound(rival["elo"].toDouble()), now["round"].toInt() + 1};
            if (minutes > 0)
                startTimedGame(minutes, increment, 1, mine, "fischer", 0, 0);
            else
                playComputer(mine);
            return;
        }
    } catch (const std::exception &e) {
        fail(e);
    }
}

// La partie de ligue vient de finir : son résultat, puis ceux des autres échiquiers.
void Controller::leagueGameEnded(const QString &result) {
    auto now = league();
    if (!leagueGame_.round || leagueGame_.round != now["round"].toInt() + 1 || result == "*")
        return;
    leagueGame_ = {};
    auto players = now["players"].toList();
    QVariantList last;
    for (const auto &value : leaguePairs()) {
        const auto pair = value.toMap();
        const int w = pair["white"].toInt(), b = pair["black"].toInt();
        auto white = players[w].toMap(), black = players[b].toMap();
        const auto before = ratingOf(white), rival = ratingOf(black);
        const bool mine = white["me"].toBool() || black["me"].toBool();
        const double score = mine ? (result == "1-0" ? 1 : result == "0-1" ? 0 : .5)
                                  : t64::simulatedScore(before, rival, QRandomGenerator::global()->generateDouble());
        setRating(white, t64::afterGame(before, rival, score));
        setRating(black, t64::afterGame(rival, before, 1 - score));
        white["points"] = white["points"].toDouble() + score;
        black["points"] = black["points"].toDouble() + 1 - score;
        white["games"] = white["games"].toInt() + 1;
        black["games"] = black["games"].toInt() + 1;
        if (mine) {
            const bool first = white["me"].toBool();
            emit message(tr("Ligue : votre classement passe de %1 à %2.")
                             .arg(qRound((first ? before : rival).value))
                             .arg(qRound((first ? white : black)["elo"].toDouble())));
        }
        last << QVariantMap{{"white", white["name"]}, {"black", black["name"]}, {"score", score}, {"mine", mine}};
        players[w] = white;
        players[b] = black;
    }
    now["players"] = players;
    now["last"] = last;
    now["round"] = now["round"].toInt() + 1;
    saveLeague(now);
}

// Le classement : points, puis Elo.
QVariantList Controller::leagueTable() const {
    auto players = league()["players"].toList();
    std::stable_sort(players.begin(), players.end(), [](const QVariant &a, const QVariant &b) {
        const auto x = a.toMap(), y = b.toMap();
        return std::pair(x["points"].toDouble(), x["elo"].toDouble()) > std::pair(y["points"].toDouble(), y["elo"].toDouble());
    });
    return players;
}

void Controller::nextLeagueSeason() {
    auto now = league();
    if (now.isEmpty() || now["round"].toInt() < now["rounds"].toInt())
        return;
    const auto table = leagueTable();
    int rank = 0;
    while (rank < table.size() && !table[rank].toMap()["me"].toBool())
        ++rank;
    const auto me = table.value(rank).toMap();
    const int step = rank < moving ? 1 : rank >= table.size() - moving ? -1 : 0;
    auto history = now["history"].toList();
    history << QVariantMap{{"season", now["season"]}, {"rank", rank + 1}, {"elo", qRound(me["elo"].toDouble())},
                           {"points", me["points"]}, {"step", step}};
    if (history.size() > 50)
        history.removeFirst();
    now["history"] = history;
    fillLeague(now, me, now["centre"].toInt() + 150 * step);
}

void Controller::leaveLeague() {
    settings_.remove("league");
    leagueGame_ = nextLeague_ = {};
    emit leagueChanged();
}

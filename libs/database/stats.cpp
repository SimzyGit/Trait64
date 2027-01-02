// SPDX-License-Identifier: AGPL-3.0-or-later
// Statistiques personnelles d'un profil, tous comptes réunis : sa force par cadence et son
// historique, sa performance par ouverture, sa régularité, ses habitudes (heure, jour,
// longueur des sessions, réaction après une défaite), ses rivaux et l'écart entre ses
// classements d'un site à l'autre. Rien n'est estimé
// au-delà de ce que les parties disent : un classement est celui inscrit dans la partie,
// une performance celle de la formule FIDE sur les adversaires classés.
#include "database.h"
#include "writing.h"
#include "crosstable.h"
#include "accuracy.h"
#include "rating.h"
#include "tactics.h"
#include "game.h"
#include <QDate>
#include <QDateTime>
#include <QTimeZone>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

namespace t64 {
namespace {
QString tag(const QString &header, const QString &name) {
    const auto open = "[" + name + " \"";
    const auto at = header.indexOf(open);
    if (at < 0)
        return {};
    const auto start = at + open.size(), end = header.indexOf('"', start);
    return end < 0 ? QString() : header.mid(start, end - start);
}
QString cadenceOf(const QString &header) {
    static const char *names[] = {"", "bullet", "blitz", "rapid", "classical", "correspondence"};
    return names[gameSpeed(tag(header, "Event"), header)];
}
// « AAAA.MM.JJ » et « HH:MM:SS » lus chiffre à chiffre : QDate::fromString relit son modèle
// à chaque appel, et ces deux lectures reviennent pour chaque partie du profil.
std::array<int, 3> threeNumbers(QStringView text, qsizetype first, QChar separator) {
    std::array<int, 3> out{-1, -1, -1};
    if (text.size() != first + 6 || text[first] != separator || text[first + 3] != separator)
        return out;
    const auto number = [&](qsizetype from, qsizetype size) {
        int value = 0;
        for (const auto c : text.sliced(from, size)) {
            if (c < u'0' || c > u'9')
                return -1;
            value = value * 10 + (c.unicode() - u'0');
        }
        return value;
    };
    return {number(0, first), number(first + 1, 2), number(first + 4, 2)};
}
QDate dayOf(QStringView text) {
    const auto [year, month, day] = threeNumbers(text.left(10), 4, u'.');
    return QDate(year, month, day);
}
QTime timeOf(QStringView text) {
    const auto [hour, minute, second] = threeNumbers(text, 2, u':');
    return QTime(hour, minute, second);
}
// Le début de la partie en heure locale, quand le PGN le dit : UTCDate/UTCTime (Lichess,
// Chess.com), à défaut Date/StartTime sans fuseau. Invalide sinon : une heure devinée
// fausserait les habitudes.
QDateTime startOf(const QString &header, const QString &date) {
    auto day = dayOf(tag(header, "UTCDate"));
    auto time = timeOf(tag(header, "UTCTime"));
    if (day.isValid() && time.isValid())
        return QDateTime(day, time, QTimeZone::utc()).toLocalTime();
    day = dayOf(date);
    time = timeOf(tag(header, "StartTime"));
    return day.isValid() && time.isValid() ? QDateTime(day, time) : QDateTime();
}
QString platformOf(const QString &site) {
    return site.contains("lichess", Qt::CaseInsensitive)   ? QString("lichess")
           : site.contains("chess.com", Qt::CaseInsensitive) ? QString("chesscom")
                                                             : QString();
}
// Comment la partie a fini. Chess.com l'écrit en toutes lettres, Lichess ne dit que « Normal »
// ou « Time forfeit » : le mat se lit alors sur le dernier coup, et le reste est un abandon.
QString endingOf(const QString &header, const QString &end, const QString &result) {
    const auto said = tag(header, "Termination").toLower();
    const auto has = [&](const char *word) { return said.contains(QLatin1String(word)); };
    static const QRegularExpression mate("[a-h1-8QRBN]#");
    if (result == "1/2-1/2")
        return has("repetition")                       ? "repetition"
               : has("stalemate")                      ? "stalemate"
               : has("insufficient") || has("50")      ? "material"
               : has("agreement") || said == "normal"  ? "agreement"
                                                       : "draw";
    if (result != "1-0" && result != "0-1")
        return {};
    return has("checkmate") || end.contains(mate)      ? "mate"
           : has("abandoned")                          ? "left"
           : has("time")                               ? "time"
           : has("resign") || said == "normal"         ? "resign"
                                                       : "unknown";
}
// Ce qu'il faut garder de chaque partie pour la relire dans l'ordre où elle a été jouée :
// la date seule ne départage pas les dizaines de parties d'une soirée.
constexpr int noGap = 1 << 20;
struct Played {
    QString cadence, date, opponent, platform;
    QDateTime start;
    double points; // 1, 0,5 ou 0 ; -1 pour une partie inachevée
    int rating;    // celui du joueur, 0 s'il n'est pas inscrit
    int gap;       // classement adverse moins le sien, si les deux sont inscrits ; sinon noGap
    QString title, country; // de l'adversaire : son titre (GM, IM…) et son pays, s'ils sont connus
    int moves = 0, errors = 0; // coups jugés par le moteur, et fautes ou gaffes parmi eux
    int round = 0;             // la ronde, devant l'échiquier seulement
    QString event = {};
    QString order = {};     // ce qui le range dans le temps, préparé une fois avant le tri
};
struct Tally {
    int games = 0, moves = 0, errors = 0;
    double points = 0;
    void add(const Played &g) { ++games, points += g.points, moves += g.moves, errors += g.errors; }
};
// Le score, et les fautes pour cent coups quand le moteur en a jugé assez.
QVariantMap score(const Tally &t) {
    return {{"games", t.games},
            {"score", t.games ? QVariant(qRound(100 * t.points / t.games)) : QVariant()},
            {"errors", t.moves >= 100 ? QVariant(qRound(1000. * t.errors / t.moves) / 10.) : QVariant()}};
}
// Deux parties séparées de moins de 45 minutes appartiennent à la même session.
constexpr qint64 sessionGap = 45 * 60;

// Tout ce qui se lit dans l'ordre chronologique : l'historique de classement par cadence
// (dernier classement de chaque mois, record, plancher, meilleure série de victoires), les
// habitudes (heure, jour, rang dans la session, partie qui suit une défaite), les rivaux
// et l'écart entre les classements d'un site à l'autre.
QVariantMap timeline(std::vector<Played> &games, QVariantList &cadenceRows) {
    for (auto &g : games)
        g.order = g.date.left(10).replace(u'?', u'0') + u'\t' + // sans date : avant les autres
                  (g.start.isValid() ? g.start.toString(Qt::ISODate) : g.date + QString::number(g.round).rightJustified(3, u'0'));
    std::ranges::stable_sort(games, {}, &Played::order);
    struct Track {
        QMap<QString, int> months; // « AAAA.MM » → dernier classement du mois
        int peak = 0, low = 0, streak = 0, best = 0;
        QString peakDate, lowDate;
        QMap<QString, QList<int>> sites; // site → classements, dans l'ordre
    };
    QMap<QString, Track> tracks;
    // L'écart d'Elo, par tranches de cent : adversaire plus faible de 250 et plus… plus fort.
    Tally gaps[7];
    double expected[7]{}; // ce que la formule d'Elo prédisait
    Tally hours[24], weekdays[7], ranks[4], afterLoss, afterWin, overall;
    Tally moments[4];                                   // nuit, matin, après-midi, soir
    Tally rounds[3], firstOfDay, laterOfDay, boardLoss; // en tournoi : rondes 1-3, 4-6, 7 et plus
    const Played *board = nullptr;                      // la partie de tournoi précédente
    struct Rival {
        QString name; // tel qu'écrit dans ses parties
        std::array<int, 3> results{}; // gains, nulles, pertes
    };
    QHash<QString, Rival> rivals;
    QMap<QString, Tally> titles, countries;
    QMap<QString, QSet<QString>> countryPlayers;
    QMap<QString, std::pair<QString, Tally>> titled; // adversaire titré → titre, bilan
    int bestStreak = 0, streak = 0;
    const Played *previous = nullptr;
    int rank = 0;
    for (const auto &g : games) {
        auto &t = tracks[g.cadence];
        if (g.rating > 0) {
            if (!g.date.left(7).contains(u'?'))
                t.months[g.date.left(7)] = g.rating;
            if (g.rating > t.peak)
                t.peak = g.rating, t.peakDate = g.date;
            if (!t.low || g.rating < t.low)
                t.low = g.rating, t.lowDate = g.date;
            if (!g.platform.isEmpty())
                t.sites[g.platform] << g.rating;
        }
        if (g.points < 0)
            continue;
        t.streak = g.points == 1 ? t.streak + 1 : 0;
        t.best = std::max(t.best, t.streak);
        streak = g.points == 1 ? streak + 1 : 0;
        bestStreak = std::max(bestStreak, streak);
        overall.add(g);
        if (g.gap != noGap) {
            const int band = std::clamp(int(std::floor((g.gap + 350) / 100.0)), 0, 6);
            gaps[band].add(g);
            expected[band] += 1 / (1 + std::pow(10., std::clamp(g.gap, -400, 400) / 400.));
        }
        if (!g.title.isEmpty()) {
            titles[g.title].add(g);
            auto &who = titled[g.opponent];
            who.first = g.title;
            who.second.add(g);
        }
        if (!g.country.isEmpty()) {
            countries[g.country].add(g);
            countryPlayers[g.country].insert(g.opponent.toLower());
        }
        auto &rival = rivals[g.opponent.toLower()];
        if (rival.name.isEmpty())
            rival.name = g.opponent;
        ++rival.results[g.points == 1 ? 0 : g.points == 0 ? 2 : 1];
        if (g.round > 0) {
            const bool same = board && board->event == g.event;
            rounds[std::min((g.round - 1) / 3, 2)].add(g);
            (same && board->date == g.date ? laterOfDay : firstOfDay).add(g);
            if (same && board->points == 0)
                boardLoss.add(g);
            board = &g;
        }
        if (!g.start.isValid()) {
            previous = nullptr;
            continue;
        }
        hours[g.start.time().hour()].add(g);
        moments[g.start.time().hour() / 6].add(g);
        weekdays[g.start.date().dayOfWeek() - 1].add(g);
        const bool sameSession = previous && previous->start.secsTo(g.start) < sessionGap;
        rank = sameSession ? rank + 1 : 1;
        ranks[rank == 1 ? 0 : rank <= 3 ? 1 : rank <= 6 ? 2 : 3].add(g);
        if (sameSession && previous->points == 0)
            afterLoss.add(g);
        else if (sameSession && previous->points == 1)
            afterWin.add(g);
        previous = &g;
    }
    // L'historique et les records s'ajoutent à la ligne de chaque cadence.
    for (auto &row : cadenceRows) {
        auto map = row.toMap();
        const auto &t = tracks[map["cadence"].toString()];
        QVariantList months;
        for (auto it = t.months.cbegin(); it != t.months.cend(); ++it)
            months << QVariantMap{{"month", it.key()}, {"rating", it.value()}};
        map["history"] = months.mid(std::max<qsizetype>(0, months.size() - 36));
        map["peak"] = t.peak;
        map["peakDate"] = t.peakDate;
        map["low"] = t.low;
        map["lowDate"] = t.lowDate;
        map["bestStreak"] = t.best;
        // Deux sites dans la même cadence : l'écart entre leurs moyennes récentes, mesuré
        // sur vos propres parties plutôt que par une table de conversion venue d'ailleurs.
        QVariantMap sites;
        for (auto it = t.sites.cbegin(); it != t.sites.cend(); ++it) {
            const auto recent = it.value().mid(std::max<qsizetype>(0, it.value().size() - 20));
            double sum = 0;
            for (int r : recent)
                sum += r;
            sites[it.key()] = qRound(sum / double(recent.size()));
        }
        map["sites"] = sites;
        row = map;
    }
    QVariantList hourRows, dayRows, rankRows, gapRows;
    for (int b = 0; b < 7; ++b) {
        auto row = score(gaps[b]);
        row["from"] = (b - 3) * 100 - 50;
        row["expected"] = gaps[b].games ? QVariant(qRound(100 * expected[b] / gaps[b].games)) : QVariant();
        gapRows << row;
    }
    for (int h = 0; h < 24; ++h)
        hourRows << score(hours[h]);
    for (int d = 0; d < 7; ++d)
        dayRows << score(weekdays[d]);
    for (const auto &r : ranks)
        rankRows << score(r);
    QVariantList momentRows, roundRows;
    for (const auto &m : moments)
        momentRows << score(m);
    for (const auto &r : rounds)
        roundRows << score(r);
    // Les rivaux : au moins trois parties, les plus fréquents d'abord.
    QVariantList rivalRows;
    for (const auto &rival : std::as_const(rivals)) {
        const auto &[wins, draws, losses] = rival.results;
        if (wins + draws + losses >= 3)
            rivalRows << QVariantMap{{"name", rival.name}, {"wins", wins}, {"draws", draws}, {"losses", losses},
                                     {"games", wins + draws + losses},
                                     {"score", qRound(100 * (wins + .5 * draws) / (wins + draws + losses))}};
    }
    std::sort(rivalRows.begin(), rivalRows.end(), [](const QVariant &a, const QVariant &b) {
        const auto x = a.toMap(), y = b.toMap();
        const int more = x["games"].toInt() - y["games"].toInt();
        return more ? more > 0 : x["name"].toString().compare(y["name"].toString(), Qt::CaseInsensitive) < 0;
    });
    // Les titres affrontés, du plus prestigieux au moins, et les titrés les plus joués.
    static const QStringList ranking{"GM", "WGM", "IM", "WIM", "FM", "WFM", "CM", "WCM", "NM", "WNM", "LM"};
    QVariantList titleRows, titledRows, countryRows;
    for (auto it = titles.cbegin(); it != titles.cend(); ++it) {
        auto row = score(*it);
        row["title"] = it.key();
        titleRows << row;
    }
    auto rankOf = [&](const QString &title) {
        const auto i = ranking.indexOf(title);
        return i < 0 ? int(ranking.size()) : int(i);
    };
    std::sort(titleRows.begin(), titleRows.end(), [&](const QVariant &a, const QVariant &b) {
        return rankOf(a.toMap()["title"].toString()) < rankOf(b.toMap()["title"].toString());
    });
    for (auto it = titled.cbegin(); it != titled.cend(); ++it) {
        auto row = score(it->second);
        row["name"] = it.key();
        row["title"] = it->first;
        titledRows << row;
    }
    std::sort(titledRows.begin(), titledRows.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["games"].toInt() > b.toMap()["games"].toInt();
    });
    for (auto it = countries.cbegin(); it != countries.cend(); ++it) {
        auto row = score(*it);
        row["country"] = it.key();
        row["players"] = int(countryPlayers[it.key()].size());
        countryRows << row;
    }
    std::sort(countryRows.begin(), countryRows.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["players"].toInt() > b.toMap()["players"].toInt();
    });
    return {{"titles", titleRows},
            {"titled", titledRows.mid(0, 12)},
            {"countries", countryRows},
            {"habits", QVariantMap{{"hours", hourRows},
                                   {"weekdays", dayRows},
                                   {"gaps", gapRows},
                                   {"sessionRanks", rankRows},
                                   {"moments", momentRows},
                                   {"rounds", roundRows},
                                   {"firstOfDay", score(firstOfDay)},
                                   {"laterOfDay", score(laterOfDay)},
                                   {"afterBoardLoss", score(boardLoss)},
                                   {"afterLoss", score(afterLoss)},
                                   {"afterWin", score(afterWin)},
                                   {"overall", score(overall)}}},
            {"rivals", rivalRows.mid(0, 12)},
            {"bestStreak", bestStreak}};
}
} // namespace

std::vector<LogGame> Database::boardGames(const QStringList &names) const {
    if (names.isEmpty())
        return {};
    QStringList marks;
    for (qsizetype i = 0; i < names.size(); ++i)
        marks << "?";
    // Les parties à la pendule seulement : celles des sites en ligne ont leur propre bilan.
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT id,white,black,result,event,date,white_elo,black_elo,substr(pgn,1,1500) FROM games WHERE "
              "+deleted=0 AND event NOT IN ('','?','Étude Trait64') AND site NOT LIKE '%lichess%' AND site NOT "
              "LIKE '%chess.com%' AND (white COLLATE NOCASE IN (" +
              marks.join(',') + ") OR black COLLATE NOCASE IN (" + marks.join(',') + "))");
    for (int i = 0; i < 2; ++i)
        for (const auto &n : names)
            q.addBindValue(n);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    static const QRegularExpression roundTag(R"re(\[Round "([^"]*)"\])re");
    std::vector<LogGame> games;
    while (q.next()) {
        LogGame g;
        g.id = q.value(0).toLongLong();
        g.white = names.contains(q.value(1).toString(), Qt::CaseInsensitive);
        g.opponent = q.value(g.white ? 2 : 1).toString();
        const auto result = q.value(3).toString();
        g.points = result == "1-0" ? (g.white ? 1 : 0) : result == "0-1" ? (g.white ? 0 : 1) : result == "1/2-1/2" ? .5 : -1;
        g.event = q.value(4).toString();
        g.date = q.value(5).toString();
        g.myElo = q.value(g.white ? 6 : 7).toInt();
        g.opponentElo = q.value(g.white ? 7 : 6).toInt();
        if (const auto round = roundTag.match(q.value(8).toString()).captured(1); round != "?" && round != "-")
            g.round = round;
        const int speed = gameSpeed(g.event, q.value(8).toString());
        g.speed = speed == Rapid ? 1 : speed == Blitz || speed == Bullet ? 2 : 0;
        games.push_back(std::move(g));
    }
    return games;
}

QVariantMap Database::personalStats(const QStringList &names, const QDate &today, const StatsFilter &filter) const {
    QVariantMap out{{"cadences", QVariantList()}, {"openings", QVariantList()}, {"weeks", QVariantList()}};
    if (names.isEmpty())
        return out;
    QStringList marks;
    for (qsizetype i = 0; i < names.size(); ++i)
        marks << "?";
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare(
        "SELECT white,result,eco,date,white_elo,black_elo,substr(pgn,1,1500),black,site,substr(pgn,-160),"
        "white_moves,white_blunders+white_mistakes,black_moves,black_blunders+black_mistakes FROM games "
        "LEFT JOIN game_reviews ON game=id WHERE +deleted=0 AND "
        "(white COLLATE NOCASE IN (" +
        marks.join(',') + ") OR black COLLATE NOCASE IN (" + marks.join(',') + ")) ORDER BY replace(date,'?','0'),id");
    for (int i = 0; i < 2; ++i)
        for (const auto &n : names)
            q.addBindValue(n);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    struct Cadence {
        int games = 0, finished = 0, latest = 0;
        double points = 0;
        QList<int> ratings;
        QString last;
    };
    struct Opening {
        int games = 0, wins = 0, losses = 0, rated = 0;
        double points = 0;
        qint64 opponents = 0;
    };
    QMap<QString, Cadence> cadences;
    QMap<QString, Opening> openings;
    // Par ouverture et par couleur : les points marqués face à ceux que l'écart d'Elo promettait.
    struct Leak {
        int games = 0;
        double points = 0, expected = 0;
    };
    QMap<std::pair<QString, bool>, Leak> leaks;
    QMap<QString, QMap<QString, std::array<int, 3>>> endings; // cadence → fin → gains, nulles, pertes
    const auto since = filter.days > 0 ? today.addDays(-filter.days).toString("yyyy.MM.dd") : QString();
    QMap<int, int> weeks; // semaines écoulées → parties
    std::vector<Played> played;
    const auto flags = playerCountries();
    while (q.next()) {
        const bool white = names.contains(q.value(0).toString(), Qt::CaseInsensitive);
        const auto result = q.value(1).toString();
        const double points = result == "1-0"       ? (white ? 1 : 0)
                              : result == "0-1"     ? (white ? 0 : 1)
                              : result == "1/2-1/2" ? .5
                                                    : -1;
        const auto date = q.value(3).toString();
        const int mine = (white ? q.value(4) : q.value(5)).toInt(),
                  theirs = (white ? q.value(5) : q.value(4)).toInt();
        // Les en-têtes seuls : une balise absente se cherchait jusque dans les coups.
        auto header = q.value(6).toString();
        if (const auto moves = header.indexOf("]\n\n"); moves > 0)
            header.truncate(moves + 2);
        const auto cadence = cadenceOf(header);
        const auto ending = endingOf(header, q.value(9).toString(), result);
        const int gap = mine > 0 && theirs > 0 ? theirs - mine : noGap;
        if ((filter.side && (filter.side > 0) != white) || (!since.isEmpty() && (date < since || date.startsWith(u'?'))) ||
            (!filter.cadence.isEmpty() && filter.cadence != cadence) ||
            (!filter.ending.isEmpty() && filter.ending != ending) ||
            (!filter.strength.isEmpty() &&
             (gap == noGap || filter.strength != (gap > 100 ? "stronger" : gap < -100 ? "weaker" : "equal"))))
            continue;
        if (points >= 0)
            ++endings[cadence][ending][points == 1 ? 0 : points == 0 ? 2 : 1];
        auto &c = cadences[cadence];
        const auto opponent = (white ? q.value(7) : q.value(0)).toString();
        // Le titre se lit dans le PGN (Lichess, TWIC) ; un compte BOT n'est pas un titre.
        auto title = tag(header, white ? "BlackTitle" : "WhiteTitle").toUpper();
        if (title == "BOT" || title == "-")
            title.clear();
        // Le pays : la fédération inscrite au PGN, sinon celui que le site indique pour le compte.
        auto country = tag(header, white ? "BlackFed" : "WhiteFed").toUpper();
        if (country.isEmpty())
            country = flags.value(opponent.toLower());
        const auto platform = platformOf(q.value(8).toString() + tag(header, "Site"));
        // « 5 », « 5.2 » : la ronde est le premier nombre. Une année ou un numéro de partie n'en est pas une.
        const int round = platform.isEmpty() ? tag(header, "Round").section('.', 0, 0).toInt() : 0;
        played.push_back({cadence, date, opponent, platform, startOf(header, date), points, mine, gap, title,
                          isoCountry(country), q.value(white ? 10 : 12).toInt(), q.value(white ? 11 : 13).toInt(),
                          round > 0 && round < 30 ? round : 0, tag(header, "Event")});
        ++c.games;
        if (points >= 0)
            ++c.finished, c.points += points;
        if (mine > 0) {
            c.ratings << mine;
            c.latest = mine;
            c.last = date;
        }
        if (const auto eco = q.value(2).toString().left(3); !eco.isEmpty() && points >= 0) {
            auto &o = openings[eco];
            ++o.games;
            o.points += points;
            o.wins += points == 1;
            o.losses += points == 0;
            auto &leak = leaks[{eco, white}];
            ++leak.games;
            leak.points += points;
            leak.expected += gap == noGap ? .5 : 1 / (1 + std::pow(10., std::clamp(gap, -400, 400) / 400.));
            if (theirs > 0)
                ++o.rated, o.opponents += theirs;
        }
        const auto day = dayOf(date);
        if (day.isValid()) {
            const int ago = int(day.daysTo(today) / 7);
            if (ago >= 0 && ago < 12)
                ++weeks[ago];
        }
    }
    static const QStringList order{"bullet", "blitz", "rapid", "classical", "correspondence"};
    QVariantList cadenceRows;
    for (const auto &name : order) {
        if (!cadences.contains(name))
            continue;
        const auto &c = cadences[name];
        // La force du moment : la moyenne de ses vingt derniers classements inscrits.
        const auto recent = c.ratings.mid(std::max<qsizetype>(0, c.ratings.size() - 20));
        double sum = 0;
        for (int r : recent)
            sum += r;
        cadenceRows << QVariantMap{{"cadence", name},
                                   {"games", c.games},
                                   {"score", c.finished ? qRound(100 * c.points / c.finished) : -1},
                                   {"rating", c.latest},
                                   {"recent", recent.isEmpty() ? 0 : qRound(sum / double(recent.size()))},
                                   {"date", c.last}};
    }
    QVariantList openingRows;
    for (auto it = openings.cbegin(); it != openings.cend(); ++it) {
        if (it->games < 3)
            continue;
        QVariant performance;
        if (it->rated == it->games)
            performance = qRound(double(it->opponents) / it->rated) + ratingDifference(it->points, it->games);
        openingRows << QVariantMap{{"eco", it.key()},
                                   {"games", it->games},
                                   {"score", qRound(100 * it->points / it->games)},
                                   {"performance", performance}};
    }
    std::sort(openingRows.begin(), openingRows.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["games"].toInt() > b.toMap()["games"].toInt();
    });
    QVariantList leakRows;
    for (auto it = leaks.cbegin(); it != leaks.cend(); ++it)
        if (const double lost = it->expected - it->points; it->games >= 5 && lost >= 1)
            leakRows << QVariantMap{{"eco", it.key().first}, {"white", it.key().second}, {"games", it->games},
                                    {"score", qRound(100 * it->points / it->games)}, {"lost", qRound(10 * lost) / 10.}};
    std::sort(leakRows.begin(), leakRows.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["lost"].toDouble() > b.toMap()["lost"].toDouble();
    });
    QVariantList endingRows;
    for (const auto &name : order) {
        if (!endings.contains(name))
            continue;
        QVariantMap kinds;
        for (auto it = endings[name].cbegin(); it != endings[name].cend(); ++it)
            kinds[it.key()] = QVariantList{it.value()[0], it.value()[1], it.value()[2]};
        endingRows << QVariantMap{{"cadence", name}, {"kinds", kinds}};
    }
    QVariantList weekRows;
    for (int w = 11; w >= 0; --w)
        weekRows << QVariantMap{{"weeksAgo", w}, {"games", weeks.value(w)}};
    out.insert(timeline(played, cadenceRows));
    out["cadences"] = cadenceRows;
    out["openings"] = openingRows.mid(0, 30);
    out["leaks"] = leakRows.mid(0, 6);
    out["endings"] = endingRows;
    out["weeks"] = weekRows;
    return out;
}
} // namespace t64

namespace t64 {
QVariantMap Database::clockReport(const QStringList &names, int budget) {
    if (names.isEmpty())
        return {};
    QStringList marks;
    for (qsizetype i = 0; i < names.size(); ++i)
        marks << "?";
    const auto in = " COLLATE NOCASE IN (" + marks.join(',') + ")";
    const auto bind = [&](QSqlQuery &q, int times) {
        for (int i = 0; i < times; ++i)
            for (const auto &n : names)
                q.addBindValue(n);
    };
    // Les parties pas encore lues : une fois chacune, pendule ou non, les récentes d'abord.
    QSqlQuery pending(db_);
    pending.setForwardOnly(true);
    pending.prepare("SELECT id,pgn FROM games WHERE id IN (SELECT id FROM games g WHERE +deleted=0 AND (white" + in +
                    " OR black" + in + ") AND NOT EXISTS(SELECT 1 FROM clock_stats c WHERE c.game=g.id) "
                    "ORDER BY date DESC LIMIT ?)");
    bind(pending, 2);
    pending.addBindValue(budget);
    if (!pending.exec())
        throw std::runtime_error(pending.lastError().text().toStdString());
    QList<QPair<qint64, std::array<ClockUse, 2>>> read;
    while (pending.next()) {
        std::array<ClockUse, 2> use{};
        try {
            if (const auto games = parsePgn(pending.value(1).toString().toStdString()); !games.empty())
                use = clockUse(games.front());
        } catch (const std::exception &) {
            // Une partie illisible compte sans pendule : elle n'est pas relue à chaque fois.
        }
        read.append({pending.value(0).toLongLong(), use});
    }
    pending.finish();
    if (!read.isEmpty()) {
        lockFor("clock_stats");
        try {
            QSqlQuery insert(db_);
            insert.prepare("INSERT OR REPLACE INTO clock_stats VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?)");
            for (const auto &[game, use] : read)
                for (int side = 0; side < 2; ++side) {
                    const auto &u = use[size_t(side)];
                    for (const QVariant &value :
                         {QVariant(game), QVariant(side), QVariant(u.start), QVariant(u.spent[0]), QVariant(u.spent[1]),
                          QVariant(u.spent[2]), QVariant(u.moves[0]), QVariant(u.moves[1]), QVariant(u.moves[2]),
                          QVariant(u.zeitnot), QVariant(u.flagged), QVariant(u.longThinks), QVariant(u.longest)})
                        insert.addBindValue(value);
                    if (!insert.exec())
                        throw std::runtime_error(insert.lastError().text().toStdString());
                }
            sql("RELEASE clock_stats");
        } catch (...) {
            sql("ROLLBACK TO clock_stats");
            sql("RELEASE clock_stats");
            throw;
        }
    }
    // La cadence est celle des cartes et des filtres : la première pendule lue ne la donne pas,
    // Chess.com écrit 2:59,9 après le premier coup d'une partie en trois minutes.
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT substr(g.pgn,1,1500),c.spent0,c.spent1,c.spent2,c.moves0,c.moves1,c.moves2,c.zeitnot,c.flagged,"
              "c.long_thinks,c.longest,g.result=(CASE c.side WHEN 0 THEN '0-1' ELSE '1-0' END) "
              "FROM clock_stats c JOIN games g ON g.id=c.game WHERE +g.deleted=0 AND c.start>0 AND "
              "c.side=CASE WHEN g.white" + in + " THEN 0 ELSE 1 END AND (g.white" + in + " OR g.black" + in + ")");
    bind(q, 3);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    struct Clocked {
        int games = 0, zeitnot = 0, flagged = 0, longThinks = 0, losses = 0;
        double spent[3]{}, longest = 0;
        int moves[3]{};
    };
    QHash<QString, Clocked> speeds;
    int clocked = 0;
    while (q.next()) {
        auto header = q.value(0).toString();
        if (const auto moves = header.indexOf("]\n\n"); moves > 0)
            header.truncate(moves + 2);
        auto &s = speeds[cadenceOf(header)];
        ++clocked, ++s.games;
        for (int p = 0; p < 3; ++p) {
            s.spent[p] += q.value(1 + p).toDouble();
            s.moves[p] += q.value(4 + p).toInt();
        }
        s.zeitnot += q.value(7).toInt();
        s.flagged += q.value(8).toInt();
        s.longThinks += q.value(9).toInt();
        s.longest = std::max(s.longest, q.value(10).toDouble());
        s.losses += q.value(11).toInt();
    }
    QVariantList cadences;
    for (const auto *key : {"bullet", "blitz", "rapid", "classical"}) {
        const auto s = speeds.value(key);
        if (s.games < 3) // trop peu pour dire quoi que ce soit
            continue;
        const double total = s.spent[0] + s.spent[1] + s.spent[2];
        QVariantList perMove, share;
        for (int p = 0; p < 3; ++p) {
            perMove << (s.moves[p] > 0 ? QVariant(std::round(10 * s.spent[p] / s.moves[p]) / 10) : QVariant());
            share << (total > 0 ? int(std::lround(100 * s.spent[p] / total)) : 0);
        }
        cadences << QVariantMap{{"cadence", key},
                                {"games", s.games},
                                {"perMove", perMove},
                                {"share", share},
                                {"zeitnot", int(std::lround(100. * s.zeitnot / s.games))},
                                {"flagged", s.flagged},
                                {"flaggedShare", s.losses > 0 ? int(std::lround(100. * s.flagged / s.losses)) : 0},
                                {"longThinks", std::round(10. * s.longThinks / s.games) / 10},
                                {"longest", int(std::lround(s.longest))}};
    }
    return {{"games", clocked}, {"cadences", cadences}};
}

QVariantList Database::weeklyProgress(const QStringList &names, const QDate &today, int weeks) {
    weeks = std::clamp(weeks, 1, 52);
    const auto first = today.addDays(1 - today.dayOfWeek()).addDays(-7 * (weeks - 1));
    struct Week {
        int games = 0, finished = 0, reviewed = 0, blunders = 0, clocked = 0, zeitnot = 0, puzzles = 0;
        double points = 0, accuracy = 0;
        int rated = 0;
    };
    QVector<Week> rows(weeks);
    const auto bucket = [&](const QString &date) {
        const auto day = QDate::fromString(date.left(10).replace('.', '-'), "yyyy-MM-dd");
        const auto offset = day.isValid() ? first.daysTo(day) : -1;
        return offset < 0 || offset >= 7 * weeks ? -1 : int(offset / 7);
    };
    if (!names.isEmpty()) {
        clockReport(names, 500); // la pendule des parties récentes, si elle n'est pas encore lue
        QStringList marks;
        for (qsizetype i = 0; i < names.size(); ++i)
            marks << "?";
        const auto in = " COLLATE NOCASE IN (" + marks.join(',') + ")";
        QSqlQuery q(db_);
        q.setForwardOnly(true);
        // Le côté du joueur décide de tout : score, précision, gaffes, pendule.
        q.prepare("SELECT g.date,g.result,CASE WHEN g.white" + in + " THEN 0 ELSE 1 END side,"
                  "CASE WHEN g.white" + in + " THEN r.white_all ELSE r.black_all END,"
                  "CASE WHEN g.white" + in + " THEN r.white_blunders ELSE r.black_blunders END,r.game,"
                  "(SELECT c.start>0 FROM clock_stats c WHERE c.game=g.id AND c.side=CASE WHEN g.white" + in +
                  " THEN 0 ELSE 1 END),(SELECT c.zeitnot FROM clock_stats c WHERE c.game=g.id AND "
                  "c.side=CASE WHEN g.white" + in + " THEN 0 ELSE 1 END) "
                  "FROM games g LEFT JOIN game_reviews r ON r.game=g.id WHERE +g.deleted=0 AND (g.white" + in +
                  " OR g.black" + in + ") AND g.date>=?");
        for (int i = 0; i < 7; ++i)
            for (const auto &n : names)
                q.addBindValue(n);
        q.addBindValue(first.toString("yyyy.MM.dd"));
        if (!q.exec())
            throw std::runtime_error(q.lastError().text().toStdString());
        while (q.next()) {
            const int at = bucket(q.value(0).toString());
            if (at < 0)
                continue;
            auto &w = rows[at];
            ++w.games;
            const auto result = q.value(1).toString();
            const bool white = q.value(2).toInt() == 0;
            if (result == "1-0" || result == "0-1" || result == "1/2-1/2") {
                ++w.finished;
                w.points += result == "1/2-1/2" ? .5 : (result == "1-0") == white ? 1 : 0;
            }
            if (!q.value(5).isNull()) {
                ++w.reviewed;
                w.blunders += q.value(4).toInt();
                if (!q.value(3).isNull()) {
                    w.accuracy += q.value(3).toDouble();
                    ++w.rated;
                }
            }
            if (q.value(6).toBool()) {
                ++w.clocked;
                w.zeitnot += q.value(7).toInt();
            }
        }
    }
    // Les exercices ne sont pas rangés par joueur : ce sont ceux de cette bibliothèque.
    QSqlQuery puzzles(db_);
    puzzles.setForwardOnly(true);
    puzzles.prepare("SELECT at FROM puzzle_attempts WHERE success=1 AND at>=?");
    puzzles.addBindValue(first.toString("yyyy-MM-dd"));
    if (!puzzles.exec())
        throw std::runtime_error(puzzles.lastError().text().toStdString());
    while (puzzles.next())
        if (const int at = bucket(puzzles.value(0).toString()); at >= 0)
            ++rows[at].puzzles;
    QVariantList out;
    const auto ratio = [](double part, int whole, double scale) {
        return whole > 0 ? QVariant(std::round(10 * scale * part / whole) / 10) : QVariant();
    };
    for (int i = 0; i < weeks; ++i) {
        const auto &w = rows[i];
        out << QVariantMap{{"start", first.addDays(7 * i).toString(Qt::ISODate)},
                           {"games", w.games},
                           {"score", ratio(w.points, w.finished, 100)},
                           {"accuracy", ratio(w.accuracy, w.rated, 1)},
                           {"blunders", ratio(w.blunders, w.reviewed, 1)},
                           {"zeitnot", ratio(w.zeitnot, w.clocked, 100)},
                           {"puzzles", w.puzzles}};
    }
    return out;
}
QList<QPair<QString, bool>> Database::playerPgns(const QStringList &names, int limit) const {
    QList<QPair<QString, bool>> out;
    if (names.isEmpty())
        return out;
    const auto marks = QStringList(names.size(), "?").join(',');
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT pgn, white COLLATE NOCASE IN (" + marks + ") FROM games WHERE +deleted=0 AND (white COLLATE NOCASE IN (" +
              marks + ") OR black COLLATE NOCASE IN (" + marks + ")) ORDER BY date DESC, id DESC LIMIT ?");
    for (int i = 0; i < 3; ++i)
        for (const auto &n : names)
            q.addBindValue(n);
    q.addBindValue(limit);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    while (q.next())
        out.append({q.value(0).toString(), q.value(1).toBool()});
    return out;
}

QStringList Database::samplePgns(int limit) const {
    // Un pas régulier dans les identifiants plutôt qu'un tri au hasard : pas de parcours
    // complet de la table, et le même échantillon d'une fois sur l'autre.
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT pgn FROM games WHERE deleted=0 AND id % MAX(1, (SELECT COUNT(*) FROM games) / ?) = 0 LIMIT ?");
    q.addBindValue(std::max(1, limit));
    q.addBindValue(limit);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    QStringList out;
    while (q.next())
        out << q.value(0).toString();
    return out;
}
QStringList Database::recentPgns(int count) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT pgn FROM games WHERE deleted=0 ORDER BY id DESC LIMIT ?");
    q.addBindValue(count);
    run(q);
    QStringList out;
    while (q.next())
        out << q.value(0).toString();
    return out;
}
QStringList Database::randomPgns(int count, int plies) const {
    QSqlQuery bounds(db_);
    if (!bounds.exec("SELECT (SELECT MIN(id) FROM games),(SELECT MAX(id) FROM games)") || !bounds.next() || bounds.value(0).isNull())
        return {};
    const qint64 first = bounds.value(0).toLongLong(), span = bounds.value(1).toLongLong() - first + 1;
    QSqlQuery q(db_);
    q.prepare("SELECT id,pgn FROM games WHERE id>=? AND deleted=0 AND length(pgn)>? LIMIT 1");
    QStringList out;
    QSet<qint64> seen;
    for (int attempt = 0; attempt < 4 * count && out.size() < count; ++attempt) {
        q.addBindValue(first + QRandomGenerator::global()->bounded(span));
        q.addBindValue(plies * 4); // un demi-coup occupe au moins quatre signes : un tri rapide
        if (!q.exec())
            throw std::runtime_error(q.lastError().text().toStdString());
        if (q.next() && !seen.contains(q.value(0).toLongLong())) {
            seen << q.value(0).toLongLong();
            out << q.value(1).toString();
        }
    }
    return out;
}
qint64 Database::randomRatedGame() const {
    QSqlQuery bounds(db_);
    if (!bounds.exec("SELECT (SELECT MIN(id) FROM games),(SELECT MAX(id) FROM games)") || !bounds.next() || bounds.value(0).isNull())
        return 0;
    const qint64 first = bounds.value(0).toLongLong(), span = bounds.value(1).toLongLong() - first + 1;
    QSqlQuery q(db_);
    // D'un point au hasard, puis du début si la fin de la base n'a rien donné.
    // La fenêtre borne la recherche : une base entière sans Elo ne se parcourt pas à chaque question.
    q.prepare("SELECT id FROM games WHERE id BETWEEN ? AND ?+50000 AND deleted=0 AND white_elo>0 AND black_elo>0 AND plies>=40 LIMIT 1");
    for (const qint64 from : {first + QRandomGenerator::global()->bounded(span), first}) {
        q.addBindValue(from);
        q.addBindValue(from);
        run(q);
        if (q.next())
            return q.value(0).toLongLong();
    }
    return 0;
}
qint64 Database::gameOfDay(const QDate &day) const {
    QSqlQuery bounds(db_);
    if (!bounds.exec("SELECT (SELECT MIN(id) FROM games),(SELECT MAX(id) FROM games)") || !bounds.next() || bounds.value(0).isNull())
        return 0;
    const qint64 first = bounds.value(0).toLongLong(), span = bounds.value(1).toLongLong() - first + 1;
    // Un grand multiplicateur impair disperse les jours voisins dans toute la base.
    const qint64 start = first + qint64(quint64(day.toJulianDay()) * 2654435761ULL % quint64(span));
    QSqlQuery q(db_);
    q.prepare("SELECT id FROM (SELECT id,white_elo+black_elo AS level FROM games WHERE id BETWEEN ? AND ?+20000 AND deleted=0 AND "
              "plies BETWEEN 36 AND 110 AND result IN('1-0','0-1') LIMIT 200) ORDER BY level DESC,id LIMIT 1");
    for (const qint64 from : {start, first}) {
        q.addBindValue(from);
        q.addBindValue(from);
        run(q);
        if (q.next())
            return q.value(0).toLongLong();
    }
    return 0;
}
QHash<QString, int> Database::activityByDay(const QDate &first) const {
    // Les dates sont gardées en temps universel : la borne prend un jour de marge, et chaque
    // ligne est rangée à sa date locale.
    QHash<QString, int> days;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    for (const char *source : {"SELECT date(at,'localtime') AS day,COUNT(*) FROM puzzle_attempts WHERE at>=? GROUP BY day",
                               "SELECT date(reviewed,'localtime') AS day,COUNT(*) FROM review_log WHERE reviewed>=? GROUP BY day",
                               "SELECT date(reviewed,'localtime') AS day,COUNT(*) FROM repertoire_reviews WHERE reviewed>=? GROUP BY day",
                               "SELECT date(reviewed,'localtime') AS day,COUNT(*) FROM game_reviews WHERE reviewed>=? GROUP BY day"}) {
        q.prepare(source);
        q.addBindValue(first.addDays(-1).toString(Qt::ISODate));
        run(q);
        while (q.next())
            days[q.value(0).toString()] += q.value(1).toInt();
    }
    return days;
}
int Database::reviewedGames() const {
    QSqlQuery q(db_);
    q.prepare("SELECT COUNT(*) FROM game_reviews");
    run(q);
    return q.next() ? q.value(0).toInt() : 0;
}
void Database::scanGames(const QStringList &names, const std::function<bool(const ScannedGame &)> &visit) const {
    const QString columns = "SELECT id,pgn,white,black,result,white_elo+black_elo FROM games WHERE +deleted=0 AND length(pgn)>120";
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    const auto walk = [&] {
        if (!q.exec())
            throw std::runtime_error(q.lastError().text().toStdString());
        while (q.next())
            if (!visit({q.value(0).toLongLong(), q.value(1).toString(), q.value(2).toString(), q.value(3).toString(),
                        q.value(4).toString(), q.value(5).toInt()}))
                return false;
        return true;
    };
    if (!names.isEmpty()) {
        const auto marks = QStringList(names.size(), "?").join(',');
        q.prepare(columns + " AND (white COLLATE NOCASE IN (" + marks + ") OR black COLLATE NOCASE IN (" + marks +
                  ")) ORDER BY id DESC");
        for (int i = 0; i < 2; ++i)
            for (const auto &name : names)
                q.addBindValue(name);
        walk();
        return;
    }
    QSqlQuery last(db_);
    if (!last.exec("SELECT MAX(id) FROM games") || !last.next())
        return;
    const auto start = QRandomGenerator::global()->bounded(std::max<qint64>(1, last.value(0).toLongLong()));
    for (const char *half : {" AND id>=? ORDER BY id", " AND id<? ORDER BY id DESC"}) {
        q.prepare(columns + half);
        q.addBindValue(start);
        if (!walk())
            return;
    }
}
QList<qint64> Database::gameIdsAfter(qint64 after, const QStringList &names, int limit) const {
    const auto marks = QStringList(names.size(), "?").join(',');
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT id FROM games WHERE +deleted=0 AND id>?" +
              (names.isEmpty() ? QString() : " AND (white COLLATE NOCASE IN (" + marks + ") OR black COLLATE NOCASE IN (" + marks + "))") +
              " ORDER BY id LIMIT ?");
    q.addBindValue(after);
    for (int i = 0; i < (names.isEmpty() ? 0 : 2); ++i)
        for (const auto &n : names)
            q.addBindValue(n);
    q.addBindValue(limit);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    QList<qint64> out;
    while (q.next())
        out << q.value(0).toLongLong();
    return out;
}

// Une question libre : deux critères croisés. Chaque critère range la partie sous une valeur
// simple, que l'écran traduit ; une partie dont on ne sait rien pour l'un des deux est écartée.
QVariantMap Database::crossStats(const QStringList &names, const QString &rows, const QString &columns,
                                 const StatsFilter &filter) const {
    static const QStringList known{"colour", "speed", "opening", "strength", "year", "month", "weekday", "hour", "length", "ending"};
    if (!known.contains(rows) || (!columns.isEmpty() && !known.contains(columns)))
        throw std::invalid_argument("Critère inconnu.");
    if (names.isEmpty())
        return {};
    const auto marks = QStringList(names.size(), "?").join(',');
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT white,result,eco,date,white_elo,black_elo,substr(pgn,1,1500),plies,substr(pgn,-160),white_all,black_all "
              "FROM games LEFT JOIN game_reviews ON game=id WHERE +deleted=0 AND result IN('1-0','0-1','1/2-1/2') AND "
              "(white COLLATE NOCASE IN (" + marks + ") OR black COLLATE NOCASE IN (" + marks + "))");
    for (int i = 0; i < 2; ++i)
        for (const auto &name : names)
            q.addBindValue(name);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    struct Cell {
        int games = 0, reviewed = 0;
        double points = 0, accuracy = 0;
        std::vector<RatedGame> against;
    };
    QMap<QString, QMap<QString, Cell>> cells;
    QMap<QString, int> rowGames, columnGames;
    const auto since = filter.days > 0 ? QDate::currentDate().addDays(-filter.days).toString("yyyy.MM.dd") : QString();
    while (q.next()) {
        const bool white = names.contains(q.value(0).toString(), Qt::CaseInsensitive);
        const auto result = q.value(1).toString(), date = q.value(3).toString();
        auto header = q.value(6).toString();
        if (const auto moves = header.indexOf("]\n\n"); moves > 0)
            header.truncate(moves + 2);
        const int mine = q.value(white ? 4 : 5).toInt(), theirs = q.value(white ? 5 : 4).toInt();
        const int gap = mine > 0 && theirs > 0 ? theirs - mine : noGap;
        const QString strength = gap == noGap ? "" : gap > 100 ? "stronger" : gap < -100 ? "weaker" : "equal";
        if ((filter.side && (filter.side > 0) != white) || (!since.isEmpty() && (date < since || date.startsWith(u'?'))) ||
            (!filter.cadence.isEmpty() && filter.cadence != cadenceOf(header)) ||
            (!filter.ending.isEmpty() && filter.ending != endingOf(header, q.value(8).toString(), result)) ||
            (!filter.strength.isEmpty() && filter.strength != strength))
            continue;
        const auto value = [&](const QString &what) -> QString {
            if (what == "colour")
                return white ? "white" : "black";
            if (what == "speed")
                return cadenceOf(header);
            if (what == "opening")
                return q.value(2).toString().left(3);
            if (what == "strength")
                return strength;
            if (what == "year" || what == "month") {
                const auto day = dayOf(date);
                return !day.isValid() ? date.left(4).contains('?') || what == "month" ? QString() : date.left(4)
                       : what == "year" ? date.left(4) : date.mid(5, 2);
            }
            if (what == "weekday") {
                const auto day = dayOf(date);
                return day.isValid() ? QString::number(day.dayOfWeek()) : QString();
            }
            if (what == "hour") {
                // Par tranches de trois heures : une ligne par heure serait illisible.
                const auto start = startOf(header, date);
                return start.isValid() ? QString("%1").arg(start.time().hour() / 3 * 3, 2, 10, QChar('0')) : QString();
            }
            if (what == "length") {
                const int moves = (q.value(7).toInt() + 1) / 2;
                return moves <= 0 ? QString() : moves <= 20 ? "020" : moves <= 40 ? "040" : moves <= 60 ? "060" : "061";
            }
            return endingOf(header, q.value(8).toString(), result);
        };
        const auto row = value(rows), column = columns.isEmpty() ? QString("all") : value(columns);
        if (row.isEmpty() || column.isEmpty())
            continue;
        auto &cell = cells[row][column];
        const double points = result == "1/2-1/2" ? .5 : (result == "1-0") == white ? 1 : 0;
        ++cell.games;
        ++rowGames[row];
        ++columnGames[column];
        cell.points += points;
        if (theirs > 0)
            cell.against.push_back({theirs, points, {}, {}});
        if (const auto accuracy = q.value(white ? 9 : 10); !accuracy.isNull()) {
            cell.accuracy += accuracy.toDouble();
            ++cell.reviewed;
        }
    }
    // Les ouvertures par nombre de parties, le reste dans son ordre naturel.
    const auto ordered = [](const QMap<QString, int> &games, const QString &what, int most) {
        auto keys = games.keys();
        if (what == "opening")
            std::stable_sort(keys.begin(), keys.end(), [&](const QString &a, const QString &b) { return games[a] > games[b]; });
        else if (what == "speed" || what == "strength") {
            static const QStringList order{"bullet", "blitz", "rapid", "classical", "correspondence", "weaker", "equal", "stronger"};
            std::sort(keys.begin(), keys.end(), [](const QString &a, const QString &b) { return order.indexOf(a) < order.indexOf(b); });
        }
        return keys.mid(what == "year" ? std::max<qsizetype>(0, keys.size() - most) : 0, most);
    };
    const auto down = ordered(rowGames, rows, 40), across = ordered(columnGames, columns, 12);
    QVariantList table;
    for (const auto &row : down) {
        QVariantList line;
        for (const auto &column : across) {
            const auto &cell = cells[row][column];
            const auto played = performance(cell.against);
            line << QVariantMap{{"games", cell.games},
                                {"score", cell.games ? 100 * cell.points / cell.games : 0},
                                {"performance", played.games >= 5 ? played.rating : 0},
                                {"accuracy", cell.reviewed ? cell.accuracy / cell.reviewed : -1}};
        }
        table << QVariant(line);
    }
    return {{"rows", down}, {"columns", across}, {"cells", table}};
}

// Les parties à montrer. Chaque raison se vérifie sur l'échiquier ou dans le bilan ; son poids
// n'est qu'un ordre de lecture.
QVariantList Database::interestingGames(const QStringList &names, int most) const {
    const auto marks = QStringList(names.size(), "?").join(',');
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT g.id,g.white,g.black,g.date,g.result,g.plies,g.white_elo,g.black_elo,r.white_all,r.black_all,"
              "pw.chances,pb.chances,lw.chances,lb.chances,substr(g.pgn,-160) FROM game_reviews r JOIN games g ON g.id=r.game "
              "LEFT JOIN review_peaks pw ON pw.game=g.id AND pw.side=0 AND pw.ply>=0 LEFT JOIN review_peaks pb ON pb.game=g.id AND pb.side=1 AND pb.ply>=0 "
              "LEFT JOIN review_lows lw ON lw.game=g.id AND lw.side=0 AND lw.ply>=0 LEFT JOIN review_lows lb ON lb.game=g.id AND lb.side=1 AND lb.ply>=0 "
              "WHERE g.deleted=0 AND g.plies>=20" +
              (names.isEmpty() ? QString() : " AND (g.white COLLATE NOCASE IN (" + marks + ") OR g.black COLLATE NOCASE IN (" + marks + "))"));
    for (int i = 0; i < (names.isEmpty() ? 0 : 2); ++i)
        for (const auto &name : names)
            q.addBindValue(name);
    if (!q.exec())
        throw std::runtime_error(q.lastError().text().toStdString());
    struct Found {
        int interest = 0;
        QVariantMap row;
        QStringList reasons;
    };
    std::vector<Found> games;
    static const QRegularExpression mate("[a-h1-8QRBN]#");
    while (q.next()) {
        const auto result = q.value(4).toString();
        const int winner = result == "1-0" ? 0 : result == "0-1" ? 1 : -1, plies = q.value(5).toInt();
        Found game;
        const auto add = [&](int weight, const char *reason) {
            game.interest += weight;
            game.reasons << reason;
        };
        if (!q.value(10).isNull() && !q.value(11).isNull())
            add(25, "swing"); // chacun a été gagnant
        if (winner >= 0 && !q.value(12 + winner).isNull() && q.value(12 + winner).toDouble() <= 15)
            add(25, "comeback");
        if (!q.value(8).isNull() && !q.value(9).isNull() && std::min(q.value(8).toDouble(), q.value(9).toDouble()) >= 90 && plies >= 50)
            add(20, "precise");
        const int white = q.value(6).toInt(), black = q.value(7).toInt();
        if (winner >= 0 && white > 0 && black > 0 && (winner ? white - black : black - white) >= 200)
            add(15, "upset");
        if (winner >= 0 && q.value(14).toString().contains(mate))
            add(10, "mate");
        if (plies >= 160)
            add(10, "long");
        if (winner >= 0 && plies <= 50)
            add(5, "short");
        game.row = {{"id", q.value(0)}, {"white", q.value(1)}, {"black", q.value(2)}, {"date", q.value(3)}, {"result", result}};
        games.push_back(std::move(game));
    }
    const auto sorted = [&] {
        std::stable_sort(games.begin(), games.end(), [](const Found &a, const Found &b) {
            return a.interest != b.interest ? a.interest > b.interest : a.row["date"].toString() > b.row["date"].toString();
        });
    };
    sorted();
    // Sacrifices, sous-promotions et finales rares demandent de rejouer les coups : seulement
    // pour celles que le bilan a déjà mises en avant.
    if (games.size() > 400)
        games.resize(400);
    q.prepare("SELECT uci FROM positions WHERE game_id=? ORDER BY ply");
    for (auto &game : games) {
        q.bindValue(0, game.row["id"]);
        q.exec();
        chess::Board board;
        const auto result = game.row["result"].toString();
        int given = 0;
        bool under = false, rare = false;
        while (q.next()) {
            const auto uci = q.value(0).toString().toStdString();
            const auto move = uci.empty() ? chess::Move(chess::Move::NO_MOVE) : chess::uci::uciToMove(board, uci);
            if (move == chess::Move::NO_MOVE)
                continue;
            const bool won = result == (board.sideToMove() == chess::Color::WHITE ? "1-0" : "0-1");
            if (won)
                given = std::max(given, offeredMaterial(board, move));
            under = under || (move.typeOf() == chess::Move::PROMOTION && move.promotionType() != chess::PieceType::QUEEN);
            board.makeMove(move);
            if (!rare && board.occ().count() <= 5) {
                const auto count = [&](chess::PieceType type) { return board.pieces(type).count(); };
                rare = count(chess::PieceType::PAWN) == 0 &&
                       (count(chess::PieceType::BISHOP) + count(chess::PieceType::KNIGHT) >= 2 ||
                        (count(chess::PieceType::QUEEN) == 1 && count(chess::PieceType::ROOK) >= 1));
            }
        }
        if (given >= 3) {
            game.interest += 30;
            game.reasons.prepend("sacrifice");
        }
        if (under) {
            game.interest += 15;
            game.reasons << "underpromotion";
        }
        if (rare) {
            game.interest += 15;
            game.reasons << "ending";
        }
    }
    sorted();
    QVariantList out;
    for (const auto &game : games) {
        if (int(out.size()) >= most || !game.interest)
            break;
        auto row = game.row;
        row["interest"] = std::min(100, game.interest);
        row["reasons"] = game.reasons;
        out << row;
    }
    return out;
}
} // namespace t64

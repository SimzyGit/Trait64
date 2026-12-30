// SPDX-License-Identifier: AGPL-3.0-or-later
// Préparer un adversaire : ses parties rassemblées sous une base à son nom, son arbre de
// coups par couleur, et les ouvertures où il marque peu.
#include "database.h"
#include "names.h"
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace t64 {
namespace {
void need(bool ok, const QString &message) {
    if (!ok)
        throw std::runtime_error(message.toStdString());
}
QString marks(qsizetype count) {
    QStringList list;
    for (qsizetype i = 0; i < count; ++i)
        list << "?";
    return list.join(',');
}
// Les points du joueur dans une partie, -1 si elle n'est pas finie.
double pointsFor(const QString &result, bool white) {
    if (result == "1-0")
        return white ? 1 : 0;
    if (result == "0-1")
        return white ? 0 : 1;
    return result == "1/2-1/2" ? .5 : -1;
}
} // namespace

int Database::recentElo(const QStringList &names) const {
    int elo = 0;
    QString latest;
    for (const auto *side : {"white", "black"}) {
        QSqlQuery q(db_);
        q.prepare(QString("SELECT %1_elo,date FROM games WHERE deleted=0 AND %1=? AND %1_elo>0 "
                          "ORDER BY date DESC LIMIT 1").arg(QLatin1String(side)));
        for (const auto &name : names) {
            q.bindValue(0, name);
            need(q.exec(), q.lastError().text());
            if (q.next() && (elo == 0 || q.value(1).toString() > latest)) {
                elo = q.value(0).toInt();
                latest = q.value(1).toString();
            }
        }
    }
    return elo;
}
qint64 Database::lastGameId() const {
    QSqlQuery q(db_);
    need(q.exec("SELECT max(id) FROM games"), q.lastError().text());
    return q.next() ? q.value(0).toLongLong() : 0;
}
QVariantList Database::gamesSince(const QVariantList &players) const {
    struct Followed {
        QVariantMap row;
        QString key;
        qint64 since;
        int fresh = 0;
        QSet<QString> spellings;
    };
    std::vector<Followed> followed;
    qint64 oldest = std::numeric_limits<qint64>::max();
    for (const auto &value : players) {
        const auto row = value.toMap();
        // Un pseudo se compare tel quel ; un nom, à ses autres graphies.
        const auto name = row["name"].toString();
        followed.push_back({row, row["site"].toString().isEmpty() ? nameKey(name, true) : name.toLower(),
                            row["since"].toLongLong(), 0, {}});
        oldest = std::min(oldest, followed.back().since);
    }
    if (followed.empty())
        return {};
    // Quelques milliers de noms reviennent sans cesse : à qui ils appartiennent n'est cherché
    // qu'une fois.
    QHash<QString, std::vector<int>> owners;
    const auto ownersOf = [&](const QString &name) -> const std::vector<int> & {
        if (const auto known = owners.constFind(name); known != owners.cend())
            return *known;
        std::vector<int> found;
        const auto key = nameKey(name, true), plain = name.toLower();
        for (int i = 0; i < int(followed.size()); ++i)
            if (followed[i].key == (followed[i].row["site"].toString().isEmpty() ? key : plain))
                found.push_back(i);
        return *owners.insert(name, std::move(found));
    };
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT id,white,black FROM games WHERE id>? AND deleted=0");
    q.addBindValue(oldest);
    need(q.exec(), q.lastError().text());
    while (q.next()) {
        const auto id = q.value(0).toLongLong();
        for (const int side : {1, 2}) {
            const auto name = q.value(side).toString();
            for (const int i : ownersOf(name))
                if (id > followed[i].since) {
                    ++followed[i].fresh;
                    followed[i].spellings << name;
                }
        }
    }
    QVariantList rows;
    for (auto &one : followed) {
        one.row["fresh"] = one.fresh;
        one.row["spellings"] = QStringList(one.spellings.begin(), one.spellings.end());
        rows << one.row;
    }
    return rows;
}
QStringList Database::playerSpellings(const QString &name) const {
    // Les graphies d'un même joueur dans la bibliothèque : « Carlsen, Magnus », « Carlsen,M. »,
    // « Magnus Carlsen ». On part du nom de famille, puis la clé de nom tranche.
    const auto key = nameKey(name, true);
    if (key.isEmpty())
        return {};
    const auto surname = key.section('|', 0, 0);
    QSqlQuery q(db_);
    q.prepare(
        "SELECT name FROM player_counts WHERE games>0 AND name LIKE ? ORDER BY name");
    q.addBindValue("%" + surname + "%");
    need(q.exec(), q.lastError().text());
    QStringList out{name};
    while (q.next()) {
        const auto found = q.value(0).toString();
        if (!out.contains(found, Qt::CaseInsensitive) && nameKey(found, true) == key)
            out << found;
    }
    return out;
}

qint64 Database::collectPlayerGames(const QVariantMap &source, const QStringList &names) {
    const auto id = registerSource(source);
    need(id > 0, "Base de préparation impossible à créer.");
    if (names.isEmpty())
        return id;
    QSqlQuery q(db_);
    q.prepare("SELECT id FROM games WHERE +deleted=0 AND (white COLLATE NOCASE IN (" + marks(names.size()) +
              ") OR black COLLATE NOCASE IN (" + marks(names.size()) + "))");
    for (int i = 0; i < 2; ++i)
        for (const auto &n : names)
            q.addBindValue(n);
    need(q.exec(), q.lastError().text());
    QList<qint64> games;
    while (q.next())
        games << q.value(0).toLongLong();
    q.finish();
    lockFor("collect_player");
    try {
        for (auto game : games)
            linkSource(id, game);
        sql("RELEASE collect_player");
    } catch (...) {
        sql("ROLLBACK TO collect_player");
        sql("RELEASE collect_player");
        throw;
    }
    return id;
}

int Database::recentRating(const QStringList &names, int games) const {
    if (names.isEmpty())
        return 0;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    const auto in = " COLLATE NOCASE IN (" + marks(names.size()) + ")";
    // AVG porte sur toute la sous-requête : on borne d'abord aux dernières parties classées.
    q.prepare("SELECT AVG(elo) FROM (SELECT elo FROM (SELECT CASE WHEN white" + in +
              " THEN white_elo ELSE black_elo END elo,date,id FROM games WHERE +deleted=0 AND (white" + in +
              " OR black" + in + ")) WHERE elo>0 ORDER BY date DESC,id DESC LIMIT ?)");
    for (int i = 0; i < 3; ++i)
        for (const auto &n : names)
            q.addBindValue(n);
    q.addBindValue(games);
    need(q.exec(), q.lastError().text());
    return q.next() ? int(std::lround(q.value(0).toDouble())) : 0;
}

QVariantList Database::filteredTree(const QString &fen, const TreeFilter &filter) const {
    QString where = " WHERE p.key=? AND p.uci<>'' AND g.deleted=0";
    const bool byPlayer = !filter.names.isEmpty();
    if (byPlayer) {
        const auto one = [&](const char *column) {
            return QString("g.%1 COLLATE NOCASE IN (%2)").arg(column, marks(filter.names.size()));
        };
        where += " AND (" + (filter.side > 0   ? one("white")
                             : filter.side < 0 ? one("black")
                                               : one("white") + " OR " + one("black")) + ")";
    }
    if (filter.eloMin > 0 || filter.eloMax > 0)
        where += " AND g.white_elo>0 AND g.black_elo>0 AND (g.white_elo+g.black_elo)/2 BETWEEN ? AND ?";
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare(QString("SELECT uci,MIN(san),COUNT(*),SUM(result='1-0'),SUM(result='1/2-1/2'),SUM(result='0-1') FROM "
                      "(SELECT p.uci,p.san,g.result FROM ") +
              (byPlayer ? "games g CROSS JOIN positions p ON p.game_id=g.id" : "positions p CROSS JOIN games g ON g.id=p.game_id") +
              where + " LIMIT ?) GROUP BY uci ORDER BY 3 DESC");
    q.addBindValue(hashKey(fen.toStdString()));
    for (int i = 0; i < (filter.side || !byPlayer ? 1 : 2); ++i)
        for (const auto &name : filter.names)
            q.addBindValue(name);
    if (filter.eloMin > 0 || filter.eloMax > 0) {
        q.addBindValue(filter.eloMin);
        q.addBindValue(filter.eloMax > 0 ? filter.eloMax : 4000);
    }
    q.addBindValue(filter.sample);
    need(q.exec(), q.lastError().text());
    QVariantList moves;
    while (q.next())
        moves << QVariantMap{{"uci", q.value(0)},   {"san", q.value(1)},  {"count", q.value(2)},
                             {"white", q.value(3)}, {"draw", q.value(4)}, {"black", q.value(5)}};
    return moves;
}
QVariantMap Database::opponentTree(const QStringList &names, bool white, const QStringList &path) const {
    Game game;
    int node = 0;
    for (const auto &uci : path)
        node = game.play(node, uci.toStdString());
    const auto key = nodeKey(game.nodes[node]);
    QVariantMap out{
        {"fen", QString::fromStdString(game.nodes[node].fen)}, {"moves", QVariantList()}, {"games", 0}};
    if (names.isEmpty())
        return out;
    const QString column = white ? "g.white" : "g.black";
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    // Au début de la partie, toute la base passe par cette position : on part alors des parties
    // du joueur. Plus loin, c'est la position qui est rare.
    QSqlQuery common(db_);
    common.prepare("SELECT COALESCE(SUM(count),0) FROM opening_stats WHERE key=?");
    common.addBindValue(key);
    need(common.exec() && common.next(), common.lastError().text());
    const bool byPlayer = common.value(0).toLongLong() > 5000;
    q.prepare(
        "SELECT p.game_id,p.uci,p.san,g.result,g.date FROM " +
        QString(byPlayer ? "games g CROSS JOIN positions p ON p.game_id=g.id" : "positions p CROSS JOIN games g ON g.id=p.game_id") + " WHERE "
        "p.key=? AND g.deleted=0 AND " +
        column + " COLLATE NOCASE IN (" + marks(names.size()) + ") ORDER BY p.game_id,p.ply");
    q.addBindValue(key);
    for (const auto &n : names)
        q.addBindValue(n);
    need(q.exec(), q.lastError().text());
    struct Move {
        QString san, last;
        int games = 0, finished = 0;
        double points = 0;
    };
    QHash<QString, Move> moves;
    qint64 previous = -1;
    int games = 0, finished = 0;
    double points = 0;
    while (q.next()) {
        const auto id = q.value(0).toLongLong();
        if (id == previous) // une partie qui repasse par la position ne compte qu'une fois
            continue;
        previous = id;
        const double p = pointsFor(q.value(3).toString(), white);
        const auto date = q.value(4).toString();
        ++games;
        if (p >= 0)
            ++finished, points += p;
        const auto uci = q.value(1).toString();
        if (uci.isEmpty())
            continue;
        auto &move = moves[uci];
        move.san = q.value(2).toString();
        ++move.games;
        if (p >= 0)
            ++move.finished, move.points += p;
        if (!date.contains('?') && date > move.last)
            move.last = date;
    }
    QVariantList list;
    for (auto it = moves.cbegin(); it != moves.cend(); ++it)
        list << QVariantMap{{"uci", it.key()},
                            {"san", it->san},
                            {"games", it->games},
                            {"share", games ? qRound(100.0 * it->games / games) : 0},
                            {"score", it->finished ? qRound(100 * it->points / it->finished) : -1},
                            {"last", it->last}};
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["games"].toInt() > b.toMap()["games"].toInt();
    });
    out["moves"] = list;
    out["games"] = games;
    out["score"] = finished ? qRound(100 * points / finished) : -1;
    // C'est à lui de jouer quand le camp au trait est sa couleur.
    out["hisTurn"] = (game.nodes[node].fen.find(" w ") != std::string::npos) == white;
    return out;
}

QVariantList Database::opponentWeaknesses(const QStringList &names, int minimum) const {
    if (names.isEmpty())
        return {};
    QSqlQuery q(db_);
    q.prepare(
        "SELECT white,result,eco FROM games WHERE deleted=0 AND eco<>'' AND (white COLLATE NOCASE IN (" +
        marks(names.size()) + ") OR black COLLATE NOCASE IN (" + marks(names.size()) + "))");
    for (int i = 0; i < 2; ++i)
        for (const auto &n : names)
            q.addBindValue(n);
    need(q.exec(), q.lastError().text());
    struct Tally {
        int games = 0;
        double points = 0;
    };
    QMap<QPair<bool, QString>, Tally> tallies;
    while (q.next()) {
        const bool white = names.contains(q.value(0).toString(), Qt::CaseInsensitive);
        const double p = pointsFor(q.value(1).toString(), white);
        if (p < 0)
            continue;
        auto &t = tallies[{white, q.value(2).toString().left(3)}];
        ++t.games;
        t.points += p;
    }
    // Ce qu'on observe, rien d'autre : une ouverture jouée au moins `minimum` fois où il
    // marque moins de 40 %, la plus faible d'abord.
    QVariantList out;
    for (auto it = tallies.cbegin(); it != tallies.cend(); ++it) {
        const int score = qRound(100 * it->points / it->games);
        if (it->games >= minimum && score < 40)
            out << QVariantMap{
                {"white", it.key().first}, {"eco", it.key().second}, {"games", it->games}, {"score", score}};
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) {
        const auto x = a.toMap(), y = b.toMap();
        return x["score"].toInt() != y["score"].toInt() ? x["score"].toInt() < y["score"].toInt()
                                                        : x["games"].toInt() > y["games"].toInt();
    });
    return out;
}
QVariantList Database::openingLines(const QStringList &names, const QString &eco, int maxPlies) const {
    if (names.isEmpty() || eco.trimmed().isEmpty())
        return {};
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT p.game_id,p.san,g.white COLLATE NOCASE IN (" + marks(names.size()) +
              "),g.result FROM positions p JOIN games g ON g.id=p.game_id WHERE g.deleted=0 AND g.eco LIKE ? AND "
              "(g.white COLLATE NOCASE IN (" + marks(names.size()) + ") OR g.black COLLATE NOCASE IN (" +
              marks(names.size()) + ")) AND p.ply<? AND p.san IS NOT NULL ORDER BY p.game_id,p.ply");
    for (const auto &n : names)
        q.addBindValue(n);
    q.addBindValue(eco.trimmed().left(3) + '%');
    for (int i = 0; i < 2; ++i)
        for (const auto &n : names)
            q.addBindValue(n);
    q.addBindValue(std::clamp(maxPlies, 2, 40));
    need(q.exec(), q.lastError().text());
    // Un arbre des coups par couleur : chaque nœud compte ses parties et leurs points.
    struct LineNode {
        QMap<QString, int> children;
        int games = 0, finished = 0;
        double points = 0;
        qint64 example = 0;
        int depth = 0;
    };
    std::vector<LineNode> tree(2); // 0 : avec les Blancs, 1 : avec les Noirs
    int totals[2] = {0, 0};
    qint64 game = -1;
    int at = 0;
    double points = -1;
    auto count = [&](int node) {
        auto &n = tree[node];
        ++n.games;
        if (points >= 0)
            ++n.finished, n.points += points;
        if (!n.example)
            n.example = game;
    };
    while (q.next()) {
        if (const auto id = q.value(0).toLongLong(); id != game) {
            game = id;
            const bool white = q.value(2).toBool();
            points = pointsFor(q.value(3).toString(), white);
            at = white ? 0 : 1;
            ++totals[at];
            count(at);
        }
        const auto san = q.value(1).toString();
        auto it = tree[at].children.find(san);
        int next;
        if (it == tree[at].children.end()) {
            next = int(tree.size());
            const int depth = tree[at].depth + 1;
            tree[at].children.insert(san, next);
            tree.push_back({});
            tree.back().depth = depth;
        } else
            next = *it;
        at = next;
        count(at);
    }
    // Une ligne s'arrête où ses parties se dispersent : au dernier nœud que partagent au
    // moins 8 % des parties de cette couleur (et deux parties au moins).
    QVariantList lines;
    for (int side = 0; side < 2; ++side) {
        const int floor = std::max(2, int(std::ceil(totals[side] * 0.08)));
        std::function<void(int, QStringList &)> walk = [&](int node, QStringList &path) {
            bool deeper = false;
            for (auto it = tree[node].children.cbegin(); it != tree[node].children.cend(); ++it)
                if (tree[*it].games >= floor) {
                    deeper = true;
                    path << it.key();
                    walk(*it, path);
                    path.removeLast();
                }
            const auto &n = tree[node];
            if (deeper || path.isEmpty())
                return;
            lines << QVariantMap{{"white", side == 0},
                                 {"moves", path},
                                 {"games", n.games},
                                 {"share", qRound(100.0 * n.games / totals[side])},
                                 {"score", n.finished ? qRound(100 * n.points / n.finished) : -1},
                                 {"example", n.example},
                                 {"ply", n.depth}};
        };
        QStringList path;
        walk(side, path);
    }
    std::sort(lines.begin(), lines.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["games"].toInt() > b.toMap()["games"].toInt();
    });
    return lines.mid(0, 12);
}
} // namespace t64

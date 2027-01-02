// SPDX-License-Identifier: AGPL-3.0-or-later
// Organiser un répertoire : ses lignes de la plus fréquente à la plus rare, les ordres de coups
// qui y ramènent par surprise, un second choix pour les positions qui comptent, et ce qui y a
// changé jour après jour.
#include "database.h"
#include "require.h"
#include "writing.h"
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>
#include <functional>

namespace t64 {
namespace {
QStringList sansOf(const QString &root, const QStringList &line) {
    QStringList sans;
    auto board = checkedBoard(root.toStdString());
    for (const auto &uci : line) {
        const auto move = chess::uci::uciToMove(board, uci.toStdString());
        if (move == chess::Move::NO_MOVE)
            break;
        sans << QString::fromStdString(chess::uci::moveToSan(board, move));
        board.makeMove(move);
    }
    return sans;
}
constexpr int mostLines = 1500;
} // namespace

QVariantMap Database::repertoirePlan(qint64 id) const {
    const auto graph = repertoireGraph(id);
    QSqlQuery stats(db_), q(db_);
    QHash<QString, std::pair<bool, int>> memory; // clé → à revoir, rappels manqués
    q.prepare("SELECT key,due<=date('now','localtime'),reviews-successes FROM repertoire_positions WHERE repertoire=?");
    q.addBindValue(id);
    run(q);
    while (q.next())
        memory[q.value(0).toString()] = {q.value(1).toBool(), q.value(2).toInt()};
    stats.prepare("SELECT uci,count FROM opening_stats WHERE key=? AND count>0");
    struct Line {
        double chance;
        QStringList moves;
        QString leaf;
        int due = 0, missed = 0;
        bool reserve = false;
    };
    std::vector<Line> lines;
    bool cut = false;
    // Chaque ligne une fois : une position déjà vue par un autre ordre ne se déplie pas de nouveau.
    QSet<QString> seen;
    std::function<void(const QString &, Line)> walk = [&](const QString &key, Line line) {
        const auto at = graph.positions.constFind(key);
        if (at == graph.positions.cend() || cut)
            return;
        const bool mine = at->whiteToMove == graph.white;
        if (mine && !at->moves.empty()) {
            const auto [due, missed] = memory.value(key);
            line.due += due;
            line.missed += missed;
        }
        line.leaf = key;
        if (at->moves.empty() || seen.contains(key) || line.moves.size() > 120) {
            if (!line.moves.isEmpty())
                lines.push_back(std::move(line));
            cut = lines.size() >= mostLines;
            return;
        }
        seen << key;
        QHash<QString, int> counts;
        double total = 0;
        if (!mine) {
            stats.bindValue(0, hashKey(at->fen.toStdString()));
            run(stats);
            while (stats.next())
                total += counts[stats.value(0).toString()] = stats.value(1).toInt();
        }
        bool first = true;
        for (const auto &[uci, target] : at->moves) {
            auto next = line;
            next.moves << uci;
            if (mine)
                next.reserve = next.reserve || !first; // un second choix ne se joue pas d'ordinaire
            else
                next.chance *= total >= 5 ? counts.value(uci) / total : 1. / double(at->moves.size());
            walk(target, std::move(next));
            first = false;
        }
    };
    walk(graph.root, {1, {}, {}});
    std::stable_sort(lines.begin(), lines.end(), [](const Line &a, const Line &b) {
        return a.reserve != b.reserve ? b.reserve : a.chance > b.chance;
    });
    const auto root = graph.positions.value(graph.root).fen;
    QVariantList rows;
    for (const auto &line : lines)
        rows << QVariantMap{{"sans", sansOf(root, line.moves)}, {"moves", line.moves}, {"fen", graph.positions.value(line.leaf).fen},
                            {"chance", line.chance}, {"due", line.due}, {"missed", line.missed}, {"reserve", line.reserve}};
    return {{"root", root}, {"lines", rows}, {"cut", cut}, {"gaps", repertoireGaps(id)}, {"coverage", repertoireCoverage(id).covered}};
}

// Une position préparée que les parties atteignent par un coup absent du répertoire : l'adversaire
// (ou soi-même) y vient par un autre chemin, sans que l'entraînement l'ait montré.
QVariantList Database::moveOrders(qint64 id, int most) const {
    const auto graph = repertoireGraph(id);
    const auto reach = repertoireReach(graph, {});
    QSet<QPair<qint64, QString>> known;
    QHash<QString, qint64> hashes;
    for (auto at = graph.positions.cbegin(); at != graph.positions.cend(); ++at) {
        hashes[at.key()] = hashKey(at->fen.toStdString());
        for (const auto &[uci, target] : at->moves)
            known.insert({hashes[at.key()], uci});
    }
    std::vector<std::pair<double, QString>> wanted;
    for (auto at = graph.positions.cbegin(); at != graph.positions.cend(); ++at)
        if (at->whiteToMove == graph.white && !at->moves.empty() && at.key() != graph.root && reach.value(at.key()) >= .002)
            wanted.emplace_back(reach.value(at.key()), at.key());
    std::sort(wanted.rbegin(), wanted.rend());
    if (wanted.size() > 400)
        wanted.resize(400);
    QSqlQuery q(db_), path(db_);
    q.setForwardOnly(true);
    // Trois mille parties suffisent à dire par où l'on passe ; au-delà, une position du deuxième
    // coup ferait relire toute la bibliothèque.
    q.prepare("SELECT o.key,o.uci,COUNT(*),MAX(o.game_id),MAX(o.ply) FROM (SELECT game_id,ply FROM positions WHERE key=? AND ply>1 LIMIT 3000) p "
              "JOIN positions o ON o.game_id=p.game_id AND o.ply=p.ply-1 GROUP BY o.key,o.uci HAVING COUNT(*)>1");
    path.prepare("SELECT uci FROM positions WHERE game_id=? AND ply<=? ORDER BY ply");
    struct Order {
        double weight;
        QVariantMap row;
    };
    std::vector<Order> orders;
    const auto root = graph.positions.value(graph.root).fen;
    for (const auto &[chance, key] : wanted) {
        q.bindValue(0, hashes[key]);
        run(q);
        struct Way {
            int count;
            qint64 game;
            int ply;
        };
        std::vector<Way> strange;
        int total = 0;
        while (q.next()) {
            const int count = q.value(2).toInt();
            total += count;
            if (!known.contains({q.value(0).toLongLong(), q.value(1).toString()}))
                strange.push_back({count, q.value(3).toLongLong(), q.value(4).toInt()});
        }
        for (const auto &way : strange) {
            if (50 * way.count < total)
                continue;
            path.bindValue(0, way.game);
            path.bindValue(1, way.ply);
            run(path);
            QStringList line;
            while (path.next())
                line << path.value(0).toString();
            const auto sans = sansOf(root, line);
            if (line.isEmpty() || sans.size() != line.size())
                continue; // une partie partie d'une autre position
            orders.push_back({chance * way.count / total, {{"fen", graph.positions.value(key).fen}, {"count", way.count}, {"total", total},
                                                           {"moves", line}, {"sans", sans}, {"game", way.game}}});
        }
    }
    std::stable_sort(orders.begin(), orders.end(), [](const Order &a, const Order &b) { return a.weight > b.weight; });
    QVariantList rows;
    for (size_t i = 0; i < orders.size() && int(i) < most; ++i)
        rows << orders[i].row;
    return rows;
}

// Le chemin le plus court de la racine à chaque position : clé → (clé d'avant, coup).
namespace {
QStringList pathTo(const Database::RepertoireGraph &graph, const QString &wanted) {
    QHash<QString, std::pair<QString, QString>> from;
    QStringList queue{graph.root};
    for (qsizetype i = 0; i < queue.size() && !from.contains(wanted); ++i) {
        const auto key = queue[i]; // une copie : la liste grandit pendant la boucle
        for (const auto &[uci, target] : graph.positions.value(key).moves)
            if (target != graph.root && !from.contains(target)) {
                from[target] = {key, uci};
                queue << target;
            }
    }
    QStringList line;
    for (auto key = wanted; key != graph.root; key = from[key].first) {
        if (!from.contains(key))
            return {};
        line.prepend(from[key].second);
    }
    return line;
}
constexpr int occasions = 5; // passages dans la position avant de dire qu'un coup ne vient jamais
} // namespace

// Les réponses préparées que ses propres adversaires n'ont jamais jouées, alors qu'ils en ont eu
// l'occasion : ce sont des révisions sans usage.
QVariantList Database::neverMet(qint64 id, const QStringList &names, int most) const {
    if (names.isEmpty())
        return {};
    const auto graph = repertoireGraph(id);
    QHash<qint64, QHash<QString, int>> met;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare(QString("SELECT p.key,p.uci,COUNT(DISTINCT g.id) FROM games g CROSS JOIN positions p ON p.game_id=g.id WHERE g.deleted=0 AND %1 COLLATE "
                      "NOCASE IN (%2) AND p.ply<60 AND (p.ply&1)=%3 AND p.uci<>'' GROUP BY p.key,p.uci")
                  .arg(graph.white ? "g.white" : "g.black", QStringList(names.size(), "?").join(','))
                  .arg(graph.white ? 1 : 0));
    for (const auto &name : names)
        q.addBindValue(name);
    run(q);
    while (q.next())
        met[q.value(0).toLongLong()][q.value(1).toString()] = q.value(2).toInt();
    if (met.isEmpty())
        return {};
    // Ce que l'on cesserait de réviser : ses propres positions sous ce coup.
    const auto cards = [&](const QString &start) {
        QSet<QString> seen{start};
        QStringList queue{start};
        int count = 0;
        for (qsizetype i = 0; i < queue.size(); ++i) {
            const auto at = graph.positions.value(queue[i]);
            count += at.whiteToMove == graph.white && !at.moves.empty();
            for (const auto &[uci, target] : at.moves)
                if (!seen.contains(target)) {
                    seen << target;
                    queue << target;
                }
        }
        return count;
    };
    QSqlQuery stats(db_);
    stats.prepare("SELECT uci,count FROM opening_stats WHERE key=? AND count>0");
    struct Row {
        double weight;
        QVariantMap row;
    };
    std::vector<Row> found;
    for (auto at = graph.positions.cbegin(); at != graph.positions.cend(); ++at) {
        if (at->whiteToMove == graph.white || at->moves.empty())
            continue;
        const auto hash = hashKey(at->fen.toStdString());
        const auto mine = met.value(hash);
        int times = 0;
        for (const int count : mine)
            times += count;
        if (times < occasions)
            continue;
        QHash<QString, int> library;
        int total = 0;
        stats.bindValue(0, hash);
        run(stats);
        while (stats.next())
            total += library[stats.value(0).toString()] = stats.value(1).toInt();
        for (const auto &[uci, target] : at->moves) {
            if (mine.contains(uci))
                continue;
            const int saved = cards(target);
            if (!saved)
                continue;
            const double share = total ? double(library.value(uci)) / total : 0;
            // Beaucoup d'occasions, beaucoup de cartes, et un coup rare partout : à alléger d'abord.
            found.push_back({saved * times * (1 - share), {{"fen", at->fen}, {"uci", uci}, {"occasions", times}, {"cards", saved},
                                                          {"count", library.value(uci)}, {"total", total}, {"key", at.key()}}});
        }
    }
    std::stable_sort(found.begin(), found.end(), [](const Row &a, const Row &b) { return a.weight > b.weight; });
    const auto root = graph.positions.value(graph.root).fen;
    QVariantList rows;
    for (size_t i = 0; i < found.size() && int(i) < most; ++i) {
        auto row = found[i].row;
        const auto sans = sansOf(root, pathTo(graph, row.take("key").toString()) << row["uci"].toString());
        row["sans"] = sans;
        row["san"] = sans.value(sans.size() - 1);
        rows << row;
    }
    return rows;
}

// Le coup et ses suites quittent le répertoire pour un autre, du même nom « de côté » : rien
// n'est perdu, et « Comparer » les ramène d'un clic.
int Database::setAside(qint64 id, const QString &fen, const QString &uci, const QString &name) {
    const auto mine = repertoire(id);
    const auto graph = repertoireGraph(id);
    const auto at = QString::fromStdString(positionKey(fen.toStdString()));
    const auto moves = graph.positions.value(at).moves;
    const auto wanted = std::find_if(moves.begin(), moves.end(), [&](const auto &move) { return move.first == uci; });
    require(wanted != moves.end(), "Ce coup n’est plus dans le répertoire.");
    Game line(mine["root"].toString().toStdString(), mine["chess960"].toBool());
    int node = 0;
    const auto path = pathTo(graph, at) << uci;
    for (const auto &move : path)
        node = line.play(node, move.toStdString());
    lockFor("set_aside");
    try {
        qint64 aside = 0;
        for (const auto &value : repertoires())
            if (const auto one = value.toMap(); one["name"] == name && one["white"] == mine["white"] && one["chess960"] == mine["chess960"])
                aside = one["id"].toLongLong();
        if (!aside)
            aside = createRepertoire(name, mine["white"].toBool(), line);
        else
            addToRepertoire(aside, line);
        borrowMoves(aside, id, QString::fromStdString(line.nodes[size_t(node)].fen));
        const int before = int(graph.positions.size());
        removeRepertoireMove(id, fen, uci);
        const int gone = before - int(repertoireGraph(id).positions.size());
        sql("RELEASE set_aside");
        return gone;
    } catch (...) {
        sql("ROLLBACK TO set_aside");
        sql("RELEASE set_aside");
        throw;
    }
}

// Un second choix pour chaque position qui revient souvent : celui déjà préparé, sinon le coup
// qui marque le mieux dans la bibliothèque après le sien.
QVariantList Database::backupMoves(qint64 id, int most) const {
    const auto graph = repertoireGraph(id);
    const auto reach = repertoireReach(graph, {});
    std::vector<std::pair<double, QString>> wanted;
    for (auto at = graph.positions.cbegin(); at != graph.positions.cend(); ++at)
        if (at->whiteToMove == graph.white && !at->moves.empty() && reach.value(at.key()) >= .01)
            wanted.emplace_back(reach.value(at.key()), at.key());
    std::sort(wanted.rbegin(), wanted.rend());
    QSqlQuery q(db_);
    q.prepare("SELECT uci,san,count,white,draw,black FROM opening_stats WHERE key=? AND count>0 ORDER BY count DESC");
    QVariantList rows;
    for (const auto &[chance, key] : wanted) {
        if (rows.size() >= most)
            break;
        const auto &at = graph.positions[key];
        const auto board = checkedBoard(at.fen.toStdString());
        const auto describe = [&](const QString &uci) {
            return QVariantMap{{"uci", uci}, {"san", QString::fromStdString(chess::uci::moveToSan(board, chess::uci::uciToMove(board, uci.toStdString())))}};
        };
        auto main = describe(at.moves.front().first), second = at.moves.size() > 1 ? describe(at.moves[1].first) : QVariantMap();
        const bool ready = !second.isEmpty();
        q.bindValue(0, hashKey(at.fen.toStdString()));
        run(q);
        double best = -1;
        while (q.next()) {
            const auto uci = q.value(0).toString();
            const double games = q.value(3).toInt() + q.value(4).toInt() + q.value(5).toInt();
            if (games < 1)
                continue;
            const double points = q.value(graph.white ? 3 : 5).toInt() + q.value(4).toInt() / 2.;
            const QVariantMap numbers{{"uci", uci}, {"san", q.value(1)}, {"games", int(games)}, {"score", qRound(100 * points / games)}};
            if (uci == main["uci"])
                main = numbers;
            else if (ready ? uci == second["uci"] : games >= 10) {
                // Peu de parties : le score est ramené vers 50 %, pour qu'un coup joué dix fois ne passe pas devant tous.
                const double value = (points + 10) / (games + 20);
                if (ready || value > best)
                    second = numbers, best = value;
            }
        }
        if (!second.isEmpty())
            rows << QVariantMap{{"fen", at.fen}, {"chance", chance}, {"main", main}, {"second", second}, {"ready", ready}};
    }
    return rows;
}

// Reprend d'un autre répertoire ses coups dans cette position, avec toutes leurs suites.
int Database::borrowMoves(qint64 into, qint64 from, const QString &fen) {
    const auto mine = repertoire(into), theirs = repertoire(from);
    require(into != from && mine["white"] == theirs["white"] && mine["chess960"] == theirs["chess960"],
            "Choisissez deux répertoires de la même couleur.");
    const auto key = QString::fromStdString(positionKey(fen.toStdString()));
    lockFor("borrow_moves");
    try {
        QSqlQuery q(db_);
        q.prepare("SELECT 1 FROM repertoire_positions WHERE repertoire=? AND key=?");
        q.addBindValue(into);
        q.addBindValue(key);
        run(q);
        require(q.next(), "Cette position n’est pas dans le répertoire.");
        q.finish();
        const QString below = "WITH RECURSIVE below(key) AS (SELECT :key UNION SELECT m.target FROM repertoire_moves m JOIN below b ON m.key=b.key WHERE m.repertoire=:from) ";
        q.prepare(below + "INSERT OR IGNORE INTO repertoire_positions(repertoire,key,fen,white) "
                          "SELECT :into,p.key,p.fen,p.white FROM repertoire_positions p WHERE p.repertoire=:from AND p.key IN (SELECT key FROM below)");
        const auto bind = [&] {
            q.bindValue(":key", key);
            q.bindValue(":from", from);
            q.bindValue(":into", into);
        };
        bind();
        run(q);
        // Les siens d'abord : ce qu'on emprunte passe après, sans changer le coup principal.
        q.prepare(below + "INSERT OR IGNORE INTO repertoire_moves(repertoire,key,uci,target,san,note,nags,priority,model) "
                          "SELECT :into,m.key,m.uci,m.target,m.san,m.note,m.nags,m.priority+COALESCE((SELECT MAX(o.priority)+1 FROM repertoire_moves o "
                          "WHERE o.repertoire=:into AND o.key=m.key),0),m.model FROM repertoire_moves m WHERE m.repertoire=:from AND m.key IN (SELECT key FROM below)");
        bind();
        run(q);
        const int added = q.numRowsAffected();
        if (added > 0)
            logRepertoire(into, 1, added, fen, {});
        sql("RELEASE borrow_moves");
        return added;
    } catch (...) {
        sql("ROLLBACK TO borrow_moves");
        sql("RELEASE borrow_moves");
        throw;
    }
}

void Database::logRepertoire(qint64 id, int kind, int count, const QString &fen, const QString &san) {
    QSqlQuery q(db_);
    q.prepare("INSERT INTO repertoire_log(repertoire,kind,count,fen,san) VALUES(?,?,?,?,?)");
    for (const auto &value : QVariantList{id, kind, count, filled(fen), filled(san)})
        q.addBindValue(value);
    run(q);
}

QVariantList Database::repertoireHistory(qint64 id, int days) const {
    QSqlQuery q(db_);
    q.prepare("SELECT day,kind,count,fen,san FROM repertoire_log WHERE repertoire=? AND day>=date('now','localtime',?) ORDER BY id DESC LIMIT 5000");
    q.addBindValue(id);
    q.addBindValue(QString("-%1 days").arg(std::max(1, days)));
    run(q);
    QVariantList out;
    QVariantMap day;
    QVariantList changes;
    const auto close = [&] {
        if (day.isEmpty())
            return;
        day["changes"] = changes;
        out << day;
        changes.clear();
    };
    while (q.next()) {
        const auto date = q.value(0).toString();
        if (day.value("day") != date) {
            close();
            day = {{"day", date}, {"added", 0}, {"removed", 0}, {"changed", 0}};
        }
        const int kind = q.value(1).toInt(), count = q.value(2).toInt();
        const char *name = kind > 0 ? "added" : kind < 0 ? "removed" : "changed";
        day[name] = day[name].toInt() + count;
        if (changes.size() < 40 && !q.value(4).toString().isEmpty())
            changes << QVariantMap{{"kind", kind}, {"fen", q.value(3)}, {"san", q.value(4)}};
    }
    close();
    return out;
}

// Ce qu'ont joué les joueurs forts depuis cette position : à chaque coup, le plus fréquent.
QVariantList Database::strongLine(const QString &fen, int elo, int plies) const {
    QVariantList line;
    TreeFilter filter;
    filter.eloMin = elo;
    auto board = checkedBoard(fen.toStdString());
    for (int i = 0; i < plies; ++i) {
        const auto moves = filteredTree(QString::fromStdString(board.getFen()), filter);
        if (moves.isEmpty())
            break;
        auto move = moves.first().toMap();
        int total = 0;
        for (const auto &other : moves)
            total += other.toMap()["count"].toInt();
        if (i && total < 2)
            break; // une seule partie : ce n'est plus une habitude
        const auto played = chess::uci::uciToMove(board, move["uci"].toString().toStdString());
        if (played == chess::Move::NO_MOVE)
            break;
        move["total"] = total;
        line << move;
        board.makeMove(played);
    }
    return line;
}
} // namespace t64

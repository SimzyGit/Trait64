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

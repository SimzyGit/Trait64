// SPDX-License-Identifier: AGPL-3.0-or-later
// L'examen d'un répertoire : les lignes oubliées, celles que le moteur réfute, celles que
// personne ne joue et les réponses qui manquent, en une seule liste, la plus coûteuse d'abord.
// Et, contre un adversaire donné, les positions que l'on a le plus de chances de voir.
#include "accuracy.h"
#include "database.h"
#include "require.h"
#include "writing.h"
#include <QDate>
#include <QSet>
#include <QSqlQuery>
#include <algorithm>
#include <functional>

namespace t64 {
namespace {
constexpr double refuted = .08; // chances de gain perdues sur le meilleur coup
constexpr double changed = .05; // et d'une version du moteur à l'autre
constexpr int commonPosition = 40; // parties avant de dire qu'un coup ne se joue pas
double winChance(double pawns) { return winPercent(100 * pawns) / 100; }
} // namespace

void Database::keepVerdict(qint64 repertoire, const Verdict &v) {
    QSqlQuery q(db_);
    // L'avis d'un autre moteur devient l'avis précédent ; une seconde lecture du même le remplace.
    q.prepare("INSERT INTO repertoire_verdicts(repertoire,key,uci,engine,score,best,best_san,checked) "
              "VALUES(?,?,?,?,?,?,?,date('now','localtime')) ON CONFLICT(repertoire,key,uci) DO UPDATE SET "
              "old_score=CASE WHEN engine<>excluded.engine THEN score ELSE old_score END,"
              "old_engine=CASE WHEN engine<>excluded.engine THEN engine ELSE old_engine END,"
              "engine=excluded.engine,score=excluded.score,best=excluded.best,best_san=excluded.best_san,checked=excluded.checked");
    for (const auto &value : QVariantList{repertoire, v.key, v.uci, v.engine, v.score, v.best, v.bestSan})
        q.addBindValue(value);
    run(q);
}

// Les coups à soi que ce moteur n'a pas encore jugés, les plus probables d'abord.
std::vector<Database::Verdict> Database::unjudgedMoves(qint64 repertoire, const QString &engine) const {
    QSqlQuery q(db_);
    q.prepare("SELECT key,uci FROM repertoire_verdicts WHERE repertoire=? AND engine=?");
    q.addBindValue(repertoire);
    q.addBindValue(engine);
    run(q);
    QSet<QString> judged;
    while (q.next())
        judged << q.value(0).toString() + '|' + q.value(1).toString();
    const auto graph = repertoireGraph(repertoire);
    const auto reach = repertoireReach(graph, {});
    std::vector<Verdict> moves;
    for (auto at = graph.positions.cbegin(); at != graph.positions.cend(); ++at)
        if (at->whiteToMove == graph.white)
            for (const auto &[uci, target] : at->moves)
                if (!judged.contains(at.key() + '|' + uci)) {
                    Verdict move;
                    move.key = at.key();
                    move.fen = at->fen;
                    move.uci = uci;
                    moves.push_back(std::move(move));
                }
    std::sort(moves.begin(), moves.end(), [&](const Verdict &a, const Verdict &b) {
        return std::make_tuple(-reach.value(a.key), a.key, a.uci) < std::make_tuple(-reach.value(b.key), b.key, b.uci);
    });
    return moves;
}

int Database::outdatedVerdicts(const QString &engine) const {
    QSqlQuery q(db_);
    q.prepare("SELECT COUNT(*) FROM repertoire_verdicts WHERE engine<>?");
    q.addBindValue(engine);
    run(q);
    return q.next() ? q.value(0).toInt() : 0;
}

// La probabilité de passer par chaque position, en jouant ses propres coups préparés.
// `played` : les coups d'un joueur précis, par empreinte ; là où il n'en a pas, et partout s'il
// est vide, ceux de la bibliothèque, et faute de mieux une part égale entre les réponses.
QHash<QString, double> Database::repertoireReach(const RepertoireGraph &graph, const QHash<qint64, QHash<QString, int>> &played) const {
    QHash<QString, double> reach;
    QSqlQuery stats(db_);
    stats.prepare("SELECT uci,count FROM opening_stats WHERE key=? AND count>0");
    std::function<void(const QString &, double, int)> walk = [&](const QString &key, double chance, int depth) {
        const auto found = graph.positions.constFind(key);
        if (found == graph.positions.cend() || chance < 1e-4 || depth > 80)
            return;
        reach[key] += chance;
        if (found->moves.empty())
            return;
        if (found->whiteToMove == graph.white) {
            walk(found->moves.front().second, chance, depth + 1);
            return;
        }
        const auto hash = hashKey(found->fen.toStdString());
        auto counts = played.value(hash);
        if (counts.isEmpty()) {
            stats.bindValue(0, hash);
            run(stats);
            while (stats.next())
                counts[stats.value(0).toString()] = stats.value(1).toInt();
        }
        double total = 0;
        for (const int count : std::as_const(counts))
            total += count;
        for (const auto &[uci, target] : found->moves)
            walk(target, chance * (total >= (played.isEmpty() ? 5 : 1) ? counts.value(uci) / total : 1. / double(found->moves.size())), depth + 1);
    };
    walk(graph.root, 1, 0);
    return reach;
}

QVariantMap Database::repertoireExam(qint64 id) const {
    const auto graph = repertoireGraph(id);
    const auto reach = repertoireReach(graph, {});
    struct Finding {
        double weight;
        QVariantMap row;
    };
    std::vector<Finding> list;
    QVariantMap counts{{"refuted", 0}, {"changed", 0}, {"forgotten", 0}, {"missing", 0}, {"rare", 0}};
    const auto add = [&](const char *kind, const QString &key, const QString &fen, double weight, QVariantMap row) {
        row["kind"] = kind;
        row["fen"] = fen;
        row["chance"] = reach.value(key);
        counts[kind] = counts[kind].toInt() + 1;
        list.push_back({weight, std::move(row)});
    };
    const auto sanOf = [](const QString &fen, const QString &uci) {
        const auto board = checkedBoard(fen.toStdString());
        return QString::fromStdString(chess::uci::moveToSan(board, chess::uci::uciToMove(board, uci.toStdString())));
    };
    // Réfutées, ou moins bien jugées par la nouvelle version du moteur.
    QSqlQuery q(db_);
    q.prepare("SELECT key,uci,engine,score,best,best_san,old_score,old_engine,checked FROM repertoire_verdicts WHERE repertoire=?");
    q.addBindValue(id);
    run(q);
    int judged = 0;
    QString engine;
    while (q.next()) {
        const auto key = q.value(0).toString(), uci = q.value(1).toString();
        const auto at = graph.positions.constFind(key);
        if (at == graph.positions.cend())
            continue;
        ++judged;
        engine = q.value(2).toString();
        const double score = q.value(3).toDouble(), best = q.value(4).toDouble();
        const double lost = winChance(best) - winChance(score);
        const double dropped = q.value(6).isNull() ? 0 : winChance(q.value(6).toDouble()) - winChance(score);
        if (lost < refuted && dropped < changed)
            continue;
        add(dropped >= changed ? "changed" : "refuted", key, at->fen, std::max(lost, dropped) * (.05 + reach.value(key)) * 20,
            {{"uci", uci}, {"san", sanOf(at->fen, uci)}, {"score", score}, {"best", best}, {"bestSan", q.value(5)},
             {"oldScore", q.value(6)}, {"oldEngine", q.value(7)}, {"engine", engine}});
    }
    // Oubliées : ratées plus d'une fois sur trois, ou dues depuis plus d'un mois.
    q.prepare("SELECT key,fen,reviews,successes,due FROM repertoire_positions WHERE repertoire=? AND white=? AND reviews>0 AND "
              "(3*(reviews-successes)>reviews OR due<date('now','localtime','-30 days'))");
    q.addBindValue(id);
    q.addBindValue(graph.white);
    run(q);
    while (q.next()) {
        const auto key = q.value(0).toString();
        const auto at = graph.positions.constFind(key);
        if (at == graph.positions.cend() || at->moves.empty())
            continue;
        const int reviews = q.value(2).toInt(), missed = reviews - q.value(3).toInt();
        const auto late = QDate::fromString(q.value(4).toString().left(10), Qt::ISODate).daysTo(QDate::currentDate());
        add("forgotten", key, at->fen, (.3 + double(missed) / reviews) * (.05 + reach.value(key)),
            {{"uci", at->moves.front().first}, {"san", sanOf(at->fen, at->moves.front().first)}, {"missed", missed}, {"reviews", reviews}, {"late", std::max<qint64>(0, late)}});
    }
    // Trop peu jouées : préparées, mais que la bibliothèque n'a pour ainsi dire jamais vues.
    QSqlQuery stats(db_);
    stats.prepare("SELECT uci,count FROM opening_stats WHERE key=? AND count>0");
    for (auto at = graph.positions.cbegin(); at != graph.positions.cend(); ++at) {
        if (at->whiteToMove == graph.white || at->moves.size() < 2)
            continue;
        stats.bindValue(0, hashKey(at->fen.toStdString()));
        run(stats);
        QHash<QString, int> played;
        int total = 0;
        while (stats.next())
            total += played[stats.value(0).toString()] = stats.value(1).toInt();
        if (total < commonPosition)
            continue;
        for (const auto &[uci, target] : at->moves)
            if (const int count = played.value(uci); 100 * count < total)
                add("rare", at.key(), at->fen, .02 * reach.value(at.key()), {{"uci", uci}, {"san", sanOf(at->fen, uci)}, {"count", count}, {"total", total}});
    }
    // Les réponses fréquentes sans suite préparée.
    for (const auto &value : repertoireGaps(id)) {
        const auto gap = value.toMap();
        const double chance = gap["chance"].toDouble();
        if (chance < .01)
            break;
        add("missing", {}, gap["fen"].toString(), chance, {{"uci", gap["uci"]}, {"san", gap["san"]}, {"count", gap["count"]}});
        list.back().row["chance"] = chance;
    }
    std::stable_sort(list.begin(), list.end(), [](const Finding &a, const Finding &b) { return a.weight > b.weight; });
    QVariantList rows;
    for (const auto &each : list)
        if (rows.size() < 300)
            rows << each.row;
    int own = 0;
    for (const auto &position : graph.positions)
        own += position.whiteToMove == graph.white ? int(position.moves.size()) : 0;
    return {{"rows", rows}, {"counts", counts}, {"judged", judged}, {"moves", own}, {"engine", engine}};
}

QVariantList Database::likelyPositions(qint64 repertoire, const QStringList &names, int most) const {
    const auto graph = repertoireGraph(repertoire);
    // Ce que joue l'adversaire, avec la couleur que le répertoire lui donne.
    QHash<qint64, QHash<QString, int>> played;
    if (!names.isEmpty()) {
        QSqlQuery q(db_);
        q.setForwardOnly(true);
        q.prepare(QString("SELECT p.key,p.uci,COUNT(DISTINCT g.id) FROM games g CROSS JOIN positions p ON p.game_id=g.id WHERE g.deleted=0 AND %1 COLLATE "
                          "NOCASE IN (%2) AND p.ply<50 AND (p.ply&1)=%3 AND p.uci<>'' GROUP BY p.key,p.uci")
                      .arg(graph.white ? "g.black" : "g.white", QStringList(names.size(), "?").join(','))
                      .arg(graph.white ? 1 : 0));
        for (const auto &name : names)
            q.addBindValue(name);
        run(q);
        while (q.next())
            played[q.value(0).toLongLong()][q.value(1).toString()] = q.value(2).toInt();
    }
    const auto reach = repertoireReach(graph, played);
    struct Spot {
        double chance;
        QString key;
        QStringList line;
    };
    std::vector<Spot> spots;
    QSet<QString> seen;
    // Une position ne vaut d'être revue que si la ligne s'y partage ou s'y arrête : celles d'une
    // suite forcée se révisent avec la dernière.
    std::function<void(const QString &, QStringList)> walk = [&](const QString &key, QStringList line) {
        const auto at = graph.positions.constFind(key);
        if (at == graph.positions.cend() || at->moves.empty() || seen.contains(key) || reach.value(key) < .005)
            return;
        seen << key;
        if (at->whiteToMove != graph.white) {
            for (const auto &[uci, target] : at->moves)
                walk(target, line + QStringList{uci});
            return;
        }
        const auto &[uci, target] = at->moves.front();
        double next = 0;
        if (const auto after = graph.positions.constFind(target); after != graph.positions.cend())
            for (const auto &[reply, landing] : after->moves)
                if (const auto own = graph.positions.constFind(landing); own != graph.positions.cend() && !own->moves.empty())
                    next = std::max(next, reach.value(landing));
        if (next < .7 * reach.value(key) && line.size() >= 2)
            spots.push_back({reach.value(key), key, line});
        walk(target, line + QStringList{uci});
    };
    walk(graph.root, {});
    std::stable_sort(spots.begin(), spots.end(), [](const Spot &a, const Spot &b) { return a.chance > b.chance; });
    QVariantList rows;
    const auto root = graph.positions.value(graph.root).fen;
    for (const auto &spot : spots) {
        if (rows.size() >= most)
            break;
        const auto at = graph.positions.constFind(spot.key);
        QStringList sans, answers;
        auto board = checkedBoard(root.toStdString());
        for (const auto &uci : spot.line) {
            const auto move = chess::uci::uciToMove(board, uci.toStdString());
            sans << QString::fromStdString(chess::uci::moveToSan(board, move));
            board.makeMove(move);
        }
        for (const auto &[uci, target] : at->moves)
            answers << uci;
        rows << QVariantMap{{"fen", at->fen}, {"chance", std::min(1., spot.chance)}, {"path", spot.line}, {"sans", sans}, {"answers", answers}, {"root", root}};
    }
    return rows;
}
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
// Le parcours d'un joueur : la ligne qu'il n'a pas encore apprise, les coups qu'il oublie
// toujours, le rythme de chaque répertoire, la pause des révisions, et les parties modèles de
// ses propres ouvertures.
#include "database.h"
#include "game.h"
#include "writing.h"
#include <QDate>
#include <QHash>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>

namespace t64 {
namespace {
QString key(const QString &fen) {
    return QString::fromStdString(positionKey(fen.toStdString()));
}
constexpr int perDay = 20; // au retour d'une pause, ce qu'un jour reçoit de révisions en retard

QString marks(qsizetype count) {
    return QStringList(count, "?").join(',');
}
} // namespace

void Database::createCourseTables() {
    // Absent : le répertoire suit le rappel visé de tous.
    sql("CREATE TABLE IF NOT EXISTS repertoire_pace(repertoire INTEGER PRIMARY KEY REFERENCES repertoires(id) "
        "ON DELETE CASCADE,target INTEGER NOT NULL)");
}

int Database::repertoirePace(qint64 id) const {
    QSqlQuery q(db_);
    q.prepare("SELECT target FROM repertoire_pace WHERE repertoire=?");
    q.addBindValue(id);
    run(q);
    return q.next() ? std::clamp(q.value(0).toInt(), 70, 97) : 0;
}

void Database::setRepertoirePace(qint64 id, int target) {
    QSqlQuery q(db_);
    if (target <= 0) {
        q.prepare("DELETE FROM repertoire_pace WHERE repertoire=?");
        q.addBindValue(id);
    } else {
        q.prepare("INSERT INTO repertoire_pace(repertoire,target) VALUES(?,?) ON CONFLICT(repertoire) DO UPDATE SET target=excluded.target");
        q.addBindValue(id);
        q.addBindValue(std::clamp(target, 70, 97));
    }
    run(q);
}

QVariantMap Database::lineToLearn(qint64 id, const QString &from) const {
    const auto rep = repertoire(id);
    const bool white = rep["white"].toBool();
    struct Move {
        QString uci, san, note, target;
    };
    struct Position {
        QString fen;
        bool mine = false, fresh = false;
        std::vector<Move> moves;
    };
    QHash<QString, Position> positions;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT key,fen,white,reviews FROM repertoire_positions WHERE repertoire=?");
    q.addBindValue(id);
    run(q);
    while (q.next())
        positions.insert(q.value(0).toString(), {q.value(1).toString(), q.value(2).toBool() == white, q.value(3).toInt() == 0, {}});
    q.prepare("SELECT key,uci,san,note,target FROM repertoire_moves WHERE repertoire=? ORDER BY key,priority,uci");
    q.addBindValue(id);
    run(q);
    int fresh = 0;
    while (q.next())
        if (const auto at = positions.find(q.value(0).toString()); at != positions.end()) {
            fresh += at->moves.empty() && at->mine && at->fresh;
            at->moves.push_back({q.value(1).toString(), q.value(2).toString(), q.value(3).toString(), q.value(4).toString()});
        }
    QVariantMap out{{"id", id}, {"name", rep["name"]}, {"white", white}, {"chess960", rep["chess960"]}, {"fresh", fresh}, {"steps", QVariantList()}};
    auto here = key(from.isEmpty() ? rep["root"].toString() : from);
    if (!positions.contains(here))
        return out;
    out["fen"] = positions[here].fen;
    // Combien de mes coups jamais révisés se trouvent sous chaque position : de quoi choisir,
    // à chaque réponse de l'adversaire, celle qui en apprend le plus. Une position revue par
    // transposition n'est comptée qu'une fois par chemin.
    QHash<QString, int> under;
    QSet<QString> open;
    const auto weigh = [&](const auto &self, const QString &at, int depth) -> int {
        if (const auto known = under.constFind(at); known != under.cend())
            return *known;
        const auto found = positions.constFind(at);
        if (found == positions.cend() || depth > 60 || open.contains(at))
            return 0;
        open.insert(at);
        int best = 0;
        for (const auto &move : found->moves) {
            best = std::max(best, self(self, move.target, depth + 1));
            if (found->mine)
                break; // de mon côté, seul le coup préféré s'apprend
        }
        open.remove(at);
        return under[at] = best + (found->mine && found->fresh && !found->moves.empty());
    };
    weigh(weigh, here, 0);
    QVariantList steps;
    QSet<QString> seen;
    while (steps.size() < 40 && !seen.contains(here)) {
        seen.insert(here);
        const auto &at = positions[here];
        if (at.moves.empty())
            break;
        const auto move = at.mine ? at.moves.begin()
                                  : std::ranges::max_element(at.moves, {}, [&](const Move &m) { return under.value(m.target); });
        steps << QVariantMap{{"fen", at.fen}, {"uci", move->uci}, {"san", move->san}, {"note", move->note}, {"mine", at.mine}, {"fresh", at.mine && at.fresh},
                             {"after", positions.value(move->target).fen}};
        here = move->target;
    }
    // La ligne s'arrête à mon dernier coup : rien ne se récite après.
    while (!steps.isEmpty() && !steps.last().toMap()["mine"].toBool())
        steps.removeLast();
    out["steps"] = steps;
    return out;
}

QVariantList Database::hardPositions(int limit) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT p.repertoire,r.name,p.fen,p.reviews,p.successes,r.white FROM repertoire_positions p JOIN repertoires r ON r.id=p.repertoire "
              "WHERE p.white=r.white AND r.variant=0 AND p.reviews-p.successes>=2 AND 4*p.successes<3*p.reviews AND "
              "EXISTS(SELECT 1 FROM repertoire_moves m WHERE m.repertoire=p.repertoire AND m.key=p.key) "
              "ORDER BY 1.0*p.successes/p.reviews,p.reviews DESC,p.key LIMIT ?");
    q.addBindValue(limit);
    run(q);
    QVariantList rows;
    while (q.next()) {
        const auto id = q.value(0).toLongLong();
        const auto fen = q.value(2).toString();
        rows << QVariantMap{{"repertoire", id}, {"name", q.value(1)}, {"fen", fen}, {"missed", q.value(3).toInt() - q.value(4).toInt()},
                            {"reviews", q.value(3)}, {"white", q.value(5).toBool()}, {"answers", repertoireMoves(id, fen)}};
    }
    return rows;
}

void Database::pauseReviews(int days) {
    require(days != 0 && std::abs(days) <= 120, "Durée de pause inconnue.");
    lockFor("review_pause");
    try {
        const auto today = QDate::currentDate();
        // L'intervalle bouge avec l'échéance : leur différence, le jour de la dernière révision,
        // ne doit pas changer.
        for (const QString table : {"cards", "repertoire_positions"}) {
            const bool cards = table == "cards";
            QSqlQuery q(db_);
            if (days < 0) { // retour plus tôt que prévu : tout se rapproche, sans passer avant aujourd'hui
                q.prepare("UPDATE " + table + " SET interval=interval+CAST(round(julianday(max(:today,date(due,:shift)))-julianday(due)) AS INTEGER),"
                          "due=max(:today,date(due,:shift)) WHERE due>:today");
                q.bindValue(":today", today.toString(Qt::ISODate));
                q.bindValue(":shift", QString("%1 days").arg(days));
                run(q);
                continue;
            }
            // Ce qui n'est pas encore dû glisse d'autant.
            q.prepare("UPDATE " + table + " SET due=date(due,:shift),interval=interval+:days WHERE due>:today");
            q.bindValue(":days", days);
            q.bindValue(":today", today.toString(Qt::ISODate));
            q.bindValue(":shift", QString("+%1 days").arg(days));
            run(q);
            // Ce qui l'était déjà s'étale au retour, le plus ancien d'abord, au lieu de tomber
            // le même jour.
            q.prepare(cards ? "SELECT id,0 FROM cards WHERE due<=? ORDER BY due,id"
                            : "SELECT key,repertoire FROM repertoire_positions WHERE due<=? AND reviews>0 ORDER BY due,key");
            q.addBindValue(today.toString(Qt::ISODate));
            run(q);
            QList<std::pair<QVariant, QVariant>> late;
            while (q.next())
                late.emplace_back(q.value(0), q.value(1));
            q.finish();
            q.prepare(cards ? "UPDATE cards SET interval=interval+CAST(julianday(?)-julianday(due) AS INTEGER),due=? WHERE id=?"
                            : "UPDATE repertoire_positions SET interval=interval+CAST(julianday(?)-julianday(due) AS INTEGER),due=? WHERE key=? AND repertoire=?");
            for (qsizetype n = 0; n < late.size(); ++n) {
                const auto back = today.addDays(days + n / perDay).toString(Qt::ISODate);
                q.addBindValue(back);
                q.addBindValue(back);
                q.addBindValue(late[n].first);
                if (!cards)
                    q.addBindValue(late[n].second);
                run(q);
            }
            if (!cards) { // jamais vues : elles attendent simplement le retour
                q.prepare("UPDATE repertoire_positions SET due=:back WHERE due<=:today AND reviews=0");
                q.bindValue(":today", today.toString(Qt::ISODate));
                q.bindValue(":back", today.addDays(days).toString(Qt::ISODate));
                run(q);
            }
        }
        sql("RELEASE review_pause");
    } catch (...) {
        sql("ROLLBACK TO review_pause");
        sql("RELEASE review_pause");
        throw;
    }
}

QVariantList Database::modelGames(const QStringList &names, int limit) const {
    if (names.isEmpty())
        return {};
    // Mes ouvertures, couleur par couleur : au moins trois parties.
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT eco,side,COUNT(*) AS n FROM (SELECT substr(eco,1,3) AS eco,1 AS side FROM games WHERE +deleted=0 AND white COLLATE NOCASE IN (" +
              marks(names.size()) + ") UNION ALL SELECT substr(eco,1,3),0 FROM games WHERE +deleted=0 AND black COLLATE NOCASE IN (" +
              marks(names.size()) + ")) WHERE length(eco)=3 GROUP BY eco,side HAVING n>=3 ORDER BY n DESC,eco LIMIT 12");
    for (int twice = 0; twice < 2; ++twice)
        for (const auto &name : names)
            q.addBindValue(name);
    run(q);
    struct Mine {
        QString eco;
        bool white;
        int games;
    };
    std::vector<Mine> mine;
    while (q.next())
        mine.push_back({q.value(0).toString(), q.value(1).toBool(), q.value(2).toInt()});
    QVariantList rows;
    for (const auto &opening : mine) {
        // Gagnée de mon côté par un joueur fort, ni miniature ni marathon.
        QSqlQuery best(db_);
        best.prepare(QString("SELECT id,white,black,date,white_elo,black_elo,plies FROM games WHERE deleted=0 AND result=? AND eco>=? AND eco<? "
                             "AND %1_elo>=2400 AND plies BETWEEN 40 AND 110 ORDER BY white_elo+black_elo DESC,id LIMIT 3")
                         .arg(opening.white ? "white" : "black"));
        best.addBindValue(opening.white ? "1-0" : "0-1");
        best.addBindValue(opening.eco);
        best.addBindValue(opening.eco + QChar('~'));
        run(best);
        while (best.next() && rows.size() < limit)
            rows << QVariantMap{{"id", best.value(0)}, {"white", best.value(1)}, {"black", best.value(2)}, {"date", best.value(3)}, {"elo", std::max(best.value(4).toInt(), best.value(5).toInt())},
                                {"moves", (best.value(6).toInt() + 1) / 2}, {"eco", opening.eco}, {"side", opening.white}, {"mine", opening.games}};
    }
    return rows;
}

QVariantMap Database::reviewedLevel(const QStringList &names) const {
    if (names.isEmpty())
        return {};
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT white,white_elo,black_elo,site,substr(pgn,1,1500) FROM games JOIN game_reviews ON game=id WHERE +deleted=0 AND "
              "(white COLLATE NOCASE IN (" + marks(names.size()) + ") OR black COLLATE NOCASE IN (" + marks(names.size()) + ")) ORDER BY date DESC,id DESC LIMIT 200");
    for (int twice = 0; twice < 2; ++twice)
        for (const auto &name : names)
            q.addBindValue(name);
    run(q);
    // Lichess d'abord, puisque c'est là que la comparaison a été mesurée ; puis tout le reste.
    struct {
        qint64 sum = 0;
        int games = 0;
    } levels[2][2]; // [hors Lichess][rapide]
    while (q.next()) {
        const int elo = q.value(names.contains(q.value(0).toString(), Qt::CaseInsensitive) ? 1 : 2).toInt();
        const auto header = q.value(4).toString();
        const int speed = gameSpeed({}, header);
        if (elo <= 0 || speed < Blitz || speed > Classical)
            continue;
        auto &level = levels[!q.value(3).toString().contains("lichess", Qt::CaseInsensitive)][speed > Blitz];
        if (level.games < 40)
            level.sum += elo, ++level.games;
    }
    for (const auto &site : levels)
        if (const bool rapid = site[1].games > site[0].games; site[rapid].games > 0)
            return {{"elo", int(site[rapid].sum / site[rapid].games)}, {"rapid", rapid}, {"games", site[rapid].games}};
    return {};
}

QVariantList Database::winningPuzzles(int from, int to, const QString &theme, int limit) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    // Toujours les mêmes, dans le même ordre : un record n'a de sens que sur la même position.
    q.prepare("SELECT fen,solution FROM puzzles WHERE source='lichess' AND rating>=? AND rating<? AND (' '||themes||' ') LIKE ? "
              "AND popularity>=90 ORDER BY id LIMIT ?");
    q.addBindValue(from);
    q.addBindValue(to);
    q.addBindValue("% " + theme + " %");
    q.addBindValue(limit);
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"fen", q.value(0)}, {"solution", q.value(1)}};
    return rows;
}
} // namespace t64

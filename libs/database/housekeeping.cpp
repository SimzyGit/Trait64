// SPDX-License-Identifier: AGPL-3.0-or-later
// La tenue d'une base : défaire un import, enchaîner des recherches, trouver ce qui cloche
// dans les en-têtes et le corriger, et résumer une base en chiffres.
#include "database.h"
#include "writing.h"
#include <QDate>
#include <QSqlError>
#include <QSqlQuery>

namespace t64 {
namespace {
// Une date lisible mais impossible : treizième mois, 31 février, ou jour à venir.
// `swapped` reçoit la même date, jour et mois échangés, si elle devient possible.
bool impossible(const QString &date, const QDate &today, QString *swapped) {
    const auto parts = date.split('.');
    if (parts.size() != 3)
        return !date.isEmpty() && date != "?";
    if (date.contains('?')) {
        const int month = parts[1].toInt(), year = parts[0].toInt();
        return month > 12 || year > today.year();
    }
    const int year = parts[0].toInt(), month = parts[1].toInt(), day = parts[2].toInt();
    const QDate read(year, month, day);
    if (read.isValid() && read <= today.addDays(1) && year >= 1400)
        return false;
    if (const QDate other(year, day, month); other.isValid() && other <= today && year >= 1400)
        *swapped = other.toString("yyyy.MM.dd");
    return true;
}
} // namespace

std::pair<qint64, qint64> Database::importMark() const {
    QSqlQuery q(db_);
    q.prepare("SELECT (SELECT IFNULL(MAX(id),0) FROM games),(SELECT IFNULL(MAX(id),0) FROM sources)");
    run(q);
    require(q.next(), "Bibliothèque illisible.");
    return {q.value(0).toLongLong(), q.value(1).toLongLong()};
}

int Database::undoImport(std::pair<qint64, qint64> before, std::pair<qint64, qint64> after) {
    lockFor("undo_import");
    try {
        QSqlQuery q(db_);
        q.prepare("UPDATE games SET deleted=1 WHERE id>? AND id<=? AND +deleted=0");
        q.addBindValue(before.first);
        q.addBindValue(after.first);
        run(q);
        const int trashed = q.numRowsAffected();
        q.prepare("DELETE FROM source_games WHERE game_id>? AND game_id<=?");
        q.addBindValue(before.first);
        q.addBindValue(after.first);
        run(q);
        // La base que cet import avait créée s'en va avec lui, si rien d'autre n'y est entré.
        const std::pair<const char *, qint64> steps[]{
            {"DELETE FROM source_games WHERE source_id>? AND source_id<=? AND game_id<=?", after.first},
            {"UPDATE import_history SET source_id=NULL WHERE source_id>? AND source_id<=? AND ?", 1},
            {"DELETE FROM sources WHERE id>? AND id<=? AND ? AND NOT EXISTS(SELECT 1 FROM source_games s WHERE s.source_id=sources.id)", 1}};
        for (const auto &[statement, last] : steps) {
            q.prepare(statement);
            q.addBindValue(before.second);
            q.addBindValue(after.second);
            q.addBindValue(last);
            run(q);
        }
        sql("RELEASE undo_import");
        return trashed;
    } catch (...) {
        sql("ROLLBACK TO undo_import");
        sql("RELEASE undo_import");
        throw;
    }
}

qint64 Database::countSearch(const QVariantMap &step, const std::shared_ptr<std::atomic_bool> &canceled) const {
    auto filters = step["filters"].toMap();
    for (const auto *key : {"cursor", "offset", "summary"})
        filters.remove(key);
    filters["into"] = "step_hits";
    sql("CREATE TEMP TABLE IF NOT EXISTS step_hits(id INTEGER PRIMARY KEY)");
    sql("DELETE FROM temp.step_hits");
    search(step["query"].toString(), step["result"].toString(), step["favorite"].toBool(), step["position"].toString(), step["trash"].toBool(), filters, canceled);
    return rowCount("step_hits");
}

qint64 Database::rowCount(const char *table) const {
    QSqlQuery q(QString("SELECT COUNT(*) FROM temp.") + table, db_);
    require(q.next(), "Bibliothèque illisible.");
    return q.value(0).toLongLong();
}

// Chaque étape est une recherche entière ; « et » garde ce qu'elle trouve, « ou » l'ajoute,
// « sauf » le retire. Le résultat reste dans chain_hits, que la recherche affichée relit.
QList<qint64> Database::chainSearch(const QVariantList &steps, const std::shared_ptr<std::atomic_bool> &canceled) const {
    require(steps.size() <= 12, "Douze étapes au plus.");
    QList<qint64> counts;
    for (const auto &each : steps) {
        auto step = each.toMap();
        auto filters = step["filters"].toMap();
        filters.remove("chain"); // une chaîne n'en contient pas une autre
        step["filters"] = filters;
        countSearch(step, canceled);
        const auto join = step["join"].toString();
        if (counts.isEmpty()) {
            sql("CREATE TEMP TABLE IF NOT EXISTS chain_hits(id INTEGER PRIMARY KEY)");
            sql("DELETE FROM temp.chain_hits");
        }
        if (counts.isEmpty() || join == "or")
            sql("INSERT OR IGNORE INTO temp.chain_hits SELECT id FROM temp.step_hits");
        else
            sql(QString("DELETE FROM temp.chain_hits WHERE id %1 (SELECT id FROM temp.step_hits)").arg(join == "not" ? "IN" : "NOT IN"));
        counts << rowCount("chain_hits");
    }
    return counts;
}

QVariantMap Database::oddities(int limit) const {
    const auto today = QDate::currentDate();
    QVariantMap found;
    const auto keep = [&](const QString &kind, const QSqlQuery &q, const QString &fix = {}) {
        auto group = found.value(kind).toMap();
        group["count"] = group["count"].toInt() + 1;
        if (!fix.isEmpty())
            group["fixable"] = group["fixable"].toInt() + 1;
        auto rows = group["rows"].toList();
        if (rows.size() < limit) {
            rows << QVariantMap{{"id", q.value(0)}, {"white", q.value(1)}, {"black", q.value(2)}, {"date", q.value(3)}, {"result", q.value(4)}, {"plies", q.value(5)}, {"fix", fix}};
            group["rows"] = rows;
        }
        found[kind] = group;
    };
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    // Les dates sont peu nombreuses : on juge chacune une fois, puis l'on va chercher ses parties.
    q.prepare("SELECT DISTINCT date FROM games WHERE deleted=0");
    run(q);
    QHash<QString, QString> wrong;
    while (q.next()) {
        QString swapped;
        if (const auto date = q.value(0).toString(); impossible(date, today, &swapped))
            wrong.insert(date, swapped);
    }
    QSqlQuery rows(db_);
    rows.setForwardOnly(true);
    const QString columns = "SELECT id,white,black,date,result,plies FROM games WHERE deleted=0 AND ";
    rows.prepare(columns + "date=?");
    for (auto it = wrong.cbegin(); it != wrong.cend(); ++it) {
        rows.addBindValue(it.key());
        run(rows);
        while (rows.next())
            keep("date", rows, it.value());
    }
    // Une étude n'a ni adversaires ni résultat : seules les vraies parties sont examinées.
    const QString played = "white NOT IN('','?') AND black NOT IN('','?') ";
    const std::pair<const char *, QString> checks[]{
        {"result", played + "AND result='*' AND plies>=20"},
        {"same", played + "AND white=black COLLATE NOCASE"},
        {"empty", played + "AND plies<=1 AND result<>'*'"},
        {"elo", "(white_elo>3100 OR black_elo>3100 OR white_elo BETWEEN 1 AND 99 OR black_elo BETWEEN 1 AND 99)"}};
    for (const auto &[kind, where] : checks) {
        rows.prepare(columns + where);
        run(rows);
        while (rows.next())
            keep(kind, rows);
    }
    return found;
}

// Jour et mois écrits à l'envers : la date se corrige dans la colonne et dans le PGN.
int Database::fixSwappedDates() {
    const auto today = QDate::currentDate();
    QSqlQuery q(db_);
    q.prepare("SELECT DISTINCT date FROM games WHERE deleted=0");
    run(q);
    QList<std::pair<QString, QString>> wrong;
    while (q.next()) {
        QString swapped;
        if (const auto date = q.value(0).toString(); impossible(date, today, &swapped) && !swapped.isEmpty())
            wrong.emplace_back(date, swapped);
    }
    q.finish();
    lockFor("fix_dates");
    try {
        int fixed = 0;
        q.prepare("UPDATE games SET date=?,pgn=replace(pgn,?,?) WHERE date=? AND deleted=0");
        for (const auto &[from, to] : wrong) {
            q.addBindValue(to);
            q.addBindValue("[Date \"" + from + "\"]");
            q.addBindValue("[Date \"" + to + "\"]");
            q.addBindValue(from);
            run(q);
            fixed += q.numRowsAffected();
        }
        sql("RELEASE fix_dates");
        return fixed;
    } catch (...) {
        sql("ROLLBACK TO fix_dates");
        sql("RELEASE fix_dates");
        throw;
    }
}

QVariantMap Database::baseReport(qint64 source) const {
    QVariantMap out;
    const QVariantMap mine{{"sourceIds", QVariantList{source}}};
    out["games"] = countSearch({{"filters", mine}});
    const auto list = [&](const QString &statement, const QStringList &keys) {
        QSqlQuery q(db_);
        q.setForwardOnly(true);
        q.prepare(statement);
        run(q);
        QVariantList rows;
        while (q.next()) {
            QVariantMap row;
            for (int i = 0; i < keys.size(); ++i)
                row[keys[i]] = q.value(i);
            rows << row;
        }
        return rows;
    };
    const QString from = " FROM temp.step_hits h CROSS JOIN games g ON g.id=h.id ";
    out["years"] = list("SELECT substr(g.date,1,4),COUNT(*)" + from + "GROUP BY 1 ORDER BY 1", {"year", "count"});
    out["results"] = list("SELECT g.result,COUNT(*)" + from + "GROUP BY 1 ORDER BY 2 DESC", {"result", "count"});
    out["elo"] = list("SELECT (g.white_elo+g.black_elo)/400*200,COUNT(*)" + from + "WHERE g.white_elo>0 AND g.black_elo>0 GROUP BY 1 ORDER BY 1", {"elo", "count"});
    out["openings"] = list("SELECT substr(g.eco,1,3),COUNT(*),AVG(CASE g.result WHEN '1-0' THEN 100.0 WHEN '0-1' THEN 0 WHEN '1/2-1/2' THEN 50 END)" + from +
                               "WHERE g.eco<>'' GROUP BY 1 ORDER BY 2 DESC LIMIT 10",
                           {"eco", "count", "score"});
    // Deux parties aux mêmes joueurs, date, résultat et longueur : presque toujours la même.
    out["doubles"] = list("SELECT IFNULL(SUM(n-1),0) FROM (SELECT COUNT(*) AS n" + from + "GROUP BY g.white,g.black,g.date,g.result,g.plies HAVING n>1)", {"n"}).first().toMap()["n"];
    return out;
}
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
// Tactical puzzles: a local bank (Lichess CC0 export, own mistakes) and the attempt history.
#include "database.h"
#include "scheduling.h"
#include "writing.h"
#include <QDate>
#include <QHash>
#include <QRandomGenerator>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>
#include <stdexcept>

namespace t64 {
namespace {
// Un thème Lichess (« fork ») ou une ouverture (« opening:Sicilian_Defense ») : les deux se
// cherchent mot à mot, dans leur colonne.
void filterTheme(QString &statement, QVariantList &args, const QString &theme, const QString &alias = {}) {
    if (theme.isEmpty())
        return;
    const bool opening = theme.startsWith("opening:");
    statement += QString(" AND (' '||%1%2||' ') LIKE ?").arg(alias, opening ? "openings" : "themes");
    args << "% " + (opening ? theme.mid(8) : theme) + " %";
}
} // namespace

void Database::createPuzzleTables() {
    // `fen` is the position the solver faces; `solution` starts with the solver's move.
    sql("CREATE TABLE IF NOT EXISTS puzzles(id INTEGER PRIMARY KEY,ref TEXT NOT NULL UNIQUE,fen TEXT NOT "
        "NULL,"
        "solution TEXT NOT NULL,rating INTEGER NOT NULL,themes TEXT NOT NULL DEFAULT '',popularity INTEGER "
        "NOT "
        "NULL DEFAULT 0,source TEXT NOT NULL,added TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP)");
    sql("CREATE INDEX IF NOT EXISTS puzzles_rating ON puzzles(source,rating)");
    sql("CREATE INDEX IF NOT EXISTS puzzles_any_rating ON puzzles(rating)");
    sql("CREATE TABLE IF NOT EXISTS puzzle_attempts(id INTEGER PRIMARY KEY,puzzle INTEGER NOT NULL "
        "REFERENCES "
        "puzzles(id) ON DELETE CASCADE,at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,success INTEGER NOT NULL,"
        "seconds REAL NOT NULL,rating_after INTEGER NOT NULL)");
    sql("CREATE INDEX IF NOT EXISTS puzzle_attempts_puzzle ON puzzle_attempts(puzzle,success)");
    // Les exercices tirés des fautes du joueur : les parties déjà relues, et d'où vient chacun.
    sql("CREATE TABLE IF NOT EXISTS mistake_games(game INTEGER PRIMARY KEY REFERENCES games(id) ON DELETE CASCADE)");
    sql("CREATE TABLE IF NOT EXISTS puzzle_origins(puzzle INTEGER PRIMARY KEY REFERENCES puzzles(id) ON DELETE "
        "CASCADE,game INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,ply INTEGER NOT NULL,played TEXT NOT NULL)");
    // Les ouvertures des puzzles Lichess, ajoutées après coup : un nouvel import les complète.
    QSqlQuery columns(db_);
    bool hasOpenings = false;
    if (columns.exec("PRAGMA table_info(puzzles)"))
        while (columns.next())
            hasOpenings |= columns.value(1).toString() == "openings";
    if (!hasOpenings)
        sql("ALTER TABLE puzzles ADD COLUMN openings TEXT NOT NULL DEFAULT ''");
}

int Database::addPuzzles(const std::vector<Puzzle> &puzzles) {
    lockFor("puzzles_add");
    try {
        QSqlQuery q(db_);
        // Un puzzle déjà présent garde son historique ; seules ses ouvertures manquantes
        // sont complétées.
        q.prepare("INSERT INTO puzzles(ref,fen,solution,rating,themes,popularity,source,openings) "
                  "VALUES(?,?,?,?,?,?,?,?) ON CONFLICT(ref) DO UPDATE SET openings=excluded.openings "
                  "WHERE puzzles.openings='' AND excluded.openings<>''");
        int added = 0;
        for (const auto &p : puzzles) {
            q.bindValue(0, p.ref);
            q.bindValue(1, p.fen);
            q.bindValue(2, p.solution);
            q.bindValue(3, std::clamp(p.rating, 100, 3500));
            q.bindValue(4, filled(p.themes.left(500)));
            q.bindValue(5, p.popularity);
            q.bindValue(6, p.source);
            q.bindValue(7, filled(p.openings.left(300)));
            run(q);
            added += q.numRowsAffected();
        }
        sql("RELEASE puzzles_add");
        return added;
    } catch (...) {
        sql("ROLLBACK TO puzzles_add");
        sql("RELEASE puzzles_add");
        throw;
    }
}

QVariantMap Database::nextPuzzle(int rating, int spread, const QString &theme, const QString &source) const {
    // A random target inside the window, then the first unsolved puzzles above it: the index
    // does the work, so the choice stays instant on a bank of millions.
    auto *random = QRandomGenerator::global();
    // Ses propres fautes, elles, viennent dans l'ordre où elles coûtent : les plus répétées
    // d'abord, puis les plus récentes, quel que soit leur niveau.
    const bool mine = source == "mine";
    const int low = std::max(100, rating - spread), high = std::min(3500, rating + spread);
    for (int attempt = 0; attempt < 3; ++attempt) {
        const int target = mine || attempt == 2 ? 100 : low + random->bounded(std::max(1, high - low + 1));
        QString statement = "SELECT id,fen,solution,rating,themes,source FROM puzzles WHERE rating>=?";
        QVariantList args{target};
        if (!source.isEmpty()) {
            statement += " AND source=?";
            args << source;
        }
        filterTheme(statement, args, theme);
        statement +=
            " AND NOT EXISTS(SELECT 1 FROM puzzle_attempts a WHERE a.puzzle=puzzles.id AND a.success=1) "
            "ORDER BY " + QString(mine ? "popularity DESC,id DESC LIMIT 8" : "rating LIMIT 20");
        QSqlQuery q(db_);
        q.prepare(statement);
        for (const auto &arg : args)
            q.addBindValue(arg);
        run(q);
        QVariantList found;
        while (q.next())
            found << QVariantMap{{"id", q.value(0)},     {"fen", q.value(1)},    {"solution", q.value(2)},
                                 {"rating", q.value(3)}, {"themes", q.value(4)}, {"source", q.value(5)}};
        if (!found.isEmpty())
            return found[random->bounded(int(found.size()))].toMap();
    }
    return {};
}

QList<qint64> Database::pickPuzzles(int count, int rating, int spread, const QString &theme,
                                    const QString &source) const {
    QList<qint64> ids;
    // Élargie tant que la série n'est pas complète : un thème rare n'a pas cent puzzles à
    // ± 200 points.
    rating = std::clamp(rating, 0, 4000); // un niveau absurde ferait déborder les bornes
    for (int width = spread; ids.size() < count && width <= 3400; width *= 2) {
        QString statement = "SELECT id FROM puzzles WHERE rating BETWEEN ? AND ?";
        QVariantList args{rating - width, rating + width};
        if (!source.isEmpty()) {
            statement += " AND source=?";
            args << source;
        }
        filterTheme(statement, args, theme);
        statement += " ORDER BY random() LIMIT ?";
        args << count;
        QSqlQuery q(db_);
        q.prepare(statement);
        for (const auto &arg : args)
            q.addBindValue(arg);
        run(q);
        ids.clear();
        while (q.next())
            ids << q.value(0).toLongLong();
    }
    return ids;
}

QVariantMap Database::puzzle(qint64 id) const {
    QSqlQuery q(db_);
    q.prepare("SELECT id,fen,solution,rating,themes,source FROM puzzles WHERE id=?");
    q.addBindValue(id);
    run(q);
    if (!q.next())
        return {};
    return {{"id", q.value(0)},     {"fen", q.value(1)},    {"solution", q.value(2)},
            {"rating", q.value(3)}, {"themes", q.value(4)}, {"source", q.value(5)}};
}

namespace {
QString utc(const QDateTime &now) {
    return now.toUTC().toString("yyyy-MM-dd HH:mm:ss");
}
} // namespace

// Les puzzles manqués au moins une fois et dont le délai est passé, du plus oublié au moins
// oublié. La mémoire se relit dans les tentatives depuis le premier échec : rien d'autre à garder.
QList<qint64> Database::puzzlesToReview(const QDateTime &now) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT puzzle,success,julianday(?)-julianday(at) FROM puzzle_attempts WHERE puzzle IN(SELECT puzzle "
              "FROM puzzle_attempts WHERE success=0) ORDER BY puzzle,id");
    q.addBindValue(utc(now));
    run(q);
    constexpr double learned = 21; // jours : au-delà, le puzzle est acquis
    std::vector<std::pair<double, qint64>> waiting;
    qint64 current = 0;
    fsrs::Memory memory;
    double age = 0; // jours depuis la dernière tentative
    bool missed = false, solved = false;
    const auto close = [&] {
        if (!missed || (solved && memory.stability >= learned))
            return;
        // Un puzzle manqué revient le lendemain, quoi que dise la formule.
        if (age >= (solved ? fsrs::interval(memory, recallTarget) : 1))
            waiting.emplace_back(fsrs::recall(memory, age), current);
    };
    while (q.next()) {
        const auto id = q.value(0).toLongLong();
        if (id != current) {
            close();
            current = id;
            memory = {};
            missed = false;
        }
        const bool success = solved = q.value(1).toBool();
        const double back = q.value(2).toDouble();
        if (!success)
            missed = true;
        if (missed)
            memory = fsrs::review(memory, std::max(0., age - back), success ? fsrs::Good : fsrs::Again);
        age = back;
    }
    close();
    std::ranges::sort(waiting);
    QList<qint64> ids;
    for (const auto &[left, id] : waiting)
        ids << id;
    return ids;
}

QVariantMap Database::duePuzzle(const QString &theme, const QString &source, const QDateTime &now) const {
    QString statement = "SELECT id,fen,solution,rating,themes,source FROM puzzles WHERE id=?";
    QVariantList args{0};
    if (!source.isEmpty()) {
        statement += " AND source=?";
        args << source;
    }
    filterTheme(statement, args, theme);
    QSqlQuery q(db_);
    q.prepare(statement);
    for (const auto id : puzzlesToReview(now)) {
        args[0] = id;
        for (int i = 0; i < args.size(); ++i)
            q.bindValue(i, args[i]);
        run(q);
        if (q.next())
            return {{"id", q.value(0)},     {"fen", q.value(1)},    {"solution", q.value(2)}, {"rating", q.value(3)},
                    {"themes", q.value(4)}, {"source", q.value(5)}, {"review", true}};
    }
    return {};
}

int Database::duePuzzles(const QDateTime &now) const {
    return int(puzzlesToReview(now).size());
}

void Database::recordPuzzle(qint64 id, bool success, double seconds, int ratingAfter, const QDateTime &at) {
    QSqlQuery q(db_);
    q.prepare("INSERT INTO puzzle_attempts(puzzle,success,seconds,rating_after,at) VALUES(?,?,?,?,?)");
    q.addBindValue(id);
    q.addBindValue(success ? 1 : 0);
    q.addBindValue(std::max(0.0, seconds));
    q.addBindValue(ratingAfter);
    q.addBindValue(utc(at));
    run(q);
}

QVariantMap Database::puzzleStats() const {
    QSqlQuery q(db_);
    q.prepare("SELECT (SELECT COUNT(*) FROM puzzles),(SELECT COUNT(*) FROM puzzles WHERE source='mine'),"
              "(SELECT COUNT(*) FROM puzzles WHERE source='library'),"
              "(SELECT COUNT(DISTINCT puzzle) FROM puzzle_attempts WHERE success=1),"
              "(SELECT COUNT(*) FROM puzzle_attempts WHERE date(at,'localtime')=date('now','localtime')),"
              "(SELECT COALESCE(AVG(success),0) FROM (SELECT success FROM puzzle_attempts ORDER BY id DESC "
              "LIMIT 50)),"
              "(SELECT COUNT(*) FROM puzzles WHERE source='recent')");
    run(q);
    q.next();
    // Par thème : chaque tentative compte pour tous les thèmes du puzzle. Les tentatives
    // sont celles d'un joueur, quelques milliers au plus : on les lit toutes.
    QSqlQuery attempts(db_);
    attempts.prepare("SELECT p.themes,a.success FROM puzzle_attempts a JOIN puzzles p ON p.id=a.puzzle");
    run(attempts);
    QMap<QString, QPair<int, int>> tally; // thème → (tentatives, réussites)
    while (attempts.next())
        for (const auto &theme : attempts.value(0).toString().split(' ', Qt::SkipEmptyParts)) {
            auto &entry = tally[theme];
            ++entry.first;
            entry.second += attempts.value(1).toInt();
        }
    QVariantList themes;
    for (auto it = tally.cbegin(); it != tally.cend(); ++it)
        themes.append(QVariantMap{
            {"tag", it.key()}, {"attempts", it->first}, {"success", qRound(100.0 * it->second / it->first)}});
    return {{"total", q.value(0)},   {"mine", q.value(1)},
            {"library", q.value(2)}, {"recent", q.value(6)}, {"solved", q.value(3)},
            {"today", q.value(4)},   {"recentSuccess", qRound(q.value(5).toDouble() * 100)},
            {"themes", themes},      {"due", duePuzzles()}};
}
QVariantList Database::puzzleOpenings() const {
    // La famille est la première étiquette ; les variantes qui suivent l'affinent. Les
    // tentatives, peu nombreuses, sont comptées à part du gros de la base.
    const QString family = "substr(p.openings,1,instr(p.openings||' ',' ')-1)";
    QSqlQuery q(db_);
    q.prepare(QString("SELECT %1,COUNT(*),SUM(a.success) FROM puzzle_attempts a JOIN puzzles p ON p.id=a.puzzle "
                      "WHERE p.openings<>'' GROUP BY 1").arg(family));
    run(q);
    QHash<QString, QPair<int, int>> tally;
    while (q.next())
        tally[q.value(0).toString()] = {q.value(1).toInt(), q.value(2).toInt()};
    // Une famille trop rare pour remplir une séance est laissée de côté ; sur une petite
    // banque, tout compte.
    q.prepare(QString("SELECT %1,COUNT(*) FROM puzzles p WHERE p.openings<>'' GROUP BY 1 HAVING COUNT(*)>="
                      "MAX(1,(SELECT COUNT(*) FROM puzzles)/50000) ORDER BY 2 DESC").arg(family));
    run(q);
    QVariantList out;
    while (q.next()) {
        const auto [tried, won] = tally.value(q.value(0).toString());
        out << QVariantMap{{"tag", q.value(0)},
                           {"count", q.value(1)},
                           {"attempts", tried},
                           {"success", tried ? qRound(100.0 * won / tried) : 0}};
    }
    return out;
}

QVariantMap Database::dailyPuzzle(const QDate &day) const {
    QSqlQuery q(db_);
    q.prepare("SELECT MIN(id),MAX(id) FROM puzzles WHERE source='lichess'");
    run(q);
    if (!q.next() || q.value(1).isNull())
        return {};
    const qint64 low = q.value(0).toLongLong(), high = q.value(1).toLongLong();
    // Un mélange de la date (Knuth) plutôt que le jour brut : deux jours voisins ne tombent
    // pas sur des puzzles voisins.
    const quint64 seed = quint64(day.toJulianDay()) * 2654435761ULL;
    const qint64 start = low + qint64(seed % quint64(high - low + 1));
    for (const char *order : {"id>=? ORDER BY id", "id<? ORDER BY id DESC"}) {
        q.prepare(QString("SELECT id FROM puzzles WHERE source='lichess' AND rating BETWEEN 1400 AND 2200 AND %1 "
                          "LIMIT 1").arg(order));
        q.addBindValue(start);
        run(q);
        if (q.next())
            return puzzle(q.value(0).toLongLong());
    }
    return {};
}
} // namespace t64

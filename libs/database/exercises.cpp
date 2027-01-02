// SPDX-License-Identifier: AGPL-3.0-or-later
// Les séries de puzzles au choix, leurs notes et étiquettes, et ce que l'on garde de chaque
// exercice : le score, le temps, et les minutes passées dans la semaine.
#include "accuracy.h"
#include "database.h"
#include "writing.h"
#include <QHash>
#include <QRandomGenerator>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>

namespace t64 {
namespace {
// Ce que presque tous les puzzles portent : deux problèmes qui n'ont que cela en commun ne
// se ressemblent pas.
const QSet<QString> &common() {
    static const QSet<QString> tags{"short",  "long",     "veryLong",   "oneMove", "middlegame", "endgame", "opening",
                                    "crushing", "advantage", "equality", "mate",   "master",     "masterVsMaster",
                                    "superGM", "causeTime", "causeCalculation", "causeOpening", "causeEndgame", "peersFind"};
    return tags;
}
QString marks(qsizetype count) {
    return QStringList(count, "?").join(',');
}
} // namespace

void Database::createExerciseTables() {
    sql("CREATE TABLE IF NOT EXISTS puzzle_notes(puzzle INTEGER PRIMARY KEY REFERENCES puzzles(id) ON DELETE CASCADE,"
        "note TEXT NOT NULL DEFAULT '',tags TEXT NOT NULL DEFAULT '')");
    sql("CREATE TABLE IF NOT EXISTS exercise_records(id INTEGER PRIMARY KEY,at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
        "kind TEXT NOT NULL,score REAL NOT NULL,total INTEGER NOT NULL,seconds REAL NOT NULL)");
    sql("CREATE INDEX IF NOT EXISTS exercise_records_kind ON exercise_records(kind,id)");
    sql("CREATE TABLE IF NOT EXISTS work_time(day TEXT NOT NULL,area TEXT NOT NULL,seconds INTEGER NOT NULL,"
        "PRIMARY KEY(day,area)) WITHOUT ROWID");
}

QList<qint64> Database::choosePuzzles(const PuzzleWish &wish, int count) const {
    QString where = " AND rating BETWEEN ? AND ?";
    QVariantList args{std::clamp(wish.min, 0, 4000), std::clamp(wish.max, 0, 4000)};
    if (!wish.source.isEmpty()) {
        where += " AND source=?";
        args << wish.source;
    }
    if (!wish.themes.isEmpty()) {
        QStringList any;
        for (const auto &theme : wish.themes) {
            const bool opening = theme.startsWith("opening:");
            any << QString("(' '||%1||' ') LIKE ?").arg(opening ? "openings" : "themes");
            args << "% " + (opening ? theme.mid(8) : theme) + " %";
        }
        where += " AND (" + any.join(" OR ") + ")";
    }
    if (wish.moves > 0) { // n coups du joueur : 2n-1 demi-coups, donc 2n-2 espaces
        where += " AND length(solution)-length(replace(solution,' ',''))=?";
        args << 2 * wish.moves - 2;
    }
    if (wish.missed)
        where += " AND id IN (SELECT puzzle FROM puzzle_attempts WHERE success=0)";
    if (!wish.tag.isEmpty()) {
        where += " AND id IN (SELECT puzzle FROM puzzle_notes WHERE (' '||tags||' ') LIKE ?)";
        args << "% " + wish.tag + " %";
    }
    QSqlQuery q(db_);
    q.prepare("SELECT MAX(id) FROM puzzles");
    run(q);
    const qint64 last = q.next() ? q.value(0).toLongLong() : 0;
    // Quelques puzzles à partir de huit endroits tirés au sort, plutôt qu'un tri au hasard de
    // toute la banque : sur cinq millions de lignes, l'un est immédiat, l'autre non.
    QSet<qint64> seen;
    QList<qint64> found;
    const auto take = [&](qint64 from, int wanted) {
        q.prepare("SELECT id FROM puzzles WHERE id>=?" + where + " LIMIT ?");
        q.addBindValue(from);
        for (const auto &arg : args)
            q.addBindValue(arg);
        q.addBindValue(wanted);
        run(q);
        int read = 0;
        for (; q.next(); ++read)
            if (const auto id = q.value(0).toLongLong(); !seen.contains(id)) {
                seen.insert(id);
                found << id;
            }
        return read;
    };
    auto *random = QRandomGenerator::global();
    const int part = count / 4 + 1;
    for (int i = 0; i < 8 && found.size() < 2 * count; ++i)
        if (take(1 + random->bounded(std::max<qint64>(1, last)), part) < part)
            break; // rares : autant les lire tous
    if (found.size() < count)
        take(0, std::max(200, 4 * count));
    std::shuffle(found.begin(), found.end(), *random);
    return found.mid(0, count);
}

// Les puzzles qui ressemblent le plus à celui-là : les mêmes motifs, au même moment de la
// partie, à peu près à la même difficulté.
QList<qint64> Database::twinPuzzles(qint64 id, int count) const {
    const auto model = puzzle(id);
    const auto all = model["themes"].toString().split(' ', Qt::SkipEmptyParts);
    PuzzleWish wish;
    QString phase;
    for (const auto &theme : all) {
        if (!common().contains(theme))
            wish.themes << theme;
        if (theme == "opening" || theme == "middlegame" || theme == "endgame")
            phase = theme;
    }
    if (wish.themes.isEmpty() && !phase.isEmpty())
        wish.themes << phase;
    const int rating = model["rating"].toInt();
    wish.min = rating - 400;
    wish.max = rating + 400;
    std::vector<std::pair<int, qint64>> ranked;
    for (const auto other : choosePuzzles(wish, 12 * count)) {
        const auto row = puzzle(other);
        if (other == id || row["source"] == "mine")
            continue;
        const auto themes = row["themes"].toString().split(' ', Qt::SkipEmptyParts);
        int shared = themes.contains(phase) ? 1 : 0;
        for (const auto &theme : wish.themes)
            shared += 2 * themes.contains(theme);
        ranked.emplace_back(-shared, other);
    }
    std::ranges::stable_sort(ranked, {}, &std::pair<int, qint64>::first);
    QList<qint64> ids;
    for (const auto &[score, other] : ranked)
        if (ids.size() < count)
            ids << other;
    return ids;
}

qint64 Database::lastMissedPuzzle() const {
    QSqlQuery q(db_);
    q.prepare("SELECT puzzle FROM puzzle_attempts WHERE success=0 ORDER BY id DESC LIMIT 1");
    run(q);
    if (q.next())
        return q.value(0).toLongLong();
    q.prepare("SELECT id FROM puzzles WHERE source='mine' ORDER BY id DESC LIMIT 1");
    run(q);
    return q.next() ? q.value(0).toLongLong() : 0;
}

QList<qint64> Database::puzzleIds(const QStringList &refs) const {
    QHash<QString, qint64> found;
    for (qsizetype at = 0; at < refs.size(); at += 500) {
        const auto some = refs.mid(at, 500);
        QSqlQuery q(db_);
        q.prepare("SELECT ref,id FROM puzzles WHERE ref IN (" + marks(some.size()) + ")");
        for (const auto &ref : some)
            q.addBindValue(ref);
        run(q);
        while (q.next())
            found[q.value(0).toString()] = q.value(1).toLongLong();
    }
    QList<qint64> ids;
    for (const auto &ref : refs)
        if (const auto id = found.value(ref); id && !ids.contains(id))
            ids << id;
    return ids;
}

int Database::addAttempts(const std::vector<PuzzleAttempt> &attempts) {
    QStringList refs;
    for (const auto &attempt : attempts)
        refs << attempt.ref;
    QSqlQuery q(db_);
    int added = 0;
    lockFor("attempts_add");
    try {
        // Une même tentative relue deux fois ne compte qu'une fois : sa date la désigne.
        q.prepare("INSERT INTO puzzle_attempts(puzzle,success,seconds,rating_after,at) SELECT id,:success,0,rating,:at FROM puzzles "
                  "WHERE ref=:ref AND NOT EXISTS(SELECT 1 FROM puzzle_attempts a WHERE a.puzzle=puzzles.id AND a.at=:at)");
        for (const auto &attempt : attempts) {
            q.bindValue(":success", attempt.success ? 1 : 0);
            q.bindValue(":at", attempt.at.toUTC().toString("yyyy-MM-dd HH:mm:ss"));
            q.bindValue(":ref", attempt.ref);
            run(q);
            added += q.numRowsAffected();
        }
        sql("RELEASE attempts_add");
    } catch (...) {
        sql("ROLLBACK TO attempts_add");
        sql("RELEASE attempts_add");
        throw;
    }
    return added;
}

QVariantMap Database::puzzleNote(qint64 id) const {
    QSqlQuery q(db_);
    q.prepare("SELECT note,tags FROM puzzle_notes WHERE puzzle=?");
    q.addBindValue(id);
    run(q);
    return q.next() ? QVariantMap{{"note", q.value(0)}, {"tags", q.value(1)}} : QVariantMap{};
}

void Database::savePuzzleNote(qint64 id, const QString &note, const QStringList &tags) {
    QStringList clean;
    for (auto tag : tags) {
        tag = tag.trimmed().toLower().replace(' ', '-').left(30);
        if (!tag.isEmpty() && !clean.contains(tag) && clean.size() < 12)
            clean << tag;
    }
    const auto text = note.trimmed().left(2000);
    QSqlQuery q(db_);
    if (text.isEmpty() && clean.isEmpty()) {
        q.prepare("DELETE FROM puzzle_notes WHERE puzzle=?");
        q.addBindValue(id);
    } else {
        q.prepare("INSERT OR REPLACE INTO puzzle_notes(puzzle,note,tags) VALUES(?,?,?)");
        q.addBindValue(id);
        q.addBindValue(filled(text));
        q.addBindValue(filled(clean.join(' ')));
    }
    run(q);
}

QVariantList Database::puzzleTags() const {
    QMap<QString, int> tally;
    QSqlQuery q(db_);
    q.prepare("SELECT tags FROM puzzle_notes WHERE tags<>''");
    run(q);
    while (q.next())
        for (const auto &tag : q.value(0).toString().split(' ', Qt::SkipEmptyParts))
            ++tally[tag];
    QVariantList out;
    for (auto it = tally.cbegin(); it != tally.cend(); ++it)
        out << QVariantMap{{"tag", it.key()}, {"count", it.value()}};
    return out;
}

// La position d'une faute commise pressé par la pendule, et les secondes qu'il restait alors.
QVariantMap Database::hurriedPosition() const {
    QSqlQuery q(db_);
    q.prepare("SELECT p.fen,p.solution,o.ply,o.played,g.pgn,g.id,g.white,g.black,g.date FROM puzzles p JOIN puzzle_origins o "
              "ON o.puzzle=p.id JOIN games g ON g.id=o.game WHERE p.source='mine' AND p.themes LIKE '%causeTime%' "
              "ORDER BY random() LIMIT 8");
    run(q);
    while (q.next()) {
        const auto games = parsePgn(q.value(4).toString().toStdString());
        const auto line = games.empty() ? std::vector<int>{} : games.front().mainline();
        // La pendule s'écrit après le coup : celle d'avant est au coup précédent du même camp.
        const int at = q.value(2).toInt() - 1;
        if (at < 1 || at >= int(line.size()))
            continue;
        const double left = clockSeconds(games.front().nodes[size_t(line[size_t(at)])].comment);
        if (left < 0)
            continue;
        return {{"fen", q.value(0)},     {"solution", q.value(1)}, {"played", q.value(3)}, {"game", q.value(5)},
                {"white", q.value(6)},   {"black", q.value(7)},    {"date", q.value(8)},   {"ply", q.value(2)},
                {"seconds", std::clamp(int(left), 5, 120)}};
    }
    return {};
}

void Database::recordExercise(const QString &kind, double score, int total, double seconds) {
    if (kind.isEmpty() || total <= 0)
        return;
    QSqlQuery q(db_);
    q.prepare("INSERT INTO exercise_records(kind,score,total,seconds) VALUES(?,?,?,?)");
    q.addBindValue(kind.left(60));
    q.addBindValue(std::clamp(score, 0., double(total)));
    q.addBindValue(total);
    q.addBindValue(std::max(0., seconds));
    run(q);
}

// Par exercice, du plus récemment pratiqué au plus ancien : sa courbe (trente séances au plus)
// et ses deux records, la meilleure réussite et le meilleur rythme à réussite entière.
QVariantList Database::exerciseRecords() const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT kind,score,total,seconds,datetime(at,'localtime') FROM exercise_records ORDER BY id DESC LIMIT 5000");
    run(q);
    struct Practice {
        QVariantList rows;
        int count = 0, best = 0;
        double pace = 0;
    };
    QHash<QString, Practice> found;
    QStringList order;
    while (q.next()) {
        const auto kind = q.value(0).toString();
        if (!found.contains(kind))
            order << kind;
        auto &one = found[kind];
        const int percent = qRound(100 * q.value(1).toDouble() / q.value(2).toInt());
        const double pace = q.value(3).toDouble() / q.value(2).toInt();
        ++one.count;
        one.best = std::max(one.best, percent);
        if (percent >= 80 && pace > 0 && (one.pace <= 0 || pace < one.pace))
            one.pace = pace;
        if (one.rows.size() < 30)
            one.rows.prepend(QVariantMap{{"percent", percent}, {"score", q.value(1)}, {"total", q.value(2)},
                                         {"seconds", q.value(3)}, {"date", q.value(4).toString().left(10)}});
    }
    QVariantList out;
    for (const auto &kind : order) {
        const auto &one = found[kind];
        out << QVariantMap{{"kind", kind}, {"count", one.count}, {"best", one.best}, {"pace", one.pace}, {"rows", one.rows}};
    }
    return out;
}

void Database::addWork(const QString &area, int seconds, const QDate &day) {
    if (area.isEmpty() || seconds <= 0)
        return;
    QSqlQuery q(db_);
    q.prepare("INSERT INTO work_time(day,area,seconds) VALUES(?,?,?) ON CONFLICT(day,area) DO UPDATE SET seconds=seconds+excluded.seconds");
    q.addBindValue(day.toString(Qt::ISODate));
    q.addBindValue(area);
    q.addBindValue(seconds);
    run(q);
}

// Les semaines, de la plus ancienne à celle-ci : {monday, seconds, areas: {domaine: secondes}}.
QVariantList Database::workByWeek(int weeks, const QDate &today) const {
    const auto monday = today.addDays(1 - today.dayOfWeek());
    const auto first = monday.addDays(-7 * (std::clamp(weeks, 1, 104) - 1));
    QSqlQuery q(db_);
    q.prepare("SELECT day,area,seconds FROM work_time WHERE day>=?");
    q.addBindValue(first.toString(Qt::ISODate));
    run(q);
    QMap<QDate, QVariantMap> tally;
    while (q.next()) {
        const auto day = QDate::fromString(q.value(0).toString(), Qt::ISODate);
        auto &areas = tally[day.addDays(1 - day.dayOfWeek())];
        const auto area = q.value(1).toString();
        areas[area] = areas.value(area).toInt() + q.value(2).toInt();
    }
    QVariantList out;
    for (auto week = first; week <= monday; week = week.addDays(7)) {
        const auto areas = tally.value(week);
        int total = 0;
        for (const auto &part : areas)
            total += part.toInt();
        out << QVariantMap{{"monday", week.toString(Qt::ISODate)}, {"seconds", total}, {"areas", areas}};
    }
    return out;
}
} // namespace t64

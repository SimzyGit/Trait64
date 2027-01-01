// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qu'on garde à côté des parties : les versions d'une étude, le carnet de tournoi, et les
// élèves d'un entraîneur avec leurs devoirs.
#include "database.h"
#include "require.h"
#include "writing.h"
#include <QDate>
#include <QDateTime>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>

namespace t64 {
namespace {
constexpr int keptVersions = 40, versionMinutes = 10;
QString stamp() { return QDateTime::currentDateTimeUtc().toString(Qt::ISODate); }
QString text(const QVariant &value, int most) {
    return filled(value.toString().trimmed().left(most));
}
// Une case laissée vide n'est pas un zéro.
QVariant measure(const QVariant &value, double low, double high) {
    bool ok = false;
    const double number = value.toDouble(&ok);
    return !ok || value.isNull() ? QVariant() : QVariant(std::clamp(number, low, high));
}
} // namespace

// L'état d'avant est mis de côté quand une séance de travail commence : enregistrer dix fois
// en dix minutes ne fait qu'une version.
void Database::keepVersion(qint64 id, const QString &digest) {
    QSqlQuery q(db_);
    q.prepare("INSERT INTO game_versions(game,saved,pgn) SELECT id,updated,pgn FROM games WHERE id=? AND digest!=? AND updated<?");
    const auto recent = QDateTime::currentDateTimeUtc().addSecs(-60 * versionMinutes).toString(Qt::ISODate);
    q.addBindValue(id);
    q.addBindValue(digest);
    q.addBindValue(recent);
    run(q);
    if (q.numRowsAffected() <= 0)
        return;
    q.prepare("DELETE FROM game_versions WHERE game=? AND id NOT IN(SELECT id FROM game_versions WHERE game=? "
              "ORDER BY id DESC LIMIT ?)");
    q.addBindValue(id);
    q.addBindValue(id);
    q.addBindValue(keptVersions);
    run(q);
}
QVariantList Database::gameVersions(qint64 game) const {
    QSqlQuery q(db_);
    q.prepare("SELECT id,saved FROM game_versions WHERE game=? ORDER BY id DESC");
    q.addBindValue(game);
    run(q);
    QVariantList out;
    while (q.next())
        out << QVariantMap{{"id", q.value(0)}, {"saved", q.value(1)}};
    return out;
}
QString Database::versionPgn(qint64 version) const {
    QSqlQuery q(db_);
    q.prepare("SELECT pgn FROM game_versions WHERE id=?");
    q.addBindValue(version);
    run(q);
    require(q.next(), "Cette version n’existe plus.");
    return q.value(0).toString();
}
QHash<QString, qint64> Database::lichessChapters(const QString &study) const {
    // L'adresse du chapitre est dans [Site] ou dans [ChapterURL] selon l'âge de l'export.
    static const QRegularExpression address(R"re("https://lichess\.org/study/(\w{8}/\w{8})")re");
    QHash<QString, qint64> found;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT id,pgn FROM games WHERE deleted=0 AND pgn LIKE ?");
    q.addBindValue("%lichess.org/study/" + study + "/%");
    run(q);
    while (q.next())
        if (const auto match = address.match(q.value(1).toString()); match.hasMatch() && match.captured(1).startsWith(study + "/"))
            found.insert(match.captured(1), q.value(0).toLongLong());
    return found;
}

QVariantList Database::dueForecast(int days) const {
    QSqlQuery q(db_);
    q.prepare("SELECT COUNT(*) FROM cards WHERE due<=?");
    QVariantList out;
    for (int day = 0; day < days; ++day) {
        q.addBindValue(QDate::currentDate().addDays(day).toString(Qt::ISODate));
        run(q);
        out << (q.next() ? q.value(0).toInt() : 0);
        q.finish();
    }
    return out;
}
QVariantList Database::journal() const {
    QSqlQuery q(db_);
    require(q.exec("SELECT id,date,event,round,sleep,mood,energy,result,opponent,note FROM journal ORDER BY date DESC,id DESC"),
            q.lastError().text());
    QVariantList out;
    while (q.next()) {
        QVariantMap row;
        int column = 0;
        for (const auto &name : {"id", "date", "event", "round", "sleep", "mood", "energy", "result", "opponent", "note"})
            row[name] = q.value(column++);
        out << row;
    }
    return out;
}
qint64 Database::saveJournalEntry(const QVariantMap &entry) {
    const auto date = QDate::fromString(entry["date"].toString(), Qt::ISODate);
    require(date.isValid(), "Date invalide.");
    const auto id = entry["id"].toLongLong();
    QSqlQuery q(db_);
    q.prepare(id ? "UPDATE journal SET date=?,event=?,round=?,sleep=?,mood=?,energy=?,result=?,opponent=?,note=? WHERE id=?"
                 : "INSERT INTO journal(date,event,round,sleep,mood,energy,result,opponent,note) VALUES(?,?,?,?,?,?,?,?,?)");
    for (const auto &value : {QVariant(date.toString(Qt::ISODate)), QVariant(text(entry["event"], 200)), QVariant(text(entry["round"], 20)),
                              measure(entry["sleep"], 0, 24), measure(entry["mood"], 1, 5), measure(entry["energy"], 1, 5),
                              measure(entry["result"], 0, 1), measure(entry["opponent"], 0, 4000), QVariant(text(entry["note"], 4000))})
        q.addBindValue(value);
    if (id)
        q.addBindValue(id);
    run(q);
    return id ? id : q.lastInsertId().toLongLong();
}
void Database::removeJournalEntry(qint64 id) {
    QSqlQuery q(db_);
    q.prepare("DELETE FROM journal WHERE id=?");
    q.addBindValue(id);
    run(q);
}

QVariantList Database::students() const {
    QSqlQuery q(db_);
    require(q.exec("SELECT s.id,s.name,s.elo,s.note,(SELECT COUNT(*) FROM homework h WHERE h.student=s.id),"
                   "(SELECT COUNT(*) FROM homework h WHERE h.student=s.id AND h.returned!='') FROM students s "
                   "ORDER BY s.name COLLATE NOCASE"),
            q.lastError().text());
    QVariantList out;
    while (q.next())
        out << QVariantMap{{"id", q.value(0)}, {"name", q.value(1)}, {"elo", q.value(2)},
                           {"note", q.value(3)}, {"given", q.value(4)}, {"returned", q.value(5)}};
    return out;
}
qint64 Database::saveStudent(const QVariantMap &student) {
    const auto name = text(student["name"], 120);
    require(!name.isEmpty(), "Donnez le nom de l’élève.");
    const auto id = student["id"].toLongLong();
    QSqlQuery q(db_);
    q.prepare(id ? "UPDATE students SET name=?,elo=?,note=? WHERE id=?" : "INSERT INTO students(name,elo,note) VALUES(?,?,?)");
    q.addBindValue(name);
    q.addBindValue(std::clamp(student["elo"].toInt(), 0, 3500));
    q.addBindValue(text(student["note"], 4000));
    if (id)
        q.addBindValue(id);
    run(q);
    return id ? id : q.lastInsertId().toLongLong();
}
void Database::removeStudent(qint64 id) {
    QSqlQuery q(db_);
    q.prepare("DELETE FROM students WHERE id=?");
    q.addBindValue(id);
    run(q);
}
QVariantList Database::homework(qint64 student) const {
    QSqlQuery q(db_);
    q.prepare("SELECT id,uuid,title,created,due,content,answers,returned FROM homework WHERE student=? ORDER BY id DESC");
    q.addBindValue(student);
    run(q);
    QVariantList out;
    while (q.next())
        out << QVariantMap{{"id", q.value(0)}, {"uuid", q.value(1)}, {"title", q.value(2)}, {"created", q.value(3)},
                           {"due", q.value(4)}, {"content", decoded(q.value(5)).toMap()},
                           {"answers", decoded(q.value(6)).toMap()}, {"returned", q.value(7)}};
    return out;
}
qint64 Database::addHomework(qint64 student, const QString &uuid, const QString &title, const QString &due, const QVariantMap &content) {
    QSqlQuery q(db_);
    q.prepare("INSERT INTO homework(uuid,student,title,created,due,content) VALUES(?,?,?,?,?,?)");
    for (const auto &value : {QVariant(uuid), QVariant(student), QVariant(text(title, 200)), QVariant(stamp()),
                              QVariant(text(due, 10)), QVariant(json(content))})
        q.addBindValue(value);
    run(q);
    return q.lastInsertId().toLongLong();
}
void Database::removeHomework(qint64 id) {
    QSqlQuery q(db_);
    q.prepare("DELETE FROM homework WHERE id=?");
    q.addBindValue(id);
    run(q);
}
qint64 Database::returnHomework(const QString &uuid, const QVariantMap &answers) {
    QSqlQuery q(db_);
    q.prepare("UPDATE homework SET answers=?,returned=? WHERE uuid=?");
    q.addBindValue(json(answers));
    q.addBindValue(stamp());
    q.addBindValue(uuid);
    run(q);
    if (q.numRowsAffected() <= 0)
        return 0;
    q.prepare("SELECT student FROM homework WHERE uuid=?");
    q.addBindValue(uuid);
    run(q);
    return q.next() ? q.value(0).toLongLong() : 0;
}
} // namespace t64

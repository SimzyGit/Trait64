// SPDX-License-Identifier: AGPL-3.0-or-later
#include "basewriter.h"
#include "database.h"
#include "parallel.h"
#include "writing.h"
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QThread>
#include <QUuid>
#include <algorithm>
#include <optional>
#include <sstream>
#include <stdexcept>

namespace t64 {
namespace {
} // namespace
void Database::upgradeV4(int originalVersion) {
    if (originalVersion >= 4)
        return;
    if (originalVersion > 0)
        backup(path_ + ".before-v4-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite");
    sql("SAVEPOINT schema4");
    try {
        sql("CREATE TABLE sources(id INTEGER PRIMARY KEY,slug TEXT NOT NULL UNIQUE,title TEXT NOT NULL,"
            "url TEXT NOT NULL,license TEXT NOT NULL,games INTEGER NOT NULL DEFAULT 0)");
        sql("CREATE TABLE source_games(source_id INTEGER NOT NULL REFERENCES sources(id) ON DELETE CASCADE,"
            "game_id INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,PRIMARY KEY(source_id,game_id)) "
            "WITHOUT ROWID");
        sql("CREATE INDEX source_games_game ON source_games(game_id,source_id)");
        sql("CREATE TABLE import_history(id INTEGER PRIMARY KEY,source_id INTEGER REFERENCES sources(id) ON "
            "DELETE SET NULL,"
            "imported TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),"
            "filename TEXT NOT NULL,sha256 TEXT NOT NULL,processed INTEGER NOT NULL,added INTEGER NOT NULL)");
        sql("CREATE INDEX import_history_recent ON import_history(id DESC)");
        sql("CREATE INDEX games_eco_recent ON games(deleted,eco,updated DESC,id DESC)");
        sql("CREATE TRIGGER source_link_add AFTER INSERT ON source_games BEGIN UPDATE sources SET "
            "games=games+COALESCE((SELECT deleted=0 FROM games WHERE id=NEW.game_id),0) WHERE "
            "id=NEW.source_id; END");
        sql("CREATE TRIGGER source_link_remove BEFORE DELETE ON source_games BEGIN UPDATE sources SET "
            "games=games-COALESCE((SELECT deleted=0 FROM games WHERE id=OLD.game_id),0) WHERE "
            "id=OLD.source_id; END");
        sql("CREATE TRIGGER source_game_remove BEFORE DELETE ON games BEGIN DELETE FROM source_games WHERE "
            "game_id=OLD.id; END");
        sql("CREATE TRIGGER source_game_trash AFTER UPDATE OF deleted ON games WHEN OLD.deleted<>NEW.deleted "
            "BEGIN UPDATE sources SET games=games+(NEW.deleted=0)-(OLD.deleted=0) WHERE id IN(SELECT "
            "source_id FROM source_games WHERE game_id=NEW.id); END");
        sql("PRAGMA user_version=4");
        sql("RELEASE schema4");
    } catch (...) {
        sql("ROLLBACK TO schema4");
        sql("RELEASE schema4");
        throw;
    }
}
// Un recueil est une source comme une autre : un nom, des parties, et la recherche de
// la bibliothèque qui sait déjà filtrer dessus. Seule manquait la marque qui le
// distingue d'une base téléchargée, pour que l'onglet Études sache lesquelles montrer.
void Database::upgradeV11(int originalVersion) {
    if (originalVersion >= 11)
        return;
    if (originalVersion > 0)
        backup(path_ + ".before-v11-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite");
    sql("SAVEPOINT schema11");
    try {
        if (!db_.record("sources").contains("kind"))
            sql("ALTER TABLE sources ADD COLUMN kind TEXT NOT NULL DEFAULT ''");
        sql("PRAGMA user_version=11");
        sql("RELEASE schema11");
    } catch (...) {
        sql("ROLLBACK TO schema11");
        sql("RELEASE schema11");
        throw;
    }
}
// L'usage d'un recueil, pour que les chapitres d'une étude ne passent plus pour des
// joueurs. Les recueils venus de l'onglet Études sont des études jusqu'à preuve du
// contraire ; le reste, des parties.
void Database::upgradeV14(int originalVersion) {
    if (originalVersion >= 14)
        return;
    sql("SAVEPOINT schema14");
    try {
        if (!db_.record("sources").contains("purpose")) {
            sql("ALTER TABLE sources ADD COLUMN purpose TEXT NOT NULL DEFAULT 'games'");
            sql("UPDATE sources SET purpose='study' WHERE kind='study'");
        }
        sql("PRAGMA user_version=14");
        sql("RELEASE schema14");
    } catch (...) {
        sql("ROLLBACK TO schema14");
        sql("RELEASE schema14");
        throw;
    }
}
// L'ordre des chapitres d'un recueil. Vide, il suit l'import (l'identifiant des parties) ;
// un chapitre ajouté ou déplacé reçoit son rang, sans copie de sauvegarde : rien
// d'existant ne change.
void Database::upgradeV19(int originalVersion) {
    if (originalVersion >= 19)
        return;
    sql("SAVEPOINT schema19");
    try {
        if (!db_.record("source_games").contains("ord"))
            sql("ALTER TABLE source_games ADD COLUMN ord INTEGER");
        sql("PRAGMA user_version=19");
        sql("RELEASE schema19");
    } catch (...) {
        sql("ROLLBACK TO schema19");
        sql("RELEASE schema19");
        throw;
    }
}
qint64 Database::createCollection(const QString &title) {
    return registerSource({{"id", "study:" + QUuid::createUuid().toString(QUuid::WithoutBraces)},
                           {"title", title},
                           {"kind", "import"},
                           {"purpose", "study"}});
}
QVariantList Database::sourceChapters(qint64 source, int limit) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT g.id,g.white,g.black,g.event,g.date,g.result FROM source_games s JOIN games g ON "
              "g.id=s.game_id WHERE s.source_id=? AND g.deleted=0 ORDER BY COALESCE(s.ord,s.game_id),s.game_id "
              "LIMIT ?");
    q.addBindValue(source);
    q.addBindValue(std::clamp(limit, 1, 100000));
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"id", q.value(0)},   {"white", q.value(1)}, {"black", q.value(2)},
                            {"event", q.value(3)}, {"date", q.value(4)},  {"result", q.value(5)}};
    return rows;
}
qint64 Database::addChapter(qint64 source, const Game &game) {
    lockFor("add_chapter");
    try {
        const auto id = save(game);
        QSqlQuery q(db_);
        q.prepare("INSERT OR IGNORE INTO source_games(source_id,game_id,ord) SELECT ?,?,COALESCE(MAX("
                  "COALESCE(ord,game_id)),0)+1 FROM source_games WHERE source_id=?");
        q.addBindValue(source);
        q.addBindValue(id);
        q.addBindValue(source);
        run(q);
        sql("RELEASE add_chapter");
        return id;
    } catch (...) {
        sql("ROLLBACK TO add_chapter");
        sql("RELEASE add_chapter");
        throw;
    }
}
bool Database::moveChapter(qint64 source, qint64 game, int delta) {
    // La liste entière est renumérotée : un recueil compte au plus quelques centaines de
    // chapitres, et des rangs contigus évitent tout cas particulier.
    QList<qint64> order;
    {
        QSqlQuery q(db_);
        q.setForwardOnly(true);
        q.prepare("SELECT game_id FROM source_games WHERE source_id=? ORDER BY COALESCE(ord,game_id),game_id");
        q.addBindValue(source);
        run(q);
        while (q.next())
            order << q.value(0).toLongLong();
    }
    const auto from = order.indexOf(game);
    const auto to = from + delta;
    if (from < 0 || delta == 0 || to < 0 || to >= order.size())
        return false;
    order.move(from, to);
    lockFor("move_chapter");
    try {
        QSqlQuery q(db_);
        q.prepare("UPDATE source_games SET ord=? WHERE source_id=? AND game_id=?");
        for (int i = 0; i < order.size(); ++i) {
            q.bindValue(0, i + 1);
            q.bindValue(1, source);
            q.bindValue(2, order[i]);
            run(q);
        }
        sql("RELEASE move_chapter");
        return true;
    } catch (...) {
        sql("ROLLBACK TO move_chapter");
        sql("RELEASE move_chapter");
        throw;
    }
}
bool Database::removeChapter(qint64 source, qint64 game) {
    lockFor("remove_chapter");
    try {
        QSqlQuery q(db_);
        q.prepare("DELETE FROM source_games WHERE source_id=? AND game_id=?");
        q.addBindValue(source);
        q.addBindValue(game);
        run(q);
        q.prepare("UPDATE games SET deleted=1 WHERE id=? AND deleted=0 AND id NOT IN(SELECT game_id FROM "
                  "source_games)");
        q.addBindValue(game);
        run(q);
        const bool trashed = q.numRowsAffected() > 0;
        sql("RELEASE remove_chapter");
        return trashed;
    } catch (...) {
        sql("ROLLBACK TO remove_chapter");
        sql("RELEASE remove_chapter");
        throw;
    }
}
void Database::setSourcePurpose(qint64 source, const QString &purpose) {
    if (purpose != "games" && purpose != "study")
        throw std::runtime_error("Usage de recueil inconnu.");
    QSqlQuery q(db_);
    q.prepare("UPDATE sources SET purpose=? WHERE id=?");
    q.addBindValue(purpose);
    q.addBindValue(source);
    run(q);
}
int Database::removeSource(qint64 source) {
    lockFor("remove_source");
    try {
        QSqlQuery q(db_);
        q.prepare(
            "UPDATE games SET deleted=1 WHERE +deleted=0 AND id IN(SELECT game_id FROM source_games WHERE "
            "source_id=?) AND NOT EXISTS(SELECT 1 FROM source_games o WHERE o.game_id=games.id AND o.source_id<>?)");
        q.addBindValue(source);
        q.addBindValue(source);
        run(q);
        const int trashed = q.numRowsAffected();
        for (const auto *statement : {"DELETE FROM source_games WHERE source_id=?",
                                      "UPDATE import_history SET source_id=NULL WHERE source_id=?",
                                      "DELETE FROM sources WHERE id=?"}) {
            QSqlQuery step(db_);
            step.prepare(statement);
            step.addBindValue(source);
            run(step);
        }
        sql("RELEASE remove_source");
        return trashed;
    } catch (...) {
        sql("ROLLBACK TO remove_source");
        sql("RELEASE remove_source");
        throw;
    }
}
int Database::excludePlayer(qint64 source, const QString &name) {
    const auto player = name.simplified();
    if (!source || player.isEmpty())
        return 0;
    lockFor("exclude_player");
    try {
        QSqlQuery add(db_);
        add.prepare("INSERT OR IGNORE INTO source_exclusions(source_id,name) VALUES(?,?)");
        add.addBindValue(source);
        add.addBindValue(player);
        run(add);
        // Les parties du joueur quittent la base ; celles qu'aucune autre base ne garde vont
        // à la corbeille, comme à la suppression d'une base.
        sql("CREATE TEMP TABLE IF NOT EXISTS excluded_games(id INTEGER PRIMARY KEY)");
        sql("DELETE FROM excluded_games");
        QSqlQuery pick(db_);
        pick.prepare("INSERT INTO excluded_games SELECT s.game_id FROM source_games s JOIN games g ON "
                     "g.id=s.game_id WHERE s.source_id=? AND (g.white=? COLLATE NOCASE OR g.black=? "
                     "COLLATE NOCASE)");
        pick.addBindValue(source);
        pick.addBindValue(player);
        pick.addBindValue(player);
        run(pick);
        QSqlQuery unlink(db_);
        unlink.prepare("DELETE FROM source_games WHERE source_id=? AND game_id IN(SELECT id FROM excluded_games)");
        unlink.addBindValue(source);
        run(unlink);
        const int removed = unlink.numRowsAffected();
        sql("UPDATE games SET deleted=1 WHERE deleted=0 AND id IN(SELECT id FROM excluded_games) AND id NOT "
            "IN(SELECT game_id FROM source_games)");
        sql("DELETE FROM excluded_games");
        sql("RELEASE exclude_player");
        return removed;
    } catch (...) {
        sql("ROLLBACK TO exclude_player");
        sql("RELEASE exclude_player");
        throw;
    }
}
void Database::includePlayer(qint64 source, const QString &name) {
    QSqlQuery q(db_);
    q.prepare("DELETE FROM source_exclusions WHERE source_id=? AND name=?");
    q.addBindValue(source);
    q.addBindValue(name.simplified());
    run(q);
}
std::function<bool(const Game &)> Database::exclusionFilter(qint64 source) const {
    QSet<QString> names;
    for (const auto &name : excludedPlayers(source))
        names.insert(name.toCaseFolded());
    if (names.isEmpty())
        return [](const Game &) { return false; };
    return [names](const Game &game) {
        for (const char *side : {"White", "Black"}) {
            const auto it = game.tags.find(side);
            if (it != game.tags.end() &&
                names.contains(QString::fromStdString(it->second).simplified().toCaseFolded()))
                return true;
        }
        return false;
    };
}
qint64 Database::addGameToSource(const QVariantMap &source, const Game &game) {
    lockFor("add_to_source");
    try {
        const auto id = save(game);
        linkSource(registerSource(source), id);
        sql("RELEASE add_to_source");
        return id;
    } catch (...) {
        sql("ROLLBACK TO add_to_source");
        sql("RELEASE add_to_source");
        throw;
    }
}
int Database::playerGameCount(const QString &name) const {
    QSqlQuery q(db_);
    q.prepare("SELECT (SELECT COUNT(*) FROM games WHERE deleted=0 AND white=?)+(SELECT COUNT(*) FROM games WHERE "
              "deleted=0 AND black=?)");
    q.addBindValue(name);
    q.addBindValue(name);
    run(q);
    return q.next() ? q.value(0).toInt() : 0;
}
QHash<QString, QString> Database::playerCountries() const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT name,country FROM player_countries WHERE country<>''");
    run(q);
    QHash<QString, QString> out;
    while (q.next())
        out.insert(q.value(0).toString().toLower(), q.value(1).toString());
    return out;
}
void Database::savePlayerCountries(const QHash<QString, QString> &countries) {
    lockFor("player_countries");
    try {
        QSqlQuery q(db_);
        q.prepare("INSERT OR REPLACE INTO player_countries(name,country) VALUES(?,?)");
        for (auto it = countries.cbegin(); it != countries.cend(); ++it) {
            q.addBindValue(it.key().left(100));
            q.addBindValue(it.value().left(12));
            run(q);
        }
        sql("RELEASE player_countries");
    } catch (...) {
        sql("ROLLBACK TO player_countries");
        sql("RELEASE player_countries");
        throw;
    }
}
QStringList Database::opponentsWithoutCountry(const QStringList &names, const QString &platform,
                                              int limit) const {
    if (names.isEmpty())
        return {};
    QStringList marks;
    for (qsizetype i = 0; i < names.size(); ++i)
        marks << "?";
    const auto in = marks.join(',');
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT o,COUNT(*) n FROM(SELECT CASE WHEN white COLLATE NOCASE IN (" + in +
              ") THEN black ELSE white END o FROM games WHERE deleted=0 AND site LIKE ? AND (white COLLATE NOCASE "
              "IN (" + in + ") OR black COLLATE NOCASE IN (" + in +
              "))) WHERE o<>'' AND o NOT IN (SELECT name FROM player_countries) GROUP BY o ORDER BY n DESC "
              "LIMIT ?");
    for (const auto &n : names)
        q.addBindValue(n);
    q.addBindValue(platform == "lichess" ? "%lichess%" : "%chess.com%");
    for (int i = 0; i < 2; ++i)
        for (const auto &n : names)
            q.addBindValue(n);
    q.addBindValue(std::clamp(limit, 1, 1000));
    run(q);
    QStringList out;
    while (q.next())
        out << q.value(0).toString();
    return out;
}
QStringList Database::excludedPlayers(qint64 source) const {
    QSqlQuery q(db_);
    q.prepare("SELECT name FROM source_exclusions WHERE source_id=? ORDER BY name");
    q.addBindValue(source);
    run(q);
    QStringList names;
    while (q.next())
        names << q.value(0).toString();
    return names;
}
QVariantList Database::sourcePlayers(qint64 source, const QString &filter, int limit) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT name,COUNT(*) n FROM(SELECT g.white name FROM source_games s JOIN games g ON g.id=s.game_id "
              "WHERE s.source_id=? AND g.deleted=0 UNION ALL SELECT g.black FROM source_games s JOIN games g ON "
              "g.id=s.game_id WHERE s.source_id=? AND g.deleted=0) WHERE name LIKE ? ESCAPE '\\' AND "
              "name<>'' GROUP BY name ORDER BY n DESC,name LIMIT ?");
    auto pattern = filter.simplified();
    pattern.replace('\\', "\\\\").replace('%', "\\%").replace('_', "\\_");
    q.addBindValue(source);
    q.addBindValue(source);
    q.addBindValue('%' + pattern + '%');
    q.addBindValue(std::clamp(limit, 1, 200));
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"name", q.value(0)}, {"games", q.value(1)}};
    return rows;
}
QString Database::sourceList(const QVariantMap &filters) {
    QStringList ids;
    for (const auto &value : filters.value("sourceIds").toList())
        if (const auto id = value.toLongLong(); id > 0)
            ids << QString::number(id);
    if (ids.isEmpty() && filters.value("sourceId").toLongLong() > 0)
        ids << QString::number(filters["sourceId"].toLongLong());
    return ids.join(',');
}
QVariantMap Database::mergeSources(const QString &title, const QList<qint64> &sources, bool unique,
                                   const std::function<bool()> &keepGoing) {
    const auto name = title.trimmed();
    if (name.isEmpty())
        throw std::runtime_error("Donnez un nom à la nouvelle base.");
    const auto chosen = QSet<qint64>(sources.begin(), sources.end());
    if (chosen.size() < 2)
        throw std::runtime_error("Choisissez au moins deux bases à fusionner.");
    QStringList ids, licenses;
    bool study = true;
    int found = 0;
    for (const auto &value : this->sources()) {
        const auto base = value.toMap();
        if (!chosen.contains(base["id"].toLongLong()))
            continue;
        ++found;
        study = study && base["purpose"] == "study";
        if (const auto license = base["license"].toString(); !license.isEmpty() && !licenses.contains(license))
            licenses << license;
    }
    if (found != chosen.size())
        throw std::runtime_error("Une des bases choisies n’existe plus.");
    for (const auto id : chosen)
        ids << QString::number(id);
    const auto check = [&] {
        if (keepGoing && !keepGoing())
            throw std::runtime_error("Fusion interrompue : aucune base créée.");
    };
    lockFor("merge_sources");
    try {
        const auto id = registerSource({{"id", "merge:" + QUuid::createUuid().toString(QUuid::WithoutBraces)},
                                        {"title", name},
                                        {"license", licenses.isEmpty() ? QString("") : licenses.join(" · ")},
                                        {"purpose", study ? "study" : "games"}});
        check();
        // L'exemplaire gardé est celui dont le PGN est le plus long : commentaires, pendules
        // et variantes comprises. « Carlsen, Magnus » et « Carlsen, M. » sont le même joueur.
        const QString members = "SELECT DISTINCT s.game_id FROM source_games s JOIN games g ON g.id=s.game_id "
                                "WHERE s.source_id IN(" +
                                ids.join(',') + ") AND g.deleted=0";
        const QString best =
            "SELECT id FROM(SELECT g.id id,MAX(length(g.pgn)) FROM games g WHERE g.id IN(" + members +
            ") GROUP BY g.fingerprint,g.date,lower(substr(g.white,1,instr(g.white||',',',')-1)),"
            "lower(substr(g.black,1,instr(g.black||',',',')-1)),CASE WHEN g.plies>0 THEN 0 ELSE g.id END)";
        QSqlQuery q(db_);
        q.prepare("INSERT OR IGNORE INTO source_games(source_id,game_id) SELECT ?,* FROM(" +
                  (unique ? best : members) + ")");
        q.addBindValue(id);
        run(q);
        check();
        QSqlQuery count(db_);
        count.prepare("SELECT (SELECT games FROM sources WHERE id=?),(SELECT COUNT(*) FROM(" + members + "))");
        count.addBindValue(id);
        run(count);
        count.next();
        const auto kept = count.value(0).toLongLong(), all = count.value(1).toLongLong();
        count.finish();
        sql("RELEASE merge_sources");
        return {{"id", id}, {"games", kept}, {"duplicates", all - kept}};
    } catch (...) {
        sql("ROLLBACK TO merge_sources");
        sql("RELEASE merge_sources");
        throw;
    }
}
qint64 Database::registerSource(const QVariantMap &source) {
    if (source.value("id").toString().isEmpty())
        return 0;
    QSqlQuery q(db_);
    // L'usage choisi pour un recueil déjà connu reste le sien : relire le fichier ne le
    // remet pas à sa valeur par défaut. Un usage donné explicitement (l'import étiqueté)
    // l'emporte, lui.
    const bool explicitPurpose = source.contains("purpose");
    q.prepare(
        QString(
            "INSERT INTO sources(slug,title,url,license,kind,purpose) VALUES(?,?,?,?,?,?) ON CONFLICT(slug) "
            "DO UPDATE SET title=excluded.title,url=excluded.url,license=excluded.license,"
            "kind=excluded.kind") +
        (explicitPurpose ? ",purpose=excluded.purpose" : ""));
    q.addBindValue(source["id"].toString().left(200));
    q.addBindValue(source["title"].toString().left(300));
    q.addBindValue(source.value("source", QString("")).toString().left(2048));
    q.addBindValue(source.value("license", QString("")).toString().left(1000));
    q.addBindValue(source.value("kind", QString("")).toString().left(40));
    const auto purpose =
        source.value("purpose", source.value("kind").toString() == "study" ? "study" : "games").toString();
    q.addBindValue(purpose == "study" ? "study" : "games");
    run(q);
    q.prepare("SELECT id FROM sources WHERE slug=?");
    q.addBindValue(source["id"].toString().left(200));
    run(q);
    if (!q.next())
        throw std::runtime_error("Source introuvable.");
    return q.value(0).toLongLong();
}
void Database::moveSourcePath(const QString &from, const QString &to) {
    // Un fichier, ou tout ce qui vit sous un dossier : renommer le dossier déplace ses
    // fichiers, et leurs recueils doivent suivre. La comparaison par préfixe se fait à la
    // main — LIKE prendrait « _ » et « % » des noms de fichiers pour des jokers.
    QSqlQuery q(db_);
    q.prepare("UPDATE sources SET url = ? || substr(url, length(?) + 1) "
              "WHERE url = ? OR substr(url, 1, length(?) + 1) = ? || '/'");
    q.addBindValue(to);
    q.addBindValue(from);
    q.addBindValue(from);
    q.addBindValue(from);
    q.addBindValue(from);
    run(q);
}
void Database::linkSourceFile(qint64 source, const QString &path) {
    QSqlQuery q(db_);
    q.prepare("UPDATE sources SET kind='study',url=? WHERE id=?");
    q.addBindValue(path);
    q.addBindValue(source);
    run(q);
}
QString Database::sourceFile(qint64 source) const {
    QSqlQuery q(db_);
    q.prepare("SELECT url FROM sources WHERE id=? AND kind='study'");
    q.addBindValue(source);
    run(q);
    return q.next() ? q.value(0).toString() : QString();
}
qint64 Database::studyOf(qint64 game, qint64 prefer) const {
    if (game <= 0)
        return 0;
    QSqlQuery q(db_);
    q.prepare("SELECT s.source_id FROM source_games s JOIN sources o ON o.id=s.source_id WHERE s.game_id=? AND "
              "(o.kind='study' OR (o.kind='import' AND o.purpose='study')) ORDER BY s.source_id=? DESC,s.source_id "
              "LIMIT 1");
    q.addBindValue(game);
    q.addBindValue(prefer);
    run(q);
    return q.next() ? q.value(0).toLongLong() : 0;
}
void Database::linkSource(qint64 source, qint64 game) {
    if (!source)
        return;
    static const QString link = "INSERT OR IGNORE INTO source_games(source_id,game_id) VALUES(?,?)";
    auto &q = statement(link);
    q.bindValue(0, source);
    q.bindValue(1, game);
    run(q);
}
void Database::recordImport(qint64 source, const QString &file, const QString &digest, int processed,
                            int added) {
    QSqlQuery q(db_);
    q.prepare("INSERT INTO import_history(source_id,filename,sha256,processed,added) VALUES(?,?,?,?,?)");
    q.addBindValue(source ? QVariant(source) : QVariant());
    q.addBindValue(file);
    q.addBindValue(digest);
    q.addBindValue(processed);
    q.addBindValue(added);
    run(q);
}
QVariantList Database::sources() const {
    QSqlQuery q(db_);
    q.prepare("SELECT s.id,s.slug,s.title,s.url,s.license,s.games,s.kind,s.purpose,s.tags,s.folder "
              "FROM sources s ORDER BY s.title");
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"id", q.value(0)},
                            {"slug", q.value(1)},
                            {"title", q.value(2)},
                            {"source", q.value(3)},
                            {"license", q.value(4)},
                            {"games", q.value(5)},
                            {"kind", q.value(6)},
                            {"purpose", q.value(7)},
                            {"tags", q.value(8).toString().split(',', Qt::SkipEmptyParts)},
                            {"folder", q.value(9)}};
    return rows;
}
void Database::setFolder(const QVariantList &sources, const QString &folder) {
    QStringList levels;
    for (const auto &level : folder.split('/'))
        if (const auto clean = level.simplified().left(60); !clean.isEmpty() && levels.size() < 6)
            levels << clean;
    QSqlQuery q(db_);
    q.prepare("UPDATE sources SET folder=? WHERE id=?");
    for (const auto &id : sources) {
        q.bindValue(0, levels.join('/'));
        q.bindValue(1, id);
        run(q);
    }
}
QVariantList Database::bookmarks() const {
    QSqlQuery q(db_);
    q.prepare("SELECT b.id,b.name,b.fen,COALESCE(g.id,0),b.path FROM bookmarks b LEFT JOIN games g ON "
              "g.id=b.game AND g.deleted=0 ORDER BY b.id DESC");
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"id", q.value(0)},
                            {"name", q.value(1)},
                            {"fen", q.value(2)},
                            {"game", q.value(3)},
                            {"path", q.value(4).toString().split(' ', Qt::SkipEmptyParts)}};
    return rows;
}
QVariantMap Database::bookmark(qint64 id) const {
    for (const auto &row : bookmarks())
        if (row.toMap()["id"].toLongLong() == id)
            return row.toMap();
    return {};
}
void Database::addBookmark(const QString &name, const QString &fen, qint64 game, const QStringList &path) {
    QSqlQuery q(db_);
    q.prepare("INSERT INTO bookmarks(name,fen,game,path) VALUES(?,?,?,?)");
    q.addBindValue(name);
    q.addBindValue(fen);
    q.addBindValue(game > 0 ? QVariant(game) : QVariant());
    q.addBindValue(path.join(' '));
    run(q);
}
void Database::removeBookmark(qint64 id) {
    QSqlQuery q(db_);
    q.prepare("DELETE FROM bookmarks WHERE id=?");
    q.addBindValue(id);
    run(q);
}
QVariantList Database::importHistory() const {
    QSqlQuery q(db_);
    q.prepare("SELECT h.id,COALESCE(s.title,''),h.imported,h.filename,h.sha256,h.processed,h.added "
              "FROM import_history h LEFT JOIN sources s ON s.id=h.source_id ORDER BY h.id DESC LIMIT 200");
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"id", q.value(0)},   {"title", q.value(1)},  {"date", q.value(2)},
                            {"file", q.value(3)}, {"sha256", q.value(4)}, {"processed", q.value(5)},
                            {"added", q.value(6)}};
    return rows;
}
void Database::exportSource(QIODevice &output, qint64 source) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT g.pgn FROM source_games s JOIN games g ON g.id=s.game_id WHERE s.source_id=? AND "
              "g.deleted=0 ORDER BY COALESCE(s.ord,s.game_id),s.game_id");
    q.addBindValue(source);
    run(q);
    while (q.next()) {
        const auto bytes = q.value(0).toString().toUtf8() + '\n';
        if (output.write(bytes) != bytes.size())
            throw std::runtime_error(output.errorString().toStdString());
    }
    if (q.lastError().isValid())
        throw std::runtime_error(q.lastError().text().toStdString());
}
int Database::exportTo(BaseWriter &writer, qint64 source, const std::function<bool(int)> &progress) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare(source ? "SELECT g.pgn FROM source_games s JOIN games g ON g.id=s.game_id WHERE s.source_id=? AND "
                       "g.deleted=0 ORDER BY COALESCE(s.ord,s.game_id),s.game_id"
                     : "SELECT pgn FROM games WHERE deleted=0 ORDER BY id");
    if (source)
        q.addBindValue(source);
    run(q);
    // Relire les coups coûte bien plus que les écrire : on les relit par paquets, sur tous
    // les cœurs, et ils reviennent dans l'ordre.
    const int workers = std::clamp(QThread::idealThreadCount() - 1, 1, 8);
    int skipped = 0, read = 0;
    for (bool more = q.next(); more;) {
        std::string batch;
        int games = 0;
        for (; more && games < 4000 && batch.size() < 16u << 20; ++games, more = q.next())
            batch += q.value(0).toString().toStdString() + "\n";
        std::istringstream in(std::move(batch));
        const auto parse = [](const std::string &text) -> std::optional<Game> {
            try {
                return std::move(parsePgn(text, 1).at(0));
            } catch (const std::exception &) {
                return {};
            }
        };
        transformPgnParallel<std::optional<Game>>(in, workers, parse, [&](std::optional<Game> &&game, uint64_t) {
            try {
                if (!game)
                    throw Unwritable("Partie illisible.");
                writer.add(*game);
            } catch (const Unwritable &) {
                ++skipped;
            }
        });
        read += games;
        if (progress && !progress(read))
            throw std::runtime_error("Export annulé.");
    }
    if (q.lastError().isValid())
        throw std::runtime_error(q.lastError().text().toStdString());
    return skipped;
}
} // namespace t64

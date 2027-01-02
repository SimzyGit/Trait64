// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cancellation.h"
#include "writing.h"
#include "database.h"
#include "scheduling.h"
#include "require.h"
#include <QDate>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QHash>
#include <QSet>
#include <QSqlQuery>
#include <QUuid>
#include <deque>
#include <functional>
#include <memory>
#include <set>
#include <sstream>
#include <stdexcept>

namespace t64 {
namespace {
void checkpoint(const RepertoireProgress &progress, qint64 count) {
    require(!progress || progress(count), "Traitement du répertoire annulé.");
}
QString str(const std::string &v) {
    return QString::fromStdString(v);
}
QString key(const QString &fen) {
    return str(positionKey(fen.toStdString()));
}
QString title(const QString &name) {
    const auto text = name.trimmed();
    require(!text.isEmpty() && text.size() <= 200, "Nom du répertoire : 1 à 200 caractères.");
    return text;
}
} // namespace

void Database::upgradeV6(int originalVersion) {
    if (originalVersion >= 6)
        return;
    if (originalVersion > 0)
        backup(path_ + ".before-v6-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite");
    sql("SAVEPOINT schema6");
    try {
        sql("CREATE TABLE repertoires(id INTEGER PRIMARY KEY,name TEXT NOT NULL,white INTEGER NOT NULL,"
            "variant INTEGER NOT NULL,root TEXT NOT NULL,root_comment TEXT NOT NULL)");
        sql("CREATE TABLE repertoire_positions(repertoire INTEGER NOT NULL REFERENCES repertoires(id) ON "
            "DELETE CASCADE,key TEXT NOT NULL,fen TEXT NOT NULL,white INTEGER NOT NULL,"
            "due TEXT NOT NULL DEFAULT (date('now','localtime')),interval INTEGER NOT NULL DEFAULT 0,"
            "reviews INTEGER NOT NULL DEFAULT 0,successes INTEGER NOT NULL DEFAULT 0,"
            "PRIMARY KEY(repertoire,key)) WITHOUT ROWID");
        sql("CREATE INDEX repertoire_due ON repertoire_positions(repertoire,due,key)");
        sql("CREATE TABLE repertoire_moves(repertoire INTEGER NOT NULL,key TEXT NOT NULL,uci TEXT NOT NULL,"
            "target TEXT NOT NULL,san TEXT NOT NULL,note TEXT NOT NULL,nags TEXT NOT NULL DEFAULT "
            "'',priority INTEGER NOT NULL,"
            "model INTEGER REFERENCES games(id) ON DELETE SET NULL,PRIMARY KEY(repertoire,key,uci),"
            "FOREIGN KEY(repertoire,key) REFERENCES repertoire_positions(repertoire,key) ON DELETE CASCADE,"
            "FOREIGN KEY(repertoire,target) REFERENCES repertoire_positions(repertoire,key) ON DELETE "
            "CASCADE) "
            "WITHOUT ROWID");
        sql("CREATE INDEX repertoire_targets ON repertoire_moves(repertoire,target)");
        sql("CREATE TABLE repertoire_reviews(id INTEGER PRIMARY KEY,repertoire INTEGER NOT NULL REFERENCES "
            "repertoires(id) ON DELETE CASCADE,key TEXT NOT NULL,success INTEGER NOT NULL,"
            "reviewed TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')))");
        sql("PRAGMA user_version=6");
        sql("RELEASE schema6");
    } catch (...) {
        sql("ROLLBACK TO schema6");
        sql("RELEASE schema6");
        throw;
    }
}

qint64 Database::createRepertoire(const QString &name, bool white, const Game &root,
                                  const RepertoireProgress &progress, qint64 model) {
    checkpoint(progress, 0);
    const auto validated = title(name);
    checkedBoard(root.nodes.at(0).fen, root.chess960);
    lockFor("create_repertoire");
    try {
        QSqlQuery q(db_);
        q.prepare("INSERT INTO repertoires(name,white,variant,root,root_comment) VALUES(?,?,?,?,?)");
        q.addBindValue(validated);
        q.addBindValue(white);
        q.addBindValue(root.chess960);
        q.addBindValue(str(root.nodes[0].fen));
        q.addBindValue(str(root.nodes[0].comment));
        run(q);
        const auto id = q.lastInsertId().toLongLong();
        addToRepertoire(id, root, model, progress);
        sql("RELEASE create_repertoire");
        return id;
    } catch (...) {
        sql("ROLLBACK TO create_repertoire");
        sql("RELEASE create_repertoire");
        throw;
    }
}

QVariantMap Database::repertoire(qint64 id) const {
    QSqlQuery q(db_);
    q.prepare("SELECT name,white,variant,root,root_comment FROM repertoires WHERE id=?");
    q.addBindValue(id);
    run(q);
    require(q.next(), "Répertoire introuvable.");
    return {{"id", id},           {"name", q.value(0)},       {"white", q.value(1)}, {"chess960", q.value(2)},
            {"root", q.value(3)}, {"rootComment", q.value(4)}};
}

QVariantList Database::repertoires() const {
    QSqlQuery q(db_);
    q.prepare("SELECT r.id,r.name,r.white,r.variant,COUNT(p.key),"
              "COALESCE(SUM(p.due<=date('now','localtime')),0),COALESCE(SUM(p.reviews),0),"
              "COALESCE(SUM(p.successes),0),r.tags FROM repertoires r LEFT JOIN repertoire_positions p ON "
              "p.repertoire=r.id AND p.white=r.white AND EXISTS(SELECT 1 FROM repertoire_moves m WHERE "
              "m.repertoire=p.repertoire AND m.key=p.key) GROUP BY r.id ORDER BY r.name,r.id");
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"id", q.value(0)},
                            {"name", q.value(1)},
                            {"white", q.value(2)},
                            {"chess960", q.value(3)},
                            {"positions", q.value(4)},
                            {"due", q.value(5)},
                            {"reviews", q.value(6)},
                            {"successes", q.value(7)},
                            {"tags", q.value(8).toString().split(',', Qt::SkipEmptyParts)}};
    return rows;
}

void Database::renameRepertoire(qint64 id, const QString &name) {
    QSqlQuery q(db_);
    q.prepare("UPDATE repertoires SET name=? WHERE id=?");
    q.addBindValue(title(name));
    q.addBindValue(id);
    run(q);
}
void Database::deleteRepertoire(qint64 id) {
    QSqlQuery q(db_);
    q.prepare("DELETE FROM repertoires WHERE id=?");
    q.addBindValue(id);
    run(q);
}

void Database::addToRepertoire(qint64 id, const Game &game, qint64 model,
                               const RepertoireProgress &progress) {
    checkpoint(progress, 0);
    const auto rep = repertoire(id);
    require(rep["chess960"].toBool() == game.chess960, "Variante incompatible avec ce répertoire.");
    const auto rootKey = key(str(game.nodes.at(0).fen));
    QSqlQuery known(db_);
    known.prepare("SELECT 1 FROM repertoire_positions WHERE repertoire=? AND key=?");
    known.addBindValue(id);
    known.addBindValue(rootKey);
    run(known);
    require(rootKey == key(rep["root"].toString()) || known.next(),
            "L’étude doit commencer à la racine ou à une position déjà présente dans le répertoire.");
    known.finish();
    lockFor("repertoire_merge");
    try {
        // Only reachable nodes: deleted variations remain in the study's backing vector.
        std::vector<int> reachable{0};
        for (size_t i = 0; i < reachable.size(); ++i) {
            checkpoint(progress, i);
            const auto &node = game.nodes.at(reachable[i]);
            QSqlQuery q(db_);
            q.prepare("INSERT OR IGNORE INTO repertoire_positions(repertoire,key,fen,white) VALUES(?,?,?,?)");
            q.addBindValue(id);
            q.addBindValue(key(str(node.fen)));
            q.addBindValue(str(node.fen));
            q.addBindValue(checkedBoard(node.fen, game.chess960).sideToMove() == chess::Color::WHITE);
            run(q);
            require(node.children.size() <= 100000 - reachable.size(),
                    "Répertoire : étude limitée à 100 000 positions.");
            for (int child : node.children)
                reachable.push_back(child);
        }
        QSqlQuery had(db_);
        had.prepare("SELECT 1 FROM repertoire_moves WHERE repertoire=? AND key=? AND uci=?");
        int added = 0, named = 0;
        for (int parent : reachable) {
            checkpoint(progress, reachable.size());
            const auto position = key(str(game.nodes[parent].fen));
            for (int child : game.nodes[parent].children) {
                checkpoint(progress, reachable.size());
                const auto &node = game.nodes.at(child);
                had.bindValue(0, id);
                had.bindValue(1, position);
                had.bindValue(2, str(node.uci));
                run(had);
                // L'historique nomme les premiers coups ajoutés ; un gros import n'y est qu'un nombre.
                if (!had.next()) {
                    if (named < 20) {
                        logRepertoire(id, 1, 1, str(game.nodes[parent].fen), str(node.san));
                        ++named;
                    } else
                        ++added;
                }
                had.finish();
                QSqlQuery q(db_);
                q.prepare(
                    "INSERT INTO repertoire_moves(repertoire,key,uci,target,san,note,nags,priority,model) "
                    "VALUES(?,?,?,?,?,?,?,COALESCE((SELECT MAX(priority)+1 FROM repertoire_moves WHERE "
                    "repertoire=? AND key=?),0),?) ON CONFLICT(repertoire,key,uci) DO UPDATE SET "
                    "model=COALESCE(repertoire_moves.model,excluded.model),"
                    "nags=CASE WHEN repertoire_moves.nags='' THEN excluded.nags ELSE repertoire_moves.nags "
                    "END,"
                    "note=CASE WHEN "
                    "excluded.note='' OR instr(repertoire_moves.note,excluded.note)>0 THEN "
                    "repertoire_moves.note WHEN repertoire_moves.note='' THEN excluded.note ELSE "
                    "repertoire_moves.note||char(10)||excluded.note END");
                q.addBindValue(id);
                q.addBindValue(position);
                q.addBindValue(str(node.uci));
                q.addBindValue(key(str(node.fen)));
                q.addBindValue(str(node.san));
                q.addBindValue(str(node.comment));
                QStringList nags;
                for (int nag : node.nags)
                    nags << QString::number(nag);
                q.addBindValue(filled(nags.join(' ')));
                q.addBindValue(id);
                q.addBindValue(position);
                q.addBindValue(model ? QVariant(model) : QVariant());
                run(q);
            }
        }
        if (added)
            logRepertoire(id, 1, added, {}, {});
        checkpoint(progress, reachable.size());
        sql("RELEASE repertoire_merge");
    } catch (...) {
        sql("ROLLBACK TO repertoire_merge");
        sql("RELEASE repertoire_merge");
        throw;
    }
}

int Database::importRepertoireFile(qint64 id, const QString &path, const RepertoireProgress &progress) {
    checkpoint(progress, 0);
    require(QFileInfo(path).isFile(), "Choisissez un fichier PGN régulier.");
    constexpr qint64 limit = 16 * 1024 * 1024;
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), file.errorString());
    require(file.size() <= limit, "Import de répertoire limité à 16 Mio par fichier.");
    const auto bytes = file.read(limit + 1);
    require(file.error() == QFileDevice::NoError, file.errorString());
    require(bytes.size() <= limit, "Import de répertoire limité à 16 Mio par fichier.");
    return importRepertoirePgn(id, bytes, progress);
}
// Le PGN déjà en mémoire : la couche application s'en sert pour les fichiers compressés,
// qu'elle déplie elle-même — la décompression vit dans t64content, pas ici.
int Database::importRepertoirePgn(qint64 id, const QByteArray &pgn, const RepertoireProgress &progress) {
    checkpoint(progress, 0);
    constexpr int cap = 200;
    std::istringstream input(pgn.toStdString());
    qint64 done = 0;
    int count = 0;
    lockFor("repertoire_file");
    try {
        scanPgnRecords(
            input,
            [&](std::string &&record, uint64_t) {
                auto games = parsePgn(record, 1, [&] { checkpoint(progress, done); });
                if (games.empty())
                    return;
                require(++count <= cap, "Import de répertoire limité à 200 parties par fichier.");
                qint64 processed = 0;
                addToRepertoire(id, games.front(), 0, [&](qint64 positions) {
                    processed = positions;
                    checkpoint(progress, done + positions);
                    return true;
                });
                done += processed;
            },
            [&](uint64_t) { checkpoint(progress, done); });
        require(count > 0, "Aucune partie à ajouter au répertoire.");
        checkpoint(progress, done);
        sql("RELEASE repertoire_file");
        return count;
    } catch (...) {
        sql("ROLLBACK TO repertoire_file");
        sql("RELEASE repertoire_file");
        throw;
    }
}

QVariantMap Database::repertoireOverview(qint64 id, const std::shared_ptr<std::atomic_bool> &canceled) const {
    sql("SAVEPOINT repertoire_view");
    try {
        QVariantMap result;
        {
            // Remove the progress handler before releasing or rolling back the transaction.
            QueryCancellation cancellation(db_, canceled);
            const auto list = repertoires();
            QVariantMap detail;
            for (const auto &value : list) {
                const auto row = value.toMap();
                if (row["id"].toLongLong() != id)
                    continue;
                detail = repertoire(id);
                for (auto it = row.begin(); it != row.end(); ++it)
                    detail[it.key()] = it.value();
                detail["gaps"] = repertoireGaps(id);
                detail["coverage"] = repertoireCoverage(id).covered;
                detail["weaknesses"] = repertoireWeaknesses(id);
                detail["gapsLoaded"] = true;
                break;
            }
            require(!canceled || !canceled->load(), "Recherche annulée.");
            result = {{"list", list}, {"detail", detail}};
        }
        sql("RELEASE repertoire_view");
        return result;
    } catch (...) {
        sql("ROLLBACK TO repertoire_view");
        sql("RELEASE repertoire_view");
        throw;
    }
}

void Database::importRepertoire(qint64 id, const std::vector<Game> &games) {
    require(!games.empty(), "Aucune partie à ajouter au répertoire.");
    lockFor("repertoire_import");
    try {
        for (const auto &game : games)
            addToRepertoire(id, game);
        sql("RELEASE repertoire_import");
    } catch (...) {
        sql("ROLLBACK TO repertoire_import");
        sql("RELEASE repertoire_import");
        throw;
    }
}

QVariantList Database::repertoireMoves(qint64 id, const QString &fen) const {
    QSqlQuery q(db_);
    q.prepare(
        "SELECT m.uci,m.san,m.note,m.priority,COALESCE(m.model,0),p.fen,m.nags FROM repertoire_moves m JOIN "
        "repertoire_positions p ON p.repertoire=m.repertoire AND p.key=m.target WHERE m.repertoire=? "
        "AND m.key=? ORDER BY m.priority,m.uci");
    q.addBindValue(id);
    q.addBindValue(key(fen));
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"uci", q.value(0)},      {"san", q.value(1)},   {"note", q.value(2)},
                            {"priority", q.value(3)}, {"model", q.value(4)}, {"targetFen", q.value(5)},
                            {"nags", q.value(6)}};
    return rows;
}

QHash<qint64, QList<QPair<QString, QString>>> Database::plannedMoves(const QString &fen) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    // La clé primaire commence par le répertoire : le nommer évite de parcourir la table.
    q.prepare("SELECT repertoire,uci,san FROM repertoire_moves WHERE repertoire IN (SELECT id FROM repertoires) "
              "AND key=? ORDER BY repertoire,priority,uci");
    q.addBindValue(key(fen));
    run(q);
    QHash<qint64, QList<QPair<QString, QString>>> out;
    while (q.next())
        out[q.value(0).toLongLong()].append({q.value(1).toString(), q.value(2).toString()});
    return out;
}

void Database::editRepertoireMove(qint64 id, const QString &fen, const QString &uci, const QString &note,
                                  bool principal) {
    require(note.size() <= 100000, "Note limitée à 100 000 caractères.");
    lockFor("edit_repertoire");
    try {
        QSqlQuery q(db_);
        q.prepare("UPDATE repertoire_moves SET note=? WHERE repertoire=? AND key=? AND uci=?");
        q.addBindValue(filled(note));
        q.addBindValue(id);
        q.addBindValue(key(fen));
        q.addBindValue(uci);
        run(q);
        require(q.numRowsAffected() == 1, "Coup absent du répertoire.");
        if (principal) {
            q.prepare("UPDATE repertoire_moves SET priority=CASE WHEN uci=? THEN 0 ELSE priority+1 END "
                      "WHERE repertoire=? AND key=?");
            q.addBindValue(uci);
            q.addBindValue(id);
            q.addBindValue(key(fen));
            run(q);
        }
        q.prepare("SELECT san FROM repertoire_moves WHERE repertoire=? AND key=? AND uci=?");
        q.addBindValue(id);
        q.addBindValue(key(fen));
        q.addBindValue(uci);
        run(q);
        if (q.next())
            logRepertoire(id, 0, 1, fen, q.value(0).toString());
        q.finish();
        sql("RELEASE edit_repertoire");
    } catch (...) {
        sql("ROLLBACK TO edit_repertoire");
        sql("RELEASE edit_repertoire");
        throw;
    }
}

void Database::removeRepertoireMove(qint64 id, const QString &fen, const QString &uci) {
    const auto rep = repertoire(id);
    lockFor("remove_repertoire_move");
    try {
        QSqlQuery q(db_);
        const auto count = [&] {
            q.prepare("SELECT COUNT(*),MAX(CASE WHEN key=? AND uci=? THEN san END) FROM repertoire_moves WHERE repertoire=?");
            q.addBindValue(key(fen));
            q.addBindValue(uci);
            q.addBindValue(id);
            run(q);
            q.next();
            const std::pair out{q.value(0).toInt(), q.value(1).toString()};
            q.finish();
            return out;
        };
        const auto [before, san] = count();
        q.prepare("DELETE FROM repertoire_moves WHERE repertoire=? AND key=? AND uci=?");
        q.addBindValue(id);
        q.addBindValue(key(fen));
        q.addBindValue(uci);
        run(q);
        // A position reached by a different move order must remain available and keep its reviews.
        q.prepare("WITH RECURSIVE reachable(key) AS (SELECT ? UNION SELECT m.target FROM repertoire_moves m "
                  "JOIN reachable r ON r.key=m.key WHERE m.repertoire=?) DELETE FROM repertoire_positions "
                  "WHERE repertoire=? AND key NOT IN(SELECT key FROM reachable)");
        q.addBindValue(key(rep["root"].toString()));
        q.addBindValue(id);
        q.addBindValue(id);
        run(q);
        if (const int gone = before - count().first; gone > 0)
            logRepertoire(id, -1, gone, fen, san);
        sql("RELEASE remove_repertoire_move");
    } catch (...) {
        sql("ROLLBACK TO remove_repertoire_move");
        sql("RELEASE remove_repertoire_move");
        throw;
    }
}

Game Database::exportRepertoire(qint64 id, const RepertoireProgress &progress) const {
    checkpoint(progress, 0);
    sql("SAVEPOINT repertoire_export");
    try {
        const auto rep = repertoire(id);
        Game game(rep["root"].toString().toStdString(), rep["chess960"].toBool());
        game.tags["Event"] = rep["name"].toString().toStdString();
        game.tags["Trait64RepertoireSide"] = rep["white"].toBool() ? "White" : "Black";
        game.tags["Result"] = "*";
        game.tags["Trait64RepertoireId"] = std::to_string(id);
        game.nodes[0].comment = rep["rootComment"].toString().toStdString();
        std::deque<int> pending{0};
        std::set<std::string> expanded;
        while (!pending.empty()) {
            checkpoint(progress, game.nodes.size());
            const auto parent = pending.front();
            pending.pop_front();
            const auto position = game.nodes[parent].fen;
            if (!expanded.insert(positionKey(position)).second) {
                game.nodes[parent].comment +=
                    "\nTransposition : suite développée à la même position dans ce PGN.";
                continue;
            }
            for (const auto &value : repertoireMoves(id, str(position))) {
                checkpoint(progress, game.nodes.size());
                const auto move = value.toMap();
                const auto child = game.play(parent, move["uci"].toString().toStdString());
                game.nodes[child].comment = move["note"].toString().toStdString();
                for (const auto &nag : move["nags"].toString().split(' ', Qt::SkipEmptyParts))
                    game.nodes[child].nags.push_back(nag.toInt());
                pending.push_back(child);
            }
        }
        checkpoint(progress, game.nodes.size());
        sql("RELEASE repertoire_export");
        return game;
    } catch (...) {
        sql("ROLLBACK TO repertoire_export");
        sql("RELEASE repertoire_export");
        throw;
    }
}

QVariantMap Database::nextRepertoirePosition(qint64 id, bool includeFuture, bool shuffled,
                                             const QString &except, const QString &under) const {
    const auto rep = repertoire(id);
    QSqlQuery q(db_);
    // Une branche : la position demandée et tout ce que le répertoire atteint depuis elle.
    q.prepare(QString(under.isEmpty() ? "" : "WITH RECURSIVE branch(key) AS (SELECT ? UNION SELECT m.target FROM branch b JOIN "
                                             "repertoire_moves m ON m.repertoire=? AND m.key=b.key) ") +
              "SELECT p.fen,p.due,p.reviews,p.successes,p.interval FROM repertoire_positions p JOIN "
              "repertoires r ON r.id=p.repertoire WHERE p.repertoire=? AND p.white=r.white AND "
              "EXISTS(SELECT 1 FROM repertoire_moves m WHERE m.repertoire=p.repertoire AND m.key=p.key) "
              "AND (? OR p.due<=date('now','localtime')) " +
              (under.isEmpty() ? "" : "AND p.key IN (SELECT key FROM branch) ") + "ORDER BY " +
              QString(shuffled ? "p.fen=?,random()" : "p.due,p.reviews,p.key") + " LIMIT 1");
    if (!under.isEmpty()) {
        q.addBindValue(key(under));
        q.addBindValue(id);
    }
    q.addBindValue(id);
    q.addBindValue(includeFuture || shuffled);
    if (shuffled)
        q.addBindValue(except);
    run(q);
    if (!q.next())
        return {};
    auto card = QVariantMap{{"repertoire", id},        {"name", rep["name"]},   {"chess960", rep["chess960"]},
                            {"fen", q.value(0)},       {"due", q.value(1)},     {"reviews", q.value(2)},
                            {"successes", q.value(3)}, {"interval", q.value(4)}};
    card["answers"] = repertoireMoves(id, card["fen"].toString());
    return card;
}

void Database::reviewRepertoire(qint64 id, const QString &fen, bool success) {
    lockFor("repertoire_review");
    try {
        QSqlQuery q(db_);
        q.prepare("SELECT p.interval,p.reviews,p.successes,p.due,p.stability,p.difficulty FROM repertoire_positions p JOIN repertoires r ON r.id=p.repertoire "
                  "WHERE p.repertoire=? AND p.key=? AND p.white=r.white AND EXISTS(SELECT 1 FROM "
                  "repertoire_moves m WHERE m.repertoire=p.repertoire AND m.key=p.key)");
        q.addBindValue(id);
        q.addBindValue(key(fen));
        run(q);
        require(q.next(), "Position d’entraînement introuvable.");
        const int pace = repertoirePace(id);
        const auto next = afterReview(q, success, pace ? pace / 100. : recallTarget.load());
        q.finish();
        q.prepare("UPDATE repertoire_positions SET due=?,interval=?,stability=?,difficulty=?,reviews=reviews+1,successes=successes+? "
                  "WHERE repertoire=? AND key=?");
        q.addBindValue(QDate::currentDate().addDays(next.days).toString(Qt::ISODate));
        q.addBindValue(next.days);
        q.addBindValue(next.memory.stability);
        q.addBindValue(next.memory.difficulty);
        q.addBindValue(success ? 1 : 0);
        q.addBindValue(id);
        q.addBindValue(key(fen));
        run(q);
        q.prepare("INSERT INTO repertoire_reviews(repertoire,key,success) VALUES(?,?,?)");
        q.addBindValue(id);
        q.addBindValue(key(fen));
        q.addBindValue(success);
        run(q);
        sql("RELEASE repertoire_review");
    } catch (...) {
        sql("ROLLBACK TO repertoire_review");
        sql("RELEASE repertoire_review");
        throw;
    }
}

QVariantList Database::repertoireWeaknesses(qint64 id) const {
    QSqlQuery q(db_);
    q.prepare("SELECT fen,reviews,successes,due,interval FROM repertoire_positions WHERE repertoire=? "
              "AND reviews>successes ORDER BY 1.0*successes/reviews,reviews DESC,key LIMIT 100");
    q.addBindValue(id);
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"fen", q.value(0)},
                            {"reviews", q.value(1)},
                            {"successes", q.value(2)},
                            {"due", q.value(3)},
                            {"interval", q.value(4)}};
    return rows;
}

QVariantMap Database::compareRepertoires(qint64 first, qint64 second) const {
    require(first != second, "Choisissez deux répertoires différents.");
    // Les deux identifiants sont des entiers : les écrire dans la requête ne laisse entrer
    // aucun texte, et chacun y revient plusieurs fois.
    QSqlQuery counts(db_);
    counts.prepare(
        QString("SELECT (SELECT COUNT(*) FROM repertoire_positions WHERE repertoire=%1),"
                "(SELECT COUNT(*) FROM repertoire_positions WHERE repertoire=%2),"
                "(SELECT COUNT(*) FROM repertoire_positions a JOIN repertoire_positions b ON b.key=a.key"
                " WHERE a.repertoire=%1 AND b.repertoire=%2)")
            .arg(first)
            .arg(second));
    run(counts);
    counts.next();
    const qint64 shared = counts.value(2).toLongLong();
    // Les positions communes dont les coups préparés diffèrent. Les coups propres à
    // chacun sont rassemblés en une chaîne par position : la différence se lit d'un coup.
    QSqlQuery q(db_);
    q.prepare(
        QString(
            "SELECT a.fen,a.white,"
            "(SELECT group_concat(m.san,' ') FROM repertoire_moves m WHERE m.repertoire=%1 AND m.key=a.key "
            "AND NOT"
            " EXISTS(SELECT 1 FROM repertoire_moves o WHERE o.repertoire=%2 AND o.key=a.key AND "
            "o.uci=m.uci)) AS mine,"
            "(SELECT group_concat(m.san,' ') FROM repertoire_moves m WHERE m.repertoire=%2 AND m.key=a.key "
            "AND NOT"
            " EXISTS(SELECT 1 FROM repertoire_moves o WHERE o.repertoire=%1 AND o.key=a.key AND "
            "o.uci=m.uci)) AS theirs"
            " FROM repertoire_positions a JOIN repertoire_positions b ON b.key=a.key"
            " WHERE a.repertoire=%1 AND b.repertoire=%2 AND (mine IS NOT NULL OR theirs IS NOT NULL)"
            " ORDER BY length(a.fen),a.key LIMIT 200")
            .arg(first)
            .arg(second));
    run(q);
    QVariantList differences;
    while (q.next())
        differences << QVariantMap{{"fen", q.value(0)},
                                   {"whiteToMove", q.value(1).toBool()},
                                   {"first", q.value(2).toString()},
                                   {"second", q.value(3).toString()}};
    return {{"shared", shared},
            {"onlyFirst", counts.value(0).toLongLong() - shared},
            {"onlySecond", counts.value(1).toLongLong() - shared},
            {"differences", differences}};
}

Database::RepertoireGraph Database::repertoireGraph(qint64 id) const {
    RepertoireGraph graph;
    QSqlQuery q(db_);
    q.prepare("SELECT root,white FROM repertoires WHERE id=?");
    q.addBindValue(id);
    run(q);
    if (!q.next())
        return graph;
    graph.root = key(q.value(0).toString());
    graph.white = q.value(1).toBool();
    q.prepare("SELECT key,fen,white FROM repertoire_positions WHERE repertoire=?");
    q.addBindValue(id);
    run(q);
    while (q.next())
        graph.positions.insert(q.value(0).toString(), {q.value(1).toString(), q.value(2).toBool(), {}});
    q.prepare("SELECT key,uci,target FROM repertoire_moves WHERE repertoire=? ORDER BY priority,uci");
    q.addBindValue(id);
    run(q);
    while (q.next())
        if (auto found = graph.positions.find(q.value(0).toString()); found != graph.positions.end())
            found->moves.emplace_back(q.value(1).toString(), q.value(2).toString());
    return graph;
}
Database::Coverage Database::repertoireCoverage(qint64 id) const {
    Coverage result;
    const auto graph = repertoireGraph(id);
    const auto &positions = graph.positions;
    const bool white = graph.white;
    QSqlQuery stats(db_);
    stats.prepare("SELECT uci,count FROM opening_stats WHERE key=? AND count>0");
    // Les chemins sont suivis un à un : une transposition atteinte par deux chemins reçoit
    // la somme des deux. Un chemin trop rare pour peser (un dix-millième) ou trop long
    // s'arrête, ce qui borne le parcours même dans un répertoire très ramifié.
    std::function<void(const QString &, double, int)> walk = [&](const QString &key, double chance,
                                                                 int depth) {
        const auto found = positions.constFind(key);
        if (found == positions.cend() || chance < 1e-4 || depth > 80)
            return;
        if (found->whiteToMove == white) {
            // À nous de jouer : le premier coup préparé ; sans suite préparée, la ligne finit là.
            if (!found->moves.empty())
                walk(found->moves.front().second, chance, depth + 1);
            return;
        }
        stats.bindValue(0, hashKey(found->fen.toStdString()));
        run(stats);
        std::vector<std::pair<QString, qint64>> replies;
        qint64 total = 0;
        while (stats.next()) {
            replies.emplace_back(stats.value(0).toString(), stats.value(1).toLongLong());
            total += replies.back().second;
        }
        // Moins de cinq parties ne disent rien de ce que l'adversaire jouera.
        if (total < 5)
            return;
        for (const auto &[uci, count] : replies) {
            const double share = chance * double(count) / double(total);
            const auto prepared = std::find_if(found->moves.begin(), found->moves.end(),
                                               [&](const auto &move) { return move.first == uci; });
            if (prepared != found->moves.end())
                walk(prepared->second, share, depth + 1);
            else {
                result.chances[key + "|" + uci] += share;
                result.covered -= share;
            }
        }
    };
    walk(graph.root, 1.0, 0);
    result.covered = std::clamp(result.covered, 0.0, 1.0);
    return result;
}

QVariantList Database::repertoireGaps(qint64 id) const {
    // Only opponent turns. Statistics describe the local reference corpus, not theoretical truth.
    // Repertoires keep their text key; the opening statistics are keyed by position hash.
    QSqlQuery positions(db_), stats(db_);
    positions.prepare(
        "SELECT p.key,p.fen FROM repertoire_positions p JOIN repertoires r ON r.id=p.repertoire "
        "WHERE p.repertoire=? AND p.white<>r.white");
    positions.addBindValue(id);
    run(positions);
    stats.prepare(
        "SELECT o.uci,o.san,o.count,o.white,o.draw,o.black FROM opening_stats o WHERE o.key=? AND "
        "o.count>0 AND NOT EXISTS(SELECT 1 FROM repertoire_moves m WHERE m.repertoire=? AND m.key=? "
        "AND m.uci=o.uci)");
    struct Gap {
        QString key, fen, uci, san;
        qint64 count, white, draw, black;
    };
    std::vector<Gap> gaps;
    while (positions.next()) {
        const auto key = positions.value(0).toString(), fen = positions.value(1).toString();
        stats.bindValue(0, hashKey(fen.toStdString()));
        stats.bindValue(1, id);
        stats.bindValue(2, key);
        run(stats);
        while (stats.next())
            gaps.push_back({key, fen, stats.value(0).toString(), stats.value(1).toString(),
                            stats.value(2).toLongLong(), stats.value(3).toLongLong(),
                            stats.value(4).toLongLong(), stats.value(5).toLongLong()});
    }
    // D'abord ce qui fait le plus souvent sortir du répertoire, toutes positions confondues :
    // une réponse jouée 50 fois dans une position que l'on atteint rarement pèse moins
    // qu'une réponse jouée 20 fois au troisième coup.
    const auto coverage = repertoireCoverage(id);
    const auto chance = [&](const Gap &gap) { return coverage.chances.value(gap.key + "|" + gap.uci); };
    std::sort(gaps.begin(), gaps.end(), [&](const Gap &a, const Gap &b) {
        const double x = chance(a), y = chance(b);
        if (x != y)
            return x > y;
        return std::tie(b.count, a.key, a.uci) < std::tie(a.count, b.key, b.uci);
    });
    QVariantList rows;
    for (size_t i = 0; i < gaps.size() && i < 100; ++i)
        rows << QVariantMap{{"fen", gaps[i].fen},     {"uci", gaps[i].uci},       {"san", gaps[i].san},
                            {"count", gaps[i].count}, {"white", gaps[i].white},   {"draw", gaps[i].draw},
                            {"black", gaps[i].black}, {"chance", chance(gaps[i])}};
    return rows;
}

QVariantList Database::repertoireWheel(qint64 id, int depth) const {
    struct Edge {
        QString uci, san, target;
    };
    struct Sector {
        int depth, lines = 0, positions = 0, late = 0;
        const Edge *edge;
        int parent;
    };
    QHash<QString, std::vector<Edge>> moves;
    QSet<QString> due;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT key,uci,san,target FROM repertoire_moves WHERE repertoire=? ORDER BY priority DESC,san");
    q.addBindValue(id);
    q.exec();
    while (q.next())
        moves[q.value(0).toString()].push_back({q.value(1).toString(), q.value(2).toString(), q.value(3).toString()});
    q.prepare("SELECT p.key FROM repertoire_positions p JOIN repertoires r ON r.id=p.repertoire WHERE "
              "p.repertoire=? AND p.white=r.white AND p.due<=date('now','localtime')");
    q.addBindValue(id);
    q.exec();
    while (q.next())
        due.insert(q.value(0).toString());
    q.prepare("SELECT root FROM repertoires WHERE id=?");
    q.addBindValue(id);
    if (!q.exec() || !q.next())
        return {};
    // Les transpositions font d'un répertoire un graphe : on le déplie, sans repasser par une
    // position déjà sur le chemin, et sans dépasser ce qu'un œil peut lire.
    std::vector<Sector> sectors;
    QStringList path{key(q.value(0).toString())};
    const auto open = [&](auto &&self, const QString &key, int level, int parent) -> void {
        const auto found = moves.constFind(key);
        if (found == moves.constEnd() || level > depth || sectors.size() > 4000)
            return;
        for (const auto &edge : *found) {
            if (path.contains(edge.target))
                continue;
            const int at = int(sectors.size());
            sectors.push_back({level, 0, 0, 0, &edge, parent});
            path << edge.target;
            self(self, edge.target, level + 1, at);
            path.removeLast();
        }
    };
    open(open, path.first(), 1, -1);
    int lines = 0;
    for (int i = int(sectors.size()) - 1; i >= 0; --i) {
        auto &sector = sectors[i];
        sector.lines = std::max(1, sector.lines);
        ++sector.positions;
        sector.late += due.contains(sector.edge->target);
        if (sector.parent >= 0) {
            auto &above = sectors[sector.parent];
            above.lines += sector.lines;
            above.positions += sector.positions;
            above.late += sector.late;
        } else
            lines += sector.lines;
    }
    QVariantList result;
    std::vector<int> next(sectors.size() + 1, 0); // place du prochain enfant ; la racine en dernier
    std::vector<QString> ways(sectors.size());
    for (size_t i = 0; i < sectors.size(); ++i) {
        const auto &sector = sectors[i];
        int &place = next[sector.parent < 0 ? sectors.size() : size_t(sector.parent)];
        const int from = place;
        place += sector.lines;
        next[i] = from;
        ways[i] = sector.parent < 0 ? sector.edge->uci : ways[sector.parent] + ' ' + sector.edge->uci;
        result << QVariantMap{{"depth", sector.depth},
                              {"from", double(from) / lines},
                              {"span", double(sector.lines) / lines},
                              {"san", sector.edge->san},
                              {"line", ways[i]},
                              {"lines", sector.lines},
                              {"due", double(sector.late) / sector.positions}};
    }
    return result;
}
} // namespace t64

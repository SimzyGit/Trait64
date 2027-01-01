// SPDX-License-Identifier: AGPL-3.0-or-later
#include "database.h"
#include "hardware.h"
#include "writing.h"
#include <QScopeGuard>
#include <QSqlError>
#include <QThread>
#include <algorithm>
#include <limits>
#include <utility>

// Les positions d'une partie se rangent par empreinte, donc n'importe où dans l'index. Une
// partie après l'autre, un import réécrivait ainsi presque toute la base à chaque lot : dix
// gigaoctets pour 15 000 parties dans une base qui en compte 450 000. Il les dépose
// maintenant à la suite dans une table d'attente, puis arrange() les verse triées : chaque page
// de l'index n'est réécrite qu'une fois. Une partie y tient sur une seule ligne, son contenu en
// JSON : les fils de lecture l'écrivent, et SQLite ne le déplie qu'au moment de trier.
//
// Deux règles tiennent à tout instant, coupure comprise :
//  - les statistiques d'ouverture comptent exactement les lignes de `positions` ;
//  - `incoming_games` dit quelles parties ont encore des lignes en attente. Une partie
//    supprimée ou réenregistrée entre-temps en sort, et ses lignes sont ignorées.
namespace t64 {
namespace {
constexpr qint64 firstKey = std::numeric_limits<qint64>::min(), lastKey = std::numeric_limits<qint64>::max();
} // namespace

// Ajoutées sans changer de version, comme les tables des bilans.
void Database::createIncomingTables() {
    sql("CREATE TABLE IF NOT EXISTS incoming_games(game_id INTEGER PRIMARY KEY REFERENCES games(id) ON DELETE "
        "CASCADE,result TEXT,deleted INTEGER NOT NULL)");
    // positions : [[empreinte, coup suivant, sa notation], …] par demi-coup ;
    // signatures : [[pions, matériel, passé l'horizon], …].
    sql("CREATE TABLE IF NOT EXISTS incoming_rows(game_id INTEGER PRIMARY KEY,positions TEXT NOT NULL,signatures "
        "TEXT NOT NULL)");
    // Jusqu'à la 1.18, une ligne par position : un import interrompu a pu en laisser.
    QSqlQuery old(db_);
    old.prepare("SELECT COUNT(*) FROM sqlite_schema WHERE type='table' AND name IN "
                "('incoming_positions','incoming_signatures')");
    run(old);
    if (old.next() && old.value(0).toInt() == 2) {
        old.finish();
        sql("DROP TRIGGER IF EXISTS incoming_remove");
        sql("INSERT OR IGNORE INTO incoming_rows SELECT game_id,(SELECT json_group_array(json_array(key,uci,san)) "
            "FROM (SELECT key,uci,san FROM incoming_positions p WHERE p.game_id=i.game_id ORDER BY ply)),(SELECT "
            "json_group_array(json_array(pawns,material,late)) FROM incoming_signatures s WHERE "
            "s.game_id=i.game_id) FROM incoming_games i");
        sql("DROP TABLE incoming_positions");
        sql("DROP TABLE incoming_signatures");
    }
    // Le numéro d'une partie supprimée peut resservir : sa ligne part avec elle.
    sql("CREATE TRIGGER IF NOT EXISTS incoming_remove AFTER DELETE ON incoming_games BEGIN DELETE FROM "
        "incoming_rows WHERE game_id=OLD.game_id; END");
    // La tranche en cours de versement : ses parties vont jusqu'à `upto`, ses positions sont
    // déjà versées avant `next`.
    sql("CREATE TABLE IF NOT EXISTS incoming_slice(id INTEGER PRIMARY KEY CHECK(id=1),upto INTEGER NOT NULL,next "
        "INTEGER NOT NULL)");
    sql("CREATE TRIGGER IF NOT EXISTS incoming_update AFTER UPDATE OF result,deleted ON games BEGIN UPDATE "
        "incoming_games SET result=NEW.result,deleted=NEW.deleted WHERE game_id=NEW.id; END");
}

// Les lignes d'une partie telles que la table d'attente les garde. Un coup en notation ne
// contient ni guillemet ni barre oblique inverse.
void Database::Prepared::pack() {
    const auto text = [](const QString &one) { return one.isNull() ? QString("null") : '"' + one + '"'; };
    packedMoves.reserve(qsizetype(moves.size()) * 40);
    for (const auto &move : moves)
        packedMoves += (packedMoves.isEmpty() ? "[[" : ",[") + QString::number(move.key) + ',' + text(move.uci) + ',' +
                       text(move.san) + ']';
    for (const auto &[signature, late] : signatures)
        packedSignatures += (packedSignatures.isEmpty() ? "[[" : ",[") + QString::number(signature.first) + ',' +
                            QString::number(signature.second) + (late ? ",1]" : ",0]");
    for (const auto material : materials)
        packedMaterials += (packedMaterials.isEmpty() ? "[" : ",") + QString::number(material);
    for (auto *list : {&packedMoves, &packedSignatures, &packedMaterials})
        *list += list->isEmpty() ? "[]" : "]";
}

// Une phase d'import : plus de mémoire, moins de synchronisations. Voir runImportJob.
Database::ImportCache::ImportCache(const Database &d) : db(d) {
    if (db.importing_) {
        ++db.importing_;
        return;
    }
    db.sql(QString("PRAGMA cache_size=-%1").arg(cacheMegabytes() * 1024));
    db.sql("PRAGMA wal_autocheckpoint=65536");
    db.sql("PRAGMA journal_size_limit=67108864");
    db.sql("PRAGMA synchronous=NORMAL");
    ++db.importing_;
}
Database::ImportCache::~ImportCache() {
    if (--db.importing_)
        return;
    for (const auto &restore : {QString("PRAGMA synchronous=FULL"), QString("PRAGMA wal_autocheckpoint=1000"),
                                QString("PRAGMA wal_checkpoint(PASSIVE)"),
                                QString("PRAGMA cache_size=-%1").arg(defaultCacheKib)})
        try {
            db.sql(restore);
        } catch (...) {
        }
}
qint64 Database::ImportCache::cacheMegabytes() {
    return std::clamp<qint64>(installedMemoryMb() / 8, 64, 1024);
}

qint64 Database::incomingGames() const {
    QSqlQuery q(db_);
    q.prepare("SELECT COUNT(*) FROM incoming_games");
    run(q);
    return q.next() ? q.value(0).toLongLong() : 0;
}
// Une tranche doit tenir dans le cache : un kilo-octet de positions par partie, et autant à trier.
qint64 Database::incomingLimit() {
    return ImportCache::cacheMegabytes() * 256;
}

bool Database::arrangeInterrupted() const {
    QSqlQuery q(db_);
    q.prepare("SELECT 1 FROM incoming_slice");
    run(q);
    return q.next();
}

// `piece` : lignes versées d'un trait, une fraction de seconde, avant de céder la place.
bool Database::arrange(const std::function<bool(qint64, qint64)> &progress, int piece) {
    const auto total = incomingGames();
    if (!total)
        return true;
    const ImportCache cache(*this);
    // Chaque ligne versée appartient à une partie présente, la jointure l'assure ; laisser
    // SQLite le vérifier relirait une page de `games` par position.
    sql("PRAGMA foreign_keys=OFF");
    const bool gaveWay = std::exchange(givesWay, true);
    bool transaction = false;
    const auto restore = qScopeGuard([&] {
        if (transaction)
            db_.rollback();
        givesWay = gaveWay;
        for (const char *last : {"DROP TABLE IF EXISTS temp.slice_positions", "DROP TABLE IF EXISTS "
                                 "temp.slice_signatures", "PRAGMA foreign_keys=ON"})
            try {
                sql(last);
            } catch (...) {
            }
    });
    const auto begin = [&] {
        if (!transaction)
            sql("BEGIN IMMEDIATE");
        transaction = true;
    };
    const auto commit = [&] {
        if (transaction && !db_.commit())
            throw std::runtime_error(db_.lastError().text().toStdString());
        transaction = false;
    };
    const auto ask = [&](const QString &text, const QVariantList &bound = {}) {
        QSqlQuery q(db_);
        if (!q.prepare(text))
            throw std::runtime_error(q.lastError().text().toStdString());
        for (const auto &one : bound)
            q.addBindValue(one);
        run(q);
        return q.next() ? q.value(0) : QVariant();
    };
    qint64 done = 0;
    // Entre deux morceaux : céder la place à qui attend, et dire où l'on en est.
    const auto breathe = [&](double part, qint64 games) {
        if (transaction && writersWaiting > 0) {
            commit();
            for (int i = 0; writersWaiting > 0 && i < 100; ++i)
                QThread::msleep(5);
        }
        return !progress || progress(done + qint64(part * double(games)), total);
    };
    // Découpe [from ; fin] en morceaux d'environ `piece` lignes, sans séparer une même clé.
    const auto pieces = [&](const QString &table, const QString &key, qint64 from, double share, double before,
                            qint64 games, const std::function<void(qint64, qint64)> &pour) {
        const auto rows = std::max<qint64>(1, ask("SELECT COUNT(*) FROM temp." + table).toLongLong());
        for (qint64 seen = 0;; seen += piece) {
            const auto edge = ask(QString("SELECT %1 FROM temp.%2 WHERE %1>=? ORDER BY %1 LIMIT 1 OFFSET %3")
                                        .arg(key, table)
                                        .arg(piece),
                                    {from});
            const qint64 upto = edge.isValid() ? edge.toLongLong() : lastKey;
            begin();
            pour(from, upto);
            if (!breathe(before + share * std::min(1.0, double(seen + piece) / double(rows)), games))
                return false;
            if (upto == lastKey)
                return true;
            from = upto + 1;
        }
    };
    for (;;) {
        const auto first = ask("SELECT MIN(game_id) FROM incoming_games");
        if (first.isNull())
            break;
        qint64 upto = ask("SELECT upto FROM incoming_slice").toLongLong();
        qint64 next = ask("SELECT next FROM incoming_slice").toLongLong();
        const bool resumed = upto >= first.toLongLong();
        if (!resumed) {
            upto = ask("SELECT MAX(game_id) FROM (SELECT game_id FROM incoming_games ORDER BY game_id LIMIT ?)",
                         {incomingLimit()})
                       .toLongLong();
            next = firstKey;
        }
        const auto games = ask("SELECT COUNT(*) FROM incoming_games WHERE game_id<=?", {upto}).toLongLong();
        // Les parties sorties de l'attente pendant le versement sont écartées par la jointure.
        static const QString waiting = " s CROSS JOIN incoming_games i ON i.game_id=s.game_id WHERE ";
        if (!resumed) {
            sql("DROP TABLE IF EXISTS temp.slice_signatures");
            sql(QString("CREATE TEMP TABLE slice_signatures(pawns INTEGER,material INTEGER,late INTEGER,game_id "
                        "INTEGER,PRIMARY KEY(pawns,material,game_id)) WITHOUT ROWID"));
            ask("INSERT INTO temp.slice_signatures SELECT json_extract(e.value,'$[0]'),json_extract(e.value,'$[1]'),"
                  "json_extract(e.value,'$[2]'),r.game_id FROM incoming_rows r CROSS JOIN json_each(r.signatures) e "
                  "WHERE r.game_id<=? ORDER BY 1,2,4",
                  {upto});
            // Rejouées après une coupure, les signatures déjà versées sont ignorées.
            if (!pieces("slice_signatures", "pawns", firstKey, 0.4, 0.1, games, [&](qint64 from, qint64 to) {
                    ask("INSERT OR IGNORE INTO game_signatures(game_id,pawns,material,late) SELECT "
                          "s.game_id,s.pawns,s.material,s.late FROM temp.slice_signatures" +
                              waiting + "s.pawns BETWEEN ? AND ? ORDER BY s.pawns,s.material,s.game_id",
                          {from, to});
                })) {
                commit();
                return false;
            }
            begin();
            ask("INSERT OR REPLACE INTO incoming_slice(id,upto,next) VALUES(1,?,?)", {upto, next});
            commit();
            sql("DROP TABLE temp.slice_signatures");
        }
        sql("DROP TABLE IF EXISTS temp.slice_positions");
        sql("CREATE TEMP TABLE slice_positions(key INTEGER,game_id INTEGER,ply INTEGER,uci TEXT,san TEXT,PRIMARY "
            "KEY(key,game_id,ply)) WITHOUT ROWID");
        ask("INSERT INTO temp.slice_positions SELECT json_extract(e.value,'$[0]') AS k,r.game_id,e.key,"
              "json_extract(e.value,'$[1]'),json_extract(e.value,'$[2]') FROM incoming_rows r CROSS JOIN "
              "json_each(r.positions) e WHERE r.game_id<=? AND k>=? ORDER BY 1,2,3",
              {upto, next});
        if (!pieces("slice_positions", "key", next, 0.4, 0.55, games, [&](qint64 from, qint64 to) {
                // Une position répétée ne compte qu'une fois par partie, comme dans creditOpeningStats.
                ask("INSERT INTO opening_stats(key,uci,san,count,white,draw,black) SELECT "
                      "key,uci,MIN(san),COUNT(*),SUM(result='1-0'),SUM(result='1/2-1/2'),SUM(result='0-1') FROM "
                      "(SELECT s.key,s.uci,MIN(s.san) AS san,i.result FROM temp.slice_positions" +
                          waiting +
                          "s.key BETWEEN ? AND ? AND s.uci<>'' AND i.deleted=0 GROUP BY s.key,s.uci,s.game_id) "
                          "WHERE true GROUP BY key,uci ON CONFLICT(key,uci) DO UPDATE SET "
                          "count=count+excluded.count,white=white+excluded.white,draw=draw+excluded.draw,"
                          "black=black+excluded.black",
                      {from, to});
                ask("INSERT INTO positions(game_id,ply,key,uci,san) SELECT s.game_id,s.ply,s.key,s.uci,s.san "
                      "FROM temp.slice_positions" +
                          waiting + "s.key BETWEEN ? AND ? ORDER BY s.key",
                      {from, to});
                // lastKey + 1 n'existe pas : la tranche finie se reconnaît à upto=lastKey.
                ask("UPDATE incoming_slice SET next=?", {to == lastKey ? lastKey : to + 1});
            })) {
            commit();
            return false;
        }
        // Tout est versé : l'attente se vide avec le dernier morceau, d'un seul tenant.
        begin();
        for (const char *table : {"incoming_rows", "incoming_games"})
            ask(QString("DELETE FROM %1 WHERE game_id<=?").arg(table), {upto});
        ask("DELETE FROM incoming_slice");
        commit();
        sql("DROP TABLE temp.slice_positions");
        done += games;
        if (progress && !progress(done, total))
            return incomingGames() == 0;
    }
    return true;
}
} // namespace t64

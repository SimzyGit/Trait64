// SPDX-License-Identifier: AGPL-3.0-or-later
#include "database.h"
#include "scheduling.h"
#include "writing.h"
#include "cancellation.h"
#include "crosstable.h"
#include "themes.h"
#include "require.h"
#include <atomic>
#include <mutex>
#include <QBuffer>
#include <QCryptographicHash>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStorageInfo>
#include <QThread>
#include <QUuid>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#ifdef Q_OS_UNIX
#include <fcntl.h>
#endif
#ifdef Q_OS_LINUX
#include <linux/fs.h>
#include <sys/ioctl.h>
#endif

namespace t64 {
namespace {
QString s(const std::string &text) {
    return QString::fromStdString(text);
}
QString tag(const Game &g, const char *name) {
    const auto it = g.tags.find(name);
    return it == g.tags.end() ? QString() : s(it->second);
}
QString materialKey(QStringView pieces) {
    // Keep the schema-2 key byte-for-byte, without compiling a regular
    // expression for every indexed position. Only FEN piece letters count.
    QString key;
    key.reserve(32);
    for (const auto piece : pieces) {
        switch (piece.unicode()) {
        case 'p':
        case 'r':
        case 'n':
        case 'b':
        case 'q':
        case 'k':
        case 'P':
        case 'R':
        case 'N':
        case 'B':
        case 'Q':
        case 'K':
            key.append(piece);
        }
    }
    std::sort(key.begin(), key.end());
    return key;
}
} // namespace
Database::Database(const QString &path, int cacheKib) : connection_(QUuid::createUuid().toString()), path_(path) {
    try {
        QDir().mkpath(QFileInfo(path).absolutePath());
        db_ = QSqlDatabase::addDatabase("QSQLITE", connection_);
        db_.setDatabaseName(path);
        db_.setConnectOptions("QSQLITE_BUSY_TIMEOUT=5000");
        if (!db_.open())
            throw std::runtime_error(db_.lastError().text().toStdString());
        QSqlQuery version(db_);
        version.exec("PRAGMA user_version");
        version.next();
        const int v = version.value(0).toInt();
        version.finish();
        require(v <= 21, "Cette bibliothèque nécessite une version plus récente de Trait64.");
        QSqlQuery appId(db_);
        appId.exec("PRAGMA application_id");
        appId.next();
        require((v == 0 && appId.value(0).toInt() == 0) || (v >= 1 && appId.value(0).toInt() == 1412830276),
              "Ce fichier n’est pas une bibliothèque Trait64.");
        appId.finish();
        // Créer les tables n'attend pas le disque à chacune : le journal garde l'ordre, une
        // coupure ne peut que faire refaire les dernières au prochain lancement.
        sql("PRAGMA journal_mode=WAL");
        sql("PRAGMA synchronous=NORMAL");
        if (v == 0) {
            require(db_.tables().isEmpty(), "Base SQLite inconnue : ouverture refusée.");
            if (!db_.transaction())
                throw std::runtime_error(db_.lastError().text().toStdString());
            try {
                sql("CREATE TABLE games(id INTEGER PRIMARY KEY, uuid TEXT NOT NULL UNIQUE, white TEXT, black "
                    "TEXT, event TEXT, date TEXT, result TEXT, eco TEXT, collection TEXT DEFAULT '', "
                    "favorite "
                    "INTEGER DEFAULT 0, deleted INTEGER DEFAULT 0, pgn TEXT NOT NULL, digest TEXT NOT NULL, "
                    "updated TEXT NOT NULL)");
                sql("CREATE INDEX games_digest ON games(digest)");
                sql("CREATE INDEX games_players ON games(white,black)");
                sql("CREATE INDEX games_filter ON games(deleted,result,eco,date)");
                sql("CREATE TABLE positions(game_id INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE, "
                    "ply "
                    "INTEGER NOT NULL, fen TEXT NOT NULL, uci TEXT, san TEXT, PRIMARY KEY(game_id,ply))");
                sql("CREATE INDEX positions_fen ON positions(fen)");
                sql("CREATE TABLE cards(id INTEGER PRIMARY KEY, title TEXT NOT NULL, fen TEXT NOT NULL, "
                    "moves "
                    "TEXT NOT NULL, due TEXT NOT NULL, interval INTEGER DEFAULT 0, reviews INTEGER DEFAULT "
                    "0, "
                    "successes INTEGER DEFAULT 0)");
                sql("PRAGMA application_id=1412830276");
                sql("PRAGMA user_version=1");
                if (!db_.commit())
                    throw std::runtime_error(db_.lastError().text().toStdString());
            } catch (...) {
                db_.rollback();
                throw;
            }
        }
        if (v < 2) {
            if (v == 1)
                backup(path_ + ".before-v2-" + QUuid::createUuid().toString(QUuid::WithoutBraces) +
                       ".sqlite");
            require(db_.transaction(), db_.lastError().text());
            try {
                sql("ALTER TABLE games ADD COLUMN white_elo INTEGER DEFAULT 0");
                sql("ALTER TABLE games ADD COLUMN black_elo INTEGER DEFAULT 0");
                sql("ALTER TABLE games ADD COLUMN plies INTEGER DEFAULT 0");
                sql("ALTER TABLE games ADD COLUMN fingerprint TEXT DEFAULT ''");
                sql("CREATE INDEX games_fingerprint ON games(fingerprint)");
                sql("CREATE TABLE all_positions(game_id INTEGER NOT NULL REFERENCES games(id) ON DELETE "
                    "CASCADE, node INTEGER NOT NULL, fen TEXT NOT NULL, material TEXT NOT NULL, PRIMARY "
                    "KEY(game_id,node))");
                sql("CREATE INDEX all_positions_fen ON all_positions(fen)");
                sql("CREATE INDEX all_positions_material ON all_positions(material)");
                sql("CREATE TABLE review_log(id INTEGER PRIMARY KEY, card_id INTEGER REFERENCES cards(id) ON "
                    "DELETE SET NULL, reviewed TEXT NOT NULL, success INTEGER NOT NULL)");
                sql("PRAGMA user_version=2");
                if (v == 1)
                    rebuildIndexes();
                require(db_.commit(), db_.lastError().text());
            } catch (...) {
                db_.rollback();
                throw;
            }
        }
        upgradeV3(v);
        upgradeV4(v);
        upgradeV5(v);
        upgradeV6(v);
        upgradeV7(v);
        upgradeV8(v);
        upgradeV9(v);
        upgradeV10(v);
        upgradeV11(v);
        upgradeV12(v);
        upgradeV13(v);
        upgradeV14(v);
        upgradeV15(v);
        upgradeV16(v);
        upgradeV17(v);
        upgradeV18(v);
        upgradeV19(v);
        upgradeV20(v);
        upgradeV21(v);
        createPuzzleTables();
        createExerciseTables();
        createCourseTables();
        createIncomingTables();
        createSmallFacts();
        // Ce que révèle chaque partie passée au moteur (voir t64::SideFindings). Une table
        // ajoutée sans changer de version : une version antérieure de Trait64 l'ignore, et
        // un bilan qui ne l'a pas remplie se lit « à repasser au moteur ».
        sql("CREATE TABLE IF NOT EXISTS review_findings("
            "game INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,"
            "side INTEGER NOT NULL CHECK(side IN (0,1)),"
            "decisive INTEGER NOT NULL,cause INTEGER NOT NULL,"
            "missed_mates INTEGER NOT NULL,resigned_early INTEGER NOT NULL,"
            "PRIMARY KEY(game,side)) WITHOUT ROWID");
        // Les cases des fautes, des pièces perdues et des mats (voir t64::SquareMarks),
        // pour les cartes de chaleur ; ajoutée sans changer de version, comme la précédente.
        sql("CREATE TABLE IF NOT EXISTS review_squares("
            "game INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,"
            "side INTEGER NOT NULL CHECK(side IN (0,1)),kind INTEGER NOT NULL,"
            "square INTEGER NOT NULL CHECK(square BETWEEN 0 AND 63),count INTEGER NOT NULL,"
            "PRIMARY KEY(game,side,kind,square)) WITHOUT ROWID");
        // La dernière position gagnante de chaque camp (voir t64::lastWinning), pour rejouer
        // les avantages gâchés ; ajoutée sans changer de version, comme les précédentes.
        sql("CREATE TABLE IF NOT EXISTS review_peaks("
            "game INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,"
            "side INTEGER NOT NULL CHECK(side IN (0,1)),ply INTEGER NOT NULL,chances REAL NOT NULL,"
            "PRIMARY KEY(game,side)) WITHOUT ROWID");
        // Et sa pire position perdue (t64::worstLosing), pour les parties sauvées.
        sql("CREATE TABLE IF NOT EXISTS review_lows("
            "game INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,"
            "side INTEGER NOT NULL CHECK(side IN (0,1)),ply INTEGER NOT NULL,chances REAL NOT NULL,"
            "PRIMARY KEY(game,side)) WITHOUT ROWID");
        // Ce qu'un moteur pense de chaque coup préparé, et ce qu'en pensait la version d'avant.
        sql("CREATE TABLE IF NOT EXISTS repertoire_verdicts("
            "repertoire INTEGER NOT NULL,key TEXT NOT NULL,uci TEXT NOT NULL,engine TEXT NOT NULL,"
            "score REAL NOT NULL,best REAL NOT NULL,best_san TEXT NOT NULL,old_score REAL,old_engine TEXT,checked TEXT NOT NULL,"
            "PRIMARY KEY(repertoire,key,uci),"
            "FOREIGN KEY(repertoire,key,uci) REFERENCES repertoire_moves(repertoire,key,uci) ON DELETE CASCADE) WITHOUT ROWID");
        // Ce qui a changé dans chaque répertoire : 1 ajouté, -1 retiré, 0 modifié.
        sql("CREATE TABLE IF NOT EXISTS repertoire_log(id INTEGER PRIMARY KEY,"
            "repertoire INTEGER NOT NULL REFERENCES repertoires(id) ON DELETE CASCADE,"
            "day TEXT NOT NULL DEFAULT (date('now','localtime')),kind INTEGER NOT NULL,count INTEGER NOT NULL,"
            "fen TEXT NOT NULL,san TEXT NOT NULL)");
        sql("CREATE INDEX IF NOT EXISTS repertoire_log_days ON repertoire_log(repertoire,id)");
        // L'usage de la pendule, lu une fois par partie dans ses [%clk] (voir t64::ClockUse).
        sql("CREATE TABLE IF NOT EXISTS clock_stats("
            "game INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,"
            "side INTEGER NOT NULL CHECK(side IN (0,1)),start REAL NOT NULL,"
            "spent0 REAL NOT NULL,spent1 REAL NOT NULL,spent2 REAL NOT NULL,"
            "moves0 INTEGER NOT NULL,moves1 INTEGER NOT NULL,moves2 INTEGER NOT NULL,"
            "zeitnot INTEGER NOT NULL,flagged INTEGER NOT NULL,long_thinks INTEGER NOT NULL,longest REAL NOT NULL,"
            "PRIMARY KEY(game,side)) WITHOUT ROWID");
        // Les terrains de chaque partie (terrains.h), lus une fois ; un terrain -1 marque une
        // partie lue, même quand elle n'en a aucun.
        sql("CREATE TABLE IF NOT EXISTS game_terrains("
            "game INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,"
            "terrain INTEGER NOT NULL,side INTEGER NOT NULL,ply INTEGER NOT NULL,"
            "PRIMARY KEY(game,terrain)) WITHOUT ROWID");
        // La cadence de chaque partie, lue à la première question posée (speeds.cpp).
        sql("CREATE TABLE IF NOT EXISTS game_speeds("
            "game_id INTEGER PRIMARY KEY REFERENCES games(id) ON DELETE CASCADE,speed INTEGER NOT NULL)");
        sql("CREATE TABLE IF NOT EXISTS player_countries(name TEXT PRIMARY KEY COLLATE NOCASE,country TEXT NOT "
            "NULL,checked TEXT NOT NULL DEFAULT (date('now'))) WITHOUT ROWID");
        // Les joueurs écartés d'une base : ajoutée sans changer de version, comme la précédente.
        sql("CREATE TABLE IF NOT EXISTS source_exclusions("
            "source_id INTEGER NOT NULL REFERENCES sources(id) ON DELETE CASCADE,"
            "name TEXT NOT NULL COLLATE NOCASE,PRIMARY KEY(source_id,name)) WITHOUT ROWID");
        sql("CREATE TABLE IF NOT EXISTS bookmarks(id INTEGER PRIMARY KEY,name TEXT NOT NULL,fen TEXT NOT NULL,"
            "game INTEGER REFERENCES games(id) ON DELETE SET NULL,path TEXT NOT NULL)");
        if (!db_.record("sources").contains("folder"))
            sql("ALTER TABLE sources ADD COLUMN folder TEXT NOT NULL DEFAULT ''");
        // La mémoire de chaque révision (fsrs.h) ; 0 : planifiée par l'ancienne règle.
        for (const char *table : {"cards", "repertoire_positions"})
            if (const auto known = db_.record(table); !known.isEmpty() && !known.contains("stability")) {
                sql(QString("ALTER TABLE %1 ADD COLUMN stability REAL NOT NULL DEFAULT 0").arg(table));
                sql(QString("ALTER TABLE %1 ADD COLUMN difficulty REAL NOT NULL DEFAULT 0").arg(table));
            }
        sql("CREATE TABLE IF NOT EXISTS index_depth(id INTEGER PRIMARY KEY CHECK(id=1),plies INTEGER NOT NULL)");
        readIndexDepth();
        fts_ = db_.tables().contains("games_fts");
        sql("PRAGMA foreign_keys=ON");
        sql("PRAGMA synchronous=FULL");
        sql(QString("PRAGMA cache_size=-%1").arg(cacheKib));
    } catch (...) {
        db_.close();
        db_ = QSqlDatabase();
        QSqlDatabase::removeDatabase(connection_);
        throw;
    }
}
void Database::readIndexDepth() {
    QSqlQuery depth("SELECT plies FROM index_depth", db_);
    plies_ = depth.next() ? std::clamp(depth.value(0).toInt(), 20, 60) : indexedPlies;
}
Database::~Database() {
    statements_.clear(); // avant la connexion qu'elles référencent
    db_.close();
    db_ = QSqlDatabase();
    QSqlDatabase::removeDatabase(connection_);
}
void Database::sql(const QString &query) const {
    const WriterTurn turn(query);
    QSqlQuery q(db_);
    if (!q.exec(query))
        throw std::runtime_error((query + ": " + q.lastError().text()).toStdString());
}

// Un point de sauvegarde qui prend d'emblée le droit d'écrire. Lire d'abord puis écrire échoue
// aussitôt (« database is locked », sans attendre) si un import a validé un lot entre-temps.
void Database::lockFor(const QString &name) const {
    sql("SAVEPOINT " + name);
    try {
        run(statement("UPDATE games SET id=id WHERE 0"));
    } catch (...) {
        sql("ROLLBACK TO " + name);
        sql("RELEASE " + name);
        throw;
    }
}

void Database::together(const QString &name, const std::function<void()> &work) const {
    lockFor(name);
    try {
        work();
    } catch (...) {
        sql("ROLLBACK TO " + name);
        sql("RELEASE " + name);
        throw;
    }
    sql("RELEASE " + name);
}

namespace {
std::atomic<const QHash<qint64, QString> *> openingCodes = nullptr;
}
void Database::useOpeningCodes(const QVariantMap &ecoByPosition) {
    static std::once_flag once;
    std::call_once(once, [&] {
        static QHash<qint64, QString> codes;
        codes.reserve(ecoByPosition.size());
        for (auto it = ecoByPosition.cbegin(); it != ecoByPosition.cend(); ++it)
            codes.insert(it.key().toLongLong(), it.value().toString().left(8));
        openingCodes = &codes;
    });
}

Database::Prepared Database::prepare(const Game &game, int plies) {
    Prepared out;
    for (const char *key : {"White", "Black", "Event", "Date", "Result", "ECO", "Site", "Round"})
        out.tags << tag(game, key);
    out.whiteElo = tag(game, "WhiteElo").toInt();
    out.blackElo = tag(game, "BlackElo").toInt();
    out.pgn = s(game.pgn());
    out.digest =
        QString::fromLatin1(QCryptographicHash::hash(out.pgn.toUtf8(), QCryptographicHash::Sha256).toHex());
    const auto line = game.mainline();
    out.plies = int(line.size()) - 1;
    QByteArray fingerprint =
        QByteArray::fromStdString(game.nodes[0].fen) + (game.chess960 ? "960" : "standard");
    for (int n : line)
        fingerprint += ' ' + QByteArray::fromStdString(game.nodes[n].uci);
    out.fingerprint =
        QString::fromLatin1(QCryptographicHash::hash(fingerprint, QCryptographicHash::Sha256).toHex());
    out.themes = gameThemes(game);
    const size_t horizon = std::min<size_t>(line.size(), size_t(plies));
    out.moves.reserve(horizon);
    for (size_t i = 0; i < horizon; ++i) {
        const bool last = i + 1 >= line.size();
        out.moves.push_back({nodeKey(game.nodes[line[i]]), last ? QString() : s(game.nodes[line[i + 1]].uci),
                             last ? QString() : s(game.nodes[line[i + 1]].san)});
    }
    // Le code de la position d'ouverture la plus profonde, comme classifyOpenings().
    if (const auto *codes = openingCodes.load(); codes && out.tags[5].isEmpty())
        for (auto move = out.moves.crbegin(); move != out.moves.crend() && out.tags[5].isEmpty(); ++move)
            out.tags[5] = codes->value(move->key);
    std::vector<char> principal(game.nodes.size(), 0);
    for (const int n : line)
        principal[n] = 1;
    // Triées, les signatures entrent dans l'ordre de leur index : moins de pages touchées.
    // À chaque signature, si elle survient passé l'horizon : seules celles-là désignent
    // des parties à rejouer, les autres sont déjà dans l'index position par position.
    std::vector<std::pair<int, int>> pending{{0, 0}};
    while (!pending.empty()) {
        const auto [n, depth] = pending.back();
        pending.pop_back();
        const auto &node = game.nodes[n];
        const auto material = materialCode(node.fen);
        out.signatures[{pawnsKey(node.fen), material}] |= depth >= plies;
        out.materials.insert(material);
        if (!principal[n] && depth < plies)
            out.variations.push_back({n, nodeKey(node)});
        for (const int child : node.children)
            pending.push_back({child, depth + 1});
    }
    return out;
}
Database::Prepared Database::prepareRecord(const std::string &pgn,
                                           const std::function<bool(const Game &)> &excluded, int plies) {
    Prepared out;
    try {
        const auto games = parsePgn(pgn, 1);
        out.empty = games.empty();
        if (out.empty)
            return out;
        if (!excluded(games.front())) {
            out = prepare(games.front(), plies);
            out.pack();
            return out;
        }
        out.excluded = true;
    } catch (const std::exception &) {
        out.unreadable = true;
    }
    return out;
}
qint64 Database::save(const Game &game, qint64 id, const QString &collection) {
    lockFor("save_game");
    try {
        const auto ready = prepare(game, plies_);
        if (id)
            keepVersion(id, ready.digest);
        const auto saved = write(ready, id, collection, &game);
        sql("RELEASE save_game");
        return saved;
    } catch (...) {
        sql("ROLLBACK TO save_game");
        sql("RELEASE save_game");
        throw;
    }
}
// Dans la transaction de l'appelant : un import en ouvre une par lot, et un point de
// sauvegarde par partie coûtait autant que l'écriture de sa ligne.
qint64 Database::write(const Prepared &game, qint64 id, const QString &collection, const Game *legacy) {
    if (!id) {
        // With no ANALYZE statistics SQLite can prefer an index starting with
        // deleted, scanning every active game for each new PGN (quadratic import).
        // This mandatory schema-1 index bounds the lookup to the matching digest.
        auto &q =
            statement("SELECT id FROM games INDEXED BY games_digest WHERE digest=? AND deleted=0 LIMIT 1");
        q.bindValue(0, game.digest);
        run(q);
        const auto known = q.next() ? q.value(0).toLongLong() : 0;
        q.finish();
        if (known)
            return known;
    }
    const bool existing = id != 0;
    if (light_ && existing) {
        // L'ancien apport aux statistiques se retire tant que l'ancien résultat et les
        // anciennes positions sont là ; celles-ci partent avant la mise à jour, pour
        // que le déclencheur de changement de résultat n'ait plus rien à corriger.
        retireOpeningStats(id);
        forgetSignatures(game, id);
        auto &waiting = statement("DELETE FROM incoming_games WHERE game_id=?");
        waiting.bindValue(0, id);
        run(waiting);
        auto &gone = statement("DELETE FROM positions WHERE game_id=?");
        gone.bindValue(0, id);
        run(gone);
    }
    // Classements, longueur et empreinte partent dans la même écriture que le reste :
    // les poser après coup réécrivait la ligne et quatre de ses index.
    static const QString change = "UPDATE games SET "
                                  "white=?,black=?,event=?,date=?,result=?,eco=?,site=?,round=?,pgn=?,digest=?,"
                                  "updated=?,white_elo=?,black_elo=?,plies=?,fingerprint=? WHERE id=?";
    static const QString create =
        "INSERT INTO games(white,black,event,date,result,eco,site,round,pgn,digest,updated,white_elo,"
        "black_elo,plies,fingerprint,uuid,collection) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)";
    auto &q = statement(id ? change : create);
    int slot = 0;
    for (const auto &value : game.tags)
        q.bindValue(slot++, value);
    q.bindValue(slot++, game.pgn);
    q.bindValue(slot++, game.digest);
    q.bindValue(slot++, QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    q.bindValue(slot++, game.whiteElo);
    q.bindValue(slot++, game.blackElo);
    q.bindValue(slot++, game.plies);
    q.bindValue(slot++, game.fingerprint);
    if (id) {
        q.bindValue(slot++, id);
        auto &speed = statement("DELETE FROM game_speeds WHERE game_id=?");
        speed.bindValue(0, id);
        run(speed);
    } else {
        q.bindValue(slot++, QUuid::createUuid().toString(QUuid::WithoutBraces));
        q.bindValue(slot++, collection);
    }
    run(q);
    if (!id)
        id = q.lastInsertId().toLongLong();
    require(q.numRowsAffected() > 0, "Partie introuvable lors de la sauvegarde.");
    if (light_) {
        indexGame(game, id, existing);
        if (incoming_) {
            auto &waiting = statement("INSERT INTO incoming_games(game_id,result,deleted) VALUES(?,?,0)");
            waiting.bindValue(0, id);
            waiting.bindValue(1, game.tags[4]);
            run(waiting);
            auto &rows = statement("INSERT INTO incoming_rows(game_id,positions,signatures) VALUES(?,?,?)");
            rows.bindValue(0, id);
            rows.bindValue(1, game.packedMoves);
            rows.bindValue(2, game.packedSignatures);
            run(rows);
        } else
            creditOpeningStats(id);
    } else if (legacy) {
        // Ancien index complet : ne sert plus qu'aux migrations d'une bibliothèque
        // antérieure au schéma 12, qui réindexent avant d'être converties.
        saveLegacyIndex(*legacy, id);
    }
    return id;
}
void Database::saveLegacyIndex(const Game &game, qint64 id) {
    {
        if (enhanced_) {
            QSqlQuery edges(db_);
            edges.prepare("DELETE FROM opening_edges WHERE game_id=?");
            edges.addBindValue(id);
            run(edges);
        }
        QSqlQuery del(db_);
        del.prepare("DELETE FROM positions WHERE game_id=?");
        del.addBindValue(id);
        run(del);
        auto line = game.mainline();
        QSqlQuery pos(db_);
        // Before migration 8 has run (only while upgrading an old library) keys are still FEN text.
        const QString column = keyed_ ? "key" : "fen";
        pos.prepare("INSERT INTO positions(game_id,ply," + column + ",uci,san) VALUES(?,?,?,?,?)");
        auto positionValue = [&](const Node &node) {
            return keyed_ ? QVariant(nodeKey(node)) : QVariant(s(positionKey(node.fen)));
        };
        for (size_t i = 0; i < line.size(); ++i) {
            pos.bindValue(0, id);
            pos.bindValue(1, int(i));
            pos.bindValue(2, positionValue(game.nodes[line[i]]));
            pos.bindValue(3, i + 1 < line.size() ? s(game.nodes[line[i + 1]].uci) : QString());
            pos.bindValue(4, i + 1 < line.size() ? s(game.nodes[line[i + 1]].san) : QString());
            run(pos);
        }
        if (enhanced_) {
            QSqlQuery edges(db_);
            edges.prepare("INSERT INTO opening_edges SELECT game_id," + column +
                          ",uci,MIN(san) FROM positions "
                          "WHERE game_id=? AND uci<>'' GROUP BY game_id," +
                          column + ",uci");
            edges.addBindValue(id);
            run(edges);
        }
        QSqlQuery erase(db_);
        erase.prepare("DELETE FROM all_positions WHERE game_id=?");
        erase.addBindValue(id);
        run(erase);
        QSqlQuery all(db_);
        all.prepare(keyed_ ? "INSERT INTO all_positions(game_id,node,key,material,pawns) VALUES(?,?,?,?,?)"
                           : "INSERT INTO all_positions(game_id,node,fen,material) VALUES(?,?,?,?)");
        std::vector<int> pending{0};
        while (!pending.empty()) {
            int n = pending.back();
            pending.pop_back();
            const auto &node = game.nodes[n];
            const auto material = materialKey(s(node.fen).section(' ', 0, 0));
            all.bindValue(0, id);
            all.bindValue(1, n);
            all.bindValue(2, positionValue(node));
            all.bindValue(3, material);
            if (keyed_)
                all.bindValue(4, pawnsKey(node.fen));
            run(all);
            pending.insert(pending.end(), node.children.begin(), node.children.end());
        }
    }
}
int Database::importGames(const std::vector<Game> &games, const std::function<bool(int)> &progress) {
    int before = stats()["games"].toInt();
    if (!db_.transaction())
        throw std::runtime_error(db_.lastError().text().toStdString());
    try {
        int count = 0;
        for (const auto &g : games) {
            require(!progress || progress(count), "Import interrompu : aucune partie ajoutée.");
            save(g);
            ++count;
        }
        require(!progress || progress(count), "Import interrompu : aucune partie ajoutée.");
        if (!db_.commit())
            throw std::runtime_error(db_.lastError().text().toStdString());
    } catch (...) {
        db_.rollback();
        throw;
    }
    return stats()["games"].toInt() - before;
}
std::vector<Game> Database::gamesEndingInMate(int limit) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT pgn FROM games WHERE deleted=0 AND pgn LIKE '%#%' ORDER BY id DESC LIMIT ?");
    q.addBindValue(limit);
    run(q);
    std::vector<Game> found;
    while (q.next()) {
        try {
            auto games = parsePgn(q.value(0).toString().toStdString());
            if (games.size() != 1 || games.front().chess960)
                continue;
            const auto line = games.front().mainline();
            const auto &san = games.front().nodes[line.back()].san;
            if (line.size() > 1 && !san.empty() && san.back() == '#')
                found.push_back(std::move(games.front()));
        } catch (const std::exception &) {
        }
    }
    return found;
}
Game Database::load(qint64 id) const {
    QSqlQuery q(db_);
    q.prepare("SELECT pgn FROM games WHERE id=?");
    q.addBindValue(id);
    run(q);
    require(q.next(), "Partie introuvable.");
    auto games = parsePgn(q.value(0).toString().toStdString());
    require(games.size() == 1, "Partie enregistrée invalide.");
    return std::move(games[0]);
}
QVariantList Database::search(const QString &query, const QString &result, bool favorite,
                              const QString &position, bool trash, const QVariantMap &filters,
                              const std::shared_ptr<std::atomic_bool> &canceled) const {
    const QueryCancellation cancellation(db_, canceled);
    const bool fullText = fts_ && query.size() >= 3 && !query.contains('%') && !query.contains('_');
    const bool exactPosition = !position.isEmpty() && !filters.value("pawnStructure").toBool();
    const bool sparsePosition = exactPosition && collectPositionMatches(position, canceled) && !fullText;
    static const QString columns =
        "SELECT g.id,g.white,g.black,g.event,g.date,g.result,g.eco,g.collection,"
        "g.favorite,g.updated,(g.white_elo+g.black_elo),g.plies,g.white_elo,g.black_elo,"
        "g.medals,g.site,g.round ";
    QString statement = columns;
    QVariantList args;
    if (fullText) {
        // FTS drives the lookup: ORDER BY must not make SQLite scan every recent game.
        statement += "FROM games_fts CROSS JOIN games g ON g.id=games_fts.rowid WHERE games_fts MATCH ? AND "
                     "g.deleted=?";
        QString term = query;
        term.replace('"', "\"\"");
        args << '"' + term + '"' << (trash ? 1 : 0);
    } else {
        // Une position rare part de ses parties et les trie ; une position courante part
        // des parties récentes et s'arrête à la page demandée. L'inverse coûte, dans le
        // premier cas, de parcourir toute la bibliothèque pour y trouver mille parties.
        statement += sparsePosition
                         ? "FROM temp.scan_hits h CROSS JOIN games g ON g.id=h.game_id WHERE g.deleted=?"
                         : "FROM games g WHERE g.deleted=?";
        args << (trash ? 1 : 0);
    }
    if (!fullText && !query.isEmpty()) {
        statement += " AND (g.white LIKE ? OR g.black LIKE ? OR g.event LIKE ? OR g.eco LIKE ? OR "
                     "g.collection LIKE ? OR g.date LIKE ?)";
        for (int i = 0; i < 6; ++i)
            args << "%" + query + "%";
    }
    if (const auto bases = sourceList(filters); !bases.isEmpty()) {
        // De grandes bases : on parcourt les parties récentes en vérifiant leur appartenance,
        // et l'on s'arrête à la page demandée. De petites : on part de leurs parties, plutôt que
        // de traverser toute la bibliothèque pour en trouver quelques-unes.
        QSqlQuery share(db_);
        share.prepare("SELECT (SELECT SUM(games) FROM sources WHERE id IN(" + bases +
                      "))*4>=(SELECT games FROM library_counts WHERE id=1)");
        run(share);
        const bool large = share.next() && share.value(0).toBool();
        statement += large || fullText || sparsePosition
                         ? " AND EXISTS(SELECT 1 FROM source_games s WHERE s.game_id=g.id AND s.source_id IN(" + bases + "))"
                         : " AND g.id IN(SELECT game_id FROM source_games WHERE source_id IN(" + bases + "))";
    }
    // Les parties rangées dans un recueil de l'onglet Études.
    if (filters.value("studies").toBool())
        statement +=
            " AND g.id IN(SELECT sg.game_id FROM sources s CROSS JOIN source_games sg ON sg.source_id=s.id "
            "WHERE s.kind IN('study','import'))";
    if (filters.contains("chain")) {
        chainSearch(filters["chain"].toList(), canceled);
        if (filters.contains("into")) // les étapes y ont laissé leurs trouvailles
            sql("DELETE FROM temp.step_hits");
        statement += " AND g.id IN(SELECT id FROM temp.chain_hits)";
    }
    if (const auto names = filters.value("players").toStringList(); !names.isEmpty()) {
        const auto marks = QStringList(names.size(), "?").join(',');
        // `side` : leur couleur ; `outcome` : gagné, perdu ou annulé, de leur point de vue.
        const auto side = filters["side"].toString(), outcome = filters["outcome"].toString();
        QStringList either;
        for (const QString colour : {"white", "black"}) {
            if (!side.isEmpty() && side != colour)
                continue;
            const bool won = (outcome == "win") == (colour == "white");
            either << "(g." + colour + " IN(" + marks + ")" +
                          (outcome.isEmpty() ? "" : outcome == "draw" ? " AND g.result='1/2-1/2'" : won ? " AND g.result='1-0'" : " AND g.result='0-1'") + ")";
            for (const auto &name : names)
                args << name;
        }
        statement += " AND (" + (either.isEmpty() ? "0" : either.join(" OR ")) + ")";
    }
    if (!filters.value("player").toString().isEmpty()) {
        const auto name = filters["player"].toString();
        const auto colour = filters["colour"].toString();
        const bool exact = filters["exactNames"].toBool();
        const auto op = exact ? "=?" : " LIKE ?";
        if (colour == "white" || colour == "black") {
            statement += " AND g." + colour + op;
            args << (exact ? name : "%" + name + "%");
        } else {
            statement += " AND (g.white" + QString(op) + " OR g.black" + op + ")";
            args << (exact ? name : "%" + name + "%") << (exact ? name : "%" + name + "%");
        }
    }
    const auto codes = filters.value("openingCodes").toStringList();
    if (filters.value("openingRequested").toBool()) {
        QStringList placeholders;
        for (const auto &code : codes) {
            placeholders << "?";
            args << code;
        }
        statement += codes.empty() ? " AND 0" : " AND g.eco IN(" + placeholders.join(',') + ")";
    }
    for (const auto &bound : QStringList{"ecoFrom", "ecoTo"}) {
        const auto code = filters.value(bound).toString().trimmed().toUpper();
        if (!code.isEmpty()) {
            require(QRegularExpression("^[A-E][0-9]{2}$").match(code).hasMatch(),
                  "Code ECO invalide (A00 à E99).");
            statement += bound == "ecoFrom" ? " AND g.eco>=?" : " AND g.eco<=?";
            args << code;
        }
    }
    if (!result.isEmpty()) {
        statement += " AND g.result=?";
        args << result;
    }
    if (favorite)
        statement += " AND g.favorite=1";
    if (!position.isEmpty()) {
        // Same pawn structure (any other pieces) or the exact position.
        const bool pawns = filters.value("pawnStructure").toBool();
        if (pawns) {
            statement += " AND g.id IN(SELECT game_id FROM game_signatures WHERE pawns=?)";
            args << pawnsKey(position.toStdString());
        } else if (!sparsePosition) {
            // Position courante, ou recherche plein texte qui mène déjà la requête.
            statement += " AND g.id IN(SELECT game_id FROM positions WHERE key=? UNION SELECT game_id FROM "
                         "variation_positions WHERE key=? UNION SELECT game_id FROM temp.scan_hits)";
            args << hashKey(position.toStdString()) << hashKey(position.toStdString());
        }
    }
    for (const auto &key : QStringList{"white", "black", "event", "eco", "collection"})
        if (!filters.value(key).toString().isEmpty()) {
            const bool exact = filters.value("exactNames").toBool();
            statement += " AND g." + key + (exact ? "=?" : " LIKE ?");
            args << (exact ? filters[key].toString() : "%" + filters[key].toString() + "%");
        }
    for (const auto &key : QStringList{"dateFrom", "dateTo"})
        if (!filters.value(key).toString().isEmpty()) {
            statement += key == "dateFrom" ? " AND g.date>=? AND g.date<':'" : " AND g.date<=?";
            args << filters[key].toString();
        }
    if (filters.value("afterId").toLongLong() > 0) {
        statement += " AND g.id>?";
        args << filters["afterId"];
    }
    if (filters.value("minElo").toInt() > 0) {
        statement += " AND g.white_elo>=? AND g.black_elo>=?";
        args << filters["minElo"] << filters["minElo"];
    }
    if (filters.value("maxElo").toInt() > 0) {
        statement += " AND g.white_elo<=? AND g.black_elo<=? AND g.white_elo>0 AND g.black_elo>0";
        args << filters["maxElo"] << filters["maxElo"];
    }
    if (filters.value("maxPlies").toInt() > 0) {
        statement += " AND g.plies<=?";
        args << filters["maxPlies"];
    }
    if (const auto placement = filters.value("placement").toString().trimmed(); !placement.isEmpty()) {
        collectPlacementMatches(placement, canceled);
        statement += " AND g.id IN(SELECT game_id FROM temp.placement_hits)";
    }
    if (const auto cqlText = filters.value("cql").toString().trimmed(); !cqlText.isEmpty()) {
        collectCqlMatches(cqlText, canceled);
        statement += " AND g.id IN(SELECT game_id FROM temp.cql_hits)";
    }
    // Le texte des commentaires et les symboles d'annotation (!!, ?…) n'ont pas d'index : la
    // recherche parcourt le PGN, en arrière-plan et annulable comme les autres.
    if (const auto text = filters.value("comment").toString().trimmed(); !text.isEmpty()) {
        auto escaped = text;
        escaped.replace("\\", "\\\\").replace("%", "\\%").replace("_", "\\_");
        statement += " AND g.pgn LIKE ? ESCAPE '\\'";
        args << "%{%" + escaped + "%}%";
    }
    if (const int nag = filters.value("nag").toInt(); nag > 0 && nag < 256) {
        statement += " AND g.pgn GLOB ?";
        args << "*$" + QString::number(nag) + "[^0-9]*";
    }
    // Une manœuvre : la même pièce passe par chaque case, coup après coup du même camp,
    // dans la ligne principale (d'autres coups peuvent s'intercaler).
    if (const auto steps = filters.value("maneuverSteps").toStringList();
        steps.size() >= 2 && steps.size() <= 8) {
        const auto piece = filters.value("maneuverPiece").toString();
        const QString san = piece.isEmpty() ? QString("*") : piece == "P" ? QString("[a-h]*") : piece + "*";
        QString join = "SELECT p0.game_id FROM positions p0";
        QStringList where;
        for (int i = 0; i + 1 < steps.size(); ++i) {
            const auto p = "p" + QString::number(i);
            if (i > 0)
                join += " JOIN positions " + p + " ON " + p + ".game_id=p0.game_id AND " + p + ".ply>p" +
                        QString::number(i - 1) + ".ply AND (" + p + ".ply-p0.ply)%2=0";
            where << p + ".uci GLOB ?" << p + ".san GLOB ?";
            args << steps[i] + steps[i + 1] + "*" << san;
        }
        statement += " AND g.id IN(" + join + " WHERE " + where.join(" AND ") + ")";
    }
    if (const int medal = filters.value("medal").toInt(); medal > 0) {
        statement += " AND (g.medals&?)<>0";
        args << medal;
    }
    if (filters.value("annotated").toBool())
        statement += " AND instr(g.pgn,'{')>0";
    // Une clé stratégique de la partie (themes.h), d'après son nom.
    if (const auto key = filters.value("theme").toString(); !key.isEmpty()) {
        int bit = -1;
        for (int i = 0; i < themeCount; ++i)
            if (themeKey(i) == key.toStdString())
                bit = i;
        require(bit >= 0, "Thème inconnu.");
        statement += " AND g.id IN(SELECT game_id FROM game_themes WHERE themes&?<>0)";
        args << (1 << bit);
    }
    // Une finale atteinte au cours de la partie, d'après le matériel de ses positions : les
    // pièces de chaque camp, pions à part, dans un sens ou dans l'autre.
    if (const auto kind = filters.value("endgame").toString(); !kind.isEmpty()) {
        static const QHash<QString, QStringList> kinds{{"pawns", {"/"}},
                                                       {"knights", {"N/n"}},
                                                       {"bishops", {"B/b"}},
                                                       {"knightBishop", {"N/b"}},
                                                       {"minor", {"N/n", "B/b", "N/b", "B/n"}},
                                                       {"rooks", {"R/r"}},
                                                       {"rookMinor", {"R/n", "R/b"}},
                                                       {"rookMinorRook", {"RN/r", "RB/r"}},
                                                       {"doubleRooks", {"RR/rr"}},
                                                       {"queens", {"Q/q"}},
                                                       {"queenRook", {"Q/r"}}};
        const auto shapes = kinds.value(kind);
        require(!shapes.isEmpty(), "Type de finale inconnu.");
        // Les quatre bits de chaque sorte de pièce dans le code du matériel (voir
        // materialCode) : P N B R Q pour les Blancs, puis p n b r q.
        static const QString pieces = "NBRQnbrq";
        static const int shifts[] = {32, 28, 24, 20, 12, 8, 4, 0};
        QStringList any;
        for (const auto &shape : shapes)
            for (const bool flip : {false, true}) {
                auto [white, black] = std::pair(shape.section('/', 0, 0), shape.section('/', 1, 1).toUpper());
                if (flip)
                    std::swap(white, black);
                QStringList parts;
                for (int i = 0; i < 8; ++i) {
                    const auto &side = i < 4 ? white : black;
                    parts << QString("(material>>%1&15)=%2").arg(shifts[i]).arg(side.count(pieces[i % 4]));
                }
                any << "(" + parts.join(" AND ") + ")";
            }
        any.removeDuplicates();
        // Quelques milliers de matériels différents pour des millions de lignes : on saute de
        // l'un à l'autre dans l'index, et l'on ne lit que les parties de ceux qui conviennent.
        statement += " AND g.id IN(SELECT game_id FROM game_material WHERE material IN(WITH RECURSIVE "
                     "each(material) AS (SELECT MIN(material) FROM game_material UNION ALL SELECT (SELECT "
                     "MIN(m.material) FROM game_material m WHERE m.material>each.material) FROM each WHERE "
                     "each.material IS NOT NULL) SELECT material FROM each WHERE " +
                     any.join(" OR ") + "))";
    }
    if (!filters.value("material").toString().isEmpty()) {
        statement += " AND g.id IN(SELECT game_id FROM game_material WHERE material=?)";
        args << materialCode(filters["material"].toString());
    }
    struct SortField {
        QString column, key;
        bool ascending;
    };
    const auto sort = filters.value("sort").toString();
    QList<SortField> order;
    if (sort == "date")
        order = {{"g.date", "date", false}};
    else if (sort == "players")
        order = {{"g.white", "white", true}, {"g.black", "black", true}};
    else if (sort == "elo")
        order = {{"(g.white_elo+g.black_elo)", "rating", false}};
    else if (sort == "length")
        order = {{"g.plies", "plies", true}};
    // Les colonnes de la liste : un clic sur leur en-tête trie sur elles.
    else if (sort == "white" || sort == "black" || sort == "result" || sort == "eco" || sort == "event" ||
             sort == "site" || sort == "round")
        order = {{"g." + sort, sort, true}};
    else if (sort == "whiteElo" || sort == "blackElo")
        order = {{sort == "whiteElo" ? "g.white_elo" : "g.black_elo", sort, false}};
    else
        order = {{"g.updated", "updated", false}};
    order << SortField{"g.id", "id", false};
    // Second clic sur le même en-tête : l'ordre inverse, départage compris.
    const bool reversed = filters.value("reverse").toBool();
    if (reversed)
        for (auto &field : order)
            field.ascending = !field.ascending;
    // Le bilan de la sélection entière : parties par année, par résultat et par tranche
    // d'Elo moyen (de cent en cent, 0 si l'un des deux manque), sans ordre ni limite.
    // Par date et par ouverture, un index donne déjà l'ordre.
    const bool light = !fullText && !sparsePosition && sort != "date" && sort != "eco" && hasFacts();
    if (filters.value("summary").toBool()) {
        if (light && onlyFacts(statement.mid(columns.size())))
            statement.replace(columns.size(), QString("FROM games g").size(), "FROM games g" + facts());
        statement = "SELECT substr(g.date,1,4),g.result,CASE WHEN g.white_elo>0 AND g.black_elo>0 THEN "
                    "(g.white_elo+g.black_elo)/200*100 ELSE 0 END,COUNT(*) " +
                    statement.mid(columns.size()) + " GROUP BY 1,2,3";
        QSqlQuery q(db_);
        q.prepare(statement);
        for (const auto &a : args)
            q.addBindValue(a);
        run(q);
        QVariantList rows;
        while (q.next())
            rows << QVariantMap{
                {"year", q.value(0)}, {"result", q.value(1)}, {"elo", q.value(2)}, {"count", q.value(3)}};
        require(!canceled || !canceled->load(), "Recherche annulée.");
        return rows;
    }
    // Les numéros seuls, dans une table temporaire : pour compter, ou pour enchaîner.
    if (const auto into = filters.value("into").toString(); !into.isEmpty()) {
        require(into == "step_hits", "Table inconnue.");
        if (light && onlyFacts(statement.mid(columns.size())))
            statement.replace(columns.size(), QString("FROM games g").size(), "FROM games g" + facts());
        QSqlQuery q(db_);
        q.prepare("INSERT OR IGNORE INTO temp.step_hits SELECT g.id " + statement.mid(columns.size()));
        for (const auto &a : args)
            q.addBindValue(a);
        run(q);
        require(!canceled || !canceled->load(), "Recherche annulée.");
        return {};
    }
    const auto cursor = filters.value("cursor").toMap();
    const bool recentCursor = !cursor.isEmpty() && order[0].key == "updated" && !reversed;
    if (!cursor.isEmpty()) {
        for (const auto &field : order)
            require(cursor.contains(field.key), "Curseur de recherche incomplet.");
        if (!recentCursor) {
            // Match SQLite's NULL ordering and use id as a stable tie-breaker.
            QStringList alternatives;
            for (int i = 0; i < order.size(); ++i) {
                QStringList terms;
                for (int j = 0; j < i; ++j) {
                    terms << order[j].column + " IS ?";
                    args << cursor[order[j].key];
                }
                const auto &field = order[i];
                const auto value = cursor[field.key];
                if (value.isNull())
                    terms << (field.ascending ? field.column + " IS NOT NULL" : "0");
                else {
                    terms << (field.ascending ? field.column + ">?"
                                              : "(" + field.column + "<? OR " + field.column + " IS NULL)");
                    args << value;
                }
                alternatives << "(" + terms.join(" AND ") + ")";
            }
            statement += " AND (" + alternatives.join(" OR ") + ")";
        }
    }
    QStringList ordering;
    for (const auto &field : order)
        ordering << field.column + (field.ascending ? " ASC" : " DESC");
    const auto orderedLimit = " ORDER BY " + ordering.join(',') + " LIMIT ?";
    const int limit = std::clamp(filters.value("limit", 1000).toInt(), 1, 1001);
    if (recentCursor) {
        // SQLite may seek on updated only for the row-value comparison
        // (updated,id)<(?,?). Large imports often share a timestamp. Two
        // disjoint, bounded ranges explicitly seek on updated+id and merge
        // at most 2*limit rows without scanning all earlier ties.
        const auto base = statement;
        const auto baseArgs = args;
        statement = "SELECT * FROM (" + base + " AND g.updated=? AND g.id<?" + orderedLimit +
                    ") "
                    "UNION ALL SELECT * FROM (" +
                    base + " AND g.updated<?" + orderedLimit +
                    ") "
                    "ORDER BY updated DESC,id DESC LIMIT ?";
        args << cursor["updated"] << cursor["id"] << limit;
        args += baseArgs;
        args << cursor["updated"] << limit << limit;
    } else {
        statement += orderedLimit;
        args << limit;
        if (cursor.isEmpty() && filters.value("offset").toInt() > 0) {
            statement += " OFFSET ?";
            args << filters["offset"].toInt();
        }
        // Les fiches suffisent à choisir la page ; seules ses parties sont lues en entier.
        if (const auto chosen = statement.mid(columns.size()); light && onlyFacts(chosen))
            statement = columns + "FROM games g WHERE g.id IN(SELECT g.id FROM games g" + facts() +
                        chosen.mid(QString("FROM games g").size()) + ") ORDER BY " + ordering.join(',');
    }
    QSqlQuery q(db_);
    q.prepare(statement);
    for (const auto &a : args)
        q.addBindValue(a);
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"id", q.value(0)},        {"white", q.value(1)},      {"black", q.value(2)},
                            {"event", q.value(3)},     {"date", q.value(4)},       {"result", q.value(5)},
                            {"eco", q.value(6)},       {"collection", q.value(7)}, {"favorite", q.value(8)},
                            {"updated", q.value(9)},   {"rating", q.value(10)},    {"plies", q.value(11)},
                            {"whiteElo", q.value(12)}, {"blackElo", q.value(13)},  {"medals", q.value(14)},
                            {"site", q.value(15)},     {"round", q.value(16)}};
    require(!q.lastError().isValid(), q.lastError().text());
    require(!canceled || !canceled->load(), "Recherche annulée.");
    return rows;
}
// Aucun index ne porte sur le nom du tournoi : la recherche plein texte réduit d'abord la
// bibliothèque aux parties dont l'en-tête contient ce nom, au lieu de la lire en entier.
QString Database::namedEvent(const QString &event) const {
    return fts_ && event.size() >= 3 ? " AND id IN(SELECT rowid FROM games_fts WHERE games_fts MATCH ?)" : QString();
}
void Database::bindEvent(QSqlQuery &q, QString event) const {
    if (fts_ && event.size() >= 3)
        q.addBindValue("event:\"" + event.replace('"', "\"\"") + '"');
}
QVariantMap Database::tournament(qint64 gameId) const {
    QSqlQuery q(db_);
    q.prepare("SELECT event,date FROM games WHERE id=?");
    q.addBindValue(gameId);
    run(q);
    require(q.next(), "Partie introuvable.");
    const auto event = q.value(0).toString().trimmed(), date = q.value(1).toString();
    // « Étude Trait64 » est le nom que porte toute étude nouvelle, pas un tournoi.
    require(!event.isEmpty() && event != "?" && event != "Étude Trait64",
          "Cette partie ne nomme pas son tournoi.");
    const auto year = date.left(4);
    const bool dated = year.size() == 4 && !year.contains('?');
    QSqlQuery games(db_);
    games.prepare(
        QString(
            "SELECT id,white,black,result,white_elo,black_elo,pgn FROM games WHERE deleted=0 AND event=?") +
        (dated ? " AND substr(date,1,4)=?" : "") + namedEvent(event) + " LIMIT 3001");
    games.addBindValue(event);
    if (dated)
        games.addBindValue(year);
    bindEvent(games, event);
    run(games);
    static const QRegularExpression round(R"(\[Round\s+"(\d+))");
    std::vector<CrossGame> found;
    while (games.next()) {
        // La ronde n'a pas de colonne : on la lit dans l'en-tête, avant le premier coup.
        const auto pgn = games.value(6).toString();
        const auto header = pgn.left(int(pgn.indexOf("\n\n")));
        const auto match = round.match(header);
        found.push_back({games.value(0).toLongLong(), games.value(1).toString(), games.value(2).toString(),
                         games.value(3).toString(), games.value(4).toInt(), games.value(5).toInt(),
                         match.hasMatch() ? match.captured(1).toInt() : 0});
    }
    require(found.size() <= 3000, "Plus de 3 000 parties sous ce nom : ce n'est pas un tournoi.");
    auto table = crosstable(found);
    table["event"] = event;
    table["year"] = dated ? year : QString();
    return table;
}

QVariantList Database::tournaments(const QString &text, int limit) const {
    // Un seul passage sur les parties, agrégé ici : compter les joueurs par une sous-requête
    // reparcourait toute la base pour chaque tournoi.
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare(
        "SELECT event,substr(date,1,4),white,black,white_elo,black_elo,id FROM games WHERE deleted=0 AND "
        "event NOT IN ('','?','Étude Trait64') AND (?='' OR event LIKE ?)");
    const auto wanted = text.trimmed();
    q.addBindValue(wanted);
    q.addBindValue("%" + wanted + "%");
    run(q);
    struct Group {
        QString event, year;
        qint64 games = 0, firstId = 0, eloSum = 0, rated = 0;
        QSet<QString> players;
    };
    QHash<QString, Group> groups;
    while (q.next()) {
        const auto event = q.value(0).toString(), year = q.value(1).toString();
        auto &group = groups[event + '\x1f' + year];
        if (group.games++ == 0) {
            group.event = event;
            group.year = year.contains('?') ? QString() : year;
            group.firstId = q.value(6).toLongLong();
        }
        group.players << q.value(2).toString() << q.value(3).toString();
        for (const int column : {4, 5})
            if (const int elo = q.value(column).toInt(); elo > 0) {
                group.eloSum += elo;
                ++group.rated;
            }
    }
    QList<Group *> ordered;
    for (auto &group : groups)
        ordered << &group;
    std::sort(ordered.begin(), ordered.end(), [](const Group *a, const Group *b) {
        return a->year != b->year ? a->year > b->year : a->event < b->event;
    });
    QVariantList rows;
    for (const auto *group : ordered) {
        if (rows.size() >= std::clamp(limit, 1, 5000))
            break;
        rows << QVariantMap{{"event", group->event},
                            {"year", group->year},
                            {"games", group->games},
                            {"players", group->players.size()},
                            {"elo", group->rated ? int(group->eloSum / group->rated) : 0},
                            {"gameId", group->firstId}};
    }
    return rows;
}

QVariantMap Database::stats() const {
    QVariantMap stats;
    for (const auto &[key, query] : std::vector<std::pair<QString, QString>>{
             {"games", "SELECT games FROM library_counts WHERE id=1"},
             {"favorites", "SELECT favorites FROM library_counts WHERE id=1"},
             {"cards", "SELECT COUNT(*) FROM cards"},
             {"due", "SELECT COUNT(*) FROM cards WHERE due<=date('now','localtime')"},
             {"reviews", "SELECT COALESCE(SUM(reviews),0) FROM cards"},
             {"todayReviews", "SELECT COUNT(*) FROM review_log WHERE reviewed>=date('now','localtime') AND "
                              "reviewed<date('now','localtime','+1 day')"},
             {"weekReviews",
              "SELECT COUNT(*) FROM review_log WHERE reviewed>=date('now','localtime','-6 days')"},
             {"successes", "SELECT COALESCE(SUM(successes),0) FROM cards"},
             {"whiteWins", "SELECT whiteWins FROM library_counts WHERE id=1"},
             {"blackWins", "SELECT blackWins FROM library_counts WHERE id=1"},
             {"draws", "SELECT draws FROM library_counts WHERE id=1"}}) {
        QSqlQuery q(db_);
        if (!q.exec(query))
            throw std::runtime_error(q.lastError().text().toStdString());
        q.next();
        stats[key] = q.value(0);
    }
    return stats;
}
QVariantList Database::explorer(const QString &position) const {
    QSqlQuery q(db_);
    q.prepare("SELECT uci,san,count,white,draw,black FROM opening_stats WHERE key=? AND count>0 ORDER BY "
              "count DESC");
    q.addBindValue(hashKey(position.toStdString()));
    run(q);
    QVariantList out;
    while (q.next())
        out << QVariantMap{{"uci", q.value(0)},   {"san", q.value(1)},  {"count", q.value(2)},
                           {"white", q.value(3)}, {"draw", q.value(4)}, {"black", q.value(5)}};
    return out;
}
QVariantMap Database::materialResults(qint64 code) const {
    QSqlQuery q(db_);
    // Le résultat, et l'écart d'Elo en trois tranches : la tendance d'une finale se lit
    // dans ce qu'elle donne quand le plus fort la joue, et quand c'est l'autre.
    q.prepare(
        "SELECT g.result,CASE WHEN g.white_elo=0 OR g.black_elo=0 THEN -1 WHEN g.white_elo-g.black_elo>=100 "
        "THEN 0 WHEN g.black_elo-g.white_elo>=100 THEN 2 ELSE 1 END AS gap,COUNT(*) FROM game_material m "
        "JOIN games g ON g.id=m.game_id WHERE m.material=? AND g.deleted=0 AND g.result<>'*' GROUP BY "
        "g.result,gap");
    q.addBindValue(code);
    run(q);
    qint64 white = 0, draws = 0, black = 0;
    std::array<qint64, 3> games{}, points{}; // points en demi-points des Blancs
    while (q.next()) {
        const auto result = q.value(0).toString();
        const int gap = q.value(1).toInt();
        const auto count = q.value(2).toLongLong();
        (result == "1-0" ? white : result == "0-1" ? black : draws) += count;
        if (gap >= 0)
            games[gap] += count, points[gap] += count * (result == "1-0" ? 2 : result == "0-1" ? 0 : 1);
    }
    QVariantList trend;
    for (int gap = 0; gap < 3; ++gap)
        trend << QVariantMap{
            {"games", games[gap]},
            {"score", games[gap] ? QVariant(qRound(50.0 * points[gap] / games[gap])) : QVariant()}};
    return {{"games", white + draws + black},
            {"white", white},
            {"draws", draws},
            {"black", black},
            {"byElo", trend}};
}
void Database::setMedals(qint64 id, int medals) {
    QSqlQuery q(db_);
    q.prepare("UPDATE games SET medals=? WHERE id=?");
    q.addBindValue(medals & 0xffff);
    q.addBindValue(id);
    run(q);
}
// Les médailles : une colonne de plus, ajoutée sans copie de sauvegarde puisque rien
// d'existant ne change.
void Database::upgradeV13(int originalVersion) {
    if (originalVersion >= 13)
        return;
    sql("SAVEPOINT schema13");
    try {
        if (!db_.record("games").contains("medals"))
            sql("ALTER TABLE games ADD COLUMN medals INTEGER NOT NULL DEFAULT 0");
        sql("PRAGMA user_version=13");
        sql("RELEASE schema13");
    } catch (...) {
        sql("ROLLBACK TO schema13");
        sql("RELEASE schema13");
        throw;
    }
}
void Database::favorite(qint64 id, bool value) {
    QSqlQuery q(db_);
    q.prepare("UPDATE games SET favorite=? WHERE id=?");
    q.addBindValue(value);
    q.addBindValue(id);
    run(q);
}
// Le dossier d'une position très jouée agrège des centaines de milliers de lignes : il
// est gardé dans la base, et les déclencheurs de upgradeV16 le jettent dès qu'une partie
// change. Un dossier est donc soit exact, soit absent.
void Database::upgradeV16(int originalVersion) {
    if (originalVersion >= 16)
        return;
    sql("SAVEPOINT schema16");
    try {
        sql("CREATE TABLE IF NOT EXISTS report_cache(key INTEGER NOT NULL,models INTEGER NOT NULL,payload "
            "BLOB "
            "NOT NULL,PRIMARY KEY(key,models)) WITHOUT ROWID");
        for (const char *event : {"INSERT", "DELETE", "UPDATE"})
            sql(QString("CREATE TRIGGER IF NOT EXISTS report_cache_%1 AFTER %2 ON games BEGIN DELETE FROM "
                        "report_cache; END")
                    .arg(QString(event).toLower(), event));
        sql("PRAGMA user_version=16");
        sql("RELEASE schema16");
    } catch (...) {
        sql("ROLLBACK TO schema16");
        sql("RELEASE schema16");
        throw;
    }
}
// Les étiquettes des bases, recueils et répertoires : un texte « a,b,c », sans copie de
// sauvegarde puisque rien d'existant ne change.
void Database::upgradeV17(int originalVersion) {
    if (originalVersion >= 17)
        return;
    sql("SAVEPOINT schema17");
    try {
        for (const char *table : {"sources", "repertoires"})
            if (!db_.record(table).contains("tags"))
                sql(QString("ALTER TABLE %1 ADD COLUMN tags TEXT NOT NULL DEFAULT ''").arg(table));
        sql("PRAGMA user_version=17");
        sql("RELEASE schema17");
    } catch (...) {
        sql("ROLLBACK TO schema17");
        sql("RELEASE schema17");
        throw;
    }
}
// Le lieu et la ronde, colonnes de la liste comme dans ChessBase. Les parties déjà
// rangées les reprennent de leur en-tête PGN, en une requête, sans copie de sauvegarde
// puisque rien d'existant ne change.
void Database::upgradeV18(int originalVersion) {
    if (originalVersion >= 18)
        return;
    sql("SAVEPOINT schema18");
    try {
        for (const char *column : {"site", "round"})
            if (!db_.record("games").contains(column))
                sql(QString("ALTER TABLE games ADD COLUMN %1 TEXT NOT NULL DEFAULT ''").arg(column));
        // Le déclencheur du cache des rapports viderait la table à chaque ligne : il
        // n'a rien à faire ici, ces colonnes n'entrent pas dans les rapports.
        sql("DROP TRIGGER IF EXISTS report_cache_update");
        for (const auto &[column, tag] : {std::pair{"site", "Site"}, std::pair{"round", "Round"}}) {
            const QString open = QString("'[%1 \"'").arg(tag);
            sql(QString("UPDATE games SET %1=substr(pgn,instr(pgn,%2)+%3,"
                        "instr(substr(pgn,instr(pgn,%2)+%3),'\"]')-1) WHERE instr(pgn,%2)>0")
                    .arg(column, open)
                    .arg(QString(tag).size() + 3));
        }
        sql("CREATE TRIGGER IF NOT EXISTS report_cache_update AFTER UPDATE ON games BEGIN DELETE FROM "
            "report_cache; END");
        sql("PRAGMA user_version=18");
        sql("RELEASE schema18");
    } catch (...) {
        sql("ROLLBACK TO schema18");
        sql("RELEASE schema18");
        throw;
    }
}
QStringList Database::cleanTags(const QStringList &tags) {
    QStringList out;
    for (auto tag : tags) {
        tag = tag.simplified().remove(',').left(40);
        if (!tag.isEmpty() && !out.contains(tag, Qt::CaseInsensitive) && out.size() < 12)
            out << tag;
    }
    return out;
}
void Database::setTags(const QString &table, qint64 id, const QStringList &tags) {
    require(table == "sources" || table == "repertoires", "Étiquettes : table inconnue.");
    QSqlQuery q(db_);
    q.prepare(QString("UPDATE %1 SET tags=? WHERE id=?").arg(table));
    q.addBindValue(filled(cleanTags(tags).join(',')));
    q.addBindValue(id);
    run(q);
}
QVariantMap Database::openingReport(const QString &fen, int models,
                                    const std::shared_ptr<std::atomic_bool> &canceled,
                                    const QStringList &speeds) const {
    const auto key = hashKey(fen.toStdString());
    if (const auto clause = speedClause(speeds); !clause.isEmpty()) {
        readSpeeds(key, canceled);
        return computeOpeningReport(key, models, canceled, clause);
    }
    {
        QSqlQuery cached(db_);
        cached.prepare("SELECT payload FROM report_cache WHERE key=? AND models=?");
        cached.addBindValue(key);
        cached.addBindValue(models);
        if (cached.exec() && cached.next()) {
            QVariantMap report;
            QDataStream in(cached.value(0).toByteArray());
            in >> report;
            if (in.status() == QDataStream::Ok && report.contains("years")) // sinon, gardé par une version d'avant
                return report;
        }
    }
    const auto before = changeMark();
    auto report = computeOpeningReport(key, models, canceled, {});
    // En dessous de quelques milliers de lignes, le calcul est plus rapide que la lecture.
    if (report["total"].toLongLong() >= 5000) {
        QByteArray payload;
        QDataStream out(&payload, QIODevice::WriteOnly);
        out << report;
        // Sans attendre : pendant un import, le verrou d'écriture est pris pour longtemps et
        // le dossier doit s'afficher tout de suite ; il sera gardé la fois suivante.
        QSqlQuery store(db_);
        store.exec("PRAGMA busy_timeout=0");
        // Ni un dossier calculé avant une écriture, ni un dossier auquel manquent les parties
        // dont les positions attendent d'être rangées : rien ne viendrait plus les corriger.
        if (store.exec("BEGIN IMMEDIATE")) {
            if (changeMark() == before) {
                store.prepare("INSERT OR REPLACE INTO report_cache(key,models,payload) SELECT ?,?,? WHERE NOT "
                              "EXISTS(SELECT 1 FROM incoming_games)");
                store.addBindValue(key);
                store.addBindValue(models);
                store.addBindValue(payload);
                store.exec();
            }
            store.exec("COMMIT");
        }
        store.exec("PRAGMA busy_timeout=5000");
    }
    return report;
}
QVariantMap Database::computeOpeningReport(qint64 key, int models,
                                           const std::shared_ptr<std::atomic_bool> &canceled,
                                           const QString &speeds) const {
    QueryCancellation cancellation(db_, canceled);
    // Les tranches sont celles que l'on distingue réellement : le club, le joueur de
    // tournoi, le maître. Une partie dont un seul Elo manque n'est pas rangée de force.
    const auto bandOf = [](int whiteElo, int blackElo) {
        if (whiteElo <= 0 || blackElo <= 0)
            return QString();
        const int mean = (whiteElo + blackElo) / 2;
        return QString(mean < 2000 ? "club" : mean < 2300 ? "tournoi" : "maitre");
    };
    // Un seul passage sur les parties qui atteignent la position, compté ici plutôt que
    // par un GROUP BY : pour la position de départ d'une grosse base ce sont toutes les
    // parties, et SQLite les triait deux fois (les coups, puis les parties modèles).
    struct Tally {
        QString san, last;
        qint64 count = 0, white = 0, draw = 0, black = 0;
        QMap<QString, qint64> bands;
        QMap<int, qint64> years;
    };
    QHash<QString, Tally> tallies;
    struct Season {
        qint64 count = 0, white = 0, draw = 0, black = 0;
    };
    QMap<int, Season> seasons;
    struct Model {
        int strength;
        QString date;
        qint64 id;
        bool operator<(const Model &other) const {
            return std::tie(strength, date) > std::tie(other.strength, other.date);
        }
    };
    std::vector<Model> strongest; // gardé trié, du plus fort au moins fort
    std::vector<std::pair<QString, qint64>> pioneers; // les plus anciennes, dans l'ordre
    const size_t wanted = models > 0 ? size_t(std::clamp(models, 1, 50)) : 0;
    QVariantMap bandTotals;
    qint64 total = 0, white = 0, draw = 0, black = 0, previous = -1;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT p.uci,p.san,g.id,g.white_elo,g.black_elo,g.result,g.date FROM positions p"
              " JOIN games g" + facts() + " ON g.id=p.game_id WHERE p.key=? AND g.deleted=0" + speeds);
    q.addBindValue(key);
    run(q);
    while (q.next()) {
        const auto uci = q.value(0).toString();
        const qint64 id = q.value(2).toLongLong();
        const int whiteElo = q.value(3).toInt(), blackElo = q.value(4).toInt();
        const auto date = q.value(6).toString();
        // Une partie qui repasse par la position n'est proposée qu'une fois en modèle ;
        // les lignes d'une même partie se suivent dans l'index.
        if (wanted && id != previous) {
            const Model model{whiteElo + blackElo, date, id};
            if (strongest.size() < wanted || model < strongest.back()) {
                strongest.insert(std::upper_bound(strongest.begin(), strongest.end(), model), model);
                if (strongest.size() > wanted)
                    strongest.pop_back();
            }
        }
        const int season = date.left(4).toInt(); // 0 : année inconnue
        if (wanted && id != previous && season > 0) {
            // « 1851.??.?? » passe avant « 1851.06.21 » : l'année seule est la plus ancienne connue.
            const std::pair mark{QString(date).replace('?', '0'), id};
            if (pioneers.size() < 5 || mark < pioneers.back()) {
                pioneers.insert(std::upper_bound(pioneers.begin(), pioneers.end(), mark), mark);
                if (pioneers.size() > 5)
                    pioneers.pop_back();
            }
        }
        previous = id;
        if (uci.isEmpty())
            continue;
        auto &tally = tallies[uci];
        const auto san = q.value(1).toString(), result = q.value(5).toString(), year = date.left(4);
        if (tally.san.isEmpty() || san < tally.san)
            tally.san = san;
        ++tally.count;
        ++total;
        if (result == "1-0")
            ++tally.white, ++white;
        else if (result == "1/2-1/2")
            ++tally.draw, ++draw;
        else if (result == "0-1")
            ++tally.black, ++black;
        if (year > tally.last)
            tally.last = year;
        if (season > 0) {
            ++tally.years[season];
            auto &all = seasons[season];
            ++all.count;
            ++(result == "1-0" ? all.white : result == "0-1" ? all.black : all.draw);
        }
        if (const auto name = bandOf(whiteElo, blackElo); !name.isEmpty()) {
            ++tally.bands[name];
            bandTotals[name] = bandTotals[name].toLongLong() + 1;
        }
    }
    require(!q.lastError().isValid() && (!canceled || !canceled->load()), "Recherche annulée.");
    // La mode : la part du coup dans les trois dernières années, comparée à celle d'avant.
    const int recentFrom = seasons.isEmpty() ? 0 : seasons.lastKey() - 2;
    qint64 recentAll = 0, olderAll = 0;
    QVariantList years;
    for (auto it = seasons.cbegin(); it != seasons.cend(); ++it) {
        (it.key() >= recentFrom ? recentAll : olderAll) += it->count;
        years << QVariantMap{{"year", it.key()},    {"count", it->count}, {"white", it->white},
                             {"draw", it->draw}, {"black", it->black}};
    }
    QVariantList moves;
    for (auto it = tallies.cbegin(); it != tallies.cend(); ++it) {
        QVariantMap move{{"uci", it.key()},    {"san", it->san},   {"count", it->count},
                         {"white", it->white}, {"draw", it->draw}, {"black", it->black}};
        if (!it->last.isEmpty())
            move["last"] = it->last;
        if (!it->bands.isEmpty()) {
            QVariantMap bands;
            for (auto band = it->bands.cbegin(); band != it->bands.cend(); ++band)
                bands[band.key()] = band.value();
            move["bands"] = bands;
        }
        if (!it->years.isEmpty())
            move["first"] = it->years.firstKey();
        if (recentAll >= 20 && olderAll >= 20) {
            qint64 recent = 0, older = 0;
            for (auto y = it->years.cbegin(); y != it->years.cend(); ++y)
                (y.key() >= recentFrom ? recent : older) += y.value();
            move["trend"] = qRound(100. * double(recent) / double(recentAll) - 100. * double(older) / double(olderAll));
        }
        moves.append(move);
    }
    // Du plus joué au moins joué : c'est l'ordre dans lequel on lit une position. À
    // nombre égal, l'ordre des coups reste le même d'une fois sur l'autre.
    std::sort(moves.begin(), moves.end(), [](const QVariant &a, const QVariant &b) {
        const auto left = a.toMap(), right = b.toMap();
        const auto x = left["count"].toLongLong(), y = right["count"].toLongLong();
        return x != y ? x > y : left["uci"].toString() < right["uci"].toString();
    });
    QVariantList best, first;
    QSqlQuery games(db_);
    games.prepare("SELECT white,black,result,date,event,white_elo,black_elo FROM games WHERE id=?");
    const auto card = [&games](qint64 id, QVariantList &list) {
        games.bindValue(0, id);
        run(games);
        if (games.next())
            list.append(QVariantMap{{"id", id},
                                    {"white", games.value(0)},
                                    {"black", games.value(1)},
                                    {"result", games.value(2)},
                                    {"date", games.value(3)},
                                    {"event", games.value(4)},
                                    {"whiteElo", games.value(5)},
                                    {"blackElo", games.value(6)}});
    };
    for (const auto &model : strongest)
        card(model.id, best);
    for (const auto &pioneer : pioneers)
        card(pioneer.second, first);
    return {{"total", total}, {"whiteWins", white},  {"draws", draw},  {"blackWins", black}, {"moves", moves},
            {"bands", bandTotals}, {"models", best}, {"years", years}, {"pioneers", first}};
}
QVariantList Database::positionStatistics(const QString &fen, const QVariantMap &filters,
                                          const std::shared_ptr<std::atomic_bool> &canceled) const {
    QueryCancellation cancellation(db_, canceled);
    const int from = filters["fromYear"].toInt(), to = filters["toYear"].toInt();
    const int min = filters["minElo"].toInt(), max = filters["maxElo"].toInt();
    require(from >= 0 && from <= 9999 && to >= 0 && to <= 9999 && (!from || !to || from <= to),
          "Période invalide.");
    require(min >= 0 && min <= 4000 && max >= 0 && max <= 4000 && (!min || !max || min <= max),
          "Plage Elo invalide.");
    const auto colour = filters.value("colour", "both").toString();
    require(colour == "white" || colour == "black" || colour == "both", "Couleur invalide.");
    QString statement =
        "SELECT DISTINCT p.game_id,p.uci,p.san,g.result,g.white_elo,g.black_elo,g.date "
        "FROM positions p JOIN games g%1 ON g.id=p.game_id WHERE p.key=? AND p.uci<>'' AND g.deleted=0";
    QVariantList args{hashKey(fen.toStdString())};
    const auto player = filters["player"].toString().trimmed();
    statement = statement.arg(player.isEmpty() ? facts() : QString()); // les noms n'y sont pas
    if (!player.isEmpty()) {
        // Sans casse : un pseudo Lichess se tape rarement avec ses majuscules. La requête
        // part de l'index des positions, la comparaison ne coûte rien.
        if (colour == "both") {
            statement += " AND (g.white=? COLLATE NOCASE OR g.black=? COLLATE NOCASE)";
            args << player << player;
        } else {
            statement += " AND g." + colour + "=? COLLATE NOCASE";
            args << player;
        }
    }
    if (const auto bases = sourceList(filters); !bases.isEmpty())
        statement += " AND EXISTS(SELECT 1 FROM source_games s WHERE s.game_id=g.id AND s.source_id IN(" + bases + "))";
    if (const auto speeds = speedClause(filters["speeds"].toStringList()); !speeds.isEmpty()) {
        readSpeeds(hashKey(fen.toStdString()), canceled);
        statement += speeds;
    }
    if (from || to)
        statement += " AND substr(g.date,1,4) GLOB '[0-9][0-9][0-9][0-9]'";
    if (from) {
        statement += " AND substr(g.date,1,4)>=?";
        args << QString::number(from).rightJustified(4, '0');
    }
    if (to) {
        statement += " AND substr(g.date,1,4)<=?";
        args << QString::number(to).rightJustified(4, '0');
    }
    if (min || max)
        statement += " AND g.white_elo>0 AND g.black_elo>0";
    if (min) {
        statement += " AND (g.white_elo+g.black_elo)/2.0>=?";
        args << min;
    }
    if (max) {
        statement += " AND (g.white_elo+g.black_elo)/2.0<=?";
        args << max;
    }
    statement =
        "WITH selected AS (" + statement +
        ") SELECT uci,MIN(san),COUNT(*),SUM(result='1-0'),"
        "SUM(result='1/2-1/2'),SUM(result='0-1'),AVG(CASE WHEN white_elo>0 AND black_elo>0 THEN "
        "(white_elo+black_elo)/2.0 END),SUM(white_elo>0 AND black_elo>0),"
        "MAX(CASE WHEN substr(date,1,4) GLOB '[0-9][0-9][0-9][0-9]' THEN substr(date,1,4) END),MIN(game_id) "
        "FROM selected GROUP BY uci ORDER BY COUNT(*) DESC,uci";
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare(statement);
    for (const auto &arg : args)
        q.addBindValue(arg);
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"uci", q.value(0)},        {"san", q.value(1)},   {"count", q.value(2)},
                            {"white", q.value(3)},      {"draw", q.value(4)},  {"black", q.value(5)},
                            {"averageElo", q.value(6)}, {"rated", q.value(7)}, {"lastYear", q.value(8)},
                            {"example", q.value(9)}};
    require(!q.lastError().isValid(), q.lastError().text());
    return rows;
}
void Database::trash(qint64 id, bool value) {
    QSqlQuery q(db_);
    q.prepare("UPDATE games SET deleted=? WHERE id=?");
    q.addBindValue(value);
    q.addBindValue(id);
    run(q);
}
void Database::collection(qint64 id, const QString &value) {
    QSqlQuery q(db_);
    q.prepare("UPDATE games SET collection=? WHERE id=?");
    q.addBindValue(value.left(200));
    q.addBindValue(id);
    run(q);
}
int Database::classifyOpenings(const QVariantMap &ecoByPosition, const RepertoireProgress &progress) {
    // Sans ce classement, `eco` ne valait que ce que le PGN portait en balise, et la
    // plupart des bases n'en portent aucune : recherche, statistiques et rangement par
    // ouverture restaient vides sans que rien ne le signale.
    lockFor("classify_openings");
    try {
        sql("CREATE TEMP TABLE IF NOT EXISTS opening_positions(key INTEGER PRIMARY KEY, eco TEXT NOT NULL)");
        sql("DELETE FROM opening_positions");
        QSqlQuery q(db_);
        q.prepare("INSERT OR IGNORE INTO opening_positions(key,eco) VALUES(?,?)");
        qint64 seen = 0;
        for (auto it = ecoByPosition.cbegin(); it != ecoByPosition.cend(); ++it) {
            require(!progress || progress(++seen), "Classement interrompu.");
            bool number = false;
            const auto key = it.key().toLongLong(&number);
            if (!number)
                continue;
            q.addBindValue(key);
            q.addBindValue(it.value().toString().left(8));
            run(q);
        }
        // `positions` ne tient que la ligne principale, indexée par (game_id, ply) : le
        // code retenu est celui de la position d'ouverture la plus profonde atteinte,
        // comme le font ChessBase et SCID. Une seule passe, sans rejouer les coups.
        q.prepare(
            "UPDATE games SET eco=(SELECT o.eco FROM positions p JOIN opening_positions o ON o.key=p.key"
            " WHERE p.game_id=games.id ORDER BY p.ply DESC LIMIT 1)"
            " WHERE deleted=0 AND COALESCE(eco,'')=''"
            " AND EXISTS(SELECT 1 FROM positions p JOIN opening_positions o ON o.key=p.key"
            " WHERE p.game_id=games.id)");
        run(q);
        const int touched = q.numRowsAffected();
        sql("RELEASE classify_openings");
        return touched;
    } catch (...) {
        sql("ROLLBACK TO classify_openings");
        sql("RELEASE classify_openings");
        throw;
    }
}
int Database::groupByOpening(const QVariantMap &labels, const RepertoireProgress &progress) {
    lockFor("group_openings");
    try {
        sql("CREATE TEMP TABLE IF NOT EXISTS opening_labels(eco TEXT PRIMARY KEY, label TEXT NOT NULL)");
        sql("DELETE FROM opening_labels");
        QSqlQuery q(db_);
        q.prepare("INSERT OR REPLACE INTO opening_labels(eco,label) VALUES(?,?)");
        qint64 seen = 0;
        for (auto it = labels.cbegin(); it != labels.cend(); ++it) {
            require(!progress || progress(++seen), "Regroupement interrompu.");
            q.addBindValue(it.key());
            q.addBindValue(it.value().toString().left(200));
            run(q);
        }
        // Un seul parcours de la bibliothèque, l'étiquette venant d'une table indexée.
        // L'index des parties commence par « deleted, result » : filtrer sur le seul code
        // ECO relirait toutes les parties, et une mise à jour par code en ferait autant
        // de fois qu'il y a de codes.
        q.prepare("UPDATE games SET collection=(SELECT label FROM opening_labels WHERE eco=games.eco)"
                  " WHERE deleted=0 AND eco IN (SELECT eco FROM opening_labels)");
        run(q);
        const int touched = q.numRowsAffected();
        sql("RELEASE group_openings");
        return touched;
    } catch (...) {
        sql("ROLLBACK TO group_openings");
        sql("RELEASE group_openings");
        throw;
    }
}
QByteArray Database::exportPgn() const {
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    exportPgn(buffer);
    return buffer.data();
}
void Database::exportPgn(QIODevice &output) const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    if (!q.exec("SELECT pgn FROM games WHERE deleted=0 ORDER BY id"))
        throw std::runtime_error(q.lastError().text().toStdString());
    while (q.next()) {
        const auto bytes = q.value(0).toString().toUtf8() + '\n';
        require(output.write(bytes) == bytes.size(), output.errorString());
    }
    require(!q.lastError().isValid(), q.lastError().text());
}
void Database::validateOutputPath(const QString &path) const {
    auto resolved = [](const QString &p) {
        const QFileInfo f(p);
        if (f.exists())
            return f.canonicalFilePath();
        const auto parent = f.dir().canonicalPath();
        return parent.isEmpty() ? f.absoluteFilePath() : parent + '/' + f.fileName();
    };
    for (const auto &base : QStringList{path_, QFileInfo(path_).canonicalFilePath()})
        for (const auto &suffix :
             QStringList{"", "-wal", "-shm", "-journal", ".import.lock", ".analysis.lock"})
            require(resolved(path) != resolved(base + suffix),
                  "L’export ne peut pas remplacer la bibliothèque ouverte, ses journaux ou ses verrous.");
}
void copyFile(const QString &from, const QString &to, const std::atomic_bool *canceled) {
    QFile in(from);
    QSaveFile out(to);
#ifdef Q_OS_UNIX
    // Une base en service : la refermer ici rendrait les verrous que SQLite y tient (ils sont
    // au processus, pas au descripteur), et un autre outil pourrait effacer son journal.
    // Ce descripteur reste donc ouvert jusqu'à la fin du programme.
    if (QFileInfo::exists(from + "-shm")) {
        const int handle = ::open(QFile::encodeName(from).constData(), O_RDONLY | O_CLOEXEC);
        require(handle >= 0 && in.open(handle, QIODevice::ReadOnly, QFileDevice::DontCloseHandle), "Lecture de la bibliothèque impossible.");
    }
#endif
    require(in.isOpen() || in.open(QIODevice::ReadOnly), in.errorString());
    require(out.open(QIODevice::WriteOnly), out.errorString());
#ifdef Q_OS_LINUX
    // Btrfs et XFS partagent les blocs : la copie est immédiate et n'occupe rien de plus.
    if (ioctl(out.handle(), FICLONE, in.handle()) == 0) {
        require(out.commit(), out.errorString());
        return;
    }
#endif
    QByteArray block(4 * 1024 * 1024, Qt::Uninitialized);
    for (;;) {
        if (canceled && canceled->load())
            throw std::runtime_error("Copie interrompue.");
        const auto size = in.read(block.data(), block.size());
        require(size >= 0, in.errorString());
        if (size == 0)
            break;
        require(out.write(block.constData(), size) == size, out.errorString());
    }
    require(out.commit(), out.errorString());
}
void Database::backup(const QString &path, const std::atomic_bool *canceled) {
    validateOutputPath(path);
    const auto journal = [&] { return QFileInfo(path_ + "-wal").size(); };
    const qint64 needed = QFileInfo(path_).size() + journal();
    const auto room = QStorageInfo(QFileInfo(path).absolutePath()).bytesAvailable();
    require(room < 0 || room > needed + needed / 20,
          "Place insuffisante sur le disque : la sauvegarde n’a pas été faite.");
    // Journal vidé et lecture ouverte, le fichier principal ne peut plus bouger : SQLite range
    // ce qui s'écrit entre-temps dans le journal. On le copie donc tel quel, sans bloquer
    // personne, au lieu de reconstruire toute la base page par page (VACUUM INTO).
    bool still = false;
    for (int attempt = 0; attempt < 5 && !still; ++attempt) {
        QSqlQuery q(db_);
        q.exec("PRAGMA wal_checkpoint(TRUNCATE)");
        q.finish();
        sql("BEGIN");
        require(q.exec("SELECT 1 FROM sqlite_master LIMIT 1"), q.lastError().text());
        q.finish();
        still = journal() == 0;
        if (!still) {
            sql("COMMIT");
            QThread::msleep(100);
        }
    }
    if (!still) { // un import écrit sans relâche : SQLite sait copier malgré lui, plus lentement
        const QString temp = path + "." + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".tmp";
        try {
            QSqlQuery q(db_);
            q.prepare("VACUUM INTO ?");
            q.addBindValue(temp);
            run(q);
            QFile::remove(path);
            require(QFile::rename(temp, path), "Impossible de créer la sauvegarde.");
        } catch (...) {
            QFile::remove(temp);
            throw;
        }
        return;
    }
    try {
        copyFile(path_, path, canceled);
    } catch (...) {
        sql("COMMIT");
        throw;
    }
    sql("COMMIT");
}
bool Database::needsStatistics() const {
    QSqlQuery q(db_);
    if (!q.exec("SELECT games FROM library_counts WHERE id=1") || !q.next())
        return false;
    const auto games = q.value(0).toLongLong();
    if (games < 2000)
        return false;
    // La table n'existe pas tant que rien n'a été mesuré : la requête échoue alors.
    if (!q.exec("SELECT stat FROM sqlite_stat1 WHERE idx='games_recent'") || !q.next())
        return true;
    const auto known = q.value(0).toString().section(' ', 0, 0).toLongLong();
    return games > 3 * known;
}
void Database::updateStatistics() {
    sql("PRAGMA analysis_limit=400");
    // Table par table : la base n'est jamais tenue plus d'un instant.
    for (const char *table : {"games", "positions", "variation_positions", "game_material", "game_signatures",
                              "game_themes", "source_games", "opening_stats", "player_counts", "puzzles"})
        sql(QString("ANALYZE ") + table);
    // L'échantillon s'arrête à quelques centaines de lignes : SQLite croirait que « deleted=0 »
    // en désigne autant, alors que c'est presque toute la base.
    sql("UPDATE sqlite_stat1 SET stat=substr(stat,1,instr(stat,' '))||substr(stat,1,instr(stat,' ')-1)||"
        "substr(substr(stat,instr(stat,' ')+1),instr(substr(stat,instr(stat,' ')+1),' ')) WHERE idx IN("
        "SELECT name FROM sqlite_schema WHERE type='index' AND tbl_name='games' AND sql LIKE '%games(deleted,%')");
    reloadStatistics();
}
void Database::reloadStatistics() {
    sql("ANALYZE sqlite_schema");
}
std::pair<qint64, qint64> Database::compact() {
    const QFileInfo file(path_);
    const auto size = [&] {
        qint64 total = 0;
        for (const char *suffix : {"", "-wal"})
            total += QFileInfo(path_ + suffix).size();
        return total;
    };
    const auto before = size();
    // SQLite réécrit toute la base à côté avant de la remplacer.
    const auto room = QStorageInfo(file.absolutePath()).bytesAvailable();
    require(room < 0 || room > before * 2,
          "Place insuffisante sur le disque : compacter demande deux fois la taille de la bibliothèque.");
    statements_.clear(); // des requêtes préparées sur la table qu'on remplace
    packSignatures();
    sql("VACUUM");
    updateStatistics();
    QSqlQuery checkpoint(db_);
    checkpoint.exec("PRAGMA wal_checkpoint(TRUNCATE)");
    return {before, size()};
}
QString Database::integrity(const std::shared_ptr<std::atomic_bool> &canceled, bool quick) const {
    const QueryCancellation cancellation(db_, canceled);
    QSqlQuery q(db_);
    if (!q.exec(quick ? "PRAGMA quick_check" : "PRAGMA integrity_check"))
        throw std::runtime_error(q.lastError().text().toStdString());
    QStringList out;
    while (q.next())
        out << q.value(0).toString();
    require(!q.lastError().isValid(), q.lastError().text());
    require(!canceled || !canceled->load(), "Vérification interrompue.");
    return out.join('\n');
}
void Database::addCard(const QString &title, const QString &fen, const QString &moves) {
    Game g(fen.toStdString());
    int node = 0;
    const auto sequence = moves.split(' ', Qt::SkipEmptyParts);
    require(!sequence.empty() && sequence.size() <= 40, "Une carte nécessite entre 1 et 40 demi-coups.");
    for (const auto &m : sequence)
        node = g.play(node, m.toStdString());
    QSqlQuery q(db_);
    q.prepare("INSERT INTO cards(title,fen,moves,due) VALUES(?,?,?,date('now','localtime'))");
    q.addBindValue(title.left(200));
    q.addBindValue(fen);
    q.addBindValue(sequence.join(' '));
    run(q);
}
QVariantList Database::cards() const {
    QSqlQuery q(db_);
    require(
        q.exec(
            "SELECT id,title,fen,moves,due,interval,reviews,successes FROM cards ORDER BY due,id LIMIT 1000"),
        q.lastError().text());
    QVariantList out;
    while (q.next())
        out << QVariantMap{{"id", q.value(0)},      {"title", q.value(1)},    {"fen", q.value(2)},
                           {"moves", q.value(3)},   {"due", q.value(4)},      {"interval", q.value(5)},
                           {"reviews", q.value(6)}, {"successes", q.value(7)}};
    return out;
}
void Database::review(qint64 id, bool success) {
    lockFor("review_card");
    try {
        QSqlQuery read(db_);
        read.prepare("SELECT interval,reviews,successes,due,stability,difficulty FROM cards WHERE id=?");
        read.addBindValue(id);
        run(read);
        require(read.next(), "Carte introuvable.");
        const auto next = afterReview(read, success);
        read.finish();
        QSqlQuery q(db_);
        q.prepare("UPDATE cards SET interval=?,stability=?,difficulty=?,reviews=reviews+1,successes=successes+?,"
                  "due=date('now','localtime','+'||?||' days') WHERE id=?");
        q.addBindValue(next.days);
        q.addBindValue(next.memory.stability);
        q.addBindValue(next.memory.difficulty);
        q.addBindValue(success ? 1 : 0);
        q.addBindValue(next.days);
        q.addBindValue(id);
        run(q);
        QSqlQuery log(db_);
        log.prepare(
            "INSERT INTO review_log(card_id,reviewed,success) VALUES(?,datetime('now','localtime'),?)");
        log.addBindValue(id);
        log.addBindValue(success);
        run(log);
        sql("RELEASE review_card");
    } catch (...) {
        sql("ROLLBACK TO review_card");
        sql("RELEASE review_card");
        throw;
    }
}
void Database::deleteCard(qint64 id) {
    QSqlQuery q(db_);
    q.prepare("DELETE FROM cards WHERE id=?");
    q.addBindValue(id);
    run(q);
}
} // namespace t64

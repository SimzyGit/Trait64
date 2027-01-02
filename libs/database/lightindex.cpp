// SPDX-License-Identifier: AGPL-3.0-or-later
// Schéma 12 : l'index allégé.
//
// Jusqu'ici chaque position de chaque partie était rangée trois fois (ligne principale,
// toutes positions, arêtes d'ouverture) : 20 Ko par partie de maître, dont plus des neuf
// dixièmes pour des positions de milieu et de fin de partie que personne d'autre n'a
// jamais jouées. Un million de parties demandait 20 Go.
//
// Désormais :
//  - les positions et l'arbre d'ouvertures ne couvrent que les `indexedPlies` premiers
//    demi-coups, là où les parties se recoupent ;
//  - chaque partie garde ses « signatures » — couples (matériel, squelette de pions)
//    rencontrés du premier au dernier coup. Elles répondent seules, et exactement, aux
//    recherches par matériel et par structure de pions ;
//  - une position exacte au-delà de l'horizon se retrouve en rejouant les seules parties
//    qui ont eu ce matériel et ces pions : quelques centaines au lieu de toute la base.
#include "cancellation.h"
#include "writing.h"
#include "cql.h"
#include "sharing.h"
#include "database.h"
#include "game.h"
#include "themes.h"
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <algorithm>
#include <cstring>
#include <future>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>

namespace t64 {
namespace {
const char *const samePositions = "(key,uci) IN(SELECT key,uci FROM positions WHERE game_id=%1 AND uci<>'')";
// Rangées par structure de pions, l'ordre où on les cherche : la table est son propre index.
// Une bibliothèque d'avant 1.16 les garde par partie, avec un index à côté presque aussi gros ;
// les mêmes requêtes servent les deux, et « Compacter » fait passer de l'un à l'autre.
const char *const signatureTable =
    "CREATE TABLE %1(pawns INTEGER NOT NULL,material INTEGER NOT NULL,game_id INTEGER NOT NULL,late INTEGER NOT "
    "NULL,PRIMARY KEY(pawns,material,game_id)) WITHOUT ROWID";
} // namespace

void Database::packSignatures() {
    QSqlQuery old(db_);
    if (!old.exec("SELECT 1 FROM sqlite_schema WHERE name='game_signatures_pawns'") || !old.next())
        return;
    old.finish();
    lockFor("pack");
    try {
        sql(QString(signatureTable).arg("packed_signatures"));
        sql("INSERT INTO packed_signatures(pawns,material,game_id,late) SELECT pawns,material,game_id,late FROM "
            "game_signatures ORDER BY 1,2,3");
        sql("DROP TABLE game_signatures");
        sql("ALTER TABLE packed_signatures RENAME TO game_signatures");
        sql("RELEASE pack");
    } catch (...) {
        sql("ROLLBACK TO pack");
        sql("RELEASE pack");
        throw;
    }
}

// Dix compteurs de quatre bits, rois exclus : le matériel tient dans un entier court,
// se compare sans chaîne et reste lisible à qui voudrait le décoder.
qint64 Database::materialCode(std::string_view fen) {
    int counts[10] = {};
    for (const char piece : fen) {
        if (piece == ' ')
            break; // seul le placement compte, pas le « b » du trait
        if (const auto at = std::string_view("PNBRQpnbrq").find(piece); at != std::string_view::npos)
            counts[at] = std::min(counts[at] + 1, 15);
    }
    qint64 code = 0;
    for (const int count : counts)
        code = code << 4 | count;
    return code;
}
qint64 Database::materialCode(const QString &pieces) {
    return materialCode(std::string_view(pieces.toStdString()));
}

// Retire des statistiques d'ouverture ce qu'une partie y avait apporté. À appeler tant
// que ses positions et son ancien résultat sont encore en base.
// Une requête préparée une fois par connexion. Un import en rejoue une dizaine par
// partie : les recompiler à chaque fois coûtait autant que de les exécuter.
QSqlQuery &Database::statement(const QString &text) const {
    auto found = statements_.find(text);
    if (found == statements_.end()) {
        found = statements_.emplace(text, QSqlQuery(db_)).first;
        if (!found->second.prepare(text))
            throw std::runtime_error((text + ": " + found->second.lastError().text()).toStdString());
    }
    return found->second;
}

void Database::retireOpeningStats(qint64 id) {
    auto &retire =
        statement(QString("UPDATE opening_stats SET count=count-1,"
                          "white=white-(SELECT result='1-0' FROM games WHERE id=?),"
                          "draw=draw-(SELECT result='1/2-1/2' FROM games WHERE id=?),"
                          "black=black-(SELECT result='0-1' FROM games WHERE id=?) WHERE ") +
                  QString(samePositions).arg("?") + " AND (SELECT deleted FROM games WHERE id=?)=0");
    for (int i = 0; i < 5; ++i)
        retire.bindValue(i, id);
    run(retire);
    auto &empty =
        statement("DELETE FROM opening_stats WHERE count<=0 AND " + QString(samePositions).arg("?"));
    empty.bindValue(0, id);
    run(empty);
}
void Database::creditOpeningStats(qint64 id) {
    auto &q = statement("INSERT INTO opening_stats(key,uci,san,count,white,draw,black) "
                        "SELECT p.key,p.uci,MIN(p.san),1,g.result='1-0',g.result='1/2-1/2',g.result='0-1' "
                        "FROM positions p JOIN games g ON g.id=p.game_id "
                        "WHERE p.game_id=? AND p.uci<>'' AND g.deleted=0 GROUP BY p.key,p.uci "
                        "ON CONFLICT(key,uci) DO UPDATE SET count=count+1,white=white+excluded.white,"
                        "draw=draw+excluded.draw,black=black+excluded.black");
    q.bindValue(0, id);
    run(q);
}

// Signatures et matériel sont rangés par valeur, pas par partie : on retrouve les lignes à
// retirer en rejouant l'ancien PGN. À appeler tant qu'il est encore en base.
void Database::forgetSignatures(const Prepared &game, qint64 id) {
    auto &read = statement("SELECT pgn FROM games WHERE id=?");
    read.bindValue(0, id);
    run(read);
    const auto pgn = read.next() ? read.value(0).toString() : QString();
    read.finish();
    const auto old = pgn == game.pgn ? Prepared() : prepareRecord(pgn.toStdString(), [](const Game &) { return false; }, plies_);
    const auto &was = pgn == game.pgn ? game : old;
    auto &sign = statement("DELETE FROM game_signatures WHERE pawns=? AND material=? AND game_id=?");
    for (const auto &[signature, late] : was.signatures) {
        sign.bindValue(0, signature.first);
        sign.bindValue(1, signature.second);
        sign.bindValue(2, id);
        run(sign);
    }
    auto &owned = statement("DELETE FROM game_material WHERE material=? AND game_id=?");
    for (const auto material : was.materials) {
        owned.bindValue(0, material);
        owned.bindValue(1, id);
        run(owned);
    }
}

void Database::indexGame(const Prepared &game, qint64 id, bool existing) {
    if (existing) {
        auto &erase = statement("DELETE FROM variation_positions WHERE game_id=?");
        erase.bindValue(0, id);
        run(erase);
    }
    static const QString addSide = "INSERT INTO variation_positions(game_id,node,key) VALUES(?,?,?)";
    for (const auto &[node, key] : game.variations) {
        auto &side = statement(addSide);
        side.bindValue(0, id);
        side.bindValue(1, node);
        side.bindValue(2, key);
        run(side);
    }
    static const QString addThemes = "INSERT INTO game_themes(game_id,themes) VALUES(?,?) ON CONFLICT(game_id) DO UPDATE SET themes=excluded.themes";
    auto &themes = statement(addThemes);
    themes.bindValue(0, id);
    themes.bindValue(1, game.themes);
    run(themes);
    if (incoming_) { // positions et signatures attendent leur rangement, voir incoming.cpp
        static const QString addMaterials =
            "INSERT OR IGNORE INTO game_material(material,game_id) SELECT value,? FROM json_each(?)";
        auto &owned = statement(addMaterials);
        owned.bindValue(0, id);
        owned.bindValue(1, game.packedMaterials);
        run(owned);
        return;
    }
    static const QString addPosition = "INSERT INTO positions(game_id,ply,key,uci,san) VALUES(?,?,?,?,?)";
    auto &pos = statement(addPosition);
    int ply = 0;
    for (const auto &move : game.moves) {
        pos.bindValue(0, id);
        pos.bindValue(1, ply++);
        pos.bindValue(2, move.key);
        pos.bindValue(3, move.uci);
        pos.bindValue(4, move.san);
        run(pos);
    }
    static const QString addSignature = "INSERT OR REPLACE INTO game_signatures(game_id,pawns,material,late) VALUES(?,?,?,?)";
    auto &sign = statement(addSignature);
    for (const auto &[signature, late] : game.signatures) {
        sign.bindValue(0, id);
        sign.bindValue(1, signature.first);
        sign.bindValue(2, signature.second);
        sign.bindValue(3, late ? 1 : 0);
        run(sign);
    }
    static const QString addMaterial = "INSERT OR IGNORE INTO game_material(material,game_id) VALUES(?,?)";
    auto &owned = statement(addMaterial);
    for (const auto material : game.materials) {
        owned.bindValue(0, material);
        owned.bindValue(1, id);
        run(owned);
    }
}

// Rassemble dans une table temporaire les parties où la position apparaît. Au-delà de
// l'horizon, ce sont celles qui ont eu ce matériel et ces pions, rejouées une fois.
// Renvoie vrai quand la table contient *toutes* les parties — position assez rare pour
// que la recherche parte d'elle — et faux quand elle ne contient que les parties
// rejouées, l'index se chargeant du reste. Le résultat est gardé tant que ni la position
// ni la base n'ont changé : paginer ne rejoue rien.
std::array<signed char, 64> Database::parsePlacement(const QString &text) {
    std::array<signed char, 64> wanted{};
    const auto tokens = text.split(QRegularExpression("[\\s,;]+"), Qt::SkipEmptyParts);
    if (tokens.isEmpty() || tokens.size() > 32)
        throw std::runtime_error("Placement invalide : de 1 à 32 pièces, par exemple « Ke1 Pd4 pd5 ».");
    for (auto token : tokens) {
        const bool absent = token.startsWith('-'); // « -Pd4 » : pas de pion blanc en d4
        if (absent)
            token.remove(0, 1);
        const auto piece = token.size() == 3 ? token[0].toLatin1() : char(0);
        const int file = token.size() == 3 ? token[1].toLatin1() - 'a' : -1;
        const int rank = token.size() == 3 ? token[2].toLatin1() - '1' : -1;
        if (!piece || !std::strchr("KQRBNPkqrbnp", piece) || file < 0 || file > 7 || rank < 0 || rank > 7)
            throw std::runtime_error(
                ("Placement invalide : « " + token + " ». Écrivez une pièce et sa case, par exemple « Ke1 ».")
                    .toStdString());
        auto &square = wanted[size_t((7 - rank) * 8 + file)];
        const auto value = static_cast<signed char>(absent ? -piece : piece);
        if (square && square != value)
            throw std::runtime_error(
                ("Placement invalide : deux pièces sur la case de « " + token + " ».").toStdString());
        square = value;
    }
    return wanted;
}
bool Database::placementMatches(const std::array<signed char, 64> &wanted, std::string_view fen) {
    size_t square = 0;
    for (const char c : fen) {
        if (c == ' ' || square >= 64)
            break;
        if (c == '/')
            continue;
        if (c >= '1' && c <= '8') {
            for (int skipped = c - '0'; skipped > 0 && square < 64; --skipped)
                if (const int piece = wanted[square++]; piece > 0)
                    return false;
        } else {
            // Une valeur négative : tout sauf cette pièce.
            const int piece = wanted[square++];
            if ((piece > 0 && piece != c) || piece == -c)
                return false;
        }
    }
    return square == 64;
}
namespace {
// Les cases où une pièce demandée n'est pas au départ : un coup doit y mener, son texte les nomme donc.
struct Reached {
    char name[2];
    bool castling; // un roque pose roi et tour sans nommer leur case
};
std::vector<Reached> reachedSquares(const std::array<signed char, 64> &wanted) {
    constexpr std::string_view start = "rnbqkbnrpppppppp                                PPPPPPPPRNBQKBNR";
    std::vector<Reached> found;
    for (size_t i = 0; i < 64; ++i) {
        const int piece = wanted[i];
        if (piece <= 0 || piece == start[i])
            continue;
        const char file = char('a' + i % 8), rank = char('8' - i / 8);
        const char kind = char(piece | 32);
        found.push_back({{file, rank}, (rank == '1' || rank == '8') && ((kind == 'k' && (file == 'g' || file == 'c')) ||
                                                                    (kind == 'r' && (file == 'f' || file == 'd')))});
    }
    return found;
}
bool mayReach(const std::vector<Reached> &squares, std::string_view pgn) {
    const auto has = [pgn](std::string_view text) { return pgn.find(text) != pgn.npos; };
    // Une position de départ ou une variante à part : on ne présume de rien.
    if (has("[FEN ") || has("[Variant "))
        return true;
    return std::ranges::all_of(squares, [&](const Reached &square) {
        return has({square.name, 2}) || (square.castling && (has("O-O") || has("0-0")));
    });
}
} // namespace

void Database::collectPlacementMatches(const QString &pattern,
                                       const std::shared_ptr<std::atomic_bool> &canceled) const {
    const auto wanted = parsePlacement(pattern);
    collectReplayMatches(
        "placement|" + pattern, "placement_hits",
        [&wanted](const Game &game) {
            return std::ranges::any_of(game.nodes, [&](const Node &node) { return placementMatches(wanted, node.fen); });
        },
        canceled, [squares = reachedSquares(wanted)](std::string_view pgn) { return mayReach(squares, pgn); });
}

void Database::collectCqlMatches(const QString &query,
                                 const std::shared_ptr<std::atomic_bool> &canceled) const {
    std::optional<cql::Query> parsed;
    try {
        parsed.emplace(query.toStdString());
    } catch (const std::invalid_argument &e) {
        throw std::runtime_error(e.what());
    }
    collectReplayMatches(
        "cql|" + query, "cql_hits",
        [&parsed](const Game &game) { return parsed->matches(game); }, canceled);
}

void Database::collectReplayMatches(const QString &key, const char *table,
                                    const std::function<bool(const Game &)> &matches,
                                    const std::shared_ptr<std::atomic_bool> &canceled,
                                    const std::function<bool(std::string_view)> &possible) const {
    // Chaque page de résultats ouvre sa propre connexion : la liste trouvée est gardée
    // pour tout le programme, tant que le fichier de la base et son journal n'ont pas
    // bougé. Sans cela, tourner une page rejouerait toute la bibliothèque.
    static QMutex guard;
    static QHash<QString, QPair<QString, QList<qint64>>> kept; // clé → (empreinte, parties)
    QString stamp = path_;
    for (const char *suffix : {"", "-wal"}) {
        const QFileInfo file(path_ + suffix);
        stamp += QString("|%1:%2").arg(file.size()).arg(file.lastModified().toMSecsSinceEpoch());
    }
    QList<qint64> hits;
    bool known = false;
    {
        const QMutexLocker lock(&guard);
        if (const auto it = kept.constFind(key); it != kept.cend() && it->first == stamp) {
            hits = it->second;
            known = true;
        }
    }
    if (!known) {
        QSqlQuery games(db_);
        games.setForwardOnly(true);
        games.prepare("SELECT id,CAST(pgn AS BLOB) FROM games WHERE deleted=0"); // sans détour par l'UTF-16
        run(games);
        // Lire la base sur ce fil, rejouer les parties sur les autres, un paquet à la fois.
        struct Page {
            qint64 id;
            QByteArray pgn;
            bool hit = false;
        };
        const auto replay = [&](std::vector<Page> pages) {
            shareOut(pages.size(), canceled, [&](size_t at) {
                const std::string_view pgn(pages[at].pgn.constData(), size_t(pages[at].pgn.size()));
                if (possible && !possible(pgn))
                    return;
                try {
                    const auto parsed = parsePgn(std::string(pgn));
                    pages[at].hit = parsed.size() == 1 && matches(parsed.front());
                } catch (const std::exception &) {
                    // Une partie illisible ne répond à rien ; les autres continuent.
                }
            });
            QList<qint64> found;
            for (const auto &page : pages)
                if (page.hit)
                    found << page.id;
            return found;
        };
        // Le paquet suivant se lit pendant que celui-ci se rejoue.
        std::future<QList<qint64>> running;
        for (bool more = true; more;) {
            std::vector<Page> pages;
            pages.reserve(4096);
            while (pages.size() < 4096 && (more = games.next()))
                pages.push_back({games.value(0).toLongLong(), games.value(1).toByteArray()});
            if (running.valid())
                hits += running.get();
            running = std::async(std::launch::async, replay, std::move(pages));
        }
        hits += running.get();
        games.finish();
        const QMutexLocker lock(&guard);
        if (kept.size() > 16) // quelques motifs suffisent : on ne garde pas tout l'historique
            kept.clear();
        kept[key] = {stamp, hits};
    }
    const QString name = QString::fromLatin1(table);
    sql("CREATE TEMP TABLE IF NOT EXISTS " + name + "(game_id INTEGER PRIMARY KEY)");
    sql("DELETE FROM " + name);
    QSqlQuery insert(db_);
    insert.prepare("INSERT OR IGNORE INTO " + name + " VALUES(?)");
    for (const auto id : hits) {
        insert.bindValue(0, id);
        run(insert);
    }
}
// Change dès que la base est écrite, par cette connexion ou par une autre.
qint64 Database::changeMark() const {
    QSqlQuery q(db_);
    qint64 mark = 0;
    for (const char *probe : {"SELECT total_changes()", "PRAGMA data_version"})
        if (q.exec(probe) && q.next())
            mark = mark * 1000003 + q.value(0).toLongLong();
    return mark;
}
bool Database::collectPositionMatches(const QString &fen,
                                      const std::shared_ptr<std::atomic_bool> &canceled) const {
    const auto key = hashKey(fen.toStdString());
    if (lateValid_ && lateKey_ == key && lateState_ == changeMark())
        return lateSparse_;
    lateValid_ = false;
    sql("CREATE TEMP TABLE IF NOT EXISTS scan_hits(game_id INTEGER PRIMARY KEY)");
    sql("DELETE FROM scan_hits");
    QSqlQuery candidates(db_);
    candidates.setForwardOnly(true);
    candidates.prepare("SELECT g.id,g.pgn FROM game_signatures s JOIN games g ON g.id=s.game_id "
                       "WHERE s.pawns=? AND s.material=? AND s.late=1");
    candidates.addBindValue(pawnsKey(fen.toStdString()));
    candidates.addBindValue(materialCode(fen.toStdString()));
    run(candidates);
    QList<qint64> hits;
    while (candidates.next()) {
        if (canceled && canceled->load())
            throw std::runtime_error("Recherche annulée.");
        const auto games = parsePgn(candidates.value(1).toString().toStdString());
        if (games.size() != 1)
            continue;
        for (const auto &node : games[0].nodes)
            if (nodeKey(node) == key) {
                hits << candidates.value(0).toLongLong();
                break;
            }
    }
    candidates.finish();
    QSqlQuery insert(db_);
    insert.prepare("INSERT OR IGNORE INTO scan_hits VALUES(?)");
    for (const auto id : hits) {
        insert.bindValue(0, id);
        run(insert);
    }
    // Rare ou courante ? On compte dans l'index, sans aller plus loin que le seuil.
    QSqlQuery count(db_);
    count.prepare(
        QString("SELECT COUNT(*) FROM (SELECT game_id FROM positions WHERE key=? UNION SELECT game_id "
                "FROM variation_positions WHERE key=? LIMIT %1)")
            .arg(sparseMatches + 1));
    count.addBindValue(key);
    count.addBindValue(key);
    run(count);
    lateSparse_ = count.next() && count.value(0).toLongLong() <= sparseMatches;
    count.finish();
    if (lateSparse_)
        for (const char *table : {"positions", "variation_positions"}) {
            QSqlQuery fill(db_);
            fill.prepare(
                QString("INSERT OR IGNORE INTO scan_hits SELECT game_id FROM %1 WHERE key=?").arg(table));
            fill.addBindValue(key);
            run(fill);
        }
    lateKey_ = key;
    lateState_ = changeMark();
    lateValid_ = true;
    return lateSparse_;
}

void Database::upgradeV12(int originalVersion) {
    if (originalVersion >= 12) {
        light_ = true;
        return;
    }
    if (originalVersion > 0)
        backup(path_ + ".before-v12-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite");
    sql("SAVEPOINT schema12");
    try {
        // Les signatures se tirent de l'ancien index, sans relire un seul PGN : le matériel
        // y est en toutes lettres, on ne le convertit qu'une fois par valeur distincte.
        // Deux tables : les couples (pions, matériel) de chaque partie, et à part le
        // matériel seul, rangé par matériel — une douzaine de lignes par partie au lieu
        // d'un troisième index sur toutes les signatures.
        sql(QString(signatureTable).arg("game_signatures"));
        sql("CREATE TABLE game_material(material INTEGER NOT NULL,game_id INTEGER NOT NULL REFERENCES "
            "games(id) "
            "ON DELETE CASCADE,PRIMARY KEY(material,game_id)) WITHOUT ROWID");
        sql("CREATE TEMP TABLE material_codes(text TEXT PRIMARY KEY,code INTEGER NOT NULL) WITHOUT ROWID");
        QSqlQuery distinct(db_), insert(db_);
        distinct.setForwardOnly(true);
        if (!distinct.exec("SELECT DISTINCT material FROM all_positions"))
            throw std::runtime_error(distinct.lastError().text().toStdString());
        insert.prepare("INSERT INTO material_codes VALUES(?,?)");
        while (distinct.next()) {
            insert.bindValue(0, distinct.value(0));
            insert.bindValue(1, materialCode(distinct.value(0).toString()));
            run(insert);
        }
        distinct.finish();
        // « Tardive » : la position est sur la ligne principale au-delà de l'horizon, ou
        // dans une variante dont l'ancien index ne dit pas la profondeur — dans le doute,
        // elle sera rejouée plutôt qu'oubliée.
        sql(QString(
                "INSERT INTO game_signatures(game_id,pawns,material,late) SELECT a.game_id,a.pawns,m.code,MAX(COALESCE((SELECT MAX(p.ply) "
                "FROM positions p WHERE p.key=a.key AND p.game_id=a.game_id)>=%1,1)) FROM all_positions a "
                "JOIN material_codes m ON m.text=a.material GROUP BY a.game_id,a.pawns,m.code")
                .arg(indexedPlies));
        sql("INSERT OR IGNORE INTO game_material SELECT material,game_id FROM game_signatures");
        sql("DROP TABLE material_codes");
        // Des variantes, seules les positions absentes de la ligne principale méritent
        // leur propre ligne : les autres se retrouvent déjà par la partie.
        sql("CREATE TABLE variation_positions(game_id INTEGER NOT NULL REFERENCES games(id) ON DELETE "
            "CASCADE,"
            "node INTEGER NOT NULL,key INTEGER NOT NULL,PRIMARY KEY(game_id,node)) WITHOUT ROWID");
        sql("INSERT INTO variation_positions SELECT a.game_id,a.node,a.key FROM all_positions a WHERE NOT "
            "EXISTS(SELECT 1 FROM positions p WHERE p.key=a.key AND p.game_id=a.game_id)");
        sql("CREATE INDEX variation_positions_key ON variation_positions(key)");
        sql("DROP TABLE all_positions");
        for (const char *name : {"edge_game_delete", "edge_add", "edge_remove", "edge_game_update"})
            sql(QString("DROP TRIGGER IF EXISTS ") + name);
        sql("DROP TABLE opening_edges");
        sql(QString("DELETE FROM positions WHERE ply>=%1").arg(indexedPlies));
        sql("DELETE FROM opening_stats");
        sql("INSERT INTO opening_stats SELECT e.key,e.uci,MIN(e.san),COUNT(*),SUM(g.result='1-0'),"
            "SUM(g.result='1/2-1/2'),SUM(g.result='0-1') FROM (SELECT game_id,key,uci,MIN(san) AS san FROM "
            "positions WHERE uci<>'' GROUP BY game_id,key,uci) e JOIN games g ON g.id=e.game_id WHERE "
            "g.deleted=0 GROUP BY e.key,e.uci");
        // Les statistiques suivent la corbeille, un résultat corrigé et une suppression
        // sans table d'arêtes : les positions de la partie suffisent à dire où agir.
        const auto there = QString(samePositions);
        sql("CREATE TRIGGER stats_game_delete BEFORE DELETE ON games WHEN OLD.deleted=0 BEGIN UPDATE "
            "opening_stats SET count=count-1,white=white-(OLD.result='1-0'),draw=draw-(OLD.result='1/2-1/2'),"
            "black=black-(OLD.result='0-1') WHERE " +
            there.arg("OLD.id") + "; DELETE FROM opening_stats WHERE count<=0 AND " + there.arg("OLD.id") +
            "; END");
        sql("CREATE TRIGGER stats_game_update AFTER UPDATE OF result,deleted ON games WHEN "
            "OLD.result<>NEW.result OR OLD.deleted<>NEW.deleted BEGIN INSERT INTO opening_stats SELECT "
            "key,uci,MIN(san),(NEW.deleted=0)-(OLD.deleted=0),(NEW.deleted=0 AND "
            "NEW.result='1-0')-(OLD.deleted=0 "
            "AND OLD.result='1-0'),(NEW.deleted=0 AND NEW.result='1/2-1/2')-(OLD.deleted=0 AND "
            "OLD.result='1/2-1/2'),(NEW.deleted=0 AND NEW.result='0-1')-(OLD.deleted=0 AND OLD.result='0-1') "
            "FROM positions WHERE game_id=NEW.id AND uci<>'' GROUP BY key,uci ON CONFLICT(key,uci) DO UPDATE "
            "SET "
            "count=count+excluded.count,white=white+excluded.white,draw=draw+excluded.draw,black=black+"
            "excluded.black; DELETE FROM opening_stats WHERE count<=0 AND " +
            there.arg("NEW.id") + "; END");
        sql("PRAGMA user_version=12");
        sql("RELEASE schema12");
    } catch (...) {
        sql("ROLLBACK TO schema12");
        sql("RELEASE schema12");
        throw;
    }
    light_ = true;
    // Une base existante rend ici au disque les neuf dixièmes de son index.
    if (originalVersion > 0)
        sql("VACUUM");
}
// Les clés stratégiques de chaque partie (themes.h) : une ligne par partie indexée, même
// sans thème, pour savoir lesquelles restent à classer. Les parties d'avant ce schéma le
// sont en réindexant la bibliothèque ; rien n'est rejoué pendant la mise à jour.
void Database::upgradeV15(int originalVersion) {
    if (originalVersion >= 15)
        return;
    sql("SAVEPOINT schema15");
    try {
        sql("CREATE TABLE IF NOT EXISTS game_themes(game_id INTEGER PRIMARY KEY REFERENCES games(id) ON "
            "DELETE "
            "CASCADE,themes INTEGER NOT NULL)");
        sql("PRAGMA user_version=15");
        sql("RELEASE schema15");
    } catch (...) {
        sql("ROLLBACK TO schema15");
        sql("RELEASE schema15");
        throw;
    }
}

int Database::gamesWithoutThemes() const {
    QSqlQuery q(db_);
    q.prepare(
        "SELECT (SELECT COUNT(*) FROM games)-(SELECT COUNT(*) FROM game_themes)");
    run(q);
    return q.next() ? q.value(0).toInt() : 0;
}
} // namespace t64

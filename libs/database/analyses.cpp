// SPDX-License-Identifier: AGPL-3.0-or-later
#include "accuracy.h"
#include "writing.h"
#include "database.h"
#include "findings.h"
#include "require.h"
#include <QHash>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QUuid>
#include <algorithm>
#include <stdexcept>

namespace t64 {
namespace {
} // namespace
void Database::upgradeV7(int originalVersion) {
    if (originalVersion >= 7)
        return;
    if (originalVersion > 0)
        backup(path_ + ".before-v7-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite");
    sql("SAVEPOINT schema7");
    try {
        sql("CREATE TABLE analysis_jobs(id INTEGER PRIMARY KEY,title TEXT NOT NULL,pgn TEXT NOT NULL,"
            "config TEXT NOT NULL,identity TEXT NOT NULL DEFAULT '{}',variations INTEGER NOT NULL,"
            "status TEXT NOT NULL DEFAULT 'queued' CHECK(status IN "
            "('queued','running','paused','completed','failed')),total INTEGER NOT NULL,"
            "done INTEGER NOT NULL DEFAULT 0,error TEXT NOT NULL DEFAULT '',"
            "created TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),"
            "updated TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')))");
        sql("CREATE INDEX analysis_pending ON analysis_jobs(status,id)");
        sql("CREATE TABLE analysis_results(job INTEGER NOT NULL REFERENCES analysis_jobs(id) ON DELETE "
            "CASCADE,ordinal INTEGER NOT NULL,node INTEGER NOT NULL,fen TEXT NOT NULL,lines TEXT NOT NULL,"
            "cached INTEGER NOT NULL,PRIMARY KEY(job,ordinal)) WITHOUT ROWID");
        sql("CREATE TABLE analysis_cache(key TEXT PRIMARY KEY,lines TEXT NOT NULL,"
            "used TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))) WITHOUT ROWID");
        sql("CREATE INDEX analysis_cache_used ON analysis_cache(used,key)");
        sql("PRAGMA user_version=7");
        sql("RELEASE schema7");
    } catch (...) {
        sql("ROLLBACK TO schema7");
        sql("RELEASE schema7");
        throw;
    }
}
void Database::upgradeV9(int originalVersion) {
    if (originalVersion >= 9)
        return;
    if (originalVersion > 0)
        backup(path_ + ".before-v9-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite");
    sql("SAVEPOINT schema9");
    try {
        // Le numéro de version ne garantit pas l'absence de la colonne : une base peut
        // avoir été rétrogradée, ou restaurée à partir d'une sauvegarde plus récente.
        auto addColumn = [&](const char *table, const char *column, const char *definition) {
            if (db_.record(table).indexOf(column) < 0)
                sql(QString("ALTER TABLE %1 ADD COLUMN %2 %3").arg(table, column, definition));
        };
        // Profondeur du dernier bilan mené à son terme : elle évite de recalculer pendant
        // des heures ce qui a déjà été vu au moins aussi loin. 0 : jamais passée en revue.
        addColumn("games", "reviewed_depth", "INTEGER NOT NULL DEFAULT 0");
        sql("CREATE INDEX IF NOT EXISTS games_review ON games(deleted,reviewed_depth,id)");
        // Une analyse lancée depuis la bibliothèque sait de quelle partie elle vient, et
        // peut donc reporter sa profondeur une fois terminée. 0 : étude sans origine.
        addColumn("analysis_jobs", "game", "INTEGER NOT NULL DEFAULT 0");
        sql("PRAGMA user_version=9");
        sql("RELEASE schema9");
    } catch (...) {
        sql("ROLLBACK TO schema9");
        sql("RELEASE schema9");
        throw;
    }
}
QVariantList Database::recentGamesToReview(int count, int depth) const {
    QSqlQuery q(db_);
    // Les identifiants ne sont pas contigus — une suppression laisse un trou —, donc on
    // désigne le lot par les plus récents plutôt que par un calcul sur les identifiants.
    q.prepare("SELECT id FROM games WHERE deleted=0 AND reviewed_depth<? AND id IN"
              "(SELECT id FROM games WHERE deleted=0 ORDER BY id DESC LIMIT ?) ORDER BY id");
    q.addBindValue(std::clamp(depth, 1, 99));
    q.addBindValue(std::clamp(count, 1, 100000));
    run(q);
    QVariantList ids;
    while (q.next())
        ids << q.value(0).toLongLong();
    return ids;
}
void Database::upgradeV10(int originalVersion) {
    if (originalVersion >= 10)
        return;
    if (originalVersion > 0)
        backup(path_ + ".before-v10-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite");
    sql("SAVEPOINT schema10");
    try {
        // Bilan chiffré d'une partie, calculé une fois et conservé. Un tableau de bord
        // qui parcourt des milliers de parties ne peut pas le recalculer à chaque
        // ouverture. Une note absente reste NULL : la phase n'a pas été atteinte, ou
        // aucun de ses coups n'a reçu d'évaluation exacte des deux côtés.
        sql("CREATE TABLE IF NOT EXISTS game_reviews("
            "game INTEGER PRIMARY KEY REFERENCES games(id) ON DELETE CASCADE,"
            "depth INTEGER NOT NULL,"
            "reviewed TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),"
            "white_all REAL,white_opening REAL,white_middlegame REAL,white_endgame REAL,"
            "black_all REAL,black_opening REAL,black_middlegame REAL,black_endgame REAL,"
            "white_moves INTEGER NOT NULL DEFAULT 0,black_moves INTEGER NOT NULL DEFAULT 0,"
            "white_blunders INTEGER NOT NULL DEFAULT 0,white_mistakes INTEGER NOT NULL DEFAULT 0,"
            "white_inaccuracies INTEGER NOT NULL DEFAULT 0,"
            "black_blunders INTEGER NOT NULL DEFAULT 0,black_mistakes INTEGER NOT NULL DEFAULT 0,"
            "black_inaccuracies INTEGER NOT NULL DEFAULT 0)");
        sql("PRAGMA user_version=10");
        sql("RELEASE schema10");
    } catch (...) {
        sql("ROLLBACK TO schema10");
        sql("RELEASE schema10");
        throw;
    }
}
void Database::upgradeV20(int originalVersion) {
    if (originalVersion >= 20)
        return;
    sql("SAVEPOINT schema20");
    try {
        // Domaines de jeu par camp (voir t64::SkillSummary). Une table à part : les
        // bilans antérieurs n'en ont pas, et une ligne absente dit « à repasser au
        // moteur » mieux qu'une colonne à zéro. Rien d'existant ne change.
        sql("CREATE TABLE IF NOT EXISTS review_skills("
            "game INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,"
            "side INTEGER NOT NULL CHECK(side IN (0,1)),"
            "chances INTEGER NOT NULL,punished INTEGER NOT NULL,"
            "quiet_sum REAL NOT NULL,quiet_moves INTEGER NOT NULL,"
            "winning INTEGER NOT NULL,losing INTEGER NOT NULL,endgame INTEGER NOT NULL,"
            "opening_exit REAL,clocked INTEGER NOT NULL,pressure INTEGER NOT NULL,"
            "pressure_errors INTEGER NOT NULL,calm_errors INTEGER NOT NULL,"
            "PRIMARY KEY(game,side)) WITHOUT ROWID");
        // Profils, bilans et fiches cherchent un joueur sans tenir compte de la casse :
        // sans index à cette collation, chaque requête relisait toute la table (près
        // d'une seconde par lecture sur un million de parties, dix lectures par écran).
        sql("CREATE INDEX IF NOT EXISTS games_white_nocase ON games(white COLLATE NOCASE)");
        sql("CREATE INDEX IF NOT EXISTS games_black_nocase ON games(black COLLATE NOCASE)");
        sql("PRAGMA user_version=20");
        sql("RELEASE schema20");
    } catch (...) {
        sql("ROLLBACK TO schema20");
        sql("RELEASE schema20");
        throw;
    }
}
// Le moteur qui a jugé chaque partie, les versions d'une étude, le carnet et les élèves.
void Database::upgradeV21(int originalVersion) {
    if (originalVersion >= 21)
        return;
    sql("SAVEPOINT schema21");
    try {
        if (!db_.record("game_reviews").contains("engine"))
            sql("ALTER TABLE game_reviews ADD COLUMN engine TEXT");
        // Les états passés d'une étude qu'on retravaille, pour pouvoir y revenir.
        sql("CREATE TABLE IF NOT EXISTS game_versions(id INTEGER PRIMARY KEY,"
            "game INTEGER NOT NULL REFERENCES games(id) ON DELETE CASCADE,saved TEXT NOT NULL,pgn TEXT NOT NULL)");
        sql("CREATE INDEX IF NOT EXISTS game_versions_game ON game_versions(game,id)");
        // Le carnet de tournoi : ce que la partie ne dit pas, sommeil, humeur, heure d'arrivée.
        sql("CREATE TABLE IF NOT EXISTS journal(id INTEGER PRIMARY KEY,date TEXT NOT NULL,event TEXT NOT NULL,"
            "round TEXT NOT NULL,sleep REAL,mood INTEGER,energy INTEGER,result REAL,opponent INTEGER,note TEXT NOT NULL)");
        // L'entraîneur : ses élèves, et les devoirs donnés avec ce qui en est revenu.
        sql("CREATE TABLE IF NOT EXISTS students(id INTEGER PRIMARY KEY,name TEXT NOT NULL,elo INTEGER NOT NULL DEFAULT 0,"
            "note TEXT NOT NULL DEFAULT '')");
        sql("CREATE TABLE IF NOT EXISTS homework(id INTEGER PRIMARY KEY,uuid TEXT NOT NULL UNIQUE,"
            "student INTEGER NOT NULL REFERENCES students(id) ON DELETE CASCADE,title TEXT NOT NULL,created TEXT NOT NULL,"
            "due TEXT NOT NULL DEFAULT '',content TEXT NOT NULL,answers TEXT NOT NULL DEFAULT '',returned TEXT NOT NULL DEFAULT '')");
        sql("CREATE INDEX IF NOT EXISTS homework_student ON homework(student,id)");
        sql("PRAGMA user_version=21");
        sql("RELEASE schema21");
    } catch (...) {
        sql("ROLLBACK TO schema21");
        sql("RELEASE schema21");
        throw;
    }
}
void Database::recordGameReview(qint64 job, qint64 game, int depth, const QString &engine) {
    const auto stored = analysisJob(job, true);
    auto games = parsePgn(stored["pgn"].toString().toStdString());
    if (games.size() != 1)
        return;
    const auto &played = games.front();
    const auto line = played.mainline();
    // Les évaluations sont rangées par nœud ; la ligne principale donne leur ordre.
    QHash<int, t64::NodeScore> byNode;
    QSqlQuery q(db_);
    q.prepare("SELECT node,lines FROM analysis_results WHERE job=?");
    q.addBindValue(job);
    run(q);
    while (q.next()) {
        const auto lines = decoded(q.value(1)).toList();
        if (lines.isEmpty())
            continue;
        const auto best = lines.first().toMap();
        // Une séquence de mat ne se convertit pas en chances de gain : elle n'entre pas
        // dans la précision, mais elle dit qu'un mat existait.
        if (best["scoreType"].toString() == "mate") {
            // « Mat en 0 » : la position est mat ; le gagnant donne le signe.
            const int mate = best["mate"].toInt();
            byNode.insert(q.value(0).toInt(), {false, 0, mate ? mate : best["winner"].toInt()});
            continue;
        }
        byNode.insert(q.value(0).toInt(), {true, best["cp"].toDouble()});
    }
    std::vector<t64::NodeScore> scores(line.size());
    for (size_t i = 0; i < line.size(); ++i)
        scores[i] = byNode.value(line[i]);
    const auto summary = t64::summarize(played, line, scores);
    if (summary.moves[0][3] == 0 && summary.moves[1][3] == 0)
        return; // Rien de mesurable : mieux vaut aucune ligne qu'une ligne vide.
    auto note = [](double value) { return value < 0 ? QVariant() : QVariant(value); };
    QSqlQuery write(db_);
    write.prepare("INSERT INTO game_reviews(game,depth,white_all,white_opening,white_middlegame,"
                  "white_endgame,black_all,black_opening,black_middlegame,black_endgame,white_moves,"
                  "black_moves,white_blunders,white_mistakes,white_inaccuracies,black_blunders,"
                  "black_mistakes,black_inaccuracies,engine) VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?) "
                  "ON CONFLICT(game) DO UPDATE SET depth=excluded.depth,"
                  "reviewed=strftime('%Y-%m-%dT%H:%M:%fZ','now'),white_all=excluded.white_all,"
                  "white_opening=excluded.white_opening,white_middlegame=excluded.white_middlegame,"
                  "white_endgame=excluded.white_endgame,black_all=excluded.black_all,"
                  "black_opening=excluded.black_opening,black_middlegame=excluded.black_middlegame,"
                  "black_endgame=excluded.black_endgame,white_moves=excluded.white_moves,"
                  "black_moves=excluded.black_moves,white_blunders=excluded.white_blunders,"
                  "white_mistakes=excluded.white_mistakes,white_inaccuracies=excluded.white_inaccuracies,"
                  "black_blunders=excluded.black_blunders,black_mistakes=excluded.black_mistakes,"
                  "black_inaccuracies=excluded.black_inaccuracies,engine=excluded.engine");
    write.addBindValue(game);
    write.addBindValue(depth);
    for (int side = 0; side < 2; ++side) {
        write.addBindValue(note(summary.all[side]));
        for (int part = 0; part < 3; ++part)
            write.addBindValue(note(summary.phase[side][part]));
    }
    write.addBindValue(summary.moves[0][3]);
    write.addBindValue(summary.moves[1][3]);
    for (int side = 0; side < 2; ++side) {
        write.addBindValue(summary.blunders[side]);
        write.addBindValue(summary.mistakes[side]);
        write.addBindValue(summary.inaccuracies[side]);
    }
    write.addBindValue(engine.isEmpty() ? QVariant() : QVariant(engine));
    run(write);
    QSqlQuery skills(db_);
    skills.prepare("INSERT OR REPLACE INTO review_skills VALUES(?,?,?,?,?,?,?,?,?,?,?,?,?,?)");
    for (int side = 0; side < 2; ++side) {
        const auto &k = summary.skills[side];
        for (const QVariant &value :
             {QVariant(game), QVariant(side), QVariant(k.chances), QVariant(k.punished), QVariant(k.quietSum),
              QVariant(k.quietMoves), QVariant(k.winning), QVariant(k.losing), QVariant(k.endgame),
              note(k.openingExit), QVariant(k.clockedMoves), QVariant(k.pressureMoves),
              QVariant(k.pressureErrors), QVariant(k.calmErrors)})
            skills.addBindValue(value);
        run(skills);
    }
    QSqlQuery found(db_);
    found.prepare("INSERT OR REPLACE INTO review_findings VALUES(?,?,?,?,?,?)");
    const auto findings = t64::gameFindings(played, line, scores);
    for (int side = 0; side < 2; ++side) {
        const auto &f = findings[size_t(side)];
        for (const QVariant &value : {QVariant(game), QVariant(side), QVariant(f.decisive), QVariant(int(f.cause)),
                                      QVariant(f.missedMates), QVariant(f.resignedEarly)})
            found.addBindValue(value);
        run(found);
    }
    for (const auto &[table, find] : {std::pair{"review_peaks", &t64::lastWinning}, std::pair{"review_lows", &t64::worstLosing}}) {
        QSqlQuery turn(db_);
        turn.prepare(QString("INSERT OR REPLACE INTO %1 VALUES(?,?,?,?)").arg(table));
        for (int side = 0; side < 2; ++side) {
            const auto [ply, chances] = find(scores, side);
            for (const QVariant &value : {QVariant(game), QVariant(side), QVariant(ply), QVariant(chances)})
                turn.addBindValue(value);
            run(turn);
        }
    }
    // Les cases, pour les cartes de chaleur : 0 fautes, 1 pièces perdues, 2 roi maté ;
    // 3, sur a1, marque la partie comme relevée, fautes ou non.
    QSqlQuery clear(db_);
    clear.prepare("DELETE FROM review_squares WHERE game=?");
    clear.addBindValue(game);
    run(clear);
    QSqlQuery mark(db_);
    mark.prepare("INSERT INTO review_squares VALUES(?,?,?,?,1) "
                 "ON CONFLICT(game,side,kind,square) DO UPDATE SET count=count+1");
    const auto add = [&](int side, int kind, int square) {
        for (const QVariant &value : {QVariant(game), QVariant(side), QVariant(kind), QVariant(square)})
            mark.addBindValue(value);
        run(mark);
    };
    const auto squares = t64::gameSquares(played, line, scores);
    for (int side = 0; side < 2; ++side) {
        add(side, 3, 0);
        for (const int square : squares.errors[side])
            add(side, 0, square);
        for (const int square : squares.losses[side])
            add(side, 1, square);
    }
    if (squares.mated >= 0)
        add(squares.matedSide, 2, squares.mated);
}
void Database::fillWinningPositions() {
    QSqlQuery q(db_);
    require(q.exec("SELECT MAX(j.id),j.game,r.depth,j.config FROM analysis_jobs j JOIN game_reviews r ON r.game=j.game "
                   "WHERE j.status='completed' AND j.game NOT IN(SELECT game FROM review_lows) GROUP BY j.game"),
            q.lastError().text());
    struct Job {
        qint64 id, game;
        int depth;
        QString engine;
    };
    std::vector<Job> jobs;
    while (q.next())
        jobs.push_back({q.value(0).toLongLong(), q.value(1).toLongLong(), q.value(2).toInt(),
                        decoded(q.value(3)).toMap().value("enginePath").toString()});
    for (const auto &job : jobs)
        together("game_review", [&] { recordGameReview(job.id, job.game, job.depth, job.engine); });
}
qint64 Database::createAnalysisJob(const QString &pgn, const QVariantMap &config, bool variations,
                                   int total, qint64 gameId) {
    require(pgn.size() <= 16 * 1024 * 1024 && total > 0 && total <= 100000, "Étude trop volumineuse.");
    if (gameId > 0) {
        // Un bilan de partie n'a pas à être gardé une fois terminé : ses chiffres sont dans
        // game_reviews et ses évaluations dans le cache. On n'en garde que les 200 derniers.
        // Compté avec les analyses ordinaires sous un plafond de 500, il bloquait le bilan
        // d'un profil après quelques dizaines de parties (24 sur 670, chez Sïmzy).
        QSqlQuery prune(db_);
        prune.prepare("DELETE FROM analysis_results WHERE job IN (SELECT id FROM analysis_jobs WHERE game>0 "
                      "AND status='completed' ORDER BY id DESC LIMIT -1 OFFSET 200)");
        run(prune);
        prune.prepare("DELETE FROM analysis_jobs WHERE id IN (SELECT id FROM analysis_jobs WHERE game>0 "
                      "AND status='completed' ORDER BY id DESC LIMIT -1 OFFSET 200)");
        run(prune);
    } else {
        // Les analyses ouvertes à la main se gardent, d'où un plafond : 500, bilans exclus.
        QSqlQuery count(db_);
        require(count.exec("SELECT COUNT(*) FROM analysis_jobs WHERE game IS NULL OR game<=0") &&
                    count.next(),
                count.lastError().text());
        require(count.value(0).toInt() < 500,
                "500 analyses conservées : exportez puis retirez les anciennes.");
    }
    auto games = parsePgn(pgn.toStdString());
    require(games.size() == 1, "Une analyse doit contenir exactement une partie.");
    const auto &tags = games.front().tags;
    auto tag = [&](const char *name) {
        auto it = tags.find(name);
        return it == tags.end() ? QString("?") : QString::fromStdString(it->second);
    };
    QSqlQuery q(db_);
    q.prepare("INSERT INTO analysis_jobs(title,pgn,config,variations,total,game) VALUES(?,?,?,?,?,?)");
    q.addBindValue((tag("White") + " — " + tag("Black")).left(400));
    q.addBindValue(pgn);
    q.addBindValue(json(config));
    q.addBindValue(variations);
    q.addBindValue(total);
    q.addBindValue(gameId);
    run(q);
    return q.lastInsertId().toLongLong();
}
QVariantList Database::analysisJobs(int limit) const {
    QSqlQuery q(db_);
    q.prepare("SELECT id,title,status,total,done,error,created,updated,variations,config FROM analysis_jobs "
              "ORDER BY id DESC" +
              QString(limit > 0 ? " LIMIT " + QString::number(limit) : QString()));
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"id", q.value(0)},         {"title", q.value(1)},
                            {"status", q.value(2)},     {"total", q.value(3)},
                            {"done", q.value(4)},       {"error", q.value(5)},
                            {"created", q.value(6)},    {"updated", q.value(7)},
                            {"variations", q.value(8)}, {"config", decoded(q.value(9))}};
    return rows;
}
qint64 Database::nextQueuedAnalysis() const {
    QSqlQuery q(db_);
    q.prepare("SELECT id FROM analysis_jobs WHERE status='queued' ORDER BY id LIMIT 1");
    run(q);
    return q.next() ? q.value(0).toLongLong() : 0;
}
int Database::pendingAnalyses() const {
    QSqlQuery q(db_);
    q.prepare("SELECT COUNT(*) FROM analysis_jobs WHERE status IN ('queued','running')");
    run(q);
    return q.next() ? q.value(0).toInt() : 0;
}
QVariantMap Database::analysisJob(qint64 id, bool includePgn) const {
    QSqlQuery q(db_);
    q.prepare(QString("SELECT ") + (includePgn ? "pgn" : "''") +
              ",config,identity,status,total,done,variations,error FROM analysis_jobs WHERE id=?");
    q.addBindValue(id);
    run(q);
    require(q.next(), "Analyse introuvable.");
    return {{"id", id},
            {"pgn", q.value(0)},
            {"config", decoded(q.value(1))},
            {"identity", decoded(q.value(2))},
            {"status", q.value(3)},
            {"total", q.value(4)},
            {"done", q.value(5)},
            {"variations", q.value(6)},
            {"error", q.value(7)}};
}
QVariantList Database::analysisResults(qint64 id, int offset, int limit) const {
    QSqlQuery q(db_);
    q.prepare("SELECT ordinal,node,fen,lines,cached FROM analysis_results WHERE job=? ORDER BY ordinal "
              "LIMIT ? OFFSET ?");
    q.addBindValue(id);
    q.addBindValue(std::clamp(limit, 1, 201));
    q.addBindValue(std::max(0, offset));
    run(q);
    QVariantList rows;
    while (q.next())
        rows << QVariantMap{{"ordinal", q.value(0)},
                            {"node", q.value(1)},
                            {"fen", q.value(2)},
                            {"lines", decoded(q.value(3))},
                            {"cached", q.value(4)}};
    return rows;
}
void Database::setAnalysisStatus(qint64 id, const QString &status, const QString &error) {
    require(QStringList{"queued", "running", "paused", "completed", "failed"}.contains(status),
            "État d’analyse invalide.");
    together("analysis_status", [&] { writeAnalysisStatus(id, status, error); });
}
void Database::writeAnalysisStatus(qint64 id, const QString &status, const QString &error) {
    QSqlQuery q(db_);
    q.prepare("UPDATE analysis_jobs SET status=?,error=?,updated=strftime('%Y-%m-%dT%H:%M:%fZ','now') "
              "WHERE id=? AND (?!='completed' OR done=total)");
    q.addBindValue(status);
    q.addBindValue(filled(error.left(2000)));
    q.addBindValue(id);
    q.addBindValue(status);
    run(q);
    require(q.numRowsAffected() == 1, "Analyse introuvable ou incomplète.");
    if (status != "completed")
        return;
    QSqlQuery origin(db_);
    origin.prepare("SELECT game,config FROM analysis_jobs WHERE id=?");
    origin.addBindValue(id);
    run(origin);
    if (!origin.next())
        return;
    const auto game = origin.value(0).toLongLong();
    const auto config = decoded(origin.value(1)).toMap();
    const int depth = config.value("depth").toInt();
    if (game <= 0 || depth <= 0)
        return;
    // Une analyse menée à son terme fait avancer la profondeur de sa partie d'origine,
    // jamais reculer : un bilan court après un bilan approfondi ne retire rien.
    QSqlQuery mark(db_);
    mark.prepare("UPDATE games SET reviewed_depth=? WHERE id=? AND reviewed_depth<?");
    mark.addBindValue(depth);
    mark.addBindValue(game);
    mark.addBindValue(depth);
    run(mark);
    // Le bilan chiffré est calculé ici, une fois, pendant que les évaluations sont sous
    // la main. Un échec ne doit pas annuler l'analyse elle-même, qui est bien terminée.
    try {
        together("game_review", [&] { recordGameReview(id, game, depth, config.value("enginePath").toString()); });
    } catch (const std::exception &) {
    }
}
void Database::setAnalysisIdentity(qint64 id, const QVariantMap &identity) {
    const auto existing = analysisJob(id, false)["identity"].toMap();
    require(existing.isEmpty() || json(existing) == json(identity),
            "Le moteur ou ses ressources ont changé. Créez une nouvelle analyse.");
    QSqlQuery q(db_);
    q.prepare("UPDATE analysis_jobs SET identity=? WHERE id=?");
    q.addBindValue(json(identity));
    q.addBindValue(id);
    run(q);
}
void Database::recoverAnalyses() {
    // Caller must hold the library's analysis lock. An interrupted search is recomputed in full.
    sql("UPDATE analysis_jobs SET status='paused',error='Interruption détectée : reprise disponible.' "
        "WHERE status='running'");
}
void Database::forgetAnalysis(qint64 id) {
    QSqlQuery q(db_);
    q.prepare("DELETE FROM analysis_jobs WHERE id=? AND status!='running'");
    q.addBindValue(id);
    run(q);
    require(q.numRowsAffected() == 1, "Mettez l’analyse en pause avant de la retirer.");
}
void Database::saveAnalysisResult(qint64 id, int ordinal, int node, const QString &fen,
                                  const QVariantList &lines, const QString &cacheKey, bool cached) {
    require(!lines.empty(), "Aucune évaluation exacte reçue.");
    const auto data = json(lines);
    require(data.size() <= 128 * 1024, "Réponse d’analyse trop volumineuse.");
    lockFor("analysis_result");
    try {
        const auto job = analysisJob(id, false);
        require(job["status"] == "running" && ordinal >= 0 && ordinal < job["total"].toInt(),
                "Analyse inactive ou position invalide.");
        if (ordinal < job["done"].toInt()) {
            sql("RELEASE analysis_result");
            return; // Retrying an already committed result must not advance the checkpoint twice.
        }
        require(ordinal == job["done"].toInt(), "Point de reprise incohérent.");
        QSqlQuery q(db_);
        q.prepare("INSERT INTO analysis_results(job,ordinal,node,fen,lines,cached) VALUES(?,?,?,?,?,?)");
        for (const auto &v : QVariantList{id, ordinal, node, fen, data, cached})
            q.addBindValue(v);
        run(q);
        q.prepare(
            "UPDATE analysis_jobs SET done=done+1,updated=strftime('%Y-%m-%dT%H:%M:%fZ','now') WHERE id=?");
        q.addBindValue(id);
        run(q);
        if (!cacheKey.isEmpty()) {
            q.prepare("INSERT INTO analysis_cache(key,lines) VALUES(?,?) ON CONFLICT(key) DO UPDATE SET "
                      "lines=excluded.lines,used=strftime('%Y-%m-%dT%H:%M:%fZ','now')");
            q.addBindValue(cacheKey);
            q.addBindValue(data);
            run(q);
            sql("DELETE FROM analysis_cache WHERE key IN (SELECT key FROM analysis_cache ORDER BY used "
                "DESC,key DESC LIMIT -1 OFFSET 10000)");
        }
        sql("RELEASE analysis_result");
    } catch (...) {
        sql("ROLLBACK TO analysis_result");
        sql("RELEASE analysis_result");
        throw;
    }
}
QVariantList Database::cachedAnalysis(const QString &key) const {
    if (key.isEmpty())
        return {};
    QSqlQuery q(db_);
    q.prepare("SELECT lines FROM analysis_cache WHERE key=?");
    q.addBindValue(key);
    run(q);
    return q.next() ? decoded(q.value(0)).toList() : QVariantList();
}
void Database::clearAnalysisCache() {
    sql("DELETE FROM analysis_cache");
}
} // namespace t64

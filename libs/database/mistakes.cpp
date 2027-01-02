// SPDX-License-Identifier: AGPL-3.0-or-later
// Les fautes d'un joueur, tirées des bilans terminés et rendues en exercices : la même
// position, à la même décision, jusqu'à ce qu'elle soit acquise.
#include "accuracy.h"
#include "writing.h"
#include "database.h"
#include "tactics.h"
#include <QCryptographicHash>
#include <QHash>
#include <QRandomGenerator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QSqlError>
#include <algorithm>

namespace t64 {
namespace {
MoveVerdict verdictOf(const QByteArray &lines) {
    const auto list = QJsonDocument::fromJson(lines).array();
    if (list.isEmpty())
        return {};
    MoveVerdict v{list.first().toObject().toVariantMap(), true, 50};
    if (v.best["scoreType"] == "mate") {
        const int mate = v.best["mate"].toInt();
        v.white = (mate ? mate : v.best["winner"].toInt()) > 0 ? 100 : 0;
    } else
        v.white = winPercent(v.best["cp"].toDouble());
    return v;
}
// La réponse attendue : le premier coup, puis la suite tant qu'elle reste forcée. Exiger
// quatre coups tranquilles d'affilée refuserait des réponses aussi bonnes que la sienne.
QStringList exercise(const std::string &fen, const QStringList &line, bool mate, QStringList &themes) {
    chess::Board board(fen);
    QStringList kept;
    for (int i = 0; i < line.size() && i < (mate ? 9 : 5); ++i) {
        const auto move = chess::uci::uciToMove(board, line[i].toStdString());
        const auto before = board;
        const bool capture = board.isCapture(move);
        board.makeMove(move);
        if (i % 2) {
            kept << line[i];
            continue;
        }
        if (i && !mate && !capture && !board.inCheck()) {
            kept.removeLast(); // la réplique qui la précédait
            break;
        }
        kept << line[i];
        if (i)
            continue;
        for (const auto &fact : explainTactics(before, board)) {
            const char *name = fact.kind == TacticalKind::Fork              ? "fork"
                               : fact.kind == TacticalKind::AbsolutePin     ? "pin"
                               : fact.kind == TacticalKind::RelativePin     ? "pin"
                               : fact.kind == TacticalKind::KingSkewer      ? "skewer"
                               : fact.kind == TacticalKind::Skewer          ? "skewer"
                               : fact.kind == TacticalKind::TrappedPiece    ? "trappedPiece"
                               : fact.kind == TacticalKind::Interference    ? "interference"
                               : fact.kind == TacticalKind::RemovedDefender ? "capturingDefender"
                               : fact.kind == TacticalKind::DoubleCheck     ? "doubleCheck"
                               : fact.kind == TacticalKind::DiscoveredCheck ||
                                       fact.kind == TacticalKind::DiscoveredAttack
                                   ? "discoveredAttack"
                                   : nullptr;
            if (name && !themes.contains(name))
                themes << name;
        }
        if (capture && exchangeValue(before, move.from(), move.to()) >= 3)
            themes << "hangingPiece";
        else if (!capture && !board.inCheck())
            themes << "quietMove";
    }
    if (kept.size() % 2 == 0 && !kept.isEmpty())
        kept.removeLast();
    return kept;
}
} // namespace

QHash<int, MoveVerdict> Database::jobVerdicts(qint64 job) const {
    QHash<int, MoveVerdict> verdicts;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT node,lines FROM analysis_results WHERE job=?");
    q.addBindValue(job);
    run(q);
    while (q.next())
        verdicts.insert(q.value(0).toInt(), verdictOf(q.value(1).toByteArray()));
    return verdicts;
}

QVariantMap Database::harvestMistakes(const QStringList &names, int budget) {
    if (names.isEmpty())
        return {{"games", 0}, {"found", 0}};
    const auto in = " COLLATE NOCASE IN (" + QStringList(names.size(), "?").join(',') + ")";
    QSqlQuery jobs(db_);
    jobs.setForwardOnly(true);
    // Le bilan le plus récent de chaque partie pas encore relue.
    jobs.prepare("SELECT MAX(j.id),g.id,g.white" + in + ",g.black" + in +
                 " FROM analysis_jobs j JOIN games g ON g.id=j.game WHERE j.status='completed' AND g.deleted=0 AND "
                 "NOT EXISTS(SELECT 1 FROM mistake_games m WHERE m.game=g.id) AND (g.white" + in + " OR g.black" + in +
                 ") GROUP BY g.id ORDER BY g.id DESC LIMIT ?");
    for (int i = 0; i < 4; ++i)
        for (const auto &name : names)
            jobs.addBindValue(name);
    jobs.addBindValue(budget);
    run(jobs);
    struct Job {
        qint64 id, game;
        bool white;
    };
    std::vector<Job> todo;
    while (jobs.next())
        todo.push_back({jobs.value(0).toLongLong(), jobs.value(1).toLongLong(), jobs.value(2).toBool()});
    jobs.finish();
    int found = 0, again = 0;
    for (const auto &job : todo) {
        lockFor("mistakes");
        try {
            const auto [fresh, repeated] = harvestGame(job.id, job.game, job.white);
            found += fresh;
            again += repeated;
            QSqlQuery done(db_);
            done.prepare("INSERT OR IGNORE INTO mistake_games VALUES(?)");
            done.addBindValue(job.game);
            run(done);
            sql("RELEASE mistakes");
        } catch (...) {
            sql("ROLLBACK TO mistakes");
            sql("RELEASE mistakes");
            throw;
        }
    }
    labelCauses();
    return {{"games", int(todo.size())}, {"found", found}, {"again", again}};
}

void Database::labelCauses() {
    std::vector<std::pair<qint64, QString>> labelled;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT p.id,p.themes,o.ply,g.pgn FROM puzzles p JOIN puzzle_origins o ON o.puzzle=p.id JOIN games g ON "
              "g.id=o.game WHERE p.source='mine' AND p.themes NOT LIKE '%cause%' LIMIT 1000");
    run(q);
    while (q.next()) {
        const auto themes = q.value(1).toString();
        QString cause = themes.contains("opening") ? "causeOpening" : themes.contains("endgame") ? "causeEndgame" : "causeCalculation";
        try {
            // Le temps passe avant le reste : sous un dixième de la pendule, on ne calcule plus.
            const auto games = parsePgn(q.value(3).toString().toStdString());
            const auto line = games.empty() ? std::vector<int>{} : games.front().mainline();
            const size_t at = size_t(q.value(2).toInt()) + 1;
            if (at < line.size()) {
                const auto clock = [&](size_t i) { return clockSeconds(games.front().nodes[size_t(line[i])].comment); };
                const double left = clock(at), start = clock(at % 2 ? 1 : 2);
                if (left >= 0 && start > 0 && left < start / 10)
                    cause = "causeTime";
            }
        } catch (const std::exception &) {
            // Une partie illisible n'a pas de pendule.
        }
        labelled.emplace_back(q.value(0).toLongLong(), cause);
    }
    q.finish();
    writeLabels(labelled);
}

void Database::labelPeers(const std::function<bool(const QString &, const QString &)> &found, const std::atomic_bool &stop,
                          int budget) {
    std::vector<std::pair<qint64, QString>> labelled;
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT id,fen,moves FROM puzzles WHERE source='mine' AND themes NOT LIKE '%peers%' ORDER BY id DESC LIMIT ?");
    q.addBindValue(budget);
    run(q);
    while (!stop && q.next())
        labelled.emplace_back(q.value(0).toLongLong(),
                              found(q.value(1).toString(), q.value(2).toString().section(' ', 0, 0)) ? "peersFind" : "peersMiss");
    q.finish();
    writeLabels(labelled);
}

void Database::writeLabels(const std::vector<std::pair<qint64, QString>> &labelled) {
    if (labelled.empty())
        return;
    lockFor("labels");
    try {
        QSqlQuery write(db_);
        write.prepare("UPDATE puzzles SET themes=themes||' '||? WHERE id=?");
        for (const auto &[id, label] : labelled) {
            write.bindValue(0, label);
            write.bindValue(1, id);
            run(write);
        }
        sql("RELEASE labels");
    } catch (...) {
        sql("ROLLBACK TO labels");
        sql("RELEASE labels");
        throw;
    }
}

std::pair<int, int> Database::harvestGame(qint64 job, qint64 game, bool white) {
    Game played;
    try {
        auto games = parsePgn(analysisJob(job, true)["pgn"].toString().toStdString());
        if (games.size() != 1 || games.front().chess960)
            return {};
        played = std::move(games.front());
    } catch (const std::exception &) {
        return {}; // illisible : inutile d'y revenir
    }
    const auto line = played.mainline();
    const auto verdicts = jobVerdicts(job);
    int fresh = 0, repeated = 0;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const auto &node = played.nodes[size_t(line[i])];
        const auto &next = played.nodes[size_t(line[i + 1])];
        if ((node.fen[node.fen.find(' ') + 1] == 'w') != white)
            continue;
        const auto before = verdicts.value(line[i]), after = verdicts.value(line[i + 1]);
        if (!before.known || !after.known)
            continue;
        const double had = white ? before.white : 100 - before.white, left = white ? after.white : 100 - after.white;
        // Une vraie faute : elle coûte au moins 15 % de chances, dans une partie encore à jouer.
        if (had - left < 15 || had < 20 || left > 85)
            continue;
        const auto best = before.best["uci"].toString().split(' ', Qt::SkipEmptyParts);
        if (best.isEmpty() || best.first().toStdString() == next.uci)
            continue;
        const bool mate = before.best["scoreType"] == "mate";
        QStringList themes{phaseOf(chess::Board(node.fen), int(i)) == Phase::Opening      ? "opening"
                           : phaseOf(chess::Board(node.fen), int(i)) == Phase::Middlegame ? "middlegame"
                                                                                          : "endgame"};
        const auto solution = exercise(node.fen, best, mate, themes);
        if (solution.isEmpty())
            continue;
        if (mate)
            themes << "mate" << QString("mateIn%1").arg(std::clamp(std::abs(before.best["mate"].toInt()), 1, 5));
        else if (had <= 58) // tenable, et un coup à trouver pour la tenir : c'est de la défense
            themes << "defensiveMove";
        // La même position à la même décision : c'est la même erreur, où qu'elle se reproduise.
        const auto ref = "mine:" + QCryptographicHash::hash(QByteArray::fromStdString(positionKey(node.fen)) + ' ' +
                                                                solution.first().toUtf8(),
                                                            QCryptographicHash::Sha1).toHex();
        QSqlQuery add(db_);
        add.prepare("INSERT INTO puzzles(ref,fen,solution,rating,themes,popularity,source) VALUES(?,?,?,?,?,1,'mine') "
                    "ON CONFLICT(ref) DO UPDATE SET popularity=popularity+1 RETURNING id,popularity");
        add.addBindValue(ref);
        add.addBindValue(QString::fromStdString(node.fen));
        add.addBindValue(solution.join(' '));
        // Plus la perte est grosse, plus elle saute aux yeux ; un coup tranquille se cache.
        add.addBindValue((had - left >= 35 ? 1250 : 1550) + (themes.contains("quietMove") ? 200 : 0));
        add.addBindValue(themes.join(' '));
        run(add);
        if (!add.next())
            continue;
        const auto id = add.value(0).toLongLong();
        ++(add.value(1).toInt() > 1 ? repeated : fresh);
        add.finish();
        QSqlQuery origin(db_);
        origin.prepare("INSERT OR REPLACE INTO puzzle_origins VALUES(?,?,?,?)");
        origin.addBindValue(id);
        origin.addBindValue(game);
        origin.addBindValue(int(i));
        origin.addBindValue(QString::fromStdString(next.san));
        run(origin);
        // Refaite en partie : l'exercice réussi hier n'est donc pas acquis, il revient à neuf.
        QSqlQuery forget(db_);
        forget.prepare("DELETE FROM puzzle_attempts WHERE puzzle=?");
        forget.addBindValue(id);
        run(forget);
    }
    return {fresh, repeated};
}

QVariantMap Database::moveToJudge(const QStringList &names, bool blunder) const {
    const auto in = " COLLATE NOCASE IN (" + QStringList(names.size(), "?").join(',') + ")";
    QSqlQuery jobs(db_);
    jobs.setForwardOnly(true);
    jobs.prepare("SELECT j.id,g.id,g.white,g.black,g.date" + (names.isEmpty() ? ",1,1" : ",g.white" + in + ",g.black" + in) +
                 " FROM analysis_jobs j JOIN games g ON g.id=j.game WHERE j.status='completed' AND g.deleted=0" +
                 (names.isEmpty() ? QString() : " AND (g.white" + in + " OR g.black" + in + ")") +
                 " ORDER BY random() LIMIT 12");
    for (int i = 0; i < 4 && !names.isEmpty(); ++i)
        for (const auto &name : names)
            jobs.addBindValue(name);
    run(jobs);
    auto *random = QRandomGenerator::global();
    while (jobs.next()) {
        Game played;
        try {
            auto games = parsePgn(analysisJob(jobs.value(0).toLongLong(), true)["pgn"].toString().toStdString());
            if (games.size() != 1 || games.front().chess960)
                continue;
            played = std::move(games.front());
        } catch (const std::exception &) {
            continue;
        }
        const auto verdicts = jobVerdicts(jobs.value(0).toLongLong());
        const auto line = played.mainline();
        QVariantList found;
        for (size_t i = 8; i + 1 < line.size(); ++i) { // après l'ouverture, qu'on joue de mémoire
            const auto &node = played.nodes[size_t(line[i])];
            const auto &next = played.nodes[size_t(line[i + 1])];
            const bool white = node.fen[node.fen.find(' ') + 1] == 'w';
            const auto before = verdicts.value(line[i]), after = verdicts.value(line[i + 1]);
            if (!jobs.value(white ? 5 : 6).toBool() || !before.known || !after.known)
                continue;
            const double had = white ? before.white : 100 - before.white, left = white ? after.white : 100 - after.white;
            // Entre les deux, un coup moyen dont on discuterait : il ne sert pas de question.
            // Une position déjà jouée d'avance non plus, ni un coup forcé.
            if (had < 20 || had > 92 || (blunder ? had - left < 15 : had - left > 2))
                continue;
            chess::Board board(node.fen);
            chess::Movelist legal;
            chess::movegen::legalmoves(legal, board);
            const auto best = before.best["uci"].toString().section(' ', 0, 0).toStdString();
            if (legal.size() < 4 || best.empty())
                continue;
            found << QVariantMap{{"fen", QString::fromStdString(node.fen)},
                                 {"uci", QString::fromStdString(next.uci)},
                                 {"san", QString::fromStdString(next.san)},
                                 {"best", QString::fromStdString(chess::uci::moveToSan(board, chess::uci::uciToMove(board, best)))},
                                 {"before", qRound(had)},
                                 {"after", qRound(left)},
                                 {"blunder", blunder},
                                 {"game", jobs.value(1)},
                                 {"white", jobs.value(2)},
                                 {"black", jobs.value(3)},
                                 {"date", jobs.value(4)},
                                 {"ply", int(i)}};
        }
        if (!found.isEmpty())
            return found[random->bounded(int(found.size()))].toMap();
    }
    return {};
}

QVariantMap Database::puzzleOrigin(qint64 puzzle) const {
    QSqlQuery q(db_);
    q.prepare("SELECT o.game,o.ply,o.played,g.white,g.black,g.date,p.popularity FROM puzzle_origins o JOIN games g ON "
              "g.id=o.game JOIN puzzles p ON p.id=o.puzzle WHERE o.puzzle=? AND g.deleted=0");
    q.addBindValue(puzzle);
    run(q);
    if (!q.next())
        return {};
    return {{"game", q.value(0)},  {"ply", q.value(1)},   {"played", q.value(2)}, {"white", q.value(3)},
            {"black", q.value(4)}, {"date", q.value(5)}, {"times", q.value(6)}};
}
QVariantList Database::mistakeThemes() const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT themes,EXISTS(SELECT 1 FROM puzzle_attempts a WHERE a.puzzle=p.id AND a.success=1) FROM puzzles p WHERE "
              "source='mine'");
    run(q);
    QMap<QString, QPair<int, int>> tally;
    while (q.next())
        for (const auto &tag : q.value(0).toString().split(' ', Qt::SkipEmptyParts)) {
            auto &entry = tally[tag];
            ++entry.first;
            entry.second += !q.value(1).toBool();
        }
    QVariantList rows;
    for (auto it = tally.cbegin(); it != tally.cend(); ++it)
        rows << QVariantMap{{"tag", it.key()}, {"count", it->first}, {"left", it->second}};
    std::stable_sort(rows.begin(), rows.end(),
                     [](const QVariant &a, const QVariant &b) { return a.toMap()["count"].toInt() > b.toMap()["count"].toInt(); });
    return rows;
}

QByteArray Database::mistakesPgn() const {
    QSqlQuery q(db_);
    q.setForwardOnly(true);
    q.prepare("SELECT p.fen,p.solution,o.played,g.white,g.black,g.date,g.event FROM puzzles p LEFT JOIN puzzle_origins o ON "
              "o.puzzle=p.id LEFT JOIN games g ON g.id=o.game WHERE p.source='mine' ORDER BY p.popularity DESC,p.id DESC");
    run(q);
    QByteArray pgn;
    while (q.next()) {
        try {
            Game game(q.value(0).toString().toStdString());
            int node = 0;
            for (const auto &uci : q.value(1).toString().split(' ', Qt::SkipEmptyParts))
                node = game.play(node, uci.toStdString());
            const char *tags[] = {"White", "Black", "Date", "Event"};
            for (int i = 0; i < 4; ++i)
                if (const auto text = q.value(3 + i).toString(); !text.isEmpty())
                    game.tags[tags[i]] = text.toStdString();
            if (const auto played = q.value(2).toString(); !played.isEmpty())
                game.nodes[0].comment = "? " + played.toStdString();
            pgn += QByteArray::fromStdString(game.pgn()) + '\n';
        } catch (const std::exception &) {
            // Un puzzle importé de travers ne doit pas emporter les autres.
        }
    }
    return pgn;
}
} // namespace t64

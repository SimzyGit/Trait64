// SPDX-License-Identifier: AGPL-3.0-or-later
// Les séries de puzzles : composées soi-même, jumelles d'une erreur, examen blanc, défi du club
// ou tirées d'un PGN. Une liste fixe, son score, son temps ; le classement n'en tient pas compte.
#include "controller.h"
#include "lichess_login.h"
#include "move_notation.h"
#include "replies.h"
#include "require.h"
#include "tactics.h"
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSaveFile>
#include <QUuid>
#include <algorithm>
using t64::require;

namespace {
constexpr int maxSaved = 30, maxChallenge = 50, examMinutes = 45;
constexpr qint64 maxSheet = 4 * 1024 * 1024, maxBook = 20 * 1024 * 1024;

QVariantList asList(const QList<qint64> &ids) {
    QVariantList out;
    out.reserve(ids.size());
    for (const auto id : ids)
        out << id;
    return out;
}
// La suite jouable d'une solution : elle finit sur un coup du joueur. Vide, elle ne vaut rien.
QString checkedLine(const std::string &fen, const QStringList &moves, int longest) {
    auto board = t64::checkedBoard(fen);
    QStringList line;
    for (const auto &uci : moves) {
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        const auto move = std::ranges::find_if(legal, [&](const chess::Move &m) { return QString::fromStdString(chess::uci::moveToUci(m)) == uci; });
        if (move == legal.end() || line.size() >= longest)
            break;
        line << uci;
        board.makeMove(*move);
    }
    if (line.size() % 2 == 0 && !line.isEmpty())
        line.removeLast();
    return line.join(' ');
}
QString refOf(const QString &source, const QString &fen, const QString &line) {
    return source + ":" + QCryptographicHash::hash((fen + ' ' + line).toUtf8(), QCryptographicHash::Sha1).toHex();
}
} // namespace

// ---- Composer et jouer ----

// {kind, name, themes, source, tag, min, max, moves, missed, count, minutes}.
void Controller::startSeries(const QVariantMap &wish) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        t64::PuzzleWish asked;
        asked.themes = wish["themes"].toStringList();
        asked.source = wish["source"].toString();
        asked.tag = wish["tag"].toString();
        asked.moves = std::clamp(wish["moves"].toInt(), 0, 10);
        asked.missed = wish["missed"].toBool();
        if (wish.contains("min"))
            asked.min = wish["min"].toInt();
        if (wish.contains("max"))
            asked.max = wish["max"].toInt();
        const auto ids = db_->choosePuzzles(asked, std::clamp(wish.value("count", 20).toInt(), 1, 200));
        require(!ids.isEmpty(), "Aucun puzzle ne correspond : élargissez le niveau, le thème ou l’origine.");
        beginSeries(wish.value("kind", "custom").toString(), wish["name"].toString(), ids, wish["minutes"].toInt());
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Quatre épreuves de cinq puzzles, à son niveau, en quarante-cinq minutes : une seule réponse
// par position, sans indice, comme devant l'échiquier.
void Controller::startExam() {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        const int rating = settings_.value("puzzleRating", 1500).toInt();
        const std::pair<const char *, QStringList> parts[]{
            {"tactics", {"fork", "pin", "skewer", "discoveredAttack", "deflection", "attraction", "hangingPiece", "trappedPiece"}},
            {"endgame", {"endgame"}},
            {"strategy", {"quietMove", "advancedPawn", "zugzwang", "defensiveMove"}},
            {"calculation", {"long", "veryLong"}}};
        QList<qint64> ids;
        QVariantList sections;
        for (const auto &[key, themes] : parts) {
            QList<qint64> chosen;
            for (const int width : {150, 400, 1500}) {
                t64::PuzzleWish wish;
                wish.themes = themes;
                wish.min = rating - width;
                wish.max = rating + width;
                for (const auto id : db_->choosePuzzles(wish, 30))
                    if (chosen.size() < 5 && !ids.contains(id) && !chosen.contains(id))
                        chosen << id;
            }
            require(chosen.size() == 5, "L’examen demande la base de puzzles Lichess : importez-la d’abord.");
            ids += chosen;
            sections << QVariantMap{{"key", key}, {"count", 5}};
        }
        beginSeries("exam", tr("Examen blanc"), ids, examMinutes);
        if (seriesActive())
            series_["sections"] = sections;
        emit puzzlesChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Dix positions qui ressemblent à une faute : celle qu'on regarde, sinon la dernière commise.
void Controller::startTwins(qint64 puzzle) {
    try {
        const auto model = puzzle > 0 ? puzzle : db_->lastMissedPuzzle();
        require(model, "Manquez d’abord un puzzle, ou relisez vos parties : il faut une erreur à reproduire.");
        const auto ids = db_->twinPuzzles(model, 10);
        require(!ids.isEmpty(), "Aucune position semblable : importez la base de puzzles Lichess.");
        beginSeries("twins", tr("Erreurs jumelles"), ids, 0);
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::beginSeries(const QString &kind, const QString &name, const QList<qint64> &ids, int minutes) {
    require(!busy_, "Un traitement est déjà en cours.");
    if (trainingActive())
        finishTraining();
    if (rushActive())
        endRush({});
    woodpecker_ = daily_ = false;
    minutes = std::clamp(minutes, 0, 180);
    series_ = {{"active", true},   {"kind", kind},     {"name", name},
               {"ids", asList(ids)}, {"count", ids.size()}, {"index", 0},
               {"solved", 0},      {"results", QVariantList()}, {"started", QDateTime::currentMSecsSinceEpoch()},
               {"minutes", minutes},
               {"deadline", minutes ? QDateTime::currentMSecsSinceEpoch() + qint64(minutes) * 60000 : 0}};
    if (minutes) {
        seriesTimer_.setInterval(1000);
        connect(&seriesTimer_, &QTimer::timeout, this, &Controller::tickSeries, Qt::UniqueConnection);
        seriesTimer_.start();
    }
    servePuzzle({}, {});
    if (!puzzleId_)
        leaveSeries();
}

void Controller::leaveSeries() {
    seriesTimer_.stop();
    if (series_.isEmpty())
        return;
    series_.clear();
    emit puzzlesChanged();
}

void Controller::tickSeries() {
    if (!seriesActive())
        seriesTimer_.stop();
    else if (QDateTime::currentMSecsSinceEpoch() >= series_.value("deadline").toLongLong())
        endSeries(tr("Temps écoulé !"));
    else
        emit puzzlesChanged();
}

// Le puzzle qu'on a sous les yeux est joué, manqué ou passé : il compte, et la série avance.
void Controller::scoreSeries(bool success) {
    const double seconds = puzzleClock_.elapsed() / 1000.0;
    recordRushAttempt(success);
    auto results = series_.value("results").toList();
    results << QVariantMap{{"id", puzzleId_}, {"ok", success}, {"seconds", qRound(seconds)}, {"rating", puzzle_.value("rating")}};
    series_["results"] = results;
    series_["index"] = results.size();
    series_["solved"] = series_.value("solved").toInt() + success;
    const int size = series_.value("count").toInt();
    if (results.size() < size) {
        emit message(success ? tr("Résolu en %1 s · %2/%3").arg(qRound(seconds)).arg(results.size()).arg(size)
                             : tr("Manqué · %1/%2").arg(results.size()).arg(size));
        emit puzzlesChanged();
        if (success && seriesStrict()) // à l'examen, rien n'attend
            QTimer::singleShot(400, this, [this, id = puzzleId_] {
                if (seriesActive() && puzzleId_ == id)
                    nextPuzzle();
            });
        return;
    }
    // Un tour plus tard : on est encore au milieu du coup joué sur l'échiquier.
    QTimer::singleShot(success ? 500 : 900, this, [this, started = series_.value("started")] {
        if (seriesActive() && series_.value("started") == started)
            endSeries({});
    });
}

// Passer, ou s'être trompé à l'examen : la réponse est perdue, la position suivante arrive.
void Controller::skipPuzzle() {
    if (!seriesActive() || !puzzleId_ || trainingComplete_)
        return;
    trainingComplete_ = trainingFailed_ = true;
    trainingMistake_.clear();
    scoreSeries(false);
    refresh();
    if (series_.value("index").toInt() < series_.value("count").toInt())
        QTimer::singleShot(0, this, [this, id = puzzleId_] {
            if (seriesActive() && puzzleId_ == id)
                nextPuzzle();
        });
}

void Controller::stopSeries() {
    if (seriesActive())
        endSeries(tr("Série arrêtée."));
}

void Controller::endSeries(const QString &why) {
    seriesTimer_.stop();
    auto report = series_;
    report["active"] = false;
    const auto results = report["results"].toList();
    const int answered = int(results.size()), total = report["count"].toInt();
    const double seconds = (QDateTime::currentMSecsSinceEpoch() - report["started"].toLongLong()) / 1000.0;
    report["seconds"] = qRound(seconds);
    // À l'examen, ce qu'on n'a pas eu le temps de voir est perdu ; ailleurs, seul compte ce qu'on a joué.
    const auto kind = report["kind"].toString();
    const int out = kind == "exam" || kind == "challenge" ? total : answered;
    if (answered)
        recordExercise("series:" + kind, report["solved"].toInt(), out, seconds);
    if (auto sections = report["sections"].toList(); !sections.isEmpty()) {
        int at = 0;
        for (auto &value : sections) {
            auto part = value.toMap();
            int solved = 0;
            for (int i = 0; i < part["count"].toInt(); ++i, ++at)
                solved += results.value(at).toMap()["ok"].toBool();
            part["solved"] = solved;
            value = part;
        }
        report["sections"] = sections;
    }
    if (kind == "challenge" && answered)
        keepChallengeResult(report);
    series_ = {};
    finishTraining();
    refreshPuzzleStats();
    series_ = report; // le bilan reste à l'écran jusqu'à la prochaine série
    series_.remove("ids");
    emit puzzlesChanged();
    if (!why.isEmpty())
        emit message(why);
    if (answered)
        emit seriesEnded();
}

// ---- Ce que l'on garde ----

QVariantList Controller::savedSeries() const {
    return settings_.value("savedSeries").toList();
}
void Controller::saveSeries(const QVariantMap &wish) {
    const auto name = wish["name"].toString().trimmed().left(80);
    if (name.isEmpty()) {
        emit message(tr("Donnez un nom à cette série."), true);
        return;
    }
    auto all = savedSeries();
    all.removeIf([&](const QVariant &one) { return one.toMap()["name"] == name; });
    auto kept = wish;
    kept["name"] = name;
    all.prepend(kept);
    settings_.setValue("savedSeries", all.mid(0, maxSaved));
    emit puzzlesChanged();
}
void Controller::removeSeries(const QString &name) {
    auto all = savedSeries();
    all.removeIf([&](const QVariant &one) { return one.toMap()["name"] == name; });
    settings_.setValue("savedSeries", all);
    emit puzzlesChanged();
}

void Controller::notePuzzle(const QString &note, const QString &tags) {
    if (!puzzleId_)
        return;
    try {
        // « à revoir, rangée » fait deux étiquettes ; sans virgule, chaque mot en est une.
        static const QRegularExpression commas("[,;]"), spaces("\\s+");
        db_->savePuzzleNote(puzzleId_, note, tags.split(tags.contains(commas) ? commas : spaces, Qt::SkipEmptyParts));
        puzzle_["own"] = db_->puzzleNote(puzzleId_);
        emit puzzlesChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}
QVariantList Controller::puzzleTags() const {
    try {
        return db_->puzzleTags();
    } catch (const std::exception &e) {
        qWarning("puzzleTags : %s", e.what());
        return {};
    }
}

void Controller::recordExercise(const QString &kind, double score, int total, double seconds) {
    try {
        db_->recordExercise(kind, score, total, seconds);
        emit exerciseRecorded();
    } catch (const std::exception &e) {
        fail(e);
    }
}
QVariantList Controller::exerciseRecords() const {
    try {
        return db_->exerciseRecords();
    } catch (const std::exception &e) {
        qWarning("exerciseRecords : %s", e.what());
        return {};
    }
}

// ---- Le défi du club : un fichier, les mêmes positions pour tous ----

QVariantMap Controller::challenge() const {
    return settings_.value("clubChallenge").toMap();
}
void Controller::newChallenge(const QString &url, const QString &title, int count, int elo) {
    try {
        const auto path = localPath(url);
        count = std::clamp(count, 5, maxChallenge);
        elo = std::clamp(elo, 400, 2800);
        QVariantList puzzles;
        // Du plus facile au plus dur : chacun en résout quelques-uns.
        for (int i = 0; i < count; ++i) {
            const int target = elo - 300 + 600 * i / std::max(1, count - 1);
            for (const auto id : db_->pickPuzzles(6, target, 80, {}, "lichess")) {
                const auto one = db_->puzzle(id);
                const QVariantMap row{{"fen", one["fen"]}, {"solution", one["solution"]}, {"rating", one["rating"]}, {"themes", one["themes"]}};
                if (!puzzles.contains(row)) {
                    puzzles << row;
                    break;
                }
            }
        }
        require(puzzles.size() == count, "Le défi demande la base de puzzles Lichess : importez-la d’abord.");
        const auto name = title.trimmed().left(120);
        const QVariantMap sheet{{"uuid", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                                {"title", name.isEmpty() ? tr("Défi de la semaine %1").arg(QDate::currentDate().weekNumber()) : name},
                                {"puzzles", puzzles},
                                {"results", QVariantList()}};
        writeChallenge(path, sheet);
        settings_.setValue("clubChallenge", sheet);
        emit puzzlesChanged();
        emit message(tr("Défi prêt : envoyez ce fichier à tout le club."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::writeChallenge(const QString &path, const QVariantMap &sheet) const {
    auto json = QJsonObject::fromVariantMap(sheet);
    json["format"] = "trait64-challenge";
    QSaveFile file(path);
    require(file.open(QIODevice::WriteOnly) && file.write(QJsonDocument(json).toJson()) > 0 && file.commit(), "Impossible d’écrire le fichier.");
}
void Controller::saveChallenge(const QString &url) {
    try {
        require(!challenge().isEmpty(), "Aucun défi en cours.");
        writeChallenge(localPath(url), challenge());
        emit message(counted(tr("Défi enregistré avec %1 résultat(s).").arg(challenge()["results"].toList().size())));
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Faux si ce n'est pas un défi. Le fichier vient de quelqu'un d'autre : tout est revérifié, et
// les résultats du même défi s'ajoutent à ceux qu'on a déjà.
bool Controller::openChallenge(const QString &path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly) && file.size() <= maxSheet, "Ce fichier ne se lit pas.");
    const auto json = QJsonDocument::fromJson(file.readAll()).object();
    if (json["format"] != "trait64-challenge")
        return false;
    const auto uuid = json["uuid"].toString();
    require(!QUuid::fromString(uuid).isNull(), "Ce défi ne se lit pas.");
    QVariantList puzzles;
    for (const auto &value : json["puzzles"].toArray()) {
        const auto one = value.toObject();
        const auto fen = QString::fromStdString(t64::checkedBoard(one["fen"].toString().toStdString()).getFen());
        const auto line = checkedLine(fen.toStdString(), one["solution"].toString().split(' ', Qt::SkipEmptyParts), 40);
        if (!line.isEmpty() && puzzles.size() < maxChallenge)
            puzzles << QVariantMap{{"fen", fen}, {"solution", line}, {"rating", std::clamp(one["rating"].toInt(1500), 100, 3500)}, {"themes", one["themes"].toString().left(300)}};
    }
    require(!puzzles.isEmpty(), "Ce défi est vide.");
    auto results = challenge().value("uuid") == uuid ? challenge().value("results").toList() : QVariantList();
    for (const auto &value : json["results"].toArray()) {
        const auto one = value.toObject();
        const auto name = one["name"].toString().trimmed().left(80);
        const bool known = std::ranges::any_of(results, [&](const QVariant &r) { return r.toMap()["name"].toString().compare(name, Qt::CaseInsensitive) == 0; });
        if (!name.isEmpty() && !known && results.size() < 500)
            results << QVariantMap{{"name", name},
                                   {"solved", std::clamp(one["solved"].toInt(), 0, int(puzzles.size()))},
                                   {"seconds", std::clamp(one["seconds"].toInt(), 0, 86400)}};
    }
    settings_.setValue("clubChallenge", QVariantMap{{"uuid", uuid}, {"title", json["title"].toString().left(120)}, {"puzzles", puzzles}, {"results", results}});
    emit puzzlesChanged();
    emit challengeOpened();
    return true;
}
void Controller::playChallenge(const QString &player) {
    try {
        const auto name = player.trimmed().left(80);
        require(!name.isEmpty(), "Écrivez votre nom : il figurera au classement.");
        const auto sheet = challenge();
        for (const auto &one : sheet["results"].toList())
            require(one.toMap()["name"].toString().compare(name, Qt::CaseInsensitive) != 0, "Ce joueur a déjà son résultat : une seule tentative compte.");
        std::vector<t64::Puzzle> rows;
        QStringList refs;
        for (const auto &value : sheet["puzzles"].toList()) {
            const auto one = value.toMap();
            const auto fen = one["fen"].toString(), line = one["solution"].toString();
            refs << refOf("challenge", fen, line);
            rows.push_back({refs.last(), fen, line, one["themes"].toString(), "challenge", one["rating"].toInt(), 0, {}});
        }
        db_->addPuzzles(rows);
        const auto ids = db_->puzzleIds(refs);
        require(!ids.isEmpty(), "Aucun défi en cours.");
        settings_.setValue("challengePlayer", name);
        beginSeries("challenge", sheet["title"].toString(), ids, 0);
        if (seriesActive())
            series_["player"] = name;
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::keepChallengeResult(const QVariantMap &report) {
    auto sheet = challenge();
    auto results = sheet["results"].toList();
    results << QVariantMap{{"name", report["player"]}, {"solved", report["solved"]}, {"seconds", report["seconds"]}};
    std::ranges::stable_sort(results, [](const QVariant &a, const QVariant &b) {
        const auto x = a.toMap(), y = b.toMap();
        return x["solved"].toInt() != y["solved"].toInt() ? x["solved"].toInt() > y["solved"].toInt() : x["seconds"].toInt() < y["seconds"].toInt();
    });
    sheet["results"] = results;
    settings_.setValue("clubChallenge", sheet);
}

// ---- Un livre d'exercices en PGN, pour la méthode Woodpecker ----

void Controller::importWoodpecker(const QString &url) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        QFile file(localPath(url));
        require(file.open(QIODevice::ReadOnly) && file.size() <= maxBook, "Ce fichier ne se lit pas.");
        std::vector<t64::Puzzle> rows;
        QStringList refs;
        for (const auto &game : t64::parsePgn(file.readAll().toStdString(), 1000)) {
            const auto line = game.mainline();
            if (game.chess960 || line.size() < 2)
                continue;
            QStringList moves;
            for (size_t i = 1; i < line.size(); ++i)
                moves << QString::fromStdString(game.nodes[size_t(line[i])].uci);
            const auto fen = QString::fromStdString(game.nodes.front().fen);
            const auto solution = checkedLine(game.nodes.front().fen, moves, 15);
            if (solution.isEmpty() || !game.tags.contains("FEN"))
                continue; // une partie entière n'est pas un exercice
            refs << refOf("book", fen, solution);
            rows.push_back({refs.last(), fen, solution, {}, "book", 1500, 0, {}});
        }
        require(!rows.empty(), "Ce PGN ne contient aucun exercice : il faut des positions de départ avec leur solution.");
        db_->addPuzzles(rows);
        beginWoodpecker(asList(db_->puzzleIds(refs)), {}, "book");
        refreshPuzzleStats();
        emit message(counted(tr("Série de %1 exercice(s) tirée de ce fichier.").arg(refs.size())));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// ---- L'historique des puzzles faits sur Lichess ----

void Controller::connectLichessPuzzles() {
    if (!lichessLogin_->start("puzzle:read"))
        return;
    QDesktopServices::openUrl(lichessLogin_->authorizeUrl());
    emit accountsChanged();
    emit message(tr("Lichess s’ouvre dans votre navigateur : autorisez Trait64, puis revenez ici."));
}

void Controller::fetchPuzzleHistory() {
    QString token;
    for (const auto &value : settings_.value("onlineAccounts").toList())
        if (const auto account = value.toMap(); account["site"] == "lichess" && !account["puzzleToken"].toString().isEmpty())
            token = account["puzzleToken"].toString();
    if (token.isEmpty()) {
        connectLichessPuzzles();
        return;
    }
    if (historyReply_)
        return;
    if (!arenaNetwork_)
        arenaNetwork_ = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl(qEnvironmentVariable("T64_LICHESS", "https://lichess.org") + "/api/puzzle/activity?max=3000"));
    request.setHeader(QNetworkRequest::UserAgentHeader, "Trait64");
    request.setRawHeader("Accept", "application/x-ndjson");
    request.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy); // le jeton ne suit pas
    request.setTransferTimeout(60000);
    historyReply_ = arenaNetwork_->get(request);
    t64::limitReply(historyReply_, 32 * 1024 * 1024);
    emit message(tr("Lecture de vos puzzles Lichess…"));
    connect(historyReply_, &QNetworkReply::finished, this, [this] {
        auto *reply = historyReply_.data();
        historyReply_ = nullptr;
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 401 || status == 403) {
            auto accounts = settings_.value("onlineAccounts").toList();
            for (auto &value : accounts) {
                auto account = value.toMap();
                account.remove("puzzleToken");
                value = account;
            }
            settings_.setValue("onlineAccounts", accounts);
            emit message(tr("Lichess refuse la lecture de vos puzzles : autorisez Trait64 de nouveau."), true);
            return;
        }
        if (reply->error() != QNetworkReply::NoError || status != 200) {
            emit message(tr("Lichess ne répond pas : ") + reply->errorString(), true);
            return;
        }
        keepPuzzleHistory(reply->readAll());
    });
}

// Une ligne par tentative : {date, win, puzzle: {id, fen, lastMove, rating, solution, themes}}.
void Controller::keepPuzzleHistory(const QByteArray &lines) {
    try {
        std::vector<t64::Puzzle> puzzles;
        std::vector<t64::PuzzleAttempt> attempts;
        for (const auto &line : lines.split('\n')) {
            const auto row = QJsonDocument::fromJson(line).object();
            const auto one = row["puzzle"].toObject();
            QStringList moves, themes;
            for (const auto &move : one["solution"].toArray())
                moves << move.toString();
            for (const auto &theme : one["themes"].toArray())
                themes << theme.toString();
            static const QRegularExpression named("^[A-Za-z0-9]{3,12}$");
            if (!named.match(one["id"].toString()).hasMatch() || moves.isEmpty())
                continue;
            try {
                auto board = t64::checkedBoard(one["fen"].toString().toStdString());
                auto fen = QString::fromStdString(board.getFen());
                auto solution = checkedLine(fen.toStdString(), moves, 40);
                if (solution.isEmpty()) { // la position d'avant : le dernier coup adverse reste à jouer
                    const auto last = one["lastMove"].toString();
                    if (checkedLine(fen.toStdString(), {last}, 1).isEmpty())
                        continue;
                    board.makeMove(chess::uci::uciToMove(board, last.toStdString()));
                    fen = QString::fromStdString(board.getFen());
                    solution = checkedLine(fen.toStdString(), moves, 40);
                }
                if (solution.isEmpty())
                    continue;
                const auto ref = "lichess:" + one["id"].toString();
                puzzles.push_back({ref, fen, solution, themes.join(' ').left(500), "lichess", one["rating"].toInt(1500), 0, {}});
                attempts.push_back({ref, row["win"].toBool(), QDateTime::fromMSecsSinceEpoch(row["date"].toInteger())});
            } catch (const std::exception &) {
                continue; // un puzzle illisible n'arrête pas les autres
            }
        }
        db_->addPuzzles(puzzles);
        const int added = db_->addAttempts(attempts);
        refreshPuzzleStats();
        emit puzzlesChanged();
        emit message(added ? counted(tr("%1 tentative(s) reprise(s) de Lichess. Celles que vous aviez manquées reviendront à réviser.").arg(added))
                           : tr("Rien de nouveau dans vos puzzles Lichess."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// ---- Deux exercices de calcul ----

// Une faute commise dans l'urgence, à rejouer avec les secondes qu'il restait.
QVariantMap Controller::hurriedQuiz() {
    try {
        auto quiz = db_->hurriedPosition();
        require(!quiz.isEmpty(), "Aucune faute commise dans l’urgence : il faut des parties avec pendule, déjà passées en bilan.");
        const auto fen = quiz["fen"].toString();
        auto board = t64::checkedBoard(fen.toStdString());
        QStringList sans;
        for (const auto &uci : quiz["solution"].toString().split(' ', Qt::SkipEmptyParts)) {
            const auto move = chess::uci::uciToMove(board, uci.toStdString());
            sans << QString::fromStdString(chess::uci::moveToSan(board, move));
            board.makeMove(move);
        }
        quiz["answer"] = quiz["solution"].toString().section(' ', 0, 0);
        quiz["line"] = t64::numberedLine(fen, sans, frenchNotation(), 20);
        quiz["played"] = t64::displaySan(quiz["played"].toString().toStdString(), frenchNotation());
        return quiz;
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}

// Mat en un et demi : un coup, et tout est mat ensuite. {fen, answers, flipped}.
QVariantMap Controller::mateNetQuiz() {
    try {
        t64::PuzzleWish wish;
        wish.themes = QStringList{"mateIn2"};
        const int rating = settings_.value("puzzleRating", 1500).toInt();
        for (const int width : {300, 4000}) {
            wish.min = rating - width;
            wish.max = rating + width;
            for (const auto id : db_->choosePuzzles(wish, 20)) {
                const auto fen = db_->puzzle(id)["fen"].toString();
                const auto board = t64::checkedBoard(fen.toStdString());
                const auto keys = t64::forcedMates(board, 2);
                // Un mat immédiat serait une réponse, mais pas l'exercice.
                if (!keys || keys->empty() || !t64::forcedMates(board, 1).value_or(std::vector<chess::Move>{chess::Move()}).empty())
                    continue;
                QStringList answers;
                for (const auto &key : *keys)
                    answers << QString::fromStdString(chess::uci::moveToUci(key));
                return {{"fen", fen}, {"answers", answers}, {"flipped", board.sideToMove() == chess::Color::BLACK}};
            }
        }
        require(false, "Aucun mat en deux : importez la base de puzzles Lichess.");
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}
// Chaque défense et son mat : [{reply, mate}], « mate » vide là où le coup choisi échoue.
QVariantList Controller::mateNet(const QString &fen, const QString &uci) const {
    QVariantList out;
    try {
        auto board = t64::checkedBoard(fen.toStdString());
        board.makeMove(chess::uci::uciToMove(board, uci.toStdString()));
        chess::Movelist replies;
        chess::movegen::legalmoves(replies, board);
        for (const auto &reply : replies) {
            const auto said = t64::displaySan(chess::uci::moveToSan(board, reply), frenchNotation());
            auto after = board;
            after.makeMove(reply);
            const auto mates = t64::forcedMates(after, 1);
            out << QVariantMap{{"reply", said},
                               {"mate", mates && !mates->empty() ? t64::displaySan(chess::uci::moveToSan(after, mates->front()), frenchNotation()) : QString()}};
        }
    } catch (const std::exception &e) {
        qWarning("mateNet : %s", e.what());
    }
    return out;
}

// ---- Le journal du temps de travail ----

// Une minute de plus au domaine en cours, si l'on a touché au logiciel dans les deux dernières.
void Controller::countWork() {
    if (QGuiApplication::applicationState() != Qt::ApplicationActive || !lastTouch_.isValid() || lastTouch_.elapsed() > 120000)
        return;
    const QString area = puzzleId_                                           ? "tactics"
                         : !endgame_.isEmpty()                               ? "endgames"
                         : !lesson_.isEmpty() || !studiedLesson_.isEmpty()   ? "strategy"
                         : trainingActive() || sprint_.value("active").toBool() ? "openings"
                         : playing_ || clockRunning_ || playingOnline() ? "play"
                                                                             : workPlace_;
    try {
        db_->addWork(area, 60);
    } catch (const std::exception &e) {
        qWarning("countWork : %s", e.what()); // base occupée : une minute de perdue, rien de grave
    }
}
bool Controller::eventFilter(QObject *watched, QEvent *event) {
    switch (event->type()) {
    case QEvent::KeyPress:
    case QEvent::MouseButtonPress:
    case QEvent::Wheel:
    case QEvent::TouchBegin:
        lastTouch_.restart();
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}
void Controller::setWorkPlace(const QString &area) {
    workPlace_ = area;
}
QVariantList Controller::workWeeks(int weeks) const {
    try {
        return db_->workByWeek(weeks);
    } catch (const std::exception &e) {
        qWarning("workWeeks : %s", e.what());
        return {};
    }
}

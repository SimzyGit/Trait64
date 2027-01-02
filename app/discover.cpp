// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qui donne envie d'ouvrir le logiciel : la partie du jour, deviner l'ouverture ou l'Elo,
// les mats types, l'activité des derniers mois et ses étapes. Et l'aide pendant une partie :
// l'indice à la demande, l'alerte quand un coup vient de tout perdre.
#include "controller.h"
#include "device.h"
#include "move_notation.h"
#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace t64;

namespace {
struct Opening {
    QString fen, eco, name, family;
};
const std::vector<Opening> &openingTable() {
    static const auto table = [] {
        std::vector<Opening> rows;
        QFile file(":/assets/openings/positions.tsv");
        if (!file.open(QIODevice::ReadOnly))
            return rows;
        while (!file.atEnd()) {
            const auto columns = QString::fromUtf8(file.readLine()).trimmed().split('\t');
            // Une virgule au plus : « Najdorf » se reconnaît, la sous-variante de sa
            // sous-variante ne s'apprend pas dans un jeu de questions.
            if (columns.size() < 3 || columns[2].count(',') > 1)
                continue;
            rows.push_back({columns[0] + " 0 1", columns[1], columns[2], columns[2].section(':', 0, 0)});
        }
        return rows;
    }();
    return table;
}
struct Mate {
    const char *key, *fen, *move;
};
constexpr Mate mates[]{
    {"backRank", "6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", "d1d8"},
    {"ladder", "4k3/7R/6R1/8/8/8/8/6K1 w - - 0 1", "g6g8"},
    {"kiss", "4k3/1Q6/4K3/8/8/8/8/8 w - - 0 1", "b7e7"},
    {"scholar", "r1bqkbnr/pppp1ppp/2n5/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 0 1", "h5f7"},
    {"smothered", "6rk/6pp/8/6N1/8/8/8/6K1 w - - 0 1", "g5f7"},
    {"epaulette", "3rkr2/8/7Q/8/8/8/8/6K1 w - - 0 1", "h6e6"},
    {"swallow", "3r1r2/4k3/7Q/5P2/8/8/8/6K1 w - - 0 1", "h6e6"},
    {"arabian", "7k/R7/5N2/8/8/8/8/6K1 w - - 0 1", "a7h7"},
    {"anastasia", "5r2/4Nppk/8/3R4/8/8/6PP/6K1 w - - 0 1", "d5h5"},
    {"damiano", "5rk1/6p1/6P1/7Q/8/8/8/6K1 w - - 0 1", "h5h7"},
    {"lolli", "5rk1/5p2/5PpQ/8/8/8/8/6K1 w - - 0 1", "h6g7"},
    {"greco", "5r1k/6p1/8/8/2B5/8/8/3Q2K1 w - - 0 1", "d1h5"},
    {"opera", "4k3/5p2/8/6B1/8/8/8/3R2K1 w - - 0 1", "d1d8"},
    {"boden", "2kr4/3p4/8/8/5B2/3B4/8/6K1 w - - 0 1", "d3a6"},
    {"morphy", "7k/7p/8/8/8/8/8/2B3RK w - - 0 1", "c1b2"},
    {"legal", "rn1q1bnr/ppp1kB1p/3p2p1/4N3/4P3/2N5/PPPP1PPP/R1BbK2R w KQ - 0 1", "c3d5"}};

// Les positions d'une partie, avec le coup qui mène à chacune.
QVariantMap replayRow(const Game &game, int plies) {
    QStringList fens, moves, sans;
    for (const int node : game.mainline()) {
        const auto &at = game.nodes[size_t(node)];
        fens << QString::fromStdString(at.fen);
        moves << QString::fromStdString(at.uci);
        sans << QString::fromStdString(at.san);
        if (fens.size() > plies)
            break;
    }
    return {{"fens", fens}, {"moves", moves}, {"sans", sans}};
}
} // namespace

QVariantMap Controller::openingQuiz() const {
    const auto &table = openingTable();
    if (table.size() < 100)
        return {};
    auto *random = QRandomGenerator::global();
    const auto &asked = table[size_t(random->bounded(int(table.size())))];
    QStringList choices{asked.name}, families{asked.family};
    // Des réponses voisines d'abord (même lettre ECO), pour que la question en soit une.
    for (int attempt = 0; attempt < 400 && choices.size() < 4; ++attempt) {
        const auto &other = table[size_t(random->bounded(int(table.size())))];
        if (families.contains(other.family) || (attempt < 200 && other.eco[0] != asked.eco[0]))
            continue;
        choices << other.name;
        families << other.family;
    }
    std::shuffle(choices.begin(), choices.end(), *random);
    return {{"fen", asked.fen}, {"eco", asked.eco}, {"name", asked.name}, {"choices", choices}};
}

QVariantMap Controller::eloQuiz() const {
    try {
        const auto id = db_->randomRatedGame();
        if (!id)
            return {};
        const auto game = db_->load(id);
        auto row = replayRow(game, 80);
        const auto tag = [&](const char *name) {
            const auto it = game.tags.find(name);
            return it == game.tags.end() ? QString() : QString::fromStdString(it->second);
        };
        row.insert({{"id", id},
                    {"elo", (tag("WhiteElo").toInt() + tag("BlackElo").toInt()) / 2},
                    {"white", tag("White")},
                    {"black", tag("Black")},
                    {"event", tag("Event")},
                    {"date", tag("Date")},
                    {"result", tag("Result")}});
        return row;
    } catch (const std::exception &) {
        return {}; // une partie illisible : l'interface en demande une autre
    }
}

QVariantMap Controller::gameOfTheDay() const {
    // Relue une fois par jour et par bibliothèque, pas à chaque retour à l'accueil.
    const auto today = QDate::currentDate();
    if (dayGameKey_ == std::pair(today, db_->path()) && !dayGame_.isEmpty())
        return dayGame_;
    try {
        const auto id = db_->gameOfDay(today);
        if (!id)
            return {};
        const auto game = db_->load(id);
        dayGame_ = replayRow(game, 300);
        for (const char *name : {"White", "Black", "Event", "Date", "Result"})
            if (const auto it = game.tags.find(name); it != game.tags.end())
                dayGame_[QString(name).toLower()] = QString::fromStdString(it->second);
        dayGame_["id"] = id;
        dayGameKey_ = {today, db_->path()};
        return dayGame_;
    } catch (const std::exception &e) {
        qWarning("gameOfTheDay : %s", e.what());
        return {};
    }
}

QVariantList Controller::matePatterns() const {
    QVariantList rows;
    for (const auto &mate : mates)
        rows << QVariantMap{{"key", mate.key}, {"fen", mate.fen}, {"move", mate.move}};
    return rows;
}

// La position après `uci`, et s'il mate : un autre mat que celui du nom reste une bonne réponse.
QVariantMap Controller::tryMate(const QString &fen, const QString &uci) const {
    try {
        auto board = checkedBoard(fen.toStdString());
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        for (const auto &move : legal) {
            const auto name = QString::fromStdString(chess::uci::moveToUci(move));
            if (name.left(4) != uci.left(4) || (name.size() > 4 && name[4] != 'q'))
                continue;
            const auto san = displaySan(chess::uci::moveToSan(board, move), frenchNotation());
            board.makeMove(move);
            return {{"fen", QString::fromStdString(board.getFen())},
                    {"san", san},
                    {"mate", gameResult(board).first == chess::GameResultReason::CHECKMATE}};
        }
    } catch (const std::exception &) {
    }
    return {};
}

QVariantMap Controller::activity(int weeks) const {
    // Du lundi d'il y a `weeks` semaines à aujourd'hui, un nombre par jour.
    const auto today = QDate::currentDate();
    const auto first = today.addDays(1 - today.dayOfWeek() - 7 * (std::clamp(weeks, 1, 60) - 1));
    QHash<QString, int> counts;
    try {
        counts = db_->activityByDay(first);
    } catch (const std::exception &e) {
        qWarning("activity : %s", e.what());
        // Base occupée : les parties jouées, elles, sont dans les réglages.
    }
    const auto played = settings_.value("playedDays").toMap();
    for (auto it = played.cbegin(); it != played.cend(); ++it)
        counts[it.key()] += it.value().toInt();
    QVariantList days;
    int total = 0, streak = 0;
    for (auto day = first; day <= today; day = day.addDays(1)) {
        const int count = counts.value(day.toString(Qt::ISODate));
        days << count;
        total += count;
        // Aujourd'hui compte dès qu'il est commencé ; vide, il ne casse pas la série.
        if (count)
            ++streak;
        else if (day != today)
            streak = 0;
    }
    return {{"first", first.toString(Qt::ISODate)}, {"days", days}, {"total", total}, {"streak", streak}};
}

QVariantList Controller::milestones() const {
    try {
        const auto stats = db_->stats();
        const auto solved = db_->puzzleStats()["solved"].toInt();
        const auto rush = settings_.value("rushBest").toMap();
        int best = 0;
        for (const auto &score : rush)
            best = std::max(best, score.toInt());
        const auto row = [](const char *key, int value, std::initializer_list<int> steps) {
            int reached = 0, next = 0, level = 0;
            for (const int step : steps) {
                if (value >= step) {
                    reached = step;
                    ++level;
                } else if (!next)
                    next = step;
            }
            return QVariantMap{{"key", key}, {"value", value}, {"reached", reached}, {"next", next},
                               {"level", level}, {"levels", int(steps.size())}};
        };
        return {row("puzzles", solved, {10, 100, 500, 2000}),
                row("rush", best, {5, 15, 30, 45}),
                row("reviews", stats["reviews"].toInt(), {10, 100, 500, 2000}),
                row("played", settings_.value("playedGames").toInt(), {1, 10, 50, 200}),
                row("analysed", db_->reviewedGames(), {1, 10, 100, 1000}),
                row("games", stats["games"].toInt(), {10, 1000, 10000, 100000}),
                row("coordinates", settings_.value("coordinatesBest").toInt(), {10, 20, 30, 40}),
                row("streak", activity(53)["streak"].toInt(), {3, 7, 30, 100})};
    } catch (const std::exception &e) {
        qWarning("milestones : %s", e.what());
        return {}; // base occupée : l'écran se remplira au prochain passage
    }
}

// Une partie jouée ici jusqu'au bout compte dans l'activité du jour.
void Controller::countPlayedGame() {
    settings_.setValue("playedGames", settings_.value("playedGames").toInt() + 1);
    auto days = settings_.value("playedDays").toMap();
    const auto today = QDate::currentDate();
    const auto key = today.toString(Qt::ISODate), oldest = today.addDays(-400).toString(Qt::ISODate);
    days[key] = days.value(key).toInt() + 1;
    while (!days.isEmpty() && days.firstKey() < oldest)
        days.erase(days.begin());
    settings_.setValue("playedDays", days);
}

void Controller::endedGame(bool engine) {
    countPlayedGame();
    if (!endgame_.isEmpty())
        return; // une finale à jouer a déjà son verdict
    // Au tour suivant : le résultat vient d'être écrit, et rien ne s'ouvre au milieu d'un coup.
    QMetaObject::invokeMethod(this, [this, engine] {
        if (engine) {
            leagueGameEnded(QString::fromStdString(game_.tags["Result"]));
            rivalGameEnded(QString::fromStdString(game_.tags["Result"]));
        }
        if (engine && childMode()) {
            const auto result = QString::fromStdString(game_.tags["Result"]);
            giveStars(result == "1/2-1/2" ? 2 : (result == "1-0") == humanWhite_ ? 3 : 1);
        }
        emit gameEnded({{"engine", engine},
                        {"humanWhite", humanWhite_},
                        {"result", QString::fromStdString(game_.tags["Result"])}});
        endVoiceGame();
        weighTakeBacks();
    }, Qt::QueuedConnection);
}

void Controller::rematch() {
    if (trainingActive() || playing_ || localGame_)
        return;
    if (rival_.active && !rival_.key.isEmpty())
        return playRival(rival_.key, !humanWhite_, lastClock_.minutes, lastClock_.increment);
    try {
        const bool white = !humanWhite_;
        Game next(game_.nodes[0].fen, game_.chess960);
        const auto me = tr("Vous").toStdString(), engine = tr("Moteur").toStdString();
        next.tags["White"] = white ? me : engine;
        next.tags["Black"] = white ? engine : me;
        replaceGame(std::move(next));
        if (lastClock_.black)
            startArmageddon(lastClock_.minutes, lastClock_.black, 1, white);
        else if (lastClock_.minutes)
            startTimedGame(lastClock_.minutes, lastClock_.increment, 1, white, lastClock_.mode, lastClock_.periodMoves,
                           lastClock_.periodMinutes);
        else
            playComputer(white);
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::replayFrom(int node, bool humanWhite) {
    if (trainingActive() || node < 0 || node >= int(game_.nodes.size()))
        return;
    navigate(node);
    playFromHere(humanWhite);
}

QString Controller::sanOf(const QString &fen, const QString &uci) const {
    try {
        const auto board = checkedBoard(fen.toStdString());
        const auto move = chess::uci::uciToMove(board, uci.section(' ', 0, 0).toStdString());
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        for (const auto &known : legal)
            if (known == move)
                return displaySan(chess::uci::moveToSan(board, move), frenchNotation());
    } catch (const std::exception &) {
    }
    return {};
}

// ---- L'aide pendant la partie ----

void Controller::ask(const QString &fen, std::function<void(const QVariantList &)> done) {
    if (const auto known = helpLines_.constFind(fen); known != helpLines_.constEnd()) {
        done(*known);
        return;
    }
    probe(fen, [this, fen, done = std::move(done)](const QVariantList &lines) {
        if (helpLines_.size() > 40)
            helpLines_.clear();
        helpLines_.insert(fen, lines);
        done(lines);
    });
}

void Controller::askHint() {
    try {
        const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
        const bool mine = !playing_ || (game_.boardAt(node_).sideToMove() == chess::Color::WHITE) == humanWhite_;
        if (trainingActive() || !mine)
            return;
        ask(fen, [this, fen](const QVariantList &lines) {
            const auto uci = lines.value(0).toMap()["uci"].toString().section(' ', 0, 0);
            if (uci.size() < 4 || fen != QString::fromStdString(game_.nodes[size_t(node_)].fen))
                return;
            const auto board = checkedBoard(fen.toStdString());
            emit hintReady({{"fen", fen},
                            {"from", uci.left(2)},
                            {"to", uci.mid(2, 2)},
                            {"san", displaySan(chess::uci::moveToSan(board, chess::uci::uciToMove(board, uci.toStdString())),
                                               frenchNotation())}});
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Le coach suit la partie sans la retenir : il note la position avant votre coup, puis celle
// d'après, et ne parle que si l'écart est lourd et que la partie n'était pas déjà jouée.
void Controller::watchPlay() {
    if (!playing_ || game_.chess960 || !(settings_.value("playCoach", false).toBool() || settings_.value("playFeedback", false).toBool())) {
        coachBefore_.clear();
        coachAfter_.clear();
        coachNode_ = 0;
        return;
    }
    const auto side = humanWhite_ ? chess::Color::WHITE : chess::Color::BLACK;
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    const auto look = [this](const QString &position) {
        try {
            ask(position, [this](const QVariantList &) { QTimer::singleShot(0, this, &Controller::watchPlay); });
        } catch (const std::exception &) {
            coachBefore_.clear(); // sans moteur, pas de coach
            coachAfter_.clear();
        }
    };
    if (coachAfter_.isEmpty()) {
        if (game_.boardAt(node_).sideToMove() == side) {
            coachBefore_ = fen;
            if (!helpLines_.contains(fen) && drillFen_ != fen)
                look(fen);
            return;
        }
        if (!node_ || node_ == coachNode_)
            return;
        // Noter chaque coup demande la position d'avant, même jouée trop vite pour qu'elle soit
        // déjà lue ; le coach, lui, n'a d'intérêt que sur-le-champ.
        const auto parent = QString::fromStdString(game_.nodes[size_t(game_.nodes[size_t(node_)].parent)].fen);
        if (settings_.value("playFeedback", false).toBool())
            coachBefore_ = parent;
        else if (parent != coachBefore_ || !helpLines_.contains(coachBefore_))
            return;
        coachAfter_ = fen;
        coachNode_ = node_;
    }
    for (const auto &position : {coachBefore_, coachAfter_})
        if (!helpLines_.contains(position)) {
            if (drillFen_ != position)
                look(position);
            return;
        }
    const auto lines = helpLines_.value(coachAfter_), planned = helpLines_.value(coachBefore_);
    const auto after = std::exchange(coachAfter_, {});
    const int sign = humanWhite_ ? 1 : -1;
    const double before = sign * planned.value(0).toMap()["score"].toDouble(),
                 now = sign * lines.value(0).toMap()["score"].toDouble();
    const bool still = coachNode_ < int(game_.nodes.size()) &&
                       QString::fromStdString(game_.nodes[size_t(coachNode_)].fen) == after;
    if (still && !lines.isEmpty() && !planned.isEmpty() && settings_.value("playFeedback", false).toBool()) {
        // Bon, moyen ou mauvais, d'après les chances perdues ; jamais le coup qu'il fallait.
        const double lost = t64::winPercent(100 * before) - t64::winPercent(100 * now);
        emit moveGraded({{"move", displaySan(game_.nodes[size_t(coachNode_)].san, frenchNotation())},
                         {"grade", lost < 5 ? 2 : lost < 14 ? 1 : 0}});
    }
    if (still && settings_.value("playCoach", false).toBool() && !lines.isEmpty() && before - now > 1.8 && before > -3 && now < 3) {
        const auto reply = moveLabel(lines[0].toMap()["san"].toString().section(' ', 0, 0));
        emit coachWarning({{"move", displaySan(game_.nodes[size_t(coachNode_)].san, frenchNotation())},
                           {"reply", reply},
                           {"loss", before - now}});
    }
    coachBefore_.clear(); // ce coup est jugé
    QTimer::singleShot(0, this, &Controller::watchPlay);
}

// ---- Apparence d'un geste ----

namespace {
struct Ambiance {
    const char *name, *board[3], *accent, *background, *pieces, *sound;
    bool light;
};
constexpr Ambiance ambianceTable[]{
    {"Atelier", {"#dfe5ea", "#8aa1b1", "#d6c36b"}, "#1f5fa8", "", "cburnett", "bois", true},
    {"Salle de tournoi", {"#eeeed2", "#769656", "#f6f669"}, "#3f7a35", "#eceee6", "cburnett", "bois", true},
    {"Café", {"#f0d9b5", "#b58863", "#dac35e"}, "#8a4f24", "#f3ece2", "merida", "bois", true},
    {"Papier", {"#f4f1ea", "#b6b0a2", "#c8b05a"}, "#7a2e2e", "#f6f4ee", "merida", "bois", true},
    {"Nuit", {"#9aa3ad", "#4a5560", "#7f6f3f"}, "#73a9e0", "", "cburnett", "bois", false},
    {"Forêt", {"#b9c4ac", "#4f6350", "#8a8b42"}, "#8fbf7f", "#171c18", "cburnett", "bois", false},
    {"Encre", {"#aab2c4", "#454d66", "#6f6a9c"}, "#9aa5e6", "#15171f", "merida", "bois", false},
    {"Braise", {"#dcc4b4", "#8c5544", "#b58243"}, "#e58a5a", "#1e1816", "cburnett", "bois", false}};
} // namespace

QVariantList Controller::ambiances() const {
    QVariantList rows;
    for (const auto &a : ambianceTable)
        rows << QVariantMap{{"name", a.name},
                            {"light", a.board[0]},
                            {"dark", a.board[1]},
                            {"accent", a.accent},
                            {"background", *a.background ? a.background : a.light ? "#eeedea" : "#1c1c1b"},
                            {"day", a.light}};
    return rows;
}

void Controller::applyAmbiance(const QString &name) {
    for (const auto &a : ambianceTable) {
        if (name != QString::fromUtf8(a.name))
            continue;
        settings_.setValue("boardLight", a.board[0]);
        settings_.setValue("boardDark", a.board[1]);
        settings_.setValue("boardHighlight", a.board[2]);
        settings_.setValue("accentColor", a.accent);
        settings_.setValue("backgroundColor", a.background);
        settings_.setValue("pieceStyle", a.pieces);
        settings_.setValue("lightTheme", a.light);
        settings_.setValue("themeMode", "manual");
        emit preferencesChanged();
        return;
    }
}

// « Comme l'appareil » ou « sombre le soir » : revu au retour dans l'application et toutes
// les cinq minutes. Un fond choisi à la main l'emporterait sur le thème : il s'efface.
void Controller::followTheme() {
    const auto mode = settings_.value("themeMode", "manual").toString();
    if (mode != "system" && mode != "evening")
        return;
    const int hour = QTime::currentTime().hour();
    const bool light = mode == "system" ? !device::darkSystem() : hour >= 7 && hour < 20;
    if (light == settings_.value("lightTheme", true).toBool() && settings_.value("backgroundColor").toString().isEmpty())
        return;
    settings_.setValue("lightTheme", light);
    settings_.setValue("backgroundColor", "");
    emit preferencesChanged();
}

// ---- Avec le téléphone ----

void Controller::shareText(const QString &text) {
    if (device::share(text))
        return;
    QGuiApplication::clipboard()->setText(text);
    emit message(tr("Partie copiée."));
}
QString Controller::studyPgn() const {
    return QString::fromStdString(game_.pgn());
}
void Controller::keepAwake(bool on) {
    device::keepAwake(on);
}
void Controller::systemBars(const QColor &color, bool light) {
    device::systemBars(color, light);
}
QVariantMap Controller::takeIncoming() {
    const auto folder = device::inbox();
    if (folder.isEmpty())
        return {};
    // L'action d'un raccourci (« play », « scan »…), une partie partagée ou un fichier ouvert.
    QVariantMap found;
    for (const auto &[name, key] : {std::pair("incoming-action", "action"), std::pair("incoming.txt", "text")})
        if (QFile file(folder + "/" + name); file.exists()) {
            if (file.open(QIODevice::ReadOnly))
                found[key] = QString::fromUtf8(file.read(8 << 20)).trimmed();
            file.close();
            file.remove();
        }
    // Les fichiers des partages passés, importés depuis longtemps.
    for (const auto &old : QDir(folder).entryInfoList({"shared-*.pgn"}, QDir::Files))
        if (old.lastModified().secsTo(QDateTime::currentDateTime()) > 3600)
            QFile::remove(old.filePath());
    if (const auto path = folder + "/incoming.pgn"; QFile::exists(path)) {
        // Un nom à lui : l'import le lit en arrière-plan, un second partage ne l'écrase pas.
        const auto kept = folder + "/shared-" + QString::number(QDateTime::currentMSecsSinceEpoch()) + ".pgn";
        if (QFile::rename(path, kept))
            found["file"] = QUrl::fromLocalFile(kept).toString();
    }
    return found;
}
// Fenêtre réduite : personne ne lit les lignes, le moteur se tait. Une partie en cours, une
// file ou une analyse profonde continuent.
void Controller::setWindowAway(bool away) {
    if (away_ == away)
        return;
    away_ = away;
    if (!analysis_ || playing_)
        return;
    if (away) {
        engine_.stop();
        askWitness();
    } else
        requestEngine();
}
void Controller::onApplicationState(Qt::ApplicationState state) {
    if (state == Qt::ApplicationActive) {
        followTheme();
        return;
    }
    if (state != Qt::ApplicationSuspended)
        return;
    // Android peut fermer l'application sans prévenir : la session s'écrit tout de suite, et
    // le moteur ne vide pas la batterie dans la poche.
    if (autosave_.isActive()) {
        autosave_.stop();
        try {
            writeSession();
        } catch (const std::exception &e) {
            qWarning("onApplicationState : %s", e.what());
        }
    }
    if (analysis_)
        toggleAnalysis();
}

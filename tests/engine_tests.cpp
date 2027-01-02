// SPDX-License-Identifier: AGPL-3.0-or-later
#include "comparison.h"
#include "deepening.h"
#include "desk.h"
#include "maia.h"
#include "game.h"
#include "tournament.h"
#include "hardware.h"
#include "uci.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <cmath>
#include <iostream>
bool waitFor(std::function<bool()> predicate, int milliseconds = 7000) {
    QEventLoop loop;
    QTimer poll, limit;
    poll.setInterval(10);
    limit.setSingleShot(true);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (predicate())
            loop.quit();
    });
    QObject::connect(&limit, &QTimer::timeout, &loop, &QEventLoop::quit);
    poll.start();
    limit.start(milliseconds);
    if (!predicate())
        loop.exec();
    return predicate();
}
void check(bool ok, const char *message) {
    if (!ok)
        throw std::runtime_error(message);
}
int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        {
            // Maia-3 contre des valeurs calculées par un autre programme (ONNX Runtime) : départ,
            // promotions des deux camps, roques vus des Noirs, prise en passant.
            struct Known {
                const char *fen;
                int elo, opponent;
                double win;
                const char *first;
                double firstShare;
                const char *second;
                double secondShare;
            };
            const auto near = [](double a, double b) { return std::abs(a - b) < .002; };
            for (const auto &k : std::initializer_list<Known>{
                {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 1500, 1500, 0.504094, "e2e4", 0.642814, "d2d4", 0.241653},
                {"8/P6k/8/8/8/8/p6K/1N6 b - - 0 1", 2600, 1500, 0.228073, "a2b1q", 0.493773, "a2a1q", 0.454159},
                {"1n5k/P7/8/8/8/8/7K/8 w - - 0 1", 2600, 800, 0.631320, "a7a8q", 0.439064, "a7b8q", 0.409724},
                {"r3k2r/pppq1ppp/2npbn2/2b1p3/2B1P3/2NPBN2/PPPQ1PPP/R3K2R b KQkq - 4 8", 600, 800, 0.271444, "e8c8", 0.392231, "e8g8", 0.257187},
                {"rnbqkbnr/ppp1p1pp/8/3pPp2/8/8/PPPP1PPP/RNBQKBNR w KQkq f6 0 3", 600, 2400, 0.013336, "f1b5", 0.165602, "d1h5", 0.150851},
            }) {
                const auto view = t64::Maia::instance().look(k.fen, k.elo, k.opponent);
                double sum = 0;
                for (const auto &move : view.moves)
                    sum += move.share;
                check(near(view.win, k.win) && view.moves[0].uci == k.first && near(view.moves[0].share, k.firstShare) &&
                          near(view.share(k.second), k.secondShare) && near(sum, 1) && near(view.win + view.draw + view.loss, 1),
                      (std::string("Maia-3 agrees with the reference: ") + k.fen).c_str());
                check(view.pick(0) == k.first && view.share(view.pick(.9999)) >= .01, "Maia never picks a slip of the mouse");
            }
        }
        const auto spin =
            t64::Uci::parseOption("option name UCI_Elo type spin default 1320 min 1320 max 3190");
        check(spin["name"] == "UCI_Elo" && t64::Uci::optionValue(spin, 1500) == "1500", "Parse spin bounds");
        bool rejected = false;
        try {
            t64::Uci::optionValue(spin, 3200);
        } catch (...) {
            rejected = true;
        }
        check(rejected, "Reject out of range UCI value");
        check(t64::Uci::optionValue(spin, 5000, true) == "3190" &&
                  t64::Uci::optionValue(spin, 1000, true) == "1320",
              "Managed spin values honor engine-declared limits");
        const auto combo = t64::Uci::parseOption(
            "option name Style type combo default Very solid var Normal var Very solid");
        check(t64::Uci::optionValue(combo, "Very solid") == "Very solid", "UCI multi-word combo");
        rejected = false;
        try {
            t64::Uci::optionValue(combo, "Attack");
        } catch (...) {
            rejected = true;
        }
        check(rejected, "Reject undeclared combo");
        const auto string = t64::Uci::parseOption("option name Eval File type string default <empty>");
        check(t64::Uci::optionValue(string, "").isEmpty() &&
                  t64::Uci::optionValue(string, "<empty>").isEmpty(),
              "Empty UCI strings and legacy markers are sent as empty values");
        rejected = false;
        try {
            t64::Uci::optionValue(string, "net\nquit");
        } catch (...) {
            rejected = true;
        }
        check(rejected && t64::Uci::parseOption("option name Bad\nquit type button").isEmpty(),
              "Reject UCI injection");
        t64::Uci engine;
        {
            QTemporaryDir dir;
            QFile fake(dir.path() + "/bounded-engine");
            check(fake.open(QIODevice::WriteOnly), "Create isolated UCI fixture");
            fake.write("#!/bin/sh\nwhile IFS= read -r line; do\ncase \"$line\" in\n"
                       "uci) printf '%s\\n' 'id name Bounded fixture' "
                       "'option name Threads type spin default 1 min 1 max 1' "
                       "'option name Hash type spin default 16 min 1 max 32' 'uciok';;\n"
                       "'setoption name Threads value 1'|'setoption name Hash value 32') ;;\n"
                       "setoption*) exit 42;;\nisready) printf 'readyok\\n';;\nquit) exit;;\nesac\ndone\n");
            fake.close();
            check(fake.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner),
                  "Make UCI fixture executable");
            t64::Uci bounded;
            bounded.start(fake.fileName(), 32, 4096, 1);
            check(waitFor([&] { return bounded.ready(); }), "Handshake adapts to bounded engine options");
            bounded.shutdown();
        }
        {
            QTemporaryDir dir;
            const auto log = dir.path() + "/commands.log";
            auto fixture = [&](const QString &name, bool elo) {
                QFile fake(dir.path() + "/" + name);
                check(fake.open(QIODevice::WriteOnly), "Create logging UCI fixture");
                fake.write(QString("#!/bin/sh\nwhile IFS= read -r line; do\nprintf '%s\\n' \"$line\" >> '%1'\n"
                                   "case \"$line\" in\nuci) printf '%s\\n' 'id name Elo fixture' "
                                   "'option name Skill Level type spin default 20 min 0 max 20' %2 'uciok';;\n"
                                   "isready) printf 'readyok\\n';;\nquit) exit;;\nesac\ndone\n")
                               .arg(log, elo ? "'option name UCI_LimitStrength type check default false' "
                                               "'option name UCI_Elo type spin default 1320 min 1320 max 3190'"
                                             : "")
                               .toUtf8());
                fake.close();
                fake.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
                return fake.fileName();
            };
            auto commands = [&] {
                QFile file(log);
                file.open(QIODevice::ReadOnly);
                const auto text = QString::fromUtf8(file.readAll());
                QFile::remove(log);
                return text;
            };
            t64::Uci limited;
            limited.setLimitElo(900);
            limited.start(fixture("elo-engine", true), 1, 16, 1, 5, {}, {{"UCI_LimitStrength", false}});
            check(waitFor([&] { return limited.ready(); }), "Elo-capable engine starts");
            limited.shutdown();
            auto sent = commands();
            check(limited.appliedElo() == 1320 && sent.contains("setoption name UCI_LimitStrength value true") &&
                      sent.contains("setoption name UCI_Elo value 1320") &&
                      sent.contains("setoption name Skill Level value 20") && !sent.contains("UCI_LimitStrength value false"),
                  "Elo target is clamped to the engine range and overrides Skill Level and custom options");
            limited.setLimitElo(0);
            limited.start(fixture("elo-engine", true), 1, 16, 1, 5);
            check(waitFor([&] { return limited.ready(); }), "Full-strength restart");
            limited.shutdown();
            sent = commands();
            check(limited.appliedElo() == 0 && !sent.contains("UCI_Elo") && sent.contains("Skill Level value 5"),
                  "No Elo target keeps the Skill Level behaviour");
            t64::Uci plain;
            plain.setLimitElo(1500);
            plain.start(fixture("plain-engine", false), 1, 16, 1, 7);
            check(waitFor([&] { return plain.ready(); }), "Engine without Elo option starts");
            plain.shutdown();
            sent = commands();
            check(plain.appliedElo() == 0 && sent.contains("Skill Level value 7"),
                  "Engines without UCI_Elo fall back to Skill Level");
        }
        {
            // Deux moteurs à la fois : celui du fond prend ce que l'autre laisse, et tous deux
            // passent après le reste de l'ordinateur.
            QTemporaryDir dir;
            const auto fixture = [&](const QString &name) {
                QFile fake(dir.path() + "/" + name);
                check(fake.open(QIODevice::WriteOnly), "Create a sharing UCI fixture");
                fake.write(QString("#!/bin/sh\nnice > '%1.nice'\nwhile IFS= read -r line; do\nprintf '%s\\n' \"$line\" >> '%1.log'\n"
                                   "case \"$line\" in\nuci) printf '%s\\n' 'option name Threads type spin default 1 min 1 max 64' 'uciok';;\n"
                                   "isready) echo readyok;;\nstop) echo 'bestmove e2e4';;\nquit) exit;;\nesac\ndone\n")
                               .arg(fake.fileName())
                               .toUtf8());
                fake.close();
                fake.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
                return fake.fileName();
            };
            const auto read = [&](const QString &name) {
                QFile file(dir.path() + "/" + name);
                file.open(QIODevice::ReadOnly);
                return QString::fromUtf8(file.readAll());
            };
            const QString fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
            t64::setWorkShare(4);
            t64::Uci shown, background;
            background.setBackground(true);
            shown.start(fixture("shown"), 3, 16, 1);
            background.start(fixture("background"), 4, 16, 1);
            check(waitFor([&] { return shown.ready() && background.ready(); }), "Both engines start");
            background.analyse(fen, "position startpos");
            check(waitFor([&] { return read("background.log").count("go ") == 1; }) && read("background.log").count("Threads value") == 1,
                  "Alone, the background work takes the whole share");
            shown.analyse(fen, "position startpos");
            check(waitFor([&] { return read("shown.log").contains("go "); }) && t64::Uci::spareThreads() == 1,
                  "A watched search takes its threads first");
            background.analyse(fen, "position startpos moves e2e4");
            check(waitFor([&] { return read("background.log").count("go ") == 2; }) && read("background.log").contains("Threads value 1\n"),
                  "The background work shrinks to what is left");
            shown.shutdown();
            check(t64::Uci::spareThreads() == 4, "A stopped engine gives its threads back");
            background.analyse(fen, "position startpos moves d2d4");
            check(waitFor([&] { return read("background.log").count("go ") == 3; }) && read("background.log").count("Threads value 4") == 2,
                  "And the background work takes them again");
            check(read("shown.nice").toInt() >= 10, "Engines run after everything else");
            background.shutdown();
            t64::setWorkShare(t64::recommendedThreads());
        }
        QSignalSpy best(&engine, &t64::Uci::bestMove), lines(&engine, &t64::Uci::lines),
            complete(&engine, &t64::Uci::completed);
        QString path = qEnvironmentVariable("T64_STOCKFISH");
        if (path.isEmpty())
            path = QStandardPaths::findExecutable("stockfish");
        if (path.isEmpty() && QFileInfo::exists("/usr/games/stockfish"))
            path = "/usr/games/stockfish";
        if (path.isEmpty()) {
            std::cerr << "Stockfish missing; engine integration skipped\n";
            return 77;
        }
        {
            check(t64::Tournament::eloDifference(.5) == 0 && t64::Tournament::eloDifference(.75) == 191 &&
                      t64::Tournament::eloDifference(1) == 798 && t64::Tournament::eloDifference(0) == -798,
                  "Score fractions map to the logistic Elo difference, bounded at both ends");
            // 6 victoires, 8 nulles, 2 défaites : +89 Elo, marge à 95 % d'environ ±125,
            // et moins de 8 % de chances que l'écart soit dû au hasard.
            check(t64::Tournament::eloMargin(6, 8, 2) >= 115 && t64::Tournament::eloMargin(6, 8, 2) <= 135 &&
                      t64::Tournament::eloMargin(0, 0, 0) == 0 && t64::Tournament::eloMargin(0, 10, 0) == 0,
                  "The 95 % Elo margin follows the per-game score spread");
            check(std::abs(t64::Tournament::likelihoodOfSuperiority(6, 2) - .9214) < .001 &&
                      t64::Tournament::likelihoodOfSuperiority(0, 0) == .5 &&
                      t64::Tournament::likelihoodOfSuperiority(3, 3) == .5,
                  "LOS comes from the decisive games only");
            // Référence : 60 % sur 400 parties confirme +20 Elo, l'égalité le rejette, vingt parties ne disent rien.
            check(t64::Tournament::sprt(140, 200, 60, 20) > t64::Tournament::sprtBound &&
                      t64::Tournament::sprt(400, 1200, 400, 20) < -t64::Tournament::sprtBound &&
                      std::abs(t64::Tournament::sprt(6, 10, 4, 20)) < t64::Tournament::sprtBound &&
                      t64::Tournament::sprt(1, 0, 0, 20) == 0,
                  "SPRT concludes when the evidence is there, not before");
            {
                // La synthèse de plusieurs moteurs : le coup le plus choisi, l'accord,
                // l'écart des évaluations en pions.
                const auto row = [](const QString &name, const QString &san, double score) {
                    return QVariantMap{
                        {"name", name},
                        {"lines", QVariantList{QVariantMap{
                                      {"san", san + " e5"}, {"score", score}, {"scoreType", "cp"}}}}};
                };
                const auto summary =
                    t64::Comparison::synthesis({row("A", "e4", .30), row("B", "e4", .45), row("C", "d4", .20),
                                                QVariantMap{{"name", "D"}}});
                check(summary["engines"] == 3 && summary["agree"] == 2 && summary["move"] == "e4" &&
                          std::abs(summary["spread"].toDouble() - .25) < 1e-9 &&
                          summary["others"].toList().first().toMap()["move"] == "d4",
                      "Several engines are summed up: majority move, agreement and evaluation spread");
                check(t64::Comparison::synthesis({row("A", "e4", .3)})["engines"] == 1 &&
                          !t64::Comparison::synthesis({row("A", "e4", .3)}).contains("move"),
                      "One engine alone is not a synthesis");
            }
            QTemporaryDir dir;
            QFile fake(dir.path() + "/illegal-engine");
            check(fake.open(QIODevice::WriteOnly), "Create illegal-move fixture");
            fake.write("#!/bin/sh\nwhile IFS= read -r line; do\ncase \"$line\" in\n"
                       "uci) printf '%s\\n' 'id name Illegal' 'uciok';;\nisready) printf 'readyok\\n';;\n"
                       "go*) printf 'bestmove a1a1\\n';;\nquit) exit;;\nesac\ndone\n");
            fake.close();
            fake.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            t64::Tournament tournament;
            QSignalSpy games(&tournament, &t64::Tournament::gameFinished), done(&tournament, &t64::Tournament::finished);
            bool rejected = false;
            try {
                tournament.start({QVariantMap{{"name", "A"}, {"enginePath", path}}, QVariantMap{{"name", "B"}, {"enginePath", path}}},
                                 {2, 100, 40, {"e2e4 e7e5 e1e3"}});
            } catch (const std::exception &) {
                rejected = true;
            }
            check(rejected && !tournament.running(), "Illegal opening lines are refused before any game");
            tournament.start({QVariantMap{{"name", "Stockfish"}, {"enginePath", path}, {"threads", 1}, {"hash", 16}},
                              QVariantMap{{"name", "Illegal"}, {"enginePath", fake.fileName()}}},
                             {2, 100, 40, {"d2d4 d7d5"}});
            check(tournament.total() == 2, "Two games per pairing, one with each colour");
            check(waitFor([&] { return !done.isEmpty(); }, 20000), "Forfeit tournament completes");
            const auto table = tournament.standings();
            check(games.size() == 2 && table[0].toMap()["name"] == "Stockfish" && table[0].toMap()["points"] == 2.0 &&
                      table[1].toMap()["losses"] == 2,
                  "An illegal move loses the game");
            const auto first = games[0].first().toString(), second = games[1].first().toString();
            check(first.contains("[White \"Stockfish\"]") && second.contains("[White \"Illegal\"]") &&
                      first.contains("coup illégal") && first.contains("1. d4 d5"),
                  "Colours alternate and the PGN records opening and termination");
            const auto parsed = t64::parsePgn((first + second).toStdString());
            check(parsed.size() == 2, "Tournament PGN is readable by Trait64");

            games.clear();
            done.clear();
            tournament.start({QVariantMap{{"name", "SF 1"}, {"enginePath", path}, {"hash", 16}},
                              QVariantMap{{"name", "SF 2"}, {"enginePath", path}, {"hash", 16}}},
                             {2, 100, 24, {}});
            check(waitFor([&] { return !done.isEmpty(); }, 60000), "Real engine match completes");
            double points = 0;
            int played = 0;
            for (const auto &row : tournament.standings()) {
                points += row.toMap()["points"].toDouble();
                played += row.toMap()["games"].toInt();
            }
            check(games.size() == 2 && points == 2.0 && played == 4 && !tournament.running(),
                  "Every game awards exactly one point");
            for (const auto &game : games) {
                const auto parsedGame = t64::parsePgn(game.first().toString().toStdString());
                check(parsedGame.size() == 1 && parsedGame.front().nodes.size() > 10, "Engine games replay legally");
            }
            // Un contre tous, puis un suisse à trois : chacun se repose une fois, avec son point.
            const QVariantList three{QVariantMap{{"name", "A"}, {"enginePath", path}}, QVariantMap{{"name", "B"}, {"enginePath", path}}, QVariantMap{{"name", "C"}, {"enginePath", path}}};
            for (const auto format : {t64::Tournament::Gauntlet, t64::Tournament::Swiss}) {
                games.clear();
                done.clear();
                t64::Tournament::Settings options{2, 100, 16, {}};
                options.format = format;
                options.rounds = 2;
                tournament.start(three, options);
                check(waitFor([&] { return !done.isEmpty(); }, 60000) && games.size() == 4, "A gauntlet and a Swiss end after four games");
                QMap<QString, int> met;
                for (const auto &row : tournament.standings())
                    met[row.toMap()["name"].toString()] = row.toMap()["games"].toInt();
                check(format == t64::Tournament::Gauntlet ? met["A"] == 4 && met["B"] == 2 && met["C"] == 2 : met["A"] + met["B"] + met["C"] >= 8,
                      "Everyone meets who they should");
            }
            tournament.start({QVariantMap{{"name", "SF 1"}, {"enginePath", path}}, QVariantMap{{"name", "SF 2"}, {"enginePath", path}}},
                             {4, 100, 300, {}});
            done.clear();
            QTimer::singleShot(300, &tournament, [&] { tournament.stop(); });
            check(waitFor([&] { return !done.isEmpty(); }, 5000) && !tournament.running(), "A tournament can be stopped");
        }
        auto start = QString::fromStdString(chess::constants::STARTPOS);
        {
            QTemporaryDir dir;
            const auto isolatedEngine = dir.path() + "/stockfish";
            check(QFile::copy(path, isolatedEngine), "Copy actual Stockfish into isolated test directory");
            check(QDir(dir.path()).mkdir("<empty>"), "Block the unintended literal debug filename");
            for (const auto &empty : QStringList{QString(), QStringLiteral("<empty>")}) {
                t64::Uci logging;
                QSignalSpy replies(&logging, &t64::Uci::bestMove);
                logging.start(isolatedEngine, 1, 16, 1, 20, {}, {{"Debug Log File", empty}});
                check(waitFor([&] { return logging.ready(); }),
                      "Disabling debug output cannot open a literal <empty> file or stop the engine");
                logging.analyse(start, "position startpos", true, 100);
                check(waitFor([&] { return !replies.empty(); }), "Engine still analyzes with debug logging disabled");
                logging.shutdown();
                check(QFileInfo(dir.path() + "/<empty>").isDir(), "Debug filename guard remains untouched");
            }
        }
        {
            // Limité à deux coups, le moteur ne parle que d'eux.
            t64::EngineDesk desk(path, 1, 16, 4);
            QSet<QString> firsts;
            for (const auto &line : desk.search(start, 8, 1000, {"a2a4", "h2h4"}))
                firsts << line.toMap()["uci"].toString().section(' ', 0, 0);
            check(firsts == QSet<QString>{"a2a4", "h2h4"}, "searchmoves restricts the first moves");
            check(desk.search(start, 6, 1000).size() == 4, "Without a restriction every move is back");
            bool missing = false;
            try {
                t64::EngineDesk("/nulle/part", 1, 16, 1).search(start, 4, 200);
            } catch (const std::exception &) {
                missing = true;
            }
            check(missing, "A missing engine is reported at once");
        }
        {
            // L'analyse profonde s'arrête à sa limite, s'enregistre et se reprend.
            t64::Deepening deep;
            deep.begin(start, false);
            deep.run(path, 1, 16, 3, 100, 12);
            check(waitFor([&] { return !deep.running(); }, 20000) && deep.studied() >= 12 && deep.deepest() >= 2,
                  "Deep analysis builds a tree up to its limit");
            const auto &nodes = deep.nodes();
            const auto best = deep.ranked(0);
            check(best.size() == 3 && nodes[0].score == nodes[size_t(best[0])].score, "The best child's score reaches the root");
            t64::Deepening again;
            check(again.restore(deep.saved()) && again.studied() == deep.studied() && again.nodes().size() == nodes.size(),
                  "Deep analysis survives a restart");
            again.run(path, 1, 16, 3, 100, deep.studied() + 3);
            check(waitFor([&] { return !again.running(); }, 20000) && again.studied() > deep.studied(), "And goes on from there");
            check(!again.restore(QJsonObject{{"nodes", QJsonArray{QJsonArray{1, 2}}}}) && again.nodes().empty(), "A damaged file is refused");
        }
        for (const auto &bad : QStringList{"score cp abc", "score cp 2147483648", "score bananas 10",
                                           "score mate -2147483648", "depth 5", "score cp 1 multipv abc"})
            check(t64::Uci::parseInfo("info " + bad + " pv e2e4", start).isEmpty(),
                  "Malformed score must never be accepted as an exact evaluation");
        check(t64::Uci::parseInfo("info string score cp 0 pv e2e4", start).isEmpty(),
              "Engine diagnostic text is not a score");
        const auto parsed = t64::Uci::parseInfo(
            "info depth 7 score cp 123 wdl 200 700 100 nodes 123456 time 42 pv e2e4 e7e5 e2e5", start);
        check(parsed["cp"].toInt() == 123 && parsed["scoreType"] == "cp" && parsed["uci"] == "e2e4 e7e5" &&
                  parsed["nodes"].toULongLong() == 123456 && parsed["time"].toInt() == 42 &&
                  parsed["wdl"].toList() == QVariantList{200, 700, 100},
              "Typed score, WDL, counters and only legal PV prefix");
        auto blackFen = start;
        blackFen.replace(" w ", " b ");
        const auto blackScore = t64::Uci::parseInfo("info score cp 25 wdl 200 700 100 pv e7e5", blackFen);
        check(blackScore["cp"].toInt() == -25 && blackScore["wdl"].toList() == QVariantList{100, 700, 200},
              "Scores and WDL consistently use White's point of view");
        const auto mateScore = t64::Uci::parseInfo("info score mate -2 pv e7e5", blackFen);
        check(mateScore["scoreType"] == "mate" && mateScore["mate"].toInt() == 2 &&
                  !mateScore["cp"].isValid(),
              "Mate is not a synthetic centipawn score");
        check(!t64::Uci::parseInfo("info score cp 0 wdl 0 0 0 pv e2e4", start).contains("wdl"),
              "Invalid WDL is omitted, not invented");
        QSignalSpy initialized(&engine, &t64::Uci::initialized);
        engine.start(path, 1, 16, 2, 20, {}, {{"UCI_LimitStrength", false}});
        check(waitFor([&] { return engine.ready(); }), "UCI handshake failed");
        check(initialized.size() == 1, "Initialization announced after readyok");
        check(!engine.options().isEmpty(), "Engine publishes option descriptors");
        check(engine.pressOption("Clear Hash"), "Declared button is actionable");
        check(waitFor([&] { return engine.ready(); }), "Ready after button");
        check(!engine.pressOption("Clear Hash\nquit"), "Reject unknown button");
        engine.analyse(start, "position fen " + start);
        check(waitFor([&] {
                  for (const auto &args : lines)
                      if (!args[0].toList().empty())
                          return true;
                  return false;
              }),
              "No analysis lines");
        t64::Game game;
        game.play(0, "e2e4");
        auto fen = QString::fromStdString(game.nodes[1].fen);
        // Rapid position switch must drain old bestmove before starting new request.
        engine.analyse(start, "position fen " + start, true, 300);
        engine.analyse(fen, "position startpos moves e2e4", true, 300);
        check(waitFor([&] { return !best.empty(); }), "No playing bestmove");
        check(best.last()[1].toString() == fen, "Stale engine move leaked");
        game.play(1, best.last()[0].toString().toStdString());
        engine.stop();
        engine.shutdown();
        check(best.size() == 1, "Old bestmove incorrectly emitted");
        check(complete.size() == 1 && !complete.last()[1].toList().empty(),
              "Completed search includes exact PV");
        check(!complete.last()[1].toList().first().toMap()["bound"].toBool(),
              "Bound score cannot replace exact completed score");
        engine.start(path, 1, 16, 1, 20);
        auto frc = QString::fromStdString(t64::chess960Fen(37));
        engine.analyse(frc, "position fen " + frc, true, 100, 24, true);
        check(waitFor([&] { return best.size() == 2; }), "Chess960 UCI reply");
        t64::Game frcGame(frc.toStdString(), true);
        frcGame.play(0, best.last()[0].toString().toStdString());
        engine.shutdown();
        {
            t64::Uci chained;
            QObject::connect(&chained, &t64::Uci::completed, &app,
                             [&](const QString &completedFen, const QVariantList &) {
                if (completedFen == start)
                    chained.analyse(fen, "position startpos moves e2e4", true, 100);
            });
            QSignalSpy searches(&chained, &t64::Uci::completed), replies(&chained, &t64::Uci::bestMove);
            chained.start(path, 1, 16, 1);
            chained.analyse(start, "position startpos", true, 100);
            check(waitFor([&] { return searches.size() >= 2; }), "Chained searches finish");
            check(searches.first()[0].toString() == start && searches.last()[0].toString() == fen,
                  "Completion signal keeps its original FEN when a receiver starts another search");
            check(replies.size() == 1 && replies.first()[1].toString() == fen,
                  "A superseded completion cannot deliver its old move as the new position's move");
            chained.shutdown();
        }
        {
            t64::Uci stopped;
            QObject::connect(&stopped, &t64::Uci::completed, &app,
                             [&](const QString &, const QVariantList &) { stopped.stop(); });
            QSignalSpy searches(&stopped, &t64::Uci::completed), replies(&stopped, &t64::Uci::bestMove);
            stopped.start(path, 1, 16, 1);
            stopped.analyse(start, "position startpos", true, 100);
            check(waitFor([&] { return !searches.empty(); }), "Stop at completion received");
            check(replies.empty(), "Stopping in a completion callback cancels move delivery");
            stopped.shutdown();
        }
        {
            // Beaucoup de variantes, comme ChessBase : 30 lignes distinctes, chacune légale,
            // et des mises à jour regroupées plutôt qu'une par ligne « info ».
            t64::Uci wide;
            QSignalSpy updates(&wide, &t64::Uci::lines);
            QVariantList last;
            QObject::connect(&wide, &t64::Uci::lines, &app, [&](const QVariantList &l) {
                if (!l.isEmpty())
                    last = l;
            });
            wide.start(path, 1, 16, 30);
            wide.analyse(start, "position startpos", false, 1500);
            check(waitFor([&] { return last.size() >= 20; }), "Up to 30 engine lines are shown");
            QSet<QString> first;
            for (const auto &line : last)
                first.insert(line.toMap()["uci"].toString().section(' ', 0, 0));
            check(first.size() == last.size(), "Every engine line starts with a different move");
            check(t64::Uci::parseInfo("info depth 10 multipv 42 score cp 10 pv e2e4", start, false)["rank"] ==
                      42,
                  "A line ranked beyond five is read");
            check(updates.size() < 100, "Engine updates are grouped, not sent once per info line");
            wide.shutdown();
        }
        t64::Comparison comparison;
        QVariantMap profile{{"name", "Stockfish A"},
                            {"enginePath", path},
                            {"hash", 16},
                            {"multiPV", 2},
                            {"analysisDepth", 8}};
        comparison.start({profile, profile}, start, "position fen " + start, false);
        auto hasBoth = [&] {
            const auto rows = comparison.rows();
            return rows.size() == 2 && !rows[0].toMap()["lines"].toList().empty() &&
                   !rows[1].toMap()["lines"].toList().empty();
        };
        check(waitFor(hasBoth), "Both UCI processes return independent analysis");
        comparison.setPosition(fen, "position startpos moves e2e4", false);
        check(comparison.rows()[0].toMap()["lines"].toList().empty(),
              "Navigation clears old comparison immediately");
        comparison.setPosition(start, "position startpos", false);
        comparison.setPosition(fen, "position startpos moves e2e4", false);
        check(waitFor(hasBoth), "Comparison follows rapid position changes");
        for (const auto &row : comparison.rows())
            for (const auto &line : row.toMap()["lines"].toList())
                check(line.toMap()["fen"].toString() == fen, "No stale comparison PV");
        comparison.stop();
        check(!comparison.running(), "All comparison processes stopped");
        std::cout << "UCI handshake, MultiPV, cancellation, legal reply and shutdown passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

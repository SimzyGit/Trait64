// SPDX-License-Identifier: AGPL-3.0-or-later
// Les exercices préparés par le moteur, les mini-jeux, les structures de pions et le
// calculateur Elo : le contrôleur, puis chaque fenêtre ouverte dans l'application.
#include "controller.h"
#include "simul.h"
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTcpSocket>
#include <QTest>
#include <QUrl>
#include <algorithm>
#include <iostream>

extern int checks;
void check(bool ok, const char *message);

namespace {
bool until(const std::function<bool()> &ready, int ms = 30000) { return QTest::qWaitFor(ready, ms); }

// Des parties d'une même ouverture, qui donnent un pion isolé, un pion de plus…
void library(Controller &c, const QString &folder) {
    const char *moves =
        "1. e4 c5 2. Nf3 e6 3. d4 cxd4 4. Nxd4 Nc6 5. Nc3 Qc7 6. Be3 a6 7. Bd3 Nf6 8. O-O Nxd4 9. Bxd4 Bc5 "
        "10. Bxc5 Qxc5 11. Kh1 d6 12. f4 O-O 13. Qf3 e5 14. f5 b5 15. Rad1 Bb7 16. a3 Rac8 17. h3 h6 18. Rfe1 "
        "Rc6 19. Bf1 Rfc8 20. Rd2 Qb6 21. Kh2 b4 22. axb4 Qxb4 23. Red1 Qxb2 24. Rxd6 Rxd6 25. Rxd6 Qxc3";
    const char *isolani =
        "1. e4 c6 2. d4 d5 3. exd5 cxd5 4. c4 Nf6 5. Nc3 e6 6. Nf3 Be7 7. cxd5 Nxd5 8. Bd3 Nc6 9. O-O O-O "
        "10. Re1 Nf6 11. a3 b6 12. Bc2 Bb7 13. Qd3 g6 14. Bh6 Re8 15. Rad1 Rc8 16. Bb3 Na5 17. Ba2 Nd5 18. Ne5 Bf6 "
        "19. Qg3 Nxc3 20. bxc3 Nc6 21. Nxc6 Bxc6 22. Qf4 Bg7 23. Bxg7 Kxg7 24. d5 exd5 25. Qd4+ Kg8";
    QFile file(folder + "/entrainement.pgn");
    check(file.open(QIODevice::WriteOnly), "The training library is written");
    // Un commentaire différent dans chacune : deux parties en tout point pareilles se fondraient.
    for (int i = 0; i < 40; ++i)
        file.write(QString("[Event \"Essai %5\"]\n[Site \"?\"]\n[Date \"2024.01.%1\"]\n[Round \"%2\"]\n[White \"Blanc%2\"]\n"
                           "[Black \"Moi\"]\n[WhiteElo \"2300\"]\n[BlackElo \"2200\"]\n[Result \"%3\"]\n\n%4 {%2} %3\n\n")
                       .arg(i % 28 + 1, 2, 10, QChar('0'))
                       .arg(i + 1)
                       .arg(i % 3 ? "1-0" : "0-1", i % 2 ? isolani : moves)
                       .arg(i / 20 + 1) // deux tournois : la courbe des performances se dessine
                       .toUtf8());
    file.close();
    QObject::connect(&c, &Controller::message, [](const QString &text) { qWarning().noquote() << text; });
    c.importFile(QUrl::fromLocalFile(file.fileName()).toString());
    const bool done = until([&] { return !c.busy() && c.games().size() >= 40; });
    if (!done) qWarning() << c.busy() << c.games().size() << c.stats();
    check(until([&] { return !c.busy() && c.games().size() >= 40; }), "The training library is imported");
}

void miniGames(Controller &c) {
    // Un pion à un pas de la dame : promouvoir gagne le mini-jeu, sans attendre le mat.
    c.startEndgame("mini:essai", "4k3/P7/8/8/8/8/7p/4K3 w - - 0 1", true, "promote", 0, 1400);
    check(c.state()["playing"].toBool(), "A mini-game starts against the engine");
    c.move("a7a8q");
    check(until([&] { return !c.state()["playing"].toBool(); }), "The first promotion ends the mini-game");
    const auto result = c.endgameResults()["mini:essai"].toMap();
    check(result["wins"].toInt() == 1 && result["tries"].toInt() == 1, "Promoting first is a success");
    // Le cavalier prend le dernier pion : l'autre camp n'a plus de quoi promouvoir.
    c.startEndgame("mini:arret", "4k3/8/8/8/8/2p5/8/N3K1N1 w - - 0 1", true, "stop", 0, 1400);
    c.move("a1b3");
    check(until([&] { return c.state()["whiteTurn"].toBool() || !c.state()["playing"].toBool(); }), "The engine answers");
    c.stopPlaying();
}

void drills(Controller &c) {
    QSignalSpy ready(&c, &Controller::drillReady);
    for (const char *kind : {"judge", "calm"}) {
        c.requestDrill(kind);
        check(until([&] { return !ready.isEmpty(); }), "An exercise is prepared");
        const auto drill = ready.takeFirst()[0].toMap();
        check(!drill["fen"].toString().isEmpty() && drill["kind"] == kind, "It has a position to look at");
    }
    c.requestDrill("convert", "pawn", 1400);
    check(until([&] { return !ready.isEmpty(); }, 60000), "The search for an advantage answers");
    if (const auto drill = ready.takeFirst()[0].toMap(); !drill.isEmpty())
        check(c.state()["playing"].toBool(), "Converting the advantage starts a game");
    c.stopPlaying();
}

void formations(Controller &c) {
    QSignalSpy ready(&c, &Controller::formationReady);
    c.requestFormation(0, -1);
    check(until([&] { return !ready.isEmpty(); }), "The games of a structure are read");
    const auto report = ready.takeFirst()[0].toMap();
    check(report["games"].toList().size() == 20 && report["library"].toMap()["games"].toInt() == 20,
          "The isolated pawn is found in the games that have it, and only there");
    c.trainFormation(true, true);
    check(c.state()["training"].toBool(), "The moves of a model game are guessed");
    c.finishTraining();
    c.trainFormation(false, false);
    check(c.state()["playing"].toBool(), "The structure is played against the engine");
    c.stopPlaying();
}

void forecast(Controller &c) {
    const QVariantList games{QVariantMap{{"elo", 2200}, {"score", 1.}}, QVariantMap{{"elo", 2000}, {"score", .5}}};
    const auto result = c.ratingForecast({{"elo", 2000}, {"k", 20}}, games);
    check(result["change"].toDouble() > 14 && result["change"].toDouble() < 16, "The calculator gives the Elo change");
}

// On note ses doutes, puis le bilan répond : la gaffe marquée est « vue », l'autre non.
void ownAnalysis(Controller &c) {
    c.newGame();
    for (const char *uci : {"e2e4", "e7e5", "f1c4", "b8c6", "d1h5", "g8f6", "h5f7"})
        c.move(uci);
    auto line = c.ownLine();
    check(line.size() == 8, "The whole game is offered to annotate");
    c.navigate(line[6].toMap()["node"].toInt());
    c.setNag(4);
    c.setComment("Je ne voyais plus f7.");
    c.analyseGame(300, true, 8);
    check(until([&] { return !c.reviewState()["running"].toBool(); }, 60000), "The review follows");
    const auto rows = c.ownAnalysis(false);
    check(std::ranges::any_of(rows, [](const QVariant &row) {
              return row.toMap()["verdict"] == "seen" || row.toMap()["verdict"] == "worry";
          }), "The engine answers the player's own mark");
}

// L'incrustation répond à cet ordinateur, et à lui seul.
QByteArray fetch(const QString &base, const QByteArray &path, const QByteArray &host = {}) {
    const QUrl url(base);
    QTcpSocket socket;
    socket.connectToHost("127.0.0.1", quint16(url.port()));
    QByteArray answer;
    QObject::connect(&socket, &QTcpSocket::readyRead, &socket, [&] { answer += socket.readAll(); });
    check(until([&] { return socket.state() == QAbstractSocket::ConnectedState; }), "The overlay page answers");
    socket.write("GET " + path + " HTTP/1.1\r\nHost: " + (host.isEmpty() ? "127.0.0.1:" + QByteArray::number(url.port()) : host) + "\r\n\r\n");
    until([&] { return socket.state() == QAbstractSocket::UnconnectedState; });
    return answer + socket.readAll();
}
void overlay(Controller &c) {
    c.newGame();
    c.move("e2e4");
    c.setOverlay(true);
    const auto url = c.overlayUrl();
    check(url.startsWith("http://127.0.0.1:"), "The overlay stays on this computer");
    const auto state = fetch(url, "/state");
    check(state.contains("200 OK") && state.contains("\"last\":\"e2e4\""), "It gives the position shown");
    check(fetch(url, "/").contains("<main>") && fetch(url, "/piece/wK.svg").contains("<svg"), "The page and its pieces are served");
    check(fetch(url, "/piece/../../main.svg").contains("404") && fetch(url, "/state", "exemple.org").contains("403"),
          "Neither another file nor another host gets through");
    c.setOverlay(false);
    check(c.overlayUrl().isEmpty(), "And it stops");
}

void sheet(Controller &c) {
    const auto read = c.decodeSheet("1. e4 c5 2. Cf3 d6 3. d4 cxd4");
    check(read["moves"].toList().size() == 6 && read["moves"].toList()[2].toMap()["san"] == "Nf3", "A French sheet is read");
    c.openSheet({"e4", "c5", "Nf3"}, {{"White", "Marie"}, {"Result", "1-0"}});
    check(c.ownLine().size() == 4 && c.state()["whiteName"] == "Marie", "And opened as a game");
}

void club(Controller &c, const QString &folder) {
    check(c.createClubTournament("Été & Échecs", "robin", 0, "Anna 1800\nBéla 1700\nCarl 1600").isEmpty(), "A club tournament starts");
    const auto pairing = c.clubTournaments()[0].toMap()["pairings"].toList()[0].toList();
    int board = 0;
    while (pairing[board].toMap()["black"].toInt() < 0)
        ++board;
    c.playClubGame(0, 0, board);
    for (const char *uci : {"f2f3", "e7e5", "g2g4", "d8h4"})
        c.move(uci);
    c.setTags({{"Result", "0-1"}});
    c.saveGame();
    QDir().mkpath(folder + "/site");
    c.exportClubSite(0, QUrl::fromLocalFile(folder + "/site").toString());
    QFile home(folder + "/site/ete-echecs/index.html");
    check(home.open(QIODevice::ReadOnly), "The site has its own folder");
    const auto html = QString::fromUtf8(home.readAll());
    check(html.contains("Été &amp; Échecs") && html.contains("0-1") && html.contains("href=\"partie-1-"),
          "Standings, results and the recorded game are on the page");
    check(QFile::exists(folder + QString("/site/ete-echecs/partie-1-%1.html").arg(board + 1)) &&
              QFile::exists(folder + "/site/ete-echecs/parties.pgn"),
          "The game page and the PGN follow");
}

void simul(Controller &c, const QString &engine) {
    auto *simul = qobject_cast<t64::Simul *>(c.simul());
    check(c.startSimul({"Un", "Deux", "Trois"}, 2, false, 0).isEmpty() && simul->boards().size() == 3, "A club simul has its boards");
    check(simul->play(0, "e2e4") && simul->play(0, "e7e5") && !simul->play(0, "e2e5"), "Both sides are written down, legal moves only");
    simul->setResult(0, "1-0");
    simul->setResult(1, "1-0"); // le simultanéiste y a les Noirs
    check(simul->score()["points"].toDouble() == 1 && simul->nextBoard(0) == 2, "The score counts from the master's side");
    c.saveSimul();
    simul->stop();
    if (engine.isEmpty())
        return;
    check(c.startSimul({"A", "B"}, 2, true, 1500).isEmpty(), "A simul against the engine starts");
    check(until([&] { return simul->boards()[1].toMap()["waiting"].toBool(); }), "The engine opens where it has White");
    check(simul->play(0, "d2d4") && until([&] { return simul->boards()[0].toMap()["waiting"].toBool(); }), "And answers elsewhere");
    simul->stop();
}

void novelties(Controller &c) {
    QSignalSpy done(&c, &Controller::noveltiesChanged);
    c.requestNovelties(2000, 1000);
    check(until([&] { return !c.novelties()["running"].toBool(); }) && !c.novelties().contains("error"), "The novelty review ends");
}

void windows(Controller &c, const QString &data) {
    QStringList warnings;
    QQmlApplicationEngine view;
    QObject::connect(&view, &QQmlEngine::warnings, &view, [&](const QList<QQmlError> &found) {
        for (const auto &each : found)
            warnings << each.toString();
    });
    view.rootContext()->setContextProperty("controller", &c);
    view.load(QUrl("qrc:/ui/Main.qml"));
    check(!view.rootObjects().isEmpty(), "The window opens");
    auto *window = qobject_cast<QQuickWindow *>(view.rootObjects().first());
    window->resize(1280, 860);
    if (const auto style = qEnvironmentVariable("T64_STYLE"); !style.isEmpty()) // pour comparer les habillages
        c.setPreference("interfaceStyle", style);
    if (qEnvironmentVariableIsSet("T64_DARK"))
        c.setPreference("lightTheme", false);
    const auto folder = qEnvironmentVariable("T64_SHOTS");
    const auto shot = [&](const QString &name) {
        QTest::qWait(folder.isEmpty() ? 40 : 700);
        if (!folder.isEmpty())
            window->grabWindow().save(folder + "/entrainement-" + name + ".png");
    };
    const auto open = [&](const char *name) {
        QVariant opened;
        QMetaObject::invokeMethod(window, "openDialog", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, name));
        auto *dialog = window->findChild<QObject *>(name);
        check(dialog && dialog->property("visible").toBool(), name);
        return dialog;
    };
    for (const char *name : {"formationsDialog", "eloCalculator", "ownAnalysis", "simulDialog", "leagueDialog", "overlayDialog", "noveltiesDialog", "sheetDialog", "portableDialog", "seriesDialog", "recordsDialog"}) {
        auto *dialog = open(name);
        QTest::qWait(600);
        shot(name);
        QMetaObject::invokeMethod(dialog, "close");
    }
    auto *endgames = open("endgamesDialog");
    {
        auto *bilan = open("seriesDialog");
        QMetaObject::invokeMethod(bilan, "showReport");
        shot("serie-bilan");
        QMetaObject::invokeMethod(bilan, "showChallenge");
        shot("serie-defi");
        QMetaObject::invokeMethod(bilan, "close");
    }
    for (const int tab : {0, 1, 3}) {
        QMetaObject::invokeMethod(endgames, "openAt", Q_ARG(QVariant, tab));
        shot("positions" + QString::number(tab));
    }
    QMetaObject::invokeMethod(endgames, "close");
    auto *mind = open("mindDialog");
    for (const char *page : {"MindJudge.qml", "MindCalm.qml", "MindThreat.qml", "MindBlunder.qml"}) {
        QMetaObject::invokeMethod(mind, "openMode", Q_ARG(QVariant, page));
        QTest::qWait(folder.isEmpty() ? 1500 : 4000);
        shot(page);
    }
    {
        // Les portraits : l'image choisie passe avant tout, l'index livré ne télécharge rien de lui-même.
        const auto kept = c.state()["tags"].toMap();
        c.setTags({{"White", "Carlsen,M"}, {"Black", "Dupont, Jean"}, {"WhiteElo", "2841"}});
        check(c.portraits()["white"].toMap()["findable"].toBool() && !c.portraits()["white"].toMap()["searching"].toBool() &&
                  !c.portraits()["black"].toMap()["findable"].toBool(),
              "A known player has a free photo, not fetched without consent");
        QImage face(600, 800, QImage::Format_RGB32);
        face.fill(QColor("#7a5c3e"));
        const auto file = QDir::tempPath() + "/portrait-essai.png";
        face.save(file);
        c.setPlayerPhoto("Dupont, Jean", QUrl::fromLocalFile(file).toString());
        const auto photo = c.portraits()["black"].toMap()["photo"].toString();
        check(QImage(photo).height() == 256 && c.portrait("dupont, jean")["own"].toBool(), "A player gets the chosen face");
        QMetaObject::invokeMethod(mind, "close");
        window->setProperty("page", 2);
        QQuickItem *portrait = nullptr;
        check(until([&] {
                  portrait = window->findChild<QQuickItem *>(c.state()["flipped"].toBool() ? "portraitBottom" : "portraitTop");
                  return portrait && portrait->isVisible();
              }),
              "The faces are shown");
        shot("portraits");
        check(portrait->property("source").toString() == photo,
              "The face stands by the board");
        c.setPlayerPhoto("Dupont, Jean", {});
        check(!QFile::exists(photo) && !c.portraits()["black"].toMap().contains("photo"), "And goes away with its file");
        QFile::remove(file);
        if (qEnvironmentVariableIsSet("T64_NETWORK")) { // à la main : Wikimedia Commons pour de vrai
            c.setPreference("portraitsOnline", true);
            check(until([&] { return c.portraits()["white"].toMap().contains("photo"); }), "The free photo arrives");
            until([&] { return !c.portraits()["white"].toMap()["credit"].toString().isEmpty(); }, 8000);
            qInfo() << c.portraits();
            shot("portraits-ligne");
            c.setPreference("portraitsOnline", false);
        }
        c.setTags(kept);
        QMetaObject::invokeMethod(mind, "open");
    }
    {
        // La menace, sur un problème du lot fourni : la montrer, c'est gagner un point.
        c.installPuzzlePack();
        check(until([&] { return !c.threatQuiz().isEmpty(); }), "The bundled puzzles give threats to find");
        const auto quiz = c.threatQuiz();
        const auto to = quiz["fen"].toString().section(' ', 1, 1);
        QMetaObject::invokeMethod(mind, "openMode", Q_ARG(QVariant, "MindThreat.qml"));
        auto *drill = mind->findChild<QObject *>("mindPage")->property("item").value<QObject *>();
        check(drill && drill->property("ready").toBool() && (to == "w" || to == "b"), "The threat exercise starts by itself");
        shot("menace");
        QMetaObject::invokeMethod(drill, "show", Q_ARG(QVariant, drill->property("answer")));
        check(mind->property("score").toInt() == 1 && mind->property("asked").toInt() == 1, "Showing the threat scores");
        shot("menace-reponse");
        // Le calcul progressif : la bonne ligne se joue sans qu'une pièce bouge.
        const auto page = [&](const char *name) {
            QMetaObject::invokeMethod(mind, "openMode", Q_ARG(QVariant, name));
            return mind->findChild<QObject *>("mindPage")->property("item").value<QObject *>();
        };
        drill = page("MindLadder.qml");
        check(drill && drill->property("ready").toBool(), "A ladder starts by itself");
        shot("calcul");
        for (const auto &step : drill->property("line").toList())
            if (const int at = drill->property("done").toInt(); drill->property("line").toList().value(at) == step)
                QMetaObject::invokeMethod(drill, "play", Q_ARG(QVariant, step.toString().left(4)));
        check(drill->property("found").toBool() && mind->property("score").toInt() == 1, "The whole line found scores once");
        shot("calcul-juste");
        // La pendule pour huit : toutes répondues, le conseil arrive.
        drill = page("MindClock.qml");
        check(drill && drill->property("series").toList().size() >= 5, "Several positions share the clock");
        shot("pendule");
        while (!drill->property("answered").toBool())
            QMetaObject::invokeMethod(drill, "play", Q_ARG(QVariant, "a1a1"));
        check(drill->property("answered").toBool() && !drill->property("advice").toString().isEmpty(), "The clock ends with advice");
        shot("pendule-bilan");
        // Le filet de mat, puis les coups remis dans l'ordre.
        drill = page("MindNet.qml");
        check(drill && drill->property("ready").toBool(), "A mate in one and a half is set");
        QMetaObject::invokeMethod(drill, "play", Q_ARG(QVariant, drill->property("quiz").toMap()["answers"].toStringList().value(0).left(4)));
        check(drill->property("correct").toBool() && mind->property("score").toInt() == 1, "The key scores");
        shot("filet");
        drill = page("MindOrder.qml");
        check(drill && drill->property("ready").toBool(), "A game is shuffled");
        shot("ordre");
        const int moves = int(drill->property("steps").toList().size());
        for (int i = 0; i < moves; ++i)
            QMetaObject::invokeMethod(drill, "place", Q_ARG(QVariant, i));
        check(drill->property("answered").toBool() && drill->property("slips").toInt() == 0, "The moves are back in order");
        shot("ordre-juste");
        page("MindHurry.qml");
        shot("urgence");
        // Une composition : la solution annoncée, jouée, mate bien.
        drill = page("MindComposition.qml");
        check(drill && drill->property("ready").toBool(), "A problem is set");
        shot("composition");
        check(!c.compositionSolution(drill->property("fen").toString(), "#2").isEmpty(), "Each problem has a solution");
        page("MindOnly.qml");
        shot("seul-coup");
        QMetaObject::invokeMethod(mind, "openMode", Q_ARG(QVariant, "MindBlunder.qml"));
        drill = mind->findChild<QObject *>("mindPage")->property("item").value<QObject *>();
        drill->setProperty("quiz", QVariantMap{{"fen", "r1bqk2r/1pppbppp/p1n2n2/4p3/B3P3/5N2/PPPP1PPP/RNBQR1K1 b kq - 5 6"}, {"uci", "b7b5"},
                                               {"san", "b5"}, {"best", "d6"}, {"before", 47}, {"after", 12}, {"blunder", true},
                                               {"white", "A"}, {"black", "Moi"}, {"date", "2026.05.01"}});
        shot("gaffe");
        QMetaObject::invokeMethod(drill, "answer", Q_ARG(QVariant, 1));
        check(mind->property("score").toInt() == 1, "Calling the blunder scores");
        shot("gaffe-reponse");
    }
    QMetaObject::invokeMethod(mind, "close");
    // Les mêmes fenêtres avec quelque chose dedans.
    if (const auto engine = qEnvironmentVariable("T64_STOCKFISH"); !engine.isEmpty()) {
        c.startSimul({"Anna", "Béla", "Carl", "Dora", "Emil", "Fanny"}, 0, false, 0);
        auto *simul = qobject_cast<t64::Simul *>(c.simul());
        for (int i = 0; i < 6; ++i)
            simul->play(i, i % 2 ? "d2d4" : "e2e4");
        auto *dialog = open("simulDialog");
        shot("simul-en-cours");
        QMetaObject::invokeMethod(dialog, "close");
        simul->stop();
    }
    auto *sheets = open("sheetDialog");
    sheets->findChild<QObject *>("sheetText")->setProperty("text", "1. e4 c5 2. Cf3 ?c6 3. Fb5 g6 4. ?? Fg7 5. Tel Cf6 6. e5 Cd5");
    QTest::qWait(500);
    shot("feuille");
    check(sheets->property("sheet").toMap()["moves"].toList().size() == 12, "The sheet window reads the text typed");
    QMetaObject::invokeMethod(sheets, "close");
    window->setProperty("page", 4);
    shot("programme");
    auto *start = window->findChild<QObject *>("startSession");
    check(start && QMetaObject::invokeMethod(start, "clicked"), "The twenty-minute session starts");
    QTest::qWait(400);
    auto *step = window->findChild<QQuickItem *>("sessionStep");
    check(step && step->isVisible(), "Its bar shows the current step");
    shot("seance");
    QMetaObject::invokeMethod(mind, "close");
    // Le profil d'un joueur dont la bibliothèque a les parties, puis sa fiche d'avant-match.
    c.addProfile("Moi");
    const int mine = int(c.profiles().size()) - 1;
    c.setProfileAliases(mine, {"Moi"});
    // Son relevé FIDE : un open classique dont aucune partie n'a été retransmise, et un rapide.
    c.setFideDetails(mine, "1234567", "Moi", 2210, 2150, 0, "", "FRA");
    QDir().mkpath(data + "/entrainement/fide");
    QFile record(data + "/entrainement/fide/1234567.json");
    check(record.open(QIODevice::WriteOnly) &&
              record.write(R"({"sheets":["2024-04-01/0"],"updated":"2027-01-01","events":{"2024-04-01/0":[
              {"id":"1","event":"Open de Foix","place":"Foix FRA","start":"2024.03.01","end":"2024.03.03","speed":0,"elo":2210,"k":20,"games":[
              {"opponent":"Dupont, Anne","elo":2390,"points":1,"white":true,"k":20,"change":14.8,"title":"IM","federation":"FRA"},
              {"opponent":"Leroy, Luc","elo":2250,"points":0.5,"white":false,"k":20,"change":1.2,"title":"","federation":"BEL"}]}],
              "2024-04-01/1":[{"id":"2","event":"Rapide d'Aix","place":"Aix FRA","start":"2024.03.10","end":"2024.03.10","speed":1,"elo":2150,"k":20,"games":[
              {"opponent":"Petit, Jean","elo":2300,"points":0,"k":20,"change":-5.8,"title":"FM","federation":"FRA"}]}]}})") > 0,
          "A FIDE record is there");
    record.close();
    QSignalSpy log(&c, &Controller::tournamentsReady), ratings(&c, &Controller::performancesReady);
    c.requestTournaments(mine);
    c.requestPerformances(mine);
    check(until([&] { return log.size() && ratings.size(); }) && log[0][1].toList().size() == 4 &&
              ratings[0][1].toMap()["unseen"].toInt() == 3 && ratings[0][1].toMap()["speeds"].toList().value(1).toInt() == 1,
          "Rated tournaments without a broadcast game count too");
    window->setProperty("page", 7);
    QTest::qWait(300);
    if (auto *tab = window->findChild<QObject *>("profilePerformancesTab"))
        QMetaObject::invokeMethod(tab, "clicked"), tab->setProperty("checked", true);
    shot("performances");
    c.prepareOpponent("library", "Moi");
    check(until([&] { return c.opponent()["status"] == "ready"; }), "The opponent is prepared");
    QVariant opened;
    QMetaObject::invokeMethod(window, "openDialog", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, "opponentPrep"));
    check(until([&] { return c.opponentPlan().contains("scenarios") && !c.opponentPlan()["loading"].toBool(); }), "His plan opens first");
    shot("plan");
    auto *sheet = window->findChild<QObject *>("matchSheet");
    check(sheet, "The match sheet is there");
    QMetaObject::invokeMethod(sheet, "open");
    shot("fiche");
    const auto html = c.matchSheet(true, 0, "Arriver tôt\n<b>pendule</b>");
    check(html.contains("(2200)") && html.contains("&lt;b&gt;pendule") && html.contains("♜"),
          "The sheet has the rating, the reminders as plain text and diagrams");
    c.exportMatchSheet(QUrl::fromLocalFile(data + "/fiche.pdf").toString(), true, 0, "Arriver tôt");
    check(QFileInfo(data + "/fiche.pdf").size() > 5000, "It is saved as a PDF");
    if (!folder.isEmpty())
        QFile::copy(data + "/fiche.pdf", folder + "/fiche.pdf");
    QMetaObject::invokeMethod(sheet, "close");
    c.setPosition("r1bq1rk1/pp3ppp/2n1pn2/3p4/1b1P4/2NB1N2/PP3PPP/R1BQ1RK1 w - - 0 10", false);
    c.setPreference("showXray", true);
    window->setProperty("page", 2);
    shot("radiographie");
    c.setPreference("showXray", false);
    if (!warnings.isEmpty())
        std::cerr << warnings.join('\n').toStdString() << '\n';
    check(warnings.isEmpty(), "No training window has a QML error");
}
} // namespace

// Les jeux de l'accueil : partie du jour, ouvertures et Elo à deviner, mats types, activité.
void discover(Controller &c) {
    const auto patterns = c.matePatterns();
    bool sound = patterns.size() == 16;
    for (const auto &row : patterns) {
        const auto mate = row.toMap();
        const auto played = c.tryMate(mate["fen"].toString(), mate["move"].toString());
        if (!played["mate"].toBool())
            qWarning() << "pas mat :" << mate["key"] << played;
        sound = sound && played["mate"].toBool();
    }
    check(sound, "Every typical mate is a legal checkmate");
    check(c.tryMate("4k3/8/8/8/8/8/8/R3K3 w - - 0 1", "a1b3").isEmpty(), "An illegal move is refused in the mates");
    bool distinct = true;
    for (int i = 0; i < 60; ++i) {
        const auto quiz = c.openingQuiz();
        auto names = quiz["choices"].toStringList();
        distinct = distinct && names.contains(quiz["name"].toString()) && names.size() == 4 && names.removeDuplicates() == 0;
    }
    check(distinct, "The opening quiz offers four different names, the right one among them");
    const auto quiz = c.eloQuiz();
    check(quiz["elo"].toInt() == 2250 && quiz["fens"].toStringList().size() > 40, "The Elo quiz takes a rated game");
    const auto day = c.gameOfTheDay();
    check(day["id"].toLongLong() > 0 && day == c.gameOfTheDay(), "The game of the day stays the same all day");
    // Un répertoire de départ : la même partie se rejoue à l'identique.
    check(day["fens"].toStringList().size() == day["moves"].toStringList().size(), "Each position knows its move");
    const auto before = c.activity(8);
    check(before["days"].toList().size() > 49 && before["days"].toList().size() <= 56, "Eight weeks end today");
    check(c.milestones().size() == 8, "Every milestone is measured");
    c.newGame();
    c.playComputer(true);
    c.resignGame();
    check(c.activity(8)["total"].toInt() == before["total"].toInt() + 1 && c.activity(8)["streak"].toInt() >= 1,
          "A game played here counts in the day's activity");
    // Les réglages qui n'étaient jamais gardés, et le thème qui se suit tout seul.
    c.setPreference("coordinatesBest", 27);
    check(c.preferences()["coordinatesBest"].toInt() == 27, "The coordinates record is kept");
    for (const auto &row : c.ambiances()) {
        const auto look = row.toMap();
        c.applyAmbiance(look["name"].toString());
        const auto now = c.preferences();
        if (now["boardDark"] != look["dark"] || now["lightTheme"] != look["day"])
            qWarning() << look << now["boardDark"] << now["lightTheme"];
        check(now["boardDark"] == look["dark"] && now["lightTheme"] == look["day"], "An ambience applies whole");
    }
    c.setPreference("themeMode", "evening");
    const int hour = QTime::currentTime().hour();
    check(c.preferences()["lightTheme"].toBool() == (hour >= 7 && hour < 20), "The evening theme follows the hour");
    c.setPreference("lightTheme", true);
    check(c.preferences()["themeMode"].toString() == "manual", "Choosing a theme stops the follow-up");
    c.setPreference("themeMode", "nimporte");
    check(c.preferences()["themeMode"].toString() == "manual", "An unknown theme mode is refused");
    // Un thème se partage par fichier, et un fichier quelconque ne change rien.
    QTemporaryDir folder;
    const auto data = folder.path();
    c.setPreference("accentColor", "#123456");
    c.setPreference("backgroundColor", "#101418");
    c.exportTheme(QUrl::fromLocalFile(data + "/theme.json").toString());
    c.resetAppearance();
    check(c.preferences()["accentColor"] != "#123456", "Appearance is back to default");
    c.importTheme(QUrl::fromLocalFile(data + "/theme.json").toString());
    check(c.preferences()["accentColor"] == "#123456" && c.preferences()["backgroundColor"] == "#101418", "A shared theme is applied");
    {
        QFile other(data + "/autre.json");
        check(other.open(QIODevice::WriteOnly) && other.write("{\"accentColor\":\"red\"}") > 0, "Foreign file");
    }
    c.importTheme(QUrl::fromLocalFile(data + "/autre.json").toString());
    check(c.preferences()["accentColor"] == "#123456", "A foreign file is not a theme");
    // Les liens montrent une position ; un lien inconnu ne touche à rien.
    c.openTarget("trait64://fen/rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR_b_KQkq_-_0_1");
    check(c.state()["fen"] == "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1", "A trait64 link opens a position");
    c.openTarget("trait64://effacer/1");
    check(c.state()["fen"] == "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1", "An unknown link does nothing");
    c.resetAppearance();
    check(c.sanOf("4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1", "e1g1") == "O-O" && c.sanOf("4k3/8/8/8/8/8/8/R3K3 w - - 0 1", "a1b3").isEmpty(),
          "A move is written in notation only when legal");
}

// Contre le moteur : l'indice, l'alerte à la gaffe, le résumé et la revanche.
void playHelp(Controller &c) {
    QSignalSpy hints(&c, &Controller::hintReady), alerts(&c, &Controller::coachWarning), ends(&c, &Controller::gameEnded);
    c.setFen("4k3/8/8/8/8/8/4P3/3QK3 w - - 0 1");
    c.askHint();
    check(until([&] { return hints.size() == 1; }), "A hint is given");
    const auto hint = hints[0][0].toMap();
    check(hint["from"].toString().size() == 2 && !hint["san"].toString().isEmpty(), "The hint names a piece");
    c.setPreference("playCoach", true);
    c.setPreference("playElo", 1400);
    c.setFen("3r2k1/5ppp/8/8/8/8/3Q1PPP/6K1 w - - 0 1");
    c.playComputer(true);
    QTest::qWait(1800);
    c.move("d2d5");
    check(until([&] { return !alerts.isEmpty(); }, 20000), "The coach sees a queen given away");
    c.resignGame();
    if (!until([&] { return ends.size() == 1; }, 5000))
        qWarning() << ends.size() << c.state()["playing"] << c.state()["status"] << c.state()["fen"];
    check(ends.size() == 1, "The end of a game is announced once");
    check(ends[0][0].toMap()["result"].toString() == "0-1" && ends[0][0].toMap()["engine"].toBool(), "The summary knows who lost");
    c.setPreference("playCoach", false);
    c.newGame();
    c.startTimedGame(3, 2, 1, true, "bronstein", 0, 0);
    c.resignGame();
    c.rematch();
    check(c.state()["playing"].toBool() && c.state()["clockRunning"].toBool() && c.state()["flipped"].toBool(),
          "A rematch keeps the clock and swaps the colours");
    check(c.state()["whiteClock"].toString().contains(QRegularExpression("^0?[23]:")), "A rematch keeps the time control");
    c.stopPlaying();
}

// ---- Séries, examen, défi du club, carnet de records ----
static void solve(Controller &c) {
    const auto fen = [&c] { return c.state()["fen"].toString(); };
    if (!fen().contains("K5"))
        return c.move("d1d8");
    // Le mat en deux de la banque, quand il sort au tirage : la réplique vient entre ses deux coups.
    c.move("a1a6");
    until([&] { return fen().contains("/p7/pP6"); }, 3000);
    c.move("b6b7");
}
static void series(Controller &c, const QString &folder) {
    const auto path = folder + "/serie.csv";
    QFile csv(path);
    check(csv.open(QIODevice::WriteOnly), "The bank for the series is written");
    csv.write("PuzzleId,FEN,Moves,Rating,RatingDeviation,Popularity,NbPlays,Themes,GameUrl,OpeningTags\n");
    const char *themes[]{"fork", "endgame", "quietMove", "long"};
    // La même idée, avec d'autres pions : quarante positions différentes.
    for (int i = 0; i < 40; ++i) {
        QString sixth;
        for (int file = 0, mask = i + 1; file < 8; ++file) {
            sixth += file != 3 && (mask & 1) ? "p" : "1"; // la colonne d reste ouverte à la tour
            if (file != 3)
                mask >>= 1;
        }
        csv.write(QString("s%1,r5k1/5ppp/%2/8/8/8/5PPP/3R2K1 b - - 0 1,a8a7 d1d8,%3,75,95,1000,%4 mateIn1,u,\n")
                      .arg(i).arg(sixth).arg(1300 + 10 * i).arg(themes[i % 4]).toUtf8());
    }
    csv.write("m1,k1K5/pp6/1P1b4/8/8/8/8/R7 b - - 0 1,d6b8 a1a6 b7a6 b6b7,1500,75,95,1000,mateIn2,u,\n");
    csv.close();
    c.importPuzzles(path, 100, 0, 0);
    check(until([&] { return !c.busy(); }) && c.puzzles()["total"].toInt() == 41, "The bank is imported");

    QSignalSpy ended(&c, &Controller::seriesEnded);
    c.startSeries({{"kind", "custom"}, {"name", "Fourchettes"}, {"themes", QStringList{"fork"}}, {"min", 1300}, {"max", 1700}, {"count", 3}});
    auto run = c.puzzles()["series"].toMap();
    check(run["active"].toBool() && run["count"].toInt() == 3 && !run.contains("ids"), "A composed series starts without giving its list away");
    const double rating = c.puzzles()["rating"].toDouble();
    solve(c);
    check(c.puzzles()["series"].toMap()["solved"].toInt() == 1 && c.state()["trainingComplete"].toBool(), "A solved puzzle counts");
    c.nextPuzzle();
    c.skipPuzzle();
    check(until([&] { return !c.state()["trainingComplete"].toBool(); }, 3000), "Skipping brings the next position");
    c.notePuzzle("La dernière rangée", "rangée, à revoir");
    check(c.puzzles()["current"].toMap()["own"].toMap()["note"].toString() == "La dernière rangée", "A note stays with its puzzle");
    check(c.puzzleTags().size() == 2, "The tags are listed");
    solve(c);
    check(until([&] { return ended.size() == 1; }, 3000), "The series ends by itself");
    run = c.puzzles()["series"].toMap();
    check(!run["active"].toBool() && run["solved"].toInt() == 2 && run["results"].toList().size() == 3, "The report keeps every answer");
    check(c.puzzles()["rating"].toDouble() == rating, "A series leaves the rating alone");
    check(!c.state()["training"].toBool(), "The board is given back after a series");
    c.startSeries({{"kind", "custom"}, {"tag", "rangée"}, {"count", 5}});
    check(c.puzzles()["series"].toMap()["count"].toInt() == 1, "A tag makes a series");
    c.stopSeries();
    check(ended.size() == 1, "A series left untouched has no report");

    c.startTwins();
    run = c.puzzles()["series"].toMap();
    check(run["kind"].toString() == "twins" && run["count"].toInt() == 10, "The last mistake finds its twins");
    c.stopSeries();

    c.startExam();
    run = c.puzzles()["series"].toMap();
    check(run["kind"].toString() == "exam" && run["count"].toInt() == 20 && run["remaining"].toInt() > 2600, "The exam has twenty positions and its clock");
    c.puzzleHint();
    c.revealCard();
    check(!c.state()["trainingComplete"].toBool(), "No hint and no solution at the exam");
    const auto first = c.puzzles()["current"].toMap()["id"].toLongLong();
    c.move("g1f1");
    check(until([&] { return c.puzzles()["current"].toMap()["id"].toLongLong() != first; }, 3000), "One answer only: the exam moves on");
    solve(c);
    check(until([&] { return c.puzzles()["series"].toMap()["index"].toInt() == 2; }, 3000), "The second answer counts");
    c.stopSeries();
    run = c.puzzles()["series"].toMap();
    check(run["sections"].toList().size() == 4 && run["sections"].toList()[0].toMap()["solved"].toInt() == 1, "The exam marks each part");

    c.saveSeries({{"name", "Ma série"}, {"count", 15}, {"themes", QStringList{"fork"}}});
    c.saveSeries({{"name", "Ma série"}, {"count", 25}});
    check(c.savedSeries().size() == 1 && c.savedSeries()[0].toMap()["count"].toInt() == 25, "A series saved twice replaces itself");
    c.removeSeries("Ma série");
    check(c.savedSeries().isEmpty(), "A saved series can go");

    const auto sheet = QUrl::fromLocalFile(folder + "/defi.t64d").toString();
    QSignalSpy opened(&c, &Controller::challengeOpened);
    c.newChallenge(sheet, "Défi de janvier", 5, 1500);
    check(c.challenge()["puzzles"].toList().size() == 5, "A club challenge is drawn");
    c.playChallenge("Alice");
    for (int i = 0; i < 5; ++i) {
        solve(c);
        if (i < 4)
            c.nextPuzzle();
    }
    check(until([&] { return c.challenge()["results"].toList().size() == 1; }, 3000), "The result joins the challenge");
    check(c.challenge()["results"].toList()[0].toMap()["solved"].toInt() == 5, "Five out of five");
    c.playChallenge("alice");
    check(!c.puzzles()["series"].toMap()["active"].toBool(), "One attempt each");
    c.saveChallenge(sheet);
    c.openHomework(sheet);
    check(opened.size() == 1 && c.challenge()["results"].toList().size() == 1, "The file comes back without doubling its results");

    QFile book(folder + "/livre.pgn");
    check(book.open(QIODevice::WriteOnly), "The exercise book is written");
    book.write("[Event \"1\"]\n[FEN \"6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1\"]\n[SetUp \"1\"]\n\n1. Rd8# *\n\n"
               "[Event \"2\"]\n\n1. e4 e5 *\n\n");
    book.close();
    c.importWoodpecker(QUrl::fromLocalFile(book.fileName()).toString());
    check(c.state()["training"].toBool(), "A book of positions becomes a set to repeat");
    c.finishTraining();

    c.keepPuzzleHistory("{\"date\":1700000000000,\"win\":false,\"puzzle\":{\"id\":\"AbCd1\",\"rating\":1444,\"themes\":[\"fork\"],"
                        "\"fen\":\"6k1/p4ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1\",\"solution\":[\"d1d8\"]}}\nrien\n");
    const auto total = c.puzzles()["total"].toInt();
    c.keepPuzzleHistory("{\"date\":1700000000000,\"win\":false,\"puzzle\":{\"id\":\"AbCd1\",\"rating\":1444,\"themes\":[\"fork\"],"
                        "\"fen\":\"6k1/p4ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1\",\"solution\":[\"d1d8\"]}}\n");
    check(c.puzzles()["total"].toInt() == total, "The Lichess history is not read twice");

    const auto net = c.mateNetQuiz();
    check(net["answers"].toStringList() == QStringList{"a1a6"}, "A mate in one and a half has its key");
    const auto lines = c.mateNet(net["fen"].toString(), "a1a6");
    check(lines.size() >= 5 && std::ranges::all_of(lines, [](const QVariant &l) { return !l.toMap()["mate"].toString().isEmpty(); }), "Every defence is mated");
    const auto hole = c.mateNet(net["fen"].toString(), "a1a5");
    check(std::ranges::any_of(hole, [](const QVariant &l) { return l.toMap()["mate"].toString().isEmpty(); }), "A wrong key leaves a way out");

    c.recordExercise("mind:MindOrder", 2, 4, 40);
    c.recordExercise("mind:MindOrder", 4, 4, 30);
    const auto records = c.exerciseRecords();
    const auto order = std::ranges::find_if(records, [](const QVariant &r) { return r.toMap()["kind"] == "mind:MindOrder"; });
    check(order != records.end() && (*order).toMap()["best"].toInt() == 100 && (*order).toMap()["count"].toInt() == 2, "The records keep the best session");
    check(c.workWeeks(12).size() == 12, "Twelve weeks of work are shown");
}

int trainingChecks(const QString &folder) {
    Controller c(folder + "/entrainement");
    c.setPreference("reviewAfterGame", false);
    library(c, folder);
    forecast(c);
    formations(c);
    discover(c);
    if (const auto engine = qEnvironmentVariable("T64_STOCKFISH"); !engine.isEmpty()) {
        c.setPreference("enginePath", engine);
        miniGames(c);
        playHelp(c);
        drills(c);
        ownAnalysis(c);
    }
    overlay(c);
    sheet(c);
    series(c, folder);
    club(c, folder);
    simul(c, qEnvironmentVariable("T64_STOCKFISH"));
    novelties(c);
    windows(c, folder);
    std::cout << checks << " training checks passed\n";
    return 0;
}

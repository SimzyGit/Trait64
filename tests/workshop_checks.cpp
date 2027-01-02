// SPDX-License-Identifier: AGPL-3.0-or-later
// Répertoires, bases, correspondance, extensions et échiquiers électroniques : des essais qui
// n'ont besoin ni de la grande fenêtre ni les uns des autres.
#include "controller.h"
#include "electronic_board.h"
#include "xfcc.h"
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <iostream>

extern int checks;
void check(bool ok, const char *message);

namespace {
bool until(const std::function<bool()> &ready, int ms = 15000) { return QTest::qWaitFor(ready, ms); }

// Un câble dont on tient l'autre bout.
class Cable final : public QIODevice {
  public:
    Cable() { open(QIODevice::ReadWrite | QIODevice::Unbuffered); }
    void arrive(const std::string &bytes) {
        in_ += QByteArray::fromStdString(bytes);
        emit readyRead();
    }
    static inline QByteArray sent;
    qint64 bytesAvailable() const override { return in_.size() + QIODevice::bytesAvailable(); }
    bool isSequential() const override { return true; }

  protected:
    qint64 readData(char *data, qint64 size) override {
        const auto part = in_.left(size);
        std::copy(part.begin(), part.end(), data);
        in_.remove(0, part.size());
        return part.size();
    }
    qint64 writeData(const char *data, qint64 size) override {
        sent.append(data, size);
        return size;
    }

  private:
    QByteArray in_;
};
std::string dgtBoard(const chess::Board &board) {
    std::string out("\x86\x00\x43", 3);
    for (const char piece : t64::placementOf(board))
        out += char(std::string_view(".PRNBKQprnbkq").find(piece));
    return out;
}

void repertoires(Controller &c) {
    c.newGame();
    for (const char *uci : {"e2e4", "e7e5", "g1f3"})
        c.move(uci);
    c.createRepertoire("Blancs", true);
    check(until([&] { return !c.busy() && !c.repertoires().isEmpty(); }), "The repertoire is created");
    const auto id = c.repertoires()[0].toMap()["id"].toLongLong();
    c.addStudyToRepertoire(id);
    check(until([&] { return !c.busy(); }), "And filled");
    // Le moteur suit le répertoire : contre les Noirs, il joue le coup préparé.
    if (const auto engine = qEnvironmentVariable("T64_STOCKFISH"); !engine.isEmpty()) {
        c.setPreference("enginePath", engine);
        c.setPreference("playRepertoire", id);
        c.newGame();
        c.playComputer(false);
        check(until([&] { return c.state()["node"].toInt() == 1; }) && c.state()["fen"].toString().contains("/4P3/"),
              "The engine opens with the move of the repertoire");
        c.stopPlaying();
        c.setPreference("playRepertoire", 0);
    }
    c.newGame();
    c.scanRepertoire(id, false);
    check(until([&] { return !c.repertoireScan()["running"].toBool(); }) &&
              c.repertoireScan()["error"].toString().isEmpty() && c.repertoireScan()["asked"].toInt() > 0,
          "The library scan ends and says how many positions it read");
    c.startRepertoireTraining(id, true, true);
    check(c.state()["repertoireShuffled"].toBool(), "Shuffled review stays shuffled for the next position");
    c.finishTraining();
    check(!c.state()["training"].toBool(), "And ends");
    c.follow("Carlsen, Magnus");
    c.follow("carlsen, magnus");
    c.follow("pas un pseudo", "lichess");
    check(c.followed().size() == 1, "A player is followed once, and a bad nickname is refused");
    c.unfollow(0);
}

void shelves(Controller &c) {
    c.newGame();
    c.move("e2e4");
    c.move("c7c5");
    c.saveGame();
    const auto marked = c.state();
    c.addBookmark("Sicilienne");
    check(c.bookmarks().size() == 1 && c.bookmarks()[0].toMap()["name"] == "Sicilienne", "A position is bookmarked");
    c.newGame();
    c.openBookmark(c.bookmarks()[0].toMap()["id"].toLongLong());
    check(c.state()["fen"] == marked["fen"] && c.state()["savedId"] == marked["savedId"] && c.state()["node"].toInt() == 2,
          "The bookmark goes back to its game, at its move");
    c.removeBookmark(c.bookmarks()[0].toMap()["id"].toLongLong());
    check(c.bookmarks().isEmpty(), "And can be removed");
    const auto kept = c.stats()["games"];
    c.compactLibrary();
    check(until([&] { return !c.busy(); }) && c.stats()["games"] == kept, "Compacting keeps the games");
    if (const auto bases = c.sources(); !bases.isEmpty()) {
        c.setBaseFolder({bases[0].toMap()["id"]}, " Tournois / 2026 // ");
        check(c.sources()[0].toMap()["folder"] == "Tournois/2026", "A base goes into a cleaned-up folder");
        c.setBaseFolder({bases[0].toMap()["id"]}, "");
        check(c.sources()[0].toMap()["folder"].toString().isEmpty(), "And out of it");
    }
    const QVariantMap clock{{"minutes", 90}, {"increment", 30}, {"mode", "fischer"}, {"periodMoves", 40}, {"periodMinutes", 30}};
    c.saveClock({{"minutes", 3}, {"increment", 2}, {"mode", "n'importe quoi"}});
    c.saveClock(clock);
    c.saveClock(clock);
    check(c.clocks().size() == 2 && c.clocks()[0].toMap() == clock && c.clocks()[1].toMap()["mode"] == "fischer",
          "Time controls are kept once each, the last first");
    c.removeClock(7);
    c.removeClock(0);
    c.removeClock(0);
    check(c.clocks().isEmpty(), "And removed");
}

void transpositions(Controller &c) {
    c.newGame();
    for (const char *uci : {"d2d4", "g8f6", "c2c4"})
        c.move(uci);
    c.navigate(0);
    for (const char *uci : {"c2c4", "g8f6", "d2d4"})
        c.move(uci);
    const auto twins = c.transpositions();
    check(twins.size() == 2 && twins["3"].toMap()["to"] == 6 && twins["6"].toMap()["to"] == 3,
          "Two move orders to one position point at each other");
    c.newGame();
    for (const char *uci : {"g1f3", "g8f6", "f3g1", "f6g8"})
        c.move(uci);
    check(c.transpositions().isEmpty(), "A repetition is not a transposition");
}

void extensions(Controller &c) {
    c.createExtension("Mon essai");
    c.createExtension("mon ESSAI");
    check(c.extensions().size() == 1 && c.extensions()[0].toMap()["usable"].toBool(), "A model extension is created once");
    const auto folder = c.extensionsFolder() + "/" + c.extensions()[0].toMap()["id"].toString();
    const auto run = [&](const QByteArray &script) {
        QFile file(folder + "/main.js");
        check(file.open(QIODevice::WriteOnly) && file.write(script) == script.size(), "The script is written");
        file.close();
        QSignalSpy answered(&c, &Controller::extensionAnswered), spoken(&c, &Controller::message);
        c.runExtension(c.extensions()[0].toMap()["id"].toString());
        check(until([&] { return !c.extensionRunning(); }, 20000), "The extension ends");
        return answered.count() ? answered[0][1].toString() : spoken.count() ? "! " + spoken.last()[0].toString() : QString();
    };
    c.newGame();
    c.move("e2e4");
    check(run("function run(g){return {text:g.moves.length+g.moves[1].san+g.legal.length,comments:{1:'bon coup',99:'non'},"
              "arrows:[{from:'e7',to:'e5'},{from:'z9',to:'e5'}]}}") == "2e420",
          "The script reads the game and answers");
    check(c.state()["comment"].toString().contains("bon coup"), "Its comments join the game");
    c.undo();
    check(!c.state()["comment"].toString().contains("bon coup"), "Undo takes them back");
    {
        QFile about(folder + "/extension.json");
        check(about.open(QIODevice::WriteOnly) && about.write(R"({"name":"Mon essai","games":2})") > 0, "The manifest asks for games");
        about.close();
        QSignalSpy drawn(&c, &Controller::extensionAnswered);
        check(run("function run(g){return {text:''+g.games.length+typeof g.games[0].white,chart:{title:'Elo',kind:'line',"
                  "rows:[{label:'a',value:3},{label:'b',value:-1},{label:'c',value:'x'},{label:'d',value:1/0}]}}}") == "2string",
              "The script reads the games of the list, as many as it asked for");
        const auto chart = drawn.last()[2].toMap();
        check(chart["rows"].toList().size() == 2 && chart["line"].toBool() && chart["low"].toDouble() == -1 && chart["high"].toDouble() == 3,
              "Its chart keeps only real numbers");
    }
    check(run("function run(g){return typeof Qt+typeof XMLHttpRequest+typeof require+typeof console}") ==
              "undefinedundefinedundefinedundefined",
          "The script reaches neither files nor network");
    check(run("function run(g){ throw new Error('panne') }").startsWith("! ") && run("var x = ;").startsWith("! "),
          "Its errors are reported");
    check(run("function run(g){ while(true){} }").startsWith("! "), "An endless script is stopped");
    check(run("function run(g){ const a=[]; while(true) a.push('x'.repeat(4000000)) }").contains("400"),
          "A greedy script is stopped, and the program keeps its memory");
}

void electronicBoards(Controller &c) {
    c.newGame();
    auto cable = std::make_unique<Cable>();
    auto *wire = cable.get();
    Cable::sent.clear();
    c.eboard().attach(std::move(cable), t64::BoardKind::Dgt);
    check(Cable::sent == "\x42\x44" && c.electronicBoard()["connected"].toBool(), "The board is asked for its position");
    chess::Board board;
    wire->arrive(dgtBoard(board));
    check(until([&] { return c.electronicBoard()["same"].toBool(); }), "The starting position is recognised");
    // e2 se vide, puis e4 se remplit : un seul coup, une fois la main partie.
    wire->arrive(std::string("\x8e\x00\x05\x34\x00", 5));
    wire->arrive(std::string("\x8e\x00\x05\x24", 4));
    wire->arrive("\x01");
    check(until([&] { return c.state()["node"].toInt() == 1; }) && c.state()["fen"].toString().contains("/4P3/"),
          "A move on the board is played on screen");
    c.move("e7e5");
    check(c.electronicBoard()["same"].toBool() == false, "A move on screen is waited for on the board");
    wire->arrive(std::string("\x8e\x00\x05\x0c\x00\x8e\x00\x05\x1c\x07", 10));
    check(until([&] { return c.electronicBoard()["same"].toBool(); }) && c.state()["node"].toInt() == 2,
          "Copying it changes nothing on screen");
    // Le plateau tourné : les Noirs du côté de h8.
    c.newGame();
    auto turned = dgtBoard(chess::Board());
    std::reverse(turned.begin() + 3, turned.end());
    wire->arrive(turned);
    check(until([&] { return c.electronicBoard()["same"].toBool(); }) && c.electronicBoard()["turned"].toBool(),
          "A board held the other way round is recognised");
    c.disconnectElectronicBoard();
    check(!c.electronicBoard()["connected"].toBool(), "And let go");
}

void correspondence(Controller &c) {
    // Un faux serveur Xfcc : une partie, au trait, puis l'accusé du coup.
    QTcpServer server;
    check(server.listen(QHostAddress::LocalHost), "The test server listens");
    QList<QByteArray> asked;
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        auto *socket = server.nextPendingConnection();
        auto *seen = new QByteArray;
        QObject::connect(socket, &QObject::destroyed, socket, [seen] { delete seen; });
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&asked, socket, seen] {
            *seen += socket->readAll();
            if (!seen->contains("</soap:Envelope>"))
                return;
            asked << *seen;
            const QByteArray open = "<?xml version=\"1.0\"?><soap:Envelope xmlns:soap=\"http://schemas.xmlsoap.org/soap/envelope/\"><soap:Body>",
                             close = "</soap:Body></soap:Envelope>";
            const auto body = seen->contains("<MakeAMove") ? open + "<MakeAMoveResponse><MakeAMoveResult>Success</MakeAMoveResult></MakeAMoveResponse>" + close
                : open + "<GetMyGamesResponse xmlns=\"x\"><GetMyGamesResult><XfccGame><id>42</id><white>Moi &amp; Cie</white><black>Elle</black>"
                         "<event>WS/M/1</event><myTurn>true</myTurn><hasWhite>true</hasWhite><moves>1. e4 e5</moves><drawOffered>false</drawOffered>"
                         "<result>Ongoing</result><daysPlayer>9</daysPlayer><hoursPlayer>3</hoursPlayer><setup>false</setup></XfccGame></GetMyGamesResult></GetMyGamesResponse>" + close;
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: text/xml\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            socket->disconnectFromHost();
            seen->clear();
        });
    });
    QSignalSpy spoken(&c, &Controller::message);
    c.fetchCorrespondence("http://exemple.org/x", "moi", "secret");
    check(spoken.count() == 1 && asked.isEmpty(), "A password never leaves without encryption");
    const auto address = QString("http://127.0.0.1:%1/Xfcc.asmx").arg(server.serverPort());
    c.fetchCorrespondence(address, "moi", "sec<ret&");
    check(until([&] { return !c.correspondence()["busy"].toBool(); }) && c.correspondence()["games"].toList().size() == 1 &&
              asked[0].contains("sec&lt;ret&amp;") && asked[0].contains("XfccBasic/GetMyGames\""),
          "The games are fetched");
    check(!QSettings().allKeys().join(' ').contains("assword", Qt::CaseInsensitive), "The password is not stored");
    c.openCorrespondence(42);
    check(c.state()["node"].toInt() == 2 && c.state()["tags"].toMap()["White"] == "Moi & Cie" && c.correspondenceMove().isEmpty(),
          "The game opens at its last move, with nothing to send yet");
    c.move("g1f3");
    check(c.correspondenceMove()["san"] == "Nf3" && c.correspondenceMove()["number"] == 2, "The reply is ready");
    c.sendCorrespondence("Bonjour", false);
    check(until([&] { return asked.size() == 3 && !c.correspondence()["busy"].toBool(); }) &&
              asked[1].contains("<gameId>42</gameId>") && asked[1].contains("<movecount>2</movecount>") &&
              asked[1].contains("<myMove>Nf3</myMove>") && asked[1].contains("<resign>false</resign>"),
          "It is sent once, and the list is read again");
    check(!t64::xfcc::games("<html>404</html>") && t64::xfcc::outcome("n'importe quoi").isEmpty(), "Other answers are refused");
}

// Un élément posé par un Loader n'est pas un enfant QObject : on descend l'arbre affiché.
QQuickItem *seen(QQuickItem *root, const QString &name) {
    if (root->objectName() == name)
        return root;
    for (auto *child : root->childItems())
        if (auto *found = seen(child, name))
            return found;
    return nullptr;
}
// Chaque nouvelle fenêtre s'ouvre dans la vraie interface, sans une erreur QML.
void dialogs(Controller &c) {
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
    if (const auto bases = c.sources(); !bases.isEmpty())
        c.setBaseFolder({bases[0].toMap()["id"]}, "Tournois/2026");
    c.saveClock({{"minutes", 90}, {"increment", 30}, {"mode", "fischer"}, {"periodMoves", 40}, {"periodMinutes", 30}});
    c.newGame();
    for (const char *uci : {"d2d4", "g8f6", "c2c4"})
        c.move(uci);
    c.addBookmark("Une position à revoir");
    c.navigate(0);
    for (const char *uci : {"c2c4", "g8f6", "d2d4"})
        c.move(uci);
    const auto folder = qEnvironmentVariable("T64_SHOTS");
    const auto shot = [&](const QString &name) {
        QTest::qWait(folder.isEmpty() ? 40 : 500);
        if (!folder.isEmpty())
            window->grabWindow().save(folder + "/atelier-" + name + ".png");
    };
    for (const int page : {0, 1, 2}) {
        window->setProperty("page", page);
        shot(QString::number(page));
        if (page == 1) {
            const auto *place = window->findChild<QQuickItem *>("libraryPreview")->parentItem();

            const auto beside = [&] { return place->x() + place->width() > place->parentItem()->width() - 2 && place->width() > 200; };
            check(beside(), "The preview stands beside the list, not over it");
            for (const int width : {1000, 1280}) {
                window->resize(width, 860);
                QTest::qWait(60);
            }
            check(beside(), "And still does after a narrow window");
        }
    }
    for (const char *name : {"electronicDialog", "correspondenceDialog", "extensionsDialog", "bookmarksDialog", "followedDialog",
                             "folderDialog", "passwordDialog", "compactDialog", "playDialog", "leagueDialog", "syncDialog", "tryDialog", "positionsDialog", "timelineDialog", "depthDialog", "openingSheetDialog",
                             "askDialog", "interestingDialog"}) {
        QVariant opened;
        QMetaObject::invokeMethod(window, "openDialog", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, name));
        auto *dialog = window->findChild<QObject *>(name);
        check(dialog && dialog->property("visible").toBool(), name);
        shot(name);
        if (name == QLatin1String("extensionsDialog"))
            for (const bool line : {false, true}) {
                QVariantList rows;
                for (int i = 0; i < 9; ++i)
                    rows << QVariantMap{{"label", QString("B%1").arg(20 + 9 * i)}, {"value", line ? 1500 + 40 * i - 70 * (i % 3) : 40 - 6 * i}};
                emit c.extensionAnswered("essai", {}, {{"title", "Parties par ouverture"}, {"line", line}, {"rows", rows}, {"low", line ? 1400 : -8}, {"high", line ? 1780 : 40}});
                shot(line ? "courbe" : "barres");
            }
        QMetaObject::invokeMethod(dialog, "close");
    }
    // Les angles morts d'un répertoire, d'après la bibliothèque.
    auto *manager = window->findChild<QObject *>("repertoiresDialog");
    check(manager && QMetaObject::invokeMethod(manager, "open"), "The repertoire manager opens");
    auto *scan = window->findChild<QObject *>("scanDialog");
    const auto id = c.repertoires()[0].toMap()["id"];
    scan->setProperty("repertoireId", id);
    scan->setProperty("repertoireName", "Blancs");
    QMetaObject::invokeMethod(scan, "open");
    c.scanRepertoire(id.toLongLong(), false);
    check(until([&] { return !c.repertoireScan()["running"].toBool(); }), "The scan ends in its window");
    shot("scan");
    QMetaObject::invokeMethod(scan, "close");
    auto *planner = window->findChild<QObject *>("planDialog");
    planner->setProperty("repertoireId", id);
    QMetaObject::invokeMethod(planner, "open");
    auto *tabs = seen(window->contentItem(), "planTabs");
    for (int i = 0; tabs && i < 4; ++i) {
        tabs->setProperty("currentIndex", i);
        check(until([&] { return planner->property("ready").toBool(); }), "Each part of the plan shows");
        shot("plan" + QString::number(i));
    }
    QMetaObject::invokeMethod(planner, "close");
    QMetaObject::invokeMethod(manager, "close");
    // La difficulté de la position, lue dans les lignes du moteur.
    if (!qEnvironmentVariable("T64_STOCKFISH").isEmpty()) {
        c.newGame();
        window->setProperty("page", 2);
        c.toggleAnalysis();
        auto *difficulty = seen(window->contentItem(), "positionDifficulty");
        check(difficulty && until([&] { return difficulty->isVisible() && !difficulty->property("text").toString().isEmpty(); }),
              "The engine lines tell how many moves are good");
        shot("difficulte");
        c.setPreference("enginePaths", true);
        shot("trajets");
        c.setPreference("enginePaths", false);
        c.toggleAnalysis();
    }
    if (!warnings.isEmpty())
        std::cerr << warnings.join('\n').toStdString() << '\n';
    check(warnings.isEmpty(), "No new window has a QML error");
}

// Ce qui sort du logiciel : une base pour SCID, une pour ChessBase, une vidéo.
void exports(Controller &c, const QString &folder) {
    for (const auto *name : {"envoi.si4", "envoi.cbh"}) {
        c.exportFile(folder + "/" + name, true);
        check(until([&] { return !c.busy(); }), "The export ends");
        const auto stem = folder + "/envoi";
        check(QFileInfo(folder + "/" + name).size() > 0 && QFileInfo(stem + (QString(name).endsWith("si4") ? ".sg4" : ".cbg")).size() > 0,
              "A base for another program has all its files");
    }
    c.newGame();
    for (const char *uci : {"e2e4", "e7e5", "g1f3", "b8c6"})
        c.move(uci);
    c.exportVideo(folder + "/partie.mp4", 20);
    check(until([&] { return !c.busy() && QFileInfo(folder + "/partie.mp4").size() > 10000; }), "The game becomes a video");
    QFile video(folder + "/partie.mp4");
    if (const auto shots = qEnvironmentVariable("T64_SHOTS"); !shots.isEmpty())
        video.copy(shots + "/partie.mp4");
    check(video.open(QIODevice::ReadOnly) && video.read(12).mid(4) == "ftypisom", "And the video is an MP4");
}

// La ligue : dix joueurs, une ronde jouée, et l'adversaire à règle spéciale à côté.
#ifndef Q_OS_WIN
// Une machine chargée : le moteur rend son coup sans avoir eu le temps d'envoyer une suite.
void hurriedEngine(Controller &c, const QString &folder) {
    QFile engine(folder + "/hurried-engine");
    check(engine.open(QIODevice::WriteOnly), "Write the hurried engine");
    engine.write("#!/bin/sh\nwhile IFS= read -r line; do\ncase \"$line\" in\n"
                 "uci) echo uciok;;\nisready) echo readyok;;\ngo*) echo bestmove e7e5;;\n"
                 "quit) exit 0;;\nesac\ndone\n");
    engine.close();
    engine.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    const auto before = c.preferences()["enginePath"];
    c.setPreference("enginePath", engine.fileName());
    c.setPreference("playRule", "tiring");
    c.newGame();
    c.playComputer(true);
    c.move("e2e4");
    check(until([&] { return c.state()["fen"].toString().contains(" w "); }, 5000), "An opponent without any line still plays");
    c.resignGame();
    c.setPreference("playRule", "");
    c.setPreference("enginePath", before);
}

// Deux moteurs : l'un trouve tout égal, l'autre voit trois pions perdus à chaque coup noir.
void twoEngines(const QString &folder) {
    Controller c(folder + "/moteurs");
    const auto make = [&](const QString &name, const QByteArray &white, const QByteArray &first = "b1c3") {
        QFile engine(folder + "/" + name);
        check(engine.open(QIODevice::WriteOnly), "Write an engine");
        engine.write("#!/bin/sh\nmove=b1c3; score=0\nwhile IFS= read -r line; do\ncase \"$line\" in\n"
                     "uci) echo \"id name " + name.toUtf8() + "\"; echo uciok;;\nisready) echo readyok;;\n"
                     "position*) set -- $line; black=0; [ $# -gt 8 ] && [ $(($# % 2)) = 0 ] && black=1; [ $# = 8 ] && [ $4 = b ] && black=1\n"
                     "if [ $black = 1 ]; then move=g8f6; score=0; else move=" + first + "; score=" + white + "; fi;;\n"
                     "go*) echo \"info depth 12 multipv 1 score cp $score nodes 1000 nps 100000 time 10 pv $move\"; echo \"bestmove $move\";;\n"
                     "quit) exit 0;;\nesac\ndone\n");
        engine.close();
        engine.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        return engine.fileName();
    };
    const auto key = [&](const QString &path) {
        for (const auto &row : c.engineChoices())
            if (row.toMap()["path"].toString() == path)
                return row.toMap()["key"].toString();
        return QString();
    };
    const auto before = c.preferences()["enginePath"]; // les réglages sont communs à toutes les bibliothèques
    const auto calm = make("calme", "0"), severe = make("severe", "300");
    c.addEngineFile(severe);
    check(c.renameEngine(key(severe), "Sévère").isEmpty() && key(severe) == "p:Sévère", "An engine is named");
    c.addEngineFile(calm);
    check(key(calm).startsWith("f:") && !c.renameEngine(key(calm), "Sévère").isEmpty(), "Two engines never share a name");
    c.newGame();
    for (const auto *move : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6"})
        c.move(move);
    c.analyseGame(50, false, 12);
    check(until([&] { return !c.reviewState()["running"].toBool() && c.review().size() == 6; }, 20000), "The first engine reviews the game");
    c.askSecondOpinion(key(calm));
    check(until([&] { return !c.reviewState()["running"].toBool(); }, 20000) && c.secondOpinion()["rows"].toList().isEmpty() && c.secondOpinion()["moves"] == 6,
          "An engine agrees with itself");
    c.askSecondOpinion(key(severe));
    check(c.secondOpinion()["running"].toBool() && until([&] { return !c.reviewState()["running"].toBool(); }, 20000), "The second one goes through it again");
    const auto opinion = c.secondOpinion();
    check(opinion["rows"].toList().size() == 6 && opinion["rows"].toList()[1].toMap()["move"].toString().startsWith("1… "),
          "The moves they judge differently are listed");
    check(c.review().size() == 6 && c.review()[1].toMap()["loss"].toDouble() < 1, "The first review stays");
    c.setPreference("reviewEngine", key(severe));
    c.analyseGame(50, false, 12);
    check(until([&] { return !c.reviewState()["running"].toBool() && c.review()[1].toMap()["loss"].toDouble() >= 250; }, 20000), "The engine chosen for reviews does them");
    // Le témoin, le coup refusé et l'avis selon la profondeur.
    const auto other = make("autre", "300", "d2d4");
    c.addEngineFile(other);
    c.renameEngine(key(other), "Autre");
    c.setPreference("enginePath", calm); // l'ajout l'avait choisi
    c.setPreference("witnessEngine", key(other));
    c.newGame();
    c.toggleAnalysis();
    check(until([&] { return c.witness()["differs"].toBool(); }, 20000) && c.witness()["name"] == "autre", "The witness speaks up when it disagrees");
    check(c.depthTrail().size() == 1 && c.depthTrail()[0].toMap()["depth"].toInt() == 12, "Each depth leaves its opinion");
    c.toggleAnalysis();
    check(c.witness().isEmpty(), "And goes quiet with the analysis");
    c.setPreference("witnessEngine", "");
    c.setPreference("enginePath", severe);
    c.tryMove("e2e5");
    check(c.tried().isEmpty(), "An illegal move is not tried");
    c.tryMove("g2g4");
    check(until([&] { return !c.tried()["running"].toBool(); }, 20000) && c.tried()["loss"].toDouble() > 2 && !c.tried()["why"].toString().isEmpty() &&
              c.tried()["steps"].toList().size() == 2,
          "The move one had in mind gets its answer");
    c.forgetTried();
    c.setPreference("enginePath", calm);
    c.measureEngine(key(calm));
    check(until([&] { return !c.engineSpeed()["running"].toBool(); }, 60000) && c.engineSpeed()["best"].toInt() == 1,
          "An engine that gains nothing from more threads keeps one");
    c.forgetEngine("p:Sévère");
    check(c.preferences()["reviewEngine"].toString().isEmpty(), "A forgotten engine has no role any more");
    c.setPreference("enginePath", before);
}
#endif

// La liste des arènes, servie par cette machine.
void arenas(Controller &c) {
    QTcpServer server;
    check(server.listen(QHostAddress::LocalHost), "A local server");
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&] {
        auto *socket = server.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket] {
            const QByteArray body = R"({"started":[{"id":"abcdefgh","fullName":"Blitz Arena","nbPlayers":12,"minutes":57,"rated":true,
                "clock":{"limit":180,"increment":0},"variant":{"key":"standard"}},
                {"id":"bulletxx","fullName":"Bullet","clock":{"limit":60,"increment":0},"variant":{"key":"standard"}},
                {"id":"atomicxx","fullName":"Atomic","clock":{"limit":180,"increment":0},"variant":{"key":"atomic"}}],"created":[]})";
            socket->readAll();
            socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                          QByteArray::number(body.size()) + "\r\n\r\n" + body);
            socket->disconnectFromHost();
        });
    });
    qputenv("T64_LICHESS", "http://127.0.0.1:" + QByteArray::number(server.serverPort()));
    c.fetchArenas();
    check(until([&] { return !c.arenas()["running"].toBool(); }), "The arenas are read");
    qunsetenv("T64_LICHESS");
    const auto rows = c.arenas()["rows"].toList();
    check(rows.size() == 2 && rows[0].toMap()["clock"] == "3+0" && rows[0].toMap()["playable"].toBool() && !rows[1].toMap()["playable"].toBool(),
          "Variants are left out, and bullet is played on the site");
}

void league(Controller &c) {
    c.leaveLeague();
    check(c.league().isEmpty() && c.leaguePairs().isEmpty(), "No league until one joins");
    c.startLeague(1500);
    check(c.leagueTable().size() == 10 && c.leaguePairs().size() == 5 && c.league()["season"] == 1, "A season has ten players");
    c.nextLeagueSeason();
    check(c.league()["season"] == 1, "A season is played to its end");
    if (qEnvironmentVariable("T64_STOCKFISH").isEmpty())
        return;
    c.newGame();
    c.playLeagueRound(0, 0);
    check(c.state()["playing"].toBool() && c.state()["ruleElo"].toInt() == 0, "The league game starts, without any special rule");
    c.resignGame();
    check(until([&] { return c.league()["round"].toInt() == 1; }), "The round is over once the game is");
    double points = 0;
    for (const auto &row : c.leagueTable())
        points += row.toMap()["points"].toDouble();
    check(points == 5 && c.league()["last"].toList().size() == 5, "Every board of the round has its result");
    c.newGame();
    c.setPreference("playRule", "tiring");
    c.playComputer(true);
    const int fresh = c.state()["ruleElo"].toInt();
    c.move("e2e4");
    check(until([&] { return c.state()["fen"].toString().contains(" w "); }), "The engine answers");
    check(fresh > 0 && c.state()["ruleElo"].toInt() == fresh - 50, "A tiring opponent loses fifty points a move");
    c.resignGame();
    c.setPreference("playRule", "");
}
// Maia-3 : elle joue sans moteur, tient les trois rôles, et dit ce que ferait un humain.
void humanPlay(Controller &c) {
    const auto before = c.preferences()["enginePath"];
    const auto plies = [&] { return c.state()["fen"].toString().section(' ', 5).toInt(); };
    const auto mine = [&] { return c.state()["fen"].toString().contains(" w "); };
    c.setPreference("enginePath", "");
    c.setPreference("humanElo", 1500);
    while (c.tabs().size() > 1)
        c.closeTab(0);
    c.newGame();
    c.lookHuman();
    check(until([&] { return c.human()["fen"] == c.state()["fen"] && !c.human()["curve"].toList().isEmpty(); }),
          "Maia-3 answers for the position shown");
    const auto moves = c.human()["moves"].toList();
    check(moves.size() == 20 && moves[0].toMap()["uci"] == "e2e4" && moves[0].toMap()["share"].toDouble() > .5 &&
              c.human()["elo"].toInt() == 1500 && c.human()["curve"].toList().size() == 11,
          "Every move with its share, at eleven levels");
    c.startMaia("rehearse", true, 1200, 2, false);
    c.lookHuman();
    check(c.human().isEmpty() && c.maiaGame()["left"].toInt() == 2, "Nothing is whispered while playing");
    c.move("e2e4");
    check(until([&] { return mine() && plies() == 2; }), "Maia plays without any engine");
    QSignalSpy ended(&c, &Controller::rehearsalEnded);
    c.move("d2d3");
    check(until([&] { return ended.size() == 1; }) && c.maiaGame().isEmpty() && !c.state()["playing"].toBool(),
          "A rehearsal stops after the moves asked for");
    c.newGame();
    c.startMaia("hand", true, 1500, 1, false);
    check(until([&] { return !c.maiaGame()["piece"].toString().isEmpty(); }), "The brain names a piece");
    // Le premier coup est de pion ou de cavalier : l'autre pièce est refusée.
    const bool pawn = c.maiaGame()["piece"] == Controller::tr("pion");
    const auto start = c.state()["fen"].toString();
    c.move(pawn ? "g1f3" : "e2e4");
    check(c.state()["fen"].toString() == start, "The hand moves only the piece it was told");
    c.move(pawn ? "e2e4" : "g1f3");
    check(c.state()["fen"].toString() != start, "And moves it where it likes");
    c.resignGame();
    c.newGame();
    c.startMaia("brain", true, 1500, 1, false);
    check(c.maiaGame()["pieces"].toList().size() == 2, "Only pawns and knights can start");
    c.move("e2e4");
    check(c.state()["fen"].toString() == start, "The brain does not touch the pieces");
    c.choosePiece("n");
    check(until([&] { return c.state()["fen"].toString() != start; }), "Maia moves the piece chosen");
    c.resignGame();
    c.setPreference("humanElo", 0);
    c.setPreference("enginePath", before);
}
} // namespace

// Un devoir part, se fait et revient : deux bibliothèques, un fichier entre elles.
void homework(const QString &folder) {
    Controller coach(folder + "/entraineur"), pupil(folder + "/eleve");
    check(coach.saveStudent({{"name", ""}}) != "" && coach.saveStudent({{"name", "Zoé"}, {"elo", 1200}}).isEmpty(), "A pupil needs a name");
    const auto id = coach.students()[0].toMap()["id"].toLongLong();
    coach.setPosition("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1", false);
    coach.move("d1d8");
    coach.step(-1);
    auto mate = coach.homeworkPosition();
    check(mate["solution"] == "d1d8", "The study gives the solution");
    mate["text"] = "Mat en un";
    QVariantList items{mate, QVariantMap{{"fen", "8/8/8/8/8/4k3/4p3/4K3 w - - 0 1"}, {"solution", "e1e8"}, {"text", "Et ici ?"}},
                       QVariantMap{{"fen", QString::fromStdString(chess::constants::STARTPOS)}, {"solution", "e2e4 e7e5 g1f3"}}};
    const auto file = folder + "/devoir.t64d", back = folder + "/reponses.t64d";
    check(!coach.giveHomework(id, " ", "", items, file).isEmpty() && !QFile::exists(file), "Homework without a title is refused");
    check(coach.giveHomework(id, "Semaine 1", "2026-12-01", items, file).isEmpty() && QFile::exists(file), "Homework is written to a file");
    QSignalSpy opened(&pupil, &Controller::homeworkOpened), returned(&coach, &Controller::homeworkReturned), spoken(&pupil, &Controller::message);
    pupil.importFile(file);
    check(opened.count() == 1 && pupil.homeworkTodo().size() == 1, "The pupil opens it like any file");
    pupil.openHomework(file);
    check(pupil.homeworkTodo().size() == 1, "Opening it twice does not double it");
    const auto work = pupil.homeworkTodo()[0].toMap();
    const auto list = work["items"].toList();
    check(list.size() == 3 && list[1].toMap()["solution"].toString().isEmpty(), "An impossible solution is dropped");
    const auto fen = list[2].toMap()["fen"].toString(), line = list[2].toMap()["solution"].toString();
    check(pupil.homeworkTargets(fen, "g1").size() == 2, "The pieces show where they go");
    const auto first = pupil.homeworkMove(fen, line, 0, "e2e4");
    check(first["ok"].toBool() && !first["done"].toBool() && first["last"] == "e7e5", "The reply is played at once");
    check(pupil.homeworkMove(first["fen"].toString(), line, 2, "g1f3")["done"].toBool() && !pupil.homeworkMove(fen, line, 0, "d2d4")["ok"].toBool() &&
              pupil.homeworkMove(fen, line, 0, "e2e5").isEmpty(),
          "Right, wrong and illegal moves are told apart");
    const auto uuid = work["uuid"].toString();
    pupil.answerHomework(uuid, 0, {{"done", true}, {"ok", true}, {"moves", "d1d8"}, {"text", "la huitième rangée"}, {"seconds", 12}});
    pupil.answerHomework(uuid, 2, {{"done", true}, {"ok", false}, {"moves", "d2d4"}});
    pupil.saveHomeworkAnswers(uuid, back);
    coach.openHomework(back);
    check(returned.count() == 1 && returned[0][0].toLongLong() == id, "The answers come back to the right pupil");
    const auto answers = coach.studentHomework(id)[0].toMap()["answers"].toMap()["answers"].toList();
    check(answers.size() == 3 && answers[0].toMap()["text"] == "la huitième rangée" && answers[0].toMap()["ok"].toBool() && !answers[1].toMap()["ok"].toBool(),
          "With every answer in its place");
    spoken.clear();
    pupil.openHomework(back);
    check(spoken.count() == 1 && spoken[0][1].toBool(), "Answers to an unknown homework are refused");
    pupil.dropHomework(uuid);
    check(pupil.homeworkTodo().isEmpty(), "Homework can be put away");
}

// Le carnet, les équipes, les versions et la fiche du répertoire.
void notebooks(Controller &c, const QString &folder) {
    check(!c.saveJournalEntry({{"date", "hier"}}).isEmpty() && c.saveJournalEntry(c.journalDraft()).isEmpty() && c.journal().size() == 1,
          "A page of the journal needs a date");
    c.removeJournalEntry(c.journal()[0].toMap()["id"].toLongLong());
    c.saveClubTeam({{"name", "Équipe 1"}, {"players", QVariantList{QVariantMap{{"name", "A"}, {"elo", 1900}}}}, {"matches", QVariantList()}});
    auto team = c.clubSquads()[0].toMap();
    check(!team["id"].toString().isEmpty(), "A team gets a number of its own");
    team["name"] = "Équipe 2";
    c.saveClubTeam(team);
    check(c.clubSquads().size() == 1 && c.clubSquads()[0].toMap()["name"] == "Équipe 2", "It is changed, not doubled");
    c.removeClubTeam(team["id"].toString());
    check(c.clubSquads().isEmpty(), "And removed");

    const auto id = c.repertoires()[0].toMap()["id"].toLongLong();
    const auto sheet = folder + "/fiche.pdf";
    c.exportRepertoireSheet(id, sheet);
    QFile pdf(sheet);
    check(pdf.open(QIODevice::ReadOnly) && pdf.read(5) == "%PDF-", "The repertoire is written on a sheet");
    for (const char *part : {"lines", "orders", "backup", "history"}) {
        c.planRepertoire(id, part);
        check(until([&] { return !c.repertoirePlan()["running"].toBool(); }) && c.repertoirePlan()["part"] == part && !c.repertoirePlan().contains("reason"),
              "Each part of the plan is read");
    }
    check(c.repertoirePlan()["rows"].toList().size() == 1, "The repertoire remembers today's changes");
    c.newGame();
    for (const char *uci : {"e2e4", "c7c5"})
        c.move(uci);
    check(!c.repertoireExit()["inside"].toBool() && c.repertoireExit()["uci"] == "c7c5", "The opponent leaves the preparation");
    c.completeRepertoire();
    check(until([&] { return c.repertoireExit()["inside"].toBool() || c.repertoireExit().isEmpty(); }), "His move joins it in one go");
    c.newGame();
    c.requestStrongLine(1000);
    check(until([&] { return !c.strongLine()["running"].toBool(); }) && c.strongLine().contains("mine"), "The sheet of an opening is read");
    c.addComparedBook(folder + "/absent.bin");
    check(c.bookRows().isEmpty(), "A missing book is not kept");
    while (c.tabs().size() > 1)
        c.closeTab(0);
    c.startRepertoireSprint(id, 60);
    check(c.repertoireSprint()["active"].toBool() && c.state()["training"].toBool(), "The race starts");
    const QDir place(folder + "/atelier");
    const t64::Database library(place.filePath(place.entryList({"*.sqlite*", "*.db"}, QDir::Files).value(0)));
    // Un coup légal que le répertoire ne retient pas.
    const auto wrong = [&] {
        const auto fen = c.state()["fen"].toString();
        QStringList good;
        for (const auto &move : library.repertoireMoves(id, fen))
            good << move.toMap()["uci"].toString();
        const auto board = t64::checkedBoard(fen.toStdString());
        chess::Movelist moves;
        chess::movegen::legalmoves(moves, board);
        const auto before = c.repertoireSprint()["errors"].toInt();
        for (const auto &move : moves)
            if (const auto uci = QString::fromStdString(chess::uci::moveToUci(move)); !good.contains(uci)) {
                c.move(uci);
                break;
            }
        return c.repertoireSprint()["errors"].toInt() == before + 1;
    };
    const auto next = [&] { return until([&] { return c.state()["training"].toBool() && !c.state()["trainingComplete"].toBool(); }); };
    check(wrong() && next() && c.repertoireSprint()["active"].toBool(), "A mistake counts, and the next position comes");
    check(wrong() && next() && wrong() && !c.repertoireSprint()["active"].toBool() && !c.state()["training"].toBool(),
          "Three mistakes end the race");
    c.newGame();
    check(c.moveClock().isEmpty(), "No clock, no time curve");
    check(c.openLichessStudy().isEmpty(), "A game from elsewhere has no Lichess study");
}

int workshopChecks(const QString &folder) {
    Controller c(folder + "/atelier");
    c.setPreference("reviewAfterGame", false);
    transpositions(c);
    shelves(c);
    extensions(c);
    electronicBoards(c);
    correspondence(c);
    repertoires(c);
    notebooks(c, folder);
    exports(c, folder);
    homework(folder);
    league(c);
#ifndef Q_OS_WIN
    hurriedEngine(c, folder);
    twoEngines(folder);
#endif
    arenas(c);
    humanPlay(c);
    dialogs(c);
    std::cout << checks << " workshop checks passed\n";
    return 0;
}

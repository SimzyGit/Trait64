// SPDX-License-Identifier: AGPL-3.0-or-later
// Les adversaires choisis, les reprises comptées, la partie d'équipe, la partie à la voix, le
// blitz à quatre et la partie avec un ami, puis leurs fenêtres, au bureau et au téléphone.
#include "bughouse.h"
#include "controller.h"
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <iostream>

extern int checks;
void check(bool ok, const char *message);

namespace {
bool until(const std::function<bool()> &ready, int ms = 20000) { return QTest::qWaitFor(ready, ms); }
int plies(const Controller &c) {
    const auto fen = c.state()["fen"].toString().split(' ');
    return (fen.value(5).toInt() - 1) * 2 + (fen.value(1) == "b");
}
QVariantMap person(const Controller &c, const QString &key) {
    for (const auto &one : c.rivals()["people"].toList())
        if (one.toMap()["key"] == key)
            return one.toMap();
    return {};
}

void rivals(Controller &c, const QString &folder) {
    const auto all = c.rivals();
    const auto people = all["people"].toList(), ladder = all["ladder"].toList();
    check(people.size() == 20 && ladder.size() == 12 && !all["month"].toMap()["name"].toString().isEmpty(), "Twenty characters, twelve rungs, a rival of the month");
    check(ladder[0].toMap()["open"].toBool() && !ladder[1].toMap()["open"].toBool(), "Only the first rung is open");
    check(person(c, "Hugo")["black"].toStringList().value(0).startsWith("1.e4 e5 2."), "Favourite openings read as moves");

    c.playRival("ladder-3", true, 0, 0);
    check(!c.state()["playing"].toBool(), "A closed rung cannot be played");
    c.playRival("Hugo", true, 0, 0);
    check(c.state()["playing"].toBool() && c.state()["blackName"] == "Hugo", "The chosen character sits down");
    c.move("d2d4");
    check(until([&] { return plies(c) == 2; }) && c.state()["fen"].toString().startsWith("rnbqkbnr/pppp1ppp/8/4p3/3P4"), "Hugo opens with his favourite gambit");
    c.resignGame();
    check(until([&] { return person(c, "Hugo")["losses"].toInt() == 1; }), "The score against a character is kept");
    c.rematch();
    check(c.state()["playing"].toBool() && c.state()["whiteName"] == "Hugo" && until([&] { return plies(c) == 1; }), "The rematch is against the same one, colours reversed");
    c.stopPlaying();
    c.playRival(c.rivals()["month"].toMap()["key"].toString(), false, 5, 0);
    check(c.state()["playing"].toBool() && c.state()["clockRunning"].toBool(), "The rival of the month plays with a clock");
    c.stopPlaying();

    // Une seule reprise, et ce qu'elle a évité.
    c.setPreference("playTakeBacks", 1);
    c.setPreference("playFeedback", true);
    QSignalSpy graded(&c, &Controller::moveGraded);
    c.playRival("Lina", true, 0, 0);
    c.move("f2f3");
    check(until([&] { return !graded.isEmpty(); }), "Every move is graded during the game");
    check(until([&] { return plies(c) == 2; }), "Lina answers");
    c.takeBack();
    check(plies(c) == 0 && c.state()["takeBacksLeft"].toInt() == 0, "One take-back is allowed");
    c.move("e2e4");
    check(until([&] { return plies(c) == 2; }), "The game goes on");
    c.takeBack();
    check(plies(c) == 2, "A second take-back is refused");
    c.resignGame();
    check(until([&] { return !c.savedMoves().isEmpty(); }) && c.savedMoves()[0].toMap()["move"].toString().endsWith("f3"), "What the take-back saved is weighed after the game");
    c.setPreference("playTakeBacks", -1);
    c.setPreference("playFeedback", false);

    // Un joueur de la bibliothèque, puis une de ses parties reprise contre sa force.
    QFile file(folder + "/imitation.pgn");
    check(file.open(QIODevice::WriteOnly), "The games to imitate are written");
    for (int i = 0; i < 3; ++i)
        file.write(QString("[Event \"Club\"]\n[Date \"2024.01.0%1\"]\n[White \"Moi\"]\n[Black \"Duval, Jean\"]\n[WhiteElo \"1500\"]\n[BlackElo \"1710\"]\n"
                           "[Result \"0-1\"]\n\n1. e4 b6 2. d4 Bb7 3. Nc3 e6 4. Nf3 {%1} 0-1\n\n").arg(i + 1).toUtf8());
    file.close();
    c.importFile(QUrl::fromLocalFile(file.fileName()).toString());
    qint64 real = 0;
    check(until([&] {
              for (const auto &row : c.games())
                  if (row.toMap()["black"] == "Duval, Jean")
                      real = row.toMap()["id"].toLongLong();
              return !c.busy() && real > 0;
          }),
          "They are imported");
    c.imitatePlayer("Duval, Jean", true, 0, 0);
    check(c.state()["playing"].toBool(), "A player from the library is imitated");
    c.move("e2e4");
    check(until([&] { return plies(c) == 2; }) && c.studyPgn().contains("b6"), "With that player's own opening");
    c.stopPlaying();
    c.imitatePlayer("Personne", true, 0, 0);
    check(!c.state()["playing"].toBool(), "An unknown player is refused");
    c.loadGame(real);
    for (int i = 0; i < 6; ++i)
        c.step(1);
    c.resumeAgainstRival();
    check(c.state()["playing"].toBool() && c.studyPgn().contains("(1710)"), "A real game goes on against the opponent's rating");
    c.stopPlaying();
}

void team(Controller &c) {
    c.startTeamGame({}, 1200, 5, 0);
    check(!c.state()["playing"].toBool(), "A team game needs a person");
    c.startTeamGame({"Ana", "", "", "Léo"}, 1200, 10, 0);
    check(c.state()["teamTurn"] == "Ana", "Ana begins");
    c.move("e2e4");
    check(until([&] { return plies(c) == 3; }) && c.state()["teamTurn"] == "Léo", "Maia fills the two empty seats");
    c.stopPlaying();
    check(c.state()["teamTurn"].toString().isEmpty(), "The game stops");
}

void voice(Controller &c) {
    c.startVoiceGame(1200, true, 0, 0);
    check(c.state()["playing"].toBool() && c.preferences()["blindfold"].toBool() && c.preferences()["announceMoves"].toBool(), "A voice game hides the pieces and speaks");
    c.playSpoken("e quatre");
    c.resignGame();
    check(until([&] { return !c.preferences()["blindfold"].toBool() && !c.preferences()["announceMoves"].toBool(); }), "The settings come back at the end");
}

void bughouse(Controller &c) {
    auto *game = qobject_cast<t64::Bughouse *>(c.bughouse());
    check(c.startBughouse({true, true, true, true}, 3, 5).isEmpty() && game->state()["active"].toBool(), "Four people sit down");
    const auto play = [&](int table, const char *uci) { check(game->move(table, uci), uci); };
    play(0, "e2e4");
    play(0, "d7d5");
    play(0, "e4d5");
    play(1, "a2a3");
    // Le pion pris par les Blancs de la première table va aux Noirs de la seconde.
    const auto pocket = game->state()["tables"].toList()[1].toMap()["pockets"].toList();
    int held = 0;
    for (const auto &one : pocket)
        held += one.toInt();
    check(held == 1 && !game->targets(1, -1).isEmpty(), "A captured pawn goes to the partner, who may drop it");
    check(!game->move(1, "P@e8"), "Not on the last rank");
    play(1, "P@e5");
    game->stop();
    check(!game->state()["active"].toBool(), "The match stops");
}

// Un relais qui se conduit comme ntfy : un flux par canal, et les messages déjà passés.
struct Relay {
    QTcpServer server;
    QList<QPointer<QTcpSocket>> streams;
    QByteArrayList lines;
    Relay() {
        check(server.listen(QHostAddress::LocalHost), "A local relay");
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            auto *socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                const auto request = socket->property("asked").toByteArray() + socket->readAll();
                socket->setProperty("asked", request);
                const auto split = request.indexOf("\r\n\r\n");
                if (split < 0)
                    return;
                if (request.startsWith("GET")) {
                    socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/x-ndjson\r\nConnection: close\r\n\r\n{\"event\":\"open\"}\n");
                    for (const auto &line : std::as_const(lines))
                        socket->write(line);
                    streams << socket;
                    return;
                }
                const auto body = request.mid(split + 4);
                const auto length = request.mid(request.toLower().indexOf("content-length:") + 15).trimmed().split('\r').first().toInt();
                if (body.size() < length)
                    return;
                const auto line = QJsonDocument(QJsonObject{{"event", "message"}, {"id", QString("m%1").arg(lines.size())},
                                                            {"message", QString::fromLatin1(body)}}).toJson(QJsonDocument::Compact) + '\n';
                lines << line;
                for (const auto &stream : std::as_const(streams))
                    if (stream)
                        stream->write(line);
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: 2\r\n\r\n{}");
                socket->disconnectFromHost();
            });
        });
    }
};

void withFriend(Controller &c) {
    Relay relay;
    const auto address = "http://127.0.0.1:" + QString::number(relay.server.serverPort());
    c.setTogetherRelay(address);
    c.setFriendName("Zoé");
    c.inviteFriend(10, 0, "white");
    auto *host = qobject_cast<t64::FriendGame *>(c.friendGame());
    const auto code = host->state()["code"].toString();
    check(code.size() == 32 && host->state()["phase"] == "waiting", "An invitation is made");
    t64::FriendGame guest;
    guest.setRelay(address);
    check(!guest.join("abc", "Max") && guest.join("trait64:" + code, "Max"), "A friend joins with it");
    check(until([&] { return host->playing() && guest.playing(); }), "The game begins on both sides");
    check(guest.state()["white"].toMap()["name"] == "Zoé" && host->state()["black"].toMap()["name"] == "Max" && !guest.state()["myWhite"].toBool(),
          "Everyone has a name and a colour");
    c.toggleAnalysis();
    check(!c.state()["analysis"].toBool(), "No engine against a friend");
    host->move("e2e4");
    check(until([&] { return guest.state()["myTurn"].toBool(); }), "The move crosses");
    guest.move("a7a4");
    check(guest.state()["moves"].toStringList().size() == 1, "An illegal move stays home");
    guest.move("f7f6");
    check(until([&] { return host->state()["myTurn"].toBool(); }), "And the answer comes back");
    // Le lien tombe : il se refait, et rien n'est perdu.
    for (const auto &stream : std::as_const(relay.streams))
        if (stream)
            stream->abort();
    relay.streams.clear();
    host->move("d2d4");
    check(until([&] { return guest.state()["moves"].toStringList().size() == 3; }), "A dropped connection heals");
    guest.draw(true);
    check(until([&] { return host->state()["drawOffer"].toBool(); }), "A draw is offered");
    host->draw(false);
    guest.move("g7g5");
    check(until([&] { return host->state()["myTurn"].toBool(); }), "And declined");
    check(!host->state()["drawOffer"].toBool(), "A refusal holds, even with the next move");
    host->move("d1h5");
    check(until([&] { return guest.state()["phase"] == "over"; }) && guest.state()["status"] == "mate" && guest.state()["winner"] == "white", "Mate ends it for both");
    c.analyseOnlineGame(true);
    check(c.studyPgn().contains("Qh5#") && host->state()["phase"] == "idle", "The game opens for analysis");
    // Un message forgé sans la clé, ou un gain réclamé sans raison, ne change rien.
    guest.leave();
    c.inviteFriend(0, 0, "black");
    check(guest.join(host->state()["code"].toString(), "Max") && until([&] { return host->playing() && guest.playing(); }), "A game without a clock");
    host->receive("n'importe quoi");
    check(host->playing(), "A forged message is ignored");
    guest.resign();
    check(until([&] { return host->state()["phase"] == "over"; }) && host->state()["winner"] == "black", "Resigning reaches the friend");
    host->leave();
    c.setTogetherRelay({});
}

void windows(Controller &c) {
    const auto folder = qEnvironmentVariable("T64_SHOTS");
    for (const bool phone : {false, true}) {
        QStringList warnings;
        QQmlApplicationEngine view;
        QObject::connect(&view, &QQmlEngine::warnings, &view, [&](const QList<QQmlError> &found) {
            for (const auto &each : found)
                warnings << each.toString();
        });
        view.rootContext()->setContextProperty("controller", &c);
        view.load(QUrl(phone ? "qrc:/ui/MobileMain.qml" : "qrc:/ui/Main.qml"));
        check(!view.rootObjects().isEmpty(), "The window opens");
        auto *window = qobject_cast<QQuickWindow *>(view.rootObjects().first());
        window->resize(phone ? 390 : 1280, phone ? 844 : 860);
        const auto shot = [&](const QString &name) {
            QTest::qWait(folder.isEmpty() ? 60 : 600);
            if (!folder.isEmpty())
                window->grabWindow().save(folder + "/jeu-" + name + (phone ? "-tel" : "") + ".png");
        };
        for (const QString name : {"rivalsDialog", "friendPlay", "bughouseDialog", "variantsDialog", "pathDialog", "learnDialog", "endgamesDialog"}) {
            auto *lazy = window->findChild<QObject *>(phone ? "mobile" + name.left(1).toUpper() + name.mid(1) : name);
            if (phone)
                QMetaObject::invokeMethod(lazy, "open");
            else {
                QVariant opened;
                QMetaObject::invokeMethod(window, "openDialog", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, name));
            }
            QTest::qWait(150);
            shot(name);
            if (name == "rivalsDialog") {
                auto *tabs = window->findChild<QQuickItem *>("rivalTabs");
                check(tabs, "The rivals have their tabs");
                for (int i = 1; i < 6; ++i) {
                    tabs->setProperty("currentIndex", i);
                    shot(name + QString::number(i));
                }
                tabs->setProperty("currentIndex", 0);
                if (auto *card = window->findChild<QQuickItem *>("rivalCard2")) {
                    QMetaObject::invokeMethod(card, "clicked");
                    shot("rivalChosen");
                }
            }
            // Fermer une fenêtre en détruit d'autres : la liste ne garde que des pointeurs surveillés.
            QList<QPointer<QObject>> open;
            for (auto *child : window->findChildren<QObject *>())
                open << child;
            for (const auto &dialog : std::as_const(open))
                if (dialog && dialog->inherits("QQuickPopup") && dialog->property("visible").toBool() && dialog->property("modal").toBool())
                    QMetaObject::invokeMethod(dialog, "close");
            QTest::qWait(60);
        }
        if (!warnings.isEmpty())
            std::cerr << warnings.join('\n').toStdString() << '\n';
        check(warnings.isEmpty(), "No warning from the new windows");
    }
}
} // namespace

int playChecks(const QString &folder) {
    Controller c(folder + "/jeu");
    c.setPreference("reviewAfterGame", false);
    c.setPreference("moveTime", 100);
    QObject::connect(&c, &Controller::message, [](const QString &text) { qWarning().noquote() << text; });
    bughouse(c);
    withFriend(c);
    team(c);
    if (const auto engine = qEnvironmentVariable("T64_STOCKFISH"); !engine.isEmpty()) {
        c.setPreference("enginePath", engine);
        rivals(c, folder);
        voice(c);
    }
    windows(c);
    std::cout << checks << " play checks passed\n";
    return 0;
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Toutes les leçons livrées se lisent dans les trois langues, leurs questions ont une réponse,
// les inscrits d'un tournoi se retrouvent et la roue d'un répertoire se referme.
#include "accessibility.h"
#include "controller.h"
#include "sealed.h"
#include "training.h"
#include <QPointer>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDate>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>
#include <iostream>

void check(bool ok, const char *message);

// L'analyse à plusieurs, contre un relais d'essai tenu ici : il garde ce qu'on lui poste et
// sert le flux ; l'autre joueur est imité avec la clé de l'invitation.
static void togetherChecks(Controller &c) {
    using namespace t64;
    const auto invitation = freshInvitation();
    check(cleanInvitation(invitation.left(4) + "-" + invitation.mid(4).toUpper()) == invitation && cleanInvitation("abc").isEmpty() &&
              cleanInvitation(invitation + "l").isEmpty(),
          "An invitation survives copying");
    const QByteArray secret(5000, 'x');
    auto sealed = seal(secret, invitation);
    check(unseal(sealed, invitation) == secret && !unseal(sealed, freshInvitation()) && !sealed.contains("xxxx"), "Only the invited read it");
    sealed[40] = char(sealed[40] ^ 1);
    check(!unseal(sealed, invitation), "A tampered message is refused");

    QTcpServer relay;
    check(relay.listen(QHostAddress::LocalHost), "A relay for the test");
    QList<QByteArray> posted;
    QTcpSocket *stream = nullptr;
    QObject::connect(&relay, &QTcpServer::newConnection, [&] {
        auto *socket = relay.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
            const auto request = socket->peek(1 << 20);
            const auto head = request.indexOf("\r\n\r\n");
            if (head < 0)
                return;
            if (request.startsWith("GET ")) {
                socket->readAll();
                stream = socket;
                socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/x-ndjson\r\nConnection: close\r\n\r\n{\"event\":\"open\"}\n");
                return;
            }
            const auto lower = request.left(head).toLower();
            const auto length = lower.mid(lower.indexOf("content-length:") + 15).split('\r')[0].trimmed().toInt();
            if (request.size() < head + 4 + length)
                return;
            posted << request.mid(head + 4, length);
            socket->readAll();
            socket->write("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}");
            socket->disconnectFromHost();
        });
    });
    c.setTogetherRelay(QString("http://127.0.0.1:%1").arg(relay.serverPort()));
    c.newGame();
    c.move("e2e4");
    c.startTogether({}, "Zoé");
    const auto code = cleanInvitation(c.together()["code"].toString());
    const auto last = [&] {
        const auto clear = posted.isEmpty() ? std::nullopt : unseal(QByteArray::fromBase64(posted.last()), code);
        return clear ? QJsonDocument::fromJson(qUncompress(*clear)).object() : QJsonObject();
    };
    check(QTest::qWaitFor([&] { return stream && !posted.isEmpty(); }, 8000) && last()["name"].toString() == "Zoé" &&
              last()["at"].toString() == "e2e4",
          "The open study is offered to whoever holds the invitation");
    const auto say = [&](int n, const char *pgn, const char *at, const QString &key) {
        const QJsonObject body{{"id", "autre"}, {"n", n}, {"name", "Ali"}, {"at", at}, {"t", QDateTime::currentMSecsSinceEpoch()}, {"pgn", pgn}};
        const auto packed = seal(qCompress(QJsonDocument(body).toJson()), key).toBase64();
        stream->write("{\"event\":\"message\",\"id\":\"m" + QByteArray::number(n) + "\",\"message\":\"" + packed + "\"}\n");
        stream->flush();
    };
    const auto sent = posted.size();
    say(1, "1. e4 c5 (1... e5) *", "e2e4 c7c5", code);
    const auto fen = [&] { return c.state()["fen"].toString(); };
    check(QTest::qWaitFor([&] { return fen().startsWith("rnbqkbnr/pp1ppppp/8/2p5/4P3"); }, 5000) && c.together()["others"].toStringList() == QStringList{"Ali"},
          "The other's moves and variations arrive");
    QTest::qWait(2300);
    check(posted.size() == sent, "What was received is not sent back");
    say(2, "1. d4 *", "d2d4", freshInvitation());
    say(1, "1. c4 *", "c2c4", code);
    QTest::qWait(200);
    check(fen().contains("2p5/4P3"), "Forged or replayed messages change nothing");
    // Les deux jouent en même temps : rien ne se perd.
    c.move("g1f3");
    say(3, "1. e4 c5 2. Nc3 *", "e2e4 c7c5 b1c3", code);
    check(QTest::qWaitFor([&] { return posted.size() > sent; }, 5000), "The merged study leaves again");
    const auto both = last()["pgn"].toString();
    check(both.contains("Nc3") && both.contains("Nf3") && both.contains("e5"), "Moves played at the same time are merged");
    c.newGame();
    const auto quiet = posted.size();
    c.move("d2d4");
    QTest::qWait(1200);
    check(posted.size() == quiet && !c.together()["here"].toBool(), "Another tab stays private");
    // Une étude trop grande pour un message : en morceaux, puis seulement ce qui change.
    c.stopTogether();
    QString noise, pgn = "1. e4 {";
    for (quint32 i = 0, seed = 7; i < 9000; ++i)
        noise += QChar('a' + int((seed = seed * 1103515245u + 12345u) >> 16) % 26);
    c.openText(pgn + noise + "} e5 2. Nf3 *");
    const auto parts = posted.size();
    c.startTogether({}, "Zoé");
    const auto room = cleanInvitation(c.together()["code"].toString());
    const auto read = [&](const QByteArray &data) { return QJsonDocument::fromJson(qUncompress(unseal(QByteArray::fromBase64(data), room).value_or(QByteArray()))).object(); };
    check(QTest::qWaitFor([&] { return posted.size() > parts && read(posted.last())["i"].toInt(-1) == read(posted.last())["k"].toInt() - 1; }, 8000),
          "A large study leaves in pieces");
    QByteArray joined;
    for (auto i = parts; i < posted.size(); ++i) {
        check(posted[i].size() <= 4000, "Each piece fits the relay");
        joined += QByteArray::fromBase64(read(posted[i])["d"].toString().toLatin1());
    }
    const auto whole = QJsonDocument::fromJson(qUncompress(joined)).object();
    check(whole["pgn"].toString().contains(noise), "The pieces give the study back");
    const auto before = posted.size();
    c.navigate(3);
    c.move("b8c6");
    check(QTest::qWaitFor([&] { return posted.size() == before + 1; }, 5000) && read(posted.last()).contains("of") && posted.last().size() < 1200,
          "Then only the change travels");
    // L'autre sens : un participant envoie les mêmes morceaux, puis une différence.
    const auto tell = [&](QJsonObject body) {
        body["id"] = "autre";
        const auto packed = seal(qCompress(QJsonDocument(body).toJson()), room).toBase64();
        stream->write("{\"event\":\"message\",\"id\":\"x\",\"message\":\"" + packed + "\"}\n");
        stream->flush();
    };
    auto theirs = whole;
    theirs["id"] = "autre";
    theirs["n"] = 1;
    theirs["pgn"] = whole["pgn"].toString().replace("Nf3", "Nc3");
    const auto packed = qCompress(QJsonDocument(theirs).toJson());
    const int count = int(packed.size() / 2000) + 1;
    for (int i = 0; i < count; ++i)
        tell({{"n", 1}, {"i", i}, {"k", count}, {"d", QString::fromLatin1(packed.mid(i * 2000, 2000).toBase64())}});
    check(QTest::qWaitFor([&] { return c.studyPgn().contains("Nc3"); }, 5000), "A study received in pieces opens");
    const auto text = theirs["pgn"].toString();
    const auto at = text.lastIndexOf("Nc3");
    tell({{"n", 2}, {"name", "Ali"}, {"at", ""}, {"of", QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex().left(16))},
          {"from", at}, {"cut", 3}, {"add", "Bc4"}});
    check(QTest::qWaitFor([&] { return c.studyPgn().contains("Bc4"); }, 5000), "A received change applies");
    const auto asked = posted.size();
    tell({{"n", 3}, {"of", "0123456789abcdef"}, {"from", 0}, {"cut", 0}, {"add", "x"}});
    check(QTest::qWaitFor([&] { return std::any_of(posted.begin() + asked, posted.end(), [&](const auto &p) { return read(p)["ask"].toString() == "autre"; }); }, 5000),
          "A change of an unknown text asks for the whole study");
    c.newGame();
    c.stopTogether();
    check(!c.together()["on"].toBool(), "Sharing stops");
    c.setTogetherRelay({});
}

void lessonChecks(Controller &c) {
    const auto before = c.preferences()["language"];
    int read = 0, all = 0, asked = 0, declared = 0, french = 0;
    QString said;
    const auto listening = QObject::connect(&c, &Controller::message, &c, [&](const QString &text, bool error) {
        if (error)
            said = text;
    });
    for (const auto *language : {"fr", "en", "pt", "de"}) {
        c.setPreference("language", language);
        const auto catalogue = c.lessonCatalogue();
        for (const auto *part : {"games", "endgames"})
            for (const auto &each : catalogue[part].toList()) {
                const auto id = each.toMap()["id"].toString();
                const auto text = c.lessonText(id);
                ++all;
                if (text["title"].toString().isEmpty() || text["intro"].toString().isEmpty() ||
                    text["summary"].toString().isEmpty() || text["source"].toString().isEmpty())
                    std::cerr << language << ' ' << id.toStdString() << " incomplete\n";
                else
                    ++read;
                if (QString(language) == "de")
                    continue;
                c.openLesson(id, false);
                const auto pgn = c.studyPgn();
                const int questions = int(pgn.count("[%tqu"));
                asked += questions;
                declared += text["questions"].toInt();
                if (questions != text["questions"].toInt())
                    std::cerr << language << ' ' << id.toStdString() << ' ' << questions << " questions " << said.toStdString() << "\n";
                if (QString(language) == "fr" && pgn.contains("Annotator") && pgn.contains("\"fr\"") &&
                    !pgn.contains(" the "))
                    ++french;
                c.closeTab(c.state()["activeTab"].toInt());
            }
    }
    QObject::disconnect(listening);
    check(read == all && all >= 4 * 90, "Every lesson has its title, presentation, summary and source");
    check(asked == declared && asked >= 3 * 196, "Every question reaches the game in the three languages");
    check(french >= 50, "The French lessons ask and comment in French");
    c.setPreference("language", "fr");

    // Une leçon menée au bout garde son meilleur score.
    const auto first = c.lessonCatalogue()["games"].toList()[0].toMap()["id"].toString();
    c.openLesson(first, true);
    check(c.state()["training"].toBool(), "A lesson starts with its questions");
    for (int i = 0; i < 40 && !c.state()["trainingComplete"].toBool(); ++i)
        for (int tries = 0; tries < 4; ++tries)
            c.move("0000");
    check(c.lessonCatalogue()["games"].toList()[0].toMap()["score"].toInt() >= 0, "The score of a finished lesson is kept");
    c.finishTraining();
    c.setPreference("language", before);

    QTemporaryDir folder;
    const auto path = folder.filePath("liste.csv");
    QFile list(path);
    check(list.open(QIODevice::WriteOnly), "List written");
    list.write("Open de Trait64;;;;\nNo.;;Nom;FideID;Fed;RtgI;Club/Ville\n1;GM;\"Durand, Zoé\";623450;FRA;2410;Lyon\n"
               "2;;Martin, Ulysse;0;FRA;0;Metz\n");
    list.close();
    c.readEntrants(QUrl::fromLocalFile(path).toString());
    check(QTest::qWaitFor([&] { return !c.entrantList()["running"].toBool(); }, 15000), "The list is read");
    const auto players = c.entrantList()["players"].toList();
    check(c.entrantList()["title"] == "Open de Trait64" && players.size() == 2 &&
              players[0].toMap()["name"] == "Durand, Zoé" && players[0].toMap()["elo"] == 2410 &&
              players[0].toMap()["fideId"] == "623450" && players[1].toMap()["fideId"].toString().isEmpty(),
          "Entrants keep their name, rating and FIDE number");

    // L'échiquier partagé : sans le bon code rien ne répond ; un visiteur propose, puis joue.
    c.newGame();
    togetherChecks(c);
    c.openNearby("ask");
    qputenv("T64_FIDE_TOURNAMENTS", "http://127.0.0.1:9/"); // jamais le vrai serveur
    c.installPuzzlePack();
    check(QTest::qWaitFor([&] { return c.puzzles()["total"].toInt() > 10000; }, 20000), "Ten thousand puzzles come with the software");
    c.startPuzzle("fork", "lichess");
    check(c.puzzles()["active"].toBool(), "They are ready to be solved, theme by theme");
    c.finishTraining();
    if (c.nearby()["on"].toBool()) {
        const QUrl base(c.nearby()["url"].toString());
        const auto ask = [&](const QString &page, bool post = false, const QString &path = {}) {
            QTcpSocket socket;
            socket.connectToHost(base.host(), quint16(base.port()));
            QByteArray answer;
            QObject::connect(&socket, &QTcpSocket::connected, &socket, [&] {
                socket.write((post ? "POST " : "GET ") + (path.isEmpty() ? base.path() : path).toUtf8() + page.toUtf8() + " HTTP/1.1\r\nHost: x\r\n\r\n");
            });
            QObject::connect(&socket, &QTcpSocket::readyRead, &socket, [&] { answer += socket.readAll(); });
            (void)QTest::qWaitFor([&] { return socket.state() == QAbstractSocket::UnconnectedState && !answer.isEmpty(); }, 5000);
            return answer;
        };
        const auto body = [](const QByteArray &answer) {
            return QJsonDocument::fromJson(answer.mid(answer.indexOf("\r\n\r\n") + 4)).object();
        };
        check(ask("", false, "/").startsWith("HTTP/1.1 404") && ask("state", false, "/abc/").startsWith("HTTP/1.1 404"),
              "Without the code of the address nothing answers");
        check(ask("").contains("<title>Trait64</title>") && ask("piece/wK.svg").contains("<svg") &&
                  ask("piece/..%2Fx.svg").startsWith("HTTP/1.1 404"),
              "The page and its pieces are served, and nothing else");
        const QString guest = "id=abcdefgh1234&name=Zo%C3%A9";
        check(body(ask("state?" + guest))["legal"].toArray().size() == 20 &&
                  c.nearby()["guests"].toList().value(0).toMap()["name"] == "Zoé",
              "A guest gives a name and may look for the move");
        ask("move?" + guest + "&uci=e2e5", true);
        check(c.nearby()["guests"].toList()[0].toMap()["move"].toString().isEmpty(), "An illegal answer is ignored");
        ask("move?" + guest + "&uci=g1f3", true);
        check(c.nearby()["guests"].toList()[0].toMap()["move"].toString().endsWith("f3") && c.studyPgn().contains("*") &&
                  !c.studyPgn().contains("Nf3"),
              "The answer reaches the host and does not touch the board");
        c.openNearby("play");
        ask("join?" + guest, true);
        c.startNearbyGame(5, 0, true);
        ask("move?" + guest + "&uci=e2e4", true);
        check(c.state()["fen"].toString().contains(" w "), "The guest cannot play for the host");
        c.move("e2e4");
        c.move("e7e5");
        check(c.state()["fen"].toString().contains(" b "), "Nor the host for the guest");
        const auto state = body(ask("move?" + guest + "&uci=c7c5", true));
        check(c.state()["fen"].toString().contains(" w ") && state["flipped"].toBool() && !state.contains("legal"),
              "The guest's move is played, seen from Black's side");
        ask("resign?" + guest, true);
        check(!c.state()["playing"].toBool() && c.studyPgn().contains("[Result \"1-0\"]"), "The guest may resign");
        // Le duel : les mêmes puzzles des deux côtés, chacun à son rythme.
        c.openNearby("duel");
        ask("join?" + guest, true);
        c.startNearbyDuel(60);
        const auto race = body(ask("state?" + guest));
        check(race["left"].toInt() > 50 && !race["legal"].toArray().isEmpty() && race["race"].toArray().size() == 2 && c.puzzles()["rush"].toMap()["active"].toBool(),
              "A duel starts on both sides");
        const auto fen = race["fen"].toString();
        check(fen == c.state()["fen"].toString(), "With the same position");
        ask("move?" + guest + "&uci=a1a1", true);
        check(body(ask("state?" + guest))["errors"].toInt() == 0, "An illegal move costs nothing");
        for (int i = 0; i < 3; ++i) { // des coups légaux au hasard finissent par se tromper
            const auto now = body(ask("state?" + guest));
            for (const auto &uci : now["legal"].toArray()) {
                const auto after = body(ask("move?" + guest + "&uci=" + uci.toString(), true));
                if (after["errors"].toInt() > now["errors"].toInt() || after["legal"].toArray().isEmpty() || after["fen"] != now["fen"])
                    break;
            }
        }
        const auto standings = c.nearby()["race"].toList();
        check(standings.size() == 2, "The standings follow both players");
        c.stopRush();
        c.finishTraining();
        const auto quiz = c.voiceQuiz(1);
        check(!quiz["spoken"].toString().isEmpty() && quiz["answer"].toString().size() >= 4, "A light position is put into words");
        QSignalSpy drill(&c, &Controller::drillReady);
        c.requestRandomEndgame("KRPvKR;rm", "win", 0);
        check(drill.isEmpty(), "An endgame is named by its pieces only");
        c.closeNearby();
        check(!c.nearby()["on"].toBool(), "Sharing stops");
    }

    // Un mot sur une case : dans le PGN, hors du texte du commentaire, effacé en le vidant.
    c.setPosition("4k3/8/8/8/8/8/8/4K3 w - - 0 1", false);
    c.setSquareText("e4", "avant-poste [fort]");
    c.setSquareText("d5", "trou");
    c.setSquareText("d5", "case faible");
    check(c.state()["squareTexts"].toList().size() == 2 && c.studyPgn().contains("[%txt d5:case faible]") &&
              c.studyPgn().contains("[%txt e4:avant-poste (fort)]") && c.state()["comment"].toString().isEmpty(),
          "Words on squares travel in the PGN");
    c.setSquareText("e4", "");
    check(c.state()["squareTexts"].toList().size() == 1, "An empty word is erased");
    c.clearAnnotations();
    check(c.state()["squareTexts"].toList().isEmpty(), "Clearing the board clears the words");
    c.findRoutes();
    check(QTest::qWaitFor([&] { return !c.routes()["running"].toBool(); }, 10000) && c.routes()["routes"].toList().isEmpty(),
          "No game, no usual journey");

    // Le mode enfant : des étoiles, et le coach avec.
    {
        const bool coach = c.preferences()["playCoach"].toBool();
        QSignalSpy told(&c, &Controller::message);
        c.setPreference("childMode", true);
        check(c.preferences()["playCoach"].toBool(), "Children's mode brings the coach");
        c.giveStars(2);
        check(c.preferences()["childStars"].toInt() == 2 && told.last().first().toString().startsWith("★★☆"), "Stars add up");
        c.setPreference("childMode", false);
        c.setPreference("playCoach", coach);
        c.setPreference("playRule", "trapper");
        check(c.preferences()["playRule"] == "trapper", "An opponent with a style");
        c.setPreference("playRule", "");
    }

    if (qEnvironmentVariableIsSet("T64_STOCKFISH")) {
        c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
        for (auto open = c.tabs().size(); open > 1; --open) // seize au plus : la position serait refusée
            c.closeTab(0);
        c.setPosition("4k3/8/8/8/8/8/8/QQ2K3 w - - 0 1", false);
        c.startPlayouts(6);
        check(QTest::qWaitFor([&] { return !c.playouts()["running"].toBool(); }, 60000) && c.playouts()["white"] == 6 &&
                  !c.playouts()["moves"].toList().isEmpty(),
              "Two queens win every simulated game");
        check(c.playouts()["games"].toList().size() == 6, "Every simulated game is kept");
        c.savePlayouts();
        check(QTest::qWaitFor([&] { return !c.busy(); }, 20000), "Saving the simulated games ends");
        bool shelved = false;
        for (const auto &row : c.sources())
            shelved |= row.toMap()["kind"] == "import" && row.toMap()["games"].toInt() >= 1; // deux parties pareilles n'en font qu'une
        check(shelved, "The simulated games become a base");
        c.openPlayout(2);
        check(c.studyPgn().contains("QQ2K3") && c.state()["canForward"].toBool(), "A simulated game replays");
        c.setPosition("r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5Q2/PPPP1PPP/RNB1K1NR b KQkq - 0 3", false);
        QElapsedTimer clock;
        clock.start();
        check(c.state()["fen"].toString().startsWith("r1bqkbnr/pppp1ppp"), "The position to measure is on the board");
        c.findPractical();
        check(QTest::qWaitFor([&] { return !c.practical()["running"].toBool(); }, 60000) &&
                  c.practical()["moves"].toList().value(0).toMap()["replies"].toInt() > 1,
              "Practical moves are ranked by the replies they leave");
        std::cout << "practical moves: " << clock.elapsed() << " ms\n";
    }
}

// Chaque nouvelle fenêtre s'ouvre remplie, sans avertissement ; avec T64_SHOTS, elle laisse
// aussi son image dans ce dossier.
void newWindows(Controller &c) {
    const auto said = QObject::connect(&c, &Controller::message, [](const QString &text, bool error) {
        if (error)
            std::cerr << text.toStdString() << '\n';
    });
    const auto quiet = qScopeGuard([&] { QObject::disconnect(said); });
    QTemporaryDir folder;
    QFile file(folder.filePath("parties.pgn"));
    check(file.open(QIODevice::WriteOnly), "Games written");
    const auto year = QDate::currentDate().year();
    const QStringList openings{"1. e4 e5 2. Nf3 Nc6 3. Bb5 a6", "1. e4 c5 2. Nf3 d6 3. d4 cxd4", "1. d4 d5 2. c4 e6 3. Nc3 Nf6"};
    for (int i = 0; i < 24; ++i) {
        const auto result = QStringList{"1-0", "1/2-1/2", "0-1"}[i % 5 > 2 ? 0 : i % 3];
        const bool white = i % 2;
        file.write(QString("[Event \"Open\"]\n[Date \"%1.%2.%3\"]\n[White \"%4\"]\n[Black \"%5\"]\n[Result \"%6\"]\n"
                           "[WhiteElo \"%7\"]\n[BlackElo \"%8\"]\n[ECO \"%9\"]\n\n")
                       .arg(year)
                       .arg(1 + i % 12, 2, 10, QChar('0'))
                       .arg(1 + i, 2, 10, QChar('0'))
                       .arg(white ? "Durand, Zoé" : "Martin, Ulysse", white ? "Martin, Ulysse" : "Durand, Zoé", result)
                       .arg(2000 + i)
                       .arg(2030 - i)
                       .arg(QStringList{"C68", "B54", "D35"}[i % 3])
                       .toUtf8());
        file.write((openings[i % 3] + " " + result + "\n\n").toUtf8());
    }
    file.close();
    c.importResumable(QUrl::fromLocalFile(file.fileName()).toString());
    check(QTest::qWaitFor([&] { return !c.busy() && c.stats()["games"].toInt() >= 24; }, 20000), "Games imported");
    c.addProfile("Durand, Zoé");
    const int profile = int(c.profiles().size()) - 1;
    QSignalSpy reviewed(&c, &Controller::yearReviewReady);
    c.requestYearReview(profile, year);
    check(reviewed.wait(10000) && reviewed[0][2].toMap()["games"] == 24, "The year of a profile is found");
    QSignalSpy events(&c, &Controller::tournamentsReady), skills(&c, &Controller::skillsReady);
    c.requestTournaments(profile);
    c.requestTournaments(profile); // demandée pendant la première : elle suit, sans se perdre
    c.requestSkills(profile);
    check(QTest::qWaitFor([&] { return events.size() == 2 && !skills.isEmpty(); }, 10000) &&
              events[0] == events[1] && skills[0][1].toMap()["reason"] == "noReview",
          "The pages of a profile are read aside and always answer");
    c.comparePlayers("Durand, Zoé", "Martin, Ulysse");
    check(QTest::qWaitFor([&] { return !c.duel()["running"].toBool(); }, 10000) &&
              c.duel()["meetings"].toList().size() == 24 && !c.duel()["openings"].toList().isEmpty(),
          "Two players are compared");
    for (int tab = 15; tab > 0; --tab)
        c.closeTab(tab); // seize onglets au plus
    c.newGame();
    QGuiApplication::clipboard()->setText("1. e4 e5 (1... c5 2. Nf3 d6 (2... Nc6 3. d4) 3. d4 cxd4 4. Nxd4 Nf6 5. Nc3 a6 (5... g6) (5... Nc6)) "
               "(1... e6 2. d4 d5 3. Nc3 Nf6 (3... Bb4)) 2. Nf3 Nc6 (2... Nf6 3. Nxe5 d6) 3. Bb5 a6 (3... Nf6 4. O-O Nxe4) "
               "4. Ba4 Nf6 5. O-O Be7 (5... Nxe4 6. d4) *");
    c.pasteClipboard();
    check(QTest::qWaitFor([&] { return !c.busy(); }, 10000), "The library is free again");
    c.createRepertoire("Mes Blancs", true);
    check(QTest::qWaitFor([&] { return !c.busy() && !c.repertoires().isEmpty(); }, 10000), "A repertoire is made");
    const auto book = c.repertoires().first().toMap()["id"];
    check(c.repertoireWheel(book.toLongLong()).size() > 25, "Its wheel is full");
    c.openNearby("ask");

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("controller", &c);
    QStringList warnings;
    QObject::connect(&engine, &QQmlEngine::warnings, [&](const QList<QQmlError> &list) {
        for (const auto &w : list)
            warnings << w.toString();
    });
    engine.loadData("import QtQuick\nimport QtQuick.Controls\nApplicationWindow { id: win; property bool preloadDialogs: false; width: 900; height: 800; visible: true }",
                    QUrl("qrc:/ui/Essai.qml"));
    check(!engine.rootObjects().isEmpty(), "A bare window");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    const auto shots = qEnvironmentVariable("T64_SHOTS");
    const QList<std::pair<QString, QVariantMap>> all{
        {"OpeningWheel", {{"repertoireId", book}, {"repertoireName", "Mes Blancs"}}},
        {"YearReview", {{"profileIndex", profile}, {"playerName", "Durand, Zoé"}}},
        {"ComparePlayers", {}}, {"Nearby", {}}, {"Playouts", {}}, {"Practical", {}}, {"Lessons", {}}, {"Entrants", {}}, {"Puzzles", {}}, {"Upcoming", {}}, {"Together", {}}, {"OnlinePlay", {}}};
    QAccessible::setActive(true);
    QStringList silent;
    for (const int width : {900, 380})
        for (const auto &[name, extra] : all) {
            window->resize(width, 800);
            QQmlComponent component(&engine, QUrl("qrc:/ui/" + name + ".qml"));
            auto properties = extra;
            properties["backend"] = QVariant::fromValue<QObject *>(&c);
            properties["parent"] = QVariant::fromValue(window->contentItem());
            std::unique_ptr<QObject> dialog(component.createWithInitialProperties(properties));
            if (!dialog) {
                std::cerr << component.errorString().toStdString();
                check(false, "A new window opens");
            }
            QMetaObject::invokeMethod(dialog.get(), "open");
            QTest::qWait(shots.isEmpty() ? 60 : 500);
            for (const auto &control : silentControls(window))
                silent << name + ": " + control;
            if (!shots.isEmpty())
                window->grabWindow().save(shots + '/' + name + QString::number(width) + ".png");
        }
    QAccessible::setActive(false);
    silent.removeDuplicates();
    if (!silent.isEmpty())
        std::cerr << silent.join('\n').toStdString() << '\n';
    check(silent.isEmpty(), "A screen reader names every control of the new windows");
    // Une partie sur un faux Lichess : le moteur se tait, un clic joue, le site répond.
    {
        QTcpServer site;
        check(site.listen(QHostAddress::LocalHost), "A stand-in for Lichess");
        QPointer<QTcpSocket> stream;
        const auto state = [](const QByteArray &moves, const QByteArray &rest) {
            return R"({"type":"gameState","moves":")" + moves + R"(","wtime":594000,"btime":571000,"winc":0,"binc":0,)" + rest + "}";
        };
        QObject::connect(&site, &QTcpServer::newConnection, [&] {
            auto *socket = site.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                const auto asked = socket->readAll();
                if (!asked.startsWith("GET ") && !asked.startsWith("POST "))
                    return;
                socket->write("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n");
                if (asked.startsWith("GET /api/board/game/stream/")) {
                    stream = socket;
                    socket->write(R"({"type":"gameFull","rated":false,"createdAt":1796185037532,"white":{"name":"Zoe","rating":1700},"black":{"aiLevel":3},"initialFen":"startpos","clock":{"initial":600000,"increment":0},"state":)" +
                                  state("e2e4 c7c5", R"("status":"started")") + "}\n");
                    return;
                }
                if (asked.contains("/move/"))
                    stream->write(state("e2e4 c7c5 g1f3 d7d6", R"("status":"started")") + "\n");
                socket->write(asked.contains("/challenge/ai") ? R"({"id":"abcd1234","player":"white"})" : R"({"ok":true})");
                socket->disconnectFromHost();
            });
        });
        auto *play = c.lichessPlay();
        play->setBase("http://127.0.0.1:" + QString::number(site.serverPort()));
        play->setAccount("Zoe", "lip_essai123");
        play->playComputer(3, 10, 0, "white");
        check(QTest::qWaitFor([&] { return play->playing(); }, 5000), "The game against the site's computer begins");
        c.toggleAnalysis();
        check(!c.state()["analysis"].toBool(), "No analysis during a game on Lichess");
        for (const int width : {900, 380}) {
            window->resize(width, 800);
            QQmlComponent component(&engine, QUrl("qrc:/ui/OnlinePlay.qml"));
            std::unique_ptr<QObject> dialog(component.createWithInitialProperties(
                {{"backend", QVariant::fromValue<QObject *>(&c)}, {"parent", QVariant::fromValue(window->contentItem())}}));
            check(dialog != nullptr, "The game window opens");
            QMetaObject::invokeMethod(dialog.get(), "open");
            QTest::qWait(400);
            auto *board = dialog->findChild<QQuickItem *>("onlineBoard");
            check(board && board->width() > 200, "The board has room");
            const auto tap = [&](int file, int rank) {
                const double cell = board->width() / 8;
                QTest::mouseClick(window, Qt::LeftButton, {}, board->mapToScene({(file + .5) * cell, (7.5 - rank) * cell}).toPoint());
            };
            if (width == 900) {
                tap(6, 0);
                QTest::qWait(150);
                if (!shots.isEmpty())
                    window->grabWindow().save(shots + "/OnlineGame900.png");
                tap(5, 2);
                check(QTest::qWaitFor([&] { return play->state()["moves"].toStringList().size() == 4; }, 5000), "Two clicks play a move");
            } else if (!shots.isEmpty())
                window->grabWindow().save(shots + "/OnlineGame380.png");
        }
        stream->write(state("e2e4 c7c5 g1f3 d7d6", R"("status":"resign","winner":"white")") + "\n");
        check(QTest::qWaitFor([&] { return play->state()["phase"] == "over"; }, 5000), "The game ends");
        c.analyseOnlineGame();
        check(play->state()["phase"] == "idle" && c.studyPgn().contains("Nf3") && c.studyPgn().contains("1-0"), "The finished game opens for analysis");
    }
    // Les finales, un onglet du profil.
    {
        QSignalSpy read(&c, &Controller::endingsReady);
        QFile extra(folder.filePath("finales.pgn"));
        check(extra.open(QIODevice::WriteOnly), "Endings written");
        for (int i = 0; i < 9; ++i)
            extra.write(QString("[White \"Durand, Zoé\"]\n[Black \"Rival %1\"]\n[Date \"2025.01.0%2\"]\n[WhiteElo \"2000\"]\n[BlackElo \"2050\"]\n"
                                "[Result \"%3\"]\n[SetUp \"1\"]\n[FEN \"%4 w - - 0 1\"]\n\n1. Kd2 Kd7 2. Kd3 Kd6 3. Kd4 Ke6 4. Ke4 Kd6 5. Kd4 %3\n\n")
                            .arg(i).arg(i + 1).arg(i % 3 ? "1-0" : "1/2-1/2",
                                                   QStringList{"4k3/p6p/8/8/8/8/P6P/R3K3", "1n2k3/p6p/8/8/8/8/P6P/4K3", "r3k3/p6p/8/8/8/8/P6P/R3K3"}[i % 3 ? 0 : i / 3])
                            .toUtf8());
        extra.close();
        const int before = c.stats()["games"].toInt();
        c.importResumable(QUrl::fromLocalFile(extra.fileName()).toString());
        check(QTest::qWaitFor([&] { return !c.busy() && c.stats()["games"].toInt() == before + 9; }, 20000), "Endings imported");
        for (const int width : {900, 380}) {
            window->resize(width, 800);
            read.clear();
            QQmlComponent component(&engine, QUrl("qrc:/ui/EndingReport.qml"));
            std::unique_ptr<QObject> page(component.createWithInitialProperties(
                {{"backend", QVariant::fromValue<QObject *>(&c)}, {"parent", QVariant::fromValue(window->contentItem())},
                 {"profileIndex", profile}, {"width", width}, {"height", 800}}));
            check(page && read.wait(20000), "The endings come back");
            check(read.last().at(1).toMap()["rows"].toList().size() == 2, "The endings of a profile are read");
            QTest::qWait(300);
            if (!shots.isEmpty())
                window->grabWindow().save(shots + "/Endings" + QString::number(width) + ".png");
        }
    }
    check(QStringList({"", "tactics", "strategy", "conversion", "defense", "endgame", "openingExit"}).contains(c.weakestSkill()),
          "The day's session asks for the weakest skill");
    // Les structures : pas une fenêtre, un onglet.
    for (const int width : {900, 380}) {
        window->resize(width, 800);
        QQmlComponent component(&engine, QUrl("qrc:/ui/Terrains.qml"));
        QSignalSpy ready(&c, &Controller::terrainsReady);
        std::unique_ptr<QObject> page(component.createWithInitialProperties(
            {{"backend", QVariant::fromValue<QObject *>(&c)}, {"parent", QVariant::fromValue(window->contentItem())},
             {"profileIndex", profile}, {"width", width}, {"height", 800}}));
        if (!page)
            std::cerr << component.errorString().toStdString();
        check(page && ready.wait(20000), "The structures of a profile are read");
        QTest::qWait(300);
        if (!shots.isEmpty())
            window->grabWindow().save(shots + "/Terrains" + QString::number(width) + ".png");
    }
    for (const auto &w : warnings)
        std::cerr << w.toStdString() << '\n';
    check(warnings.isEmpty(), "The new windows open without a warning");
    c.closeNearby();
}

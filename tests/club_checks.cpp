// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qui relie deux appareils ou un club : synchronisation directe, voix, course et quiz, photo
// d'un échiquier, diffusion sur Lichess. Tout se joue sur la machine, sans Internet.
#include "board_photo.h"
#include "broadcast_push.h"
#include "controller.h"
#include "direct_link.h"
#include "direct_sync.h"
#include "sealed.h"
#include "voice_link.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <cmath>
#include <iostream>

void check(bool ok, const char *message);

namespace {
template <typename F> bool until(F &&done, int ms = 10000) { return QTest::qWaitFor(std::forward<F>(done), ms); }

void addresses() {
    using t64::DirectLink;
    const auto code = t64::freshInvitation();
    const auto link = DirectLink::parse("trait64:sync/192.168.1.5:41234/" + code);
    check(link && link.port == 41234 && link.code == code, "A direct link is read");
    for (const auto *wrong : {"8.8.8.8:80/", "192.168.1.5:0/", "192.168.1.5:70000/", "192.168.1.999:80/", "example.org:80/"})
        check(!DirectLink::parse("trait64:sync/" + QString(wrong) + code), "Only a machine of the local network is called");
    check(!DirectLink::parse("trait64:sync/192.168.1.5:41234/court"), "A short code is refused");
    check(!t64::VoiceLink::address("224.0.0.1:5000").second && !t64::VoiceLink::address("10.0.0.2:80").second &&
              !t64::VoiceLink::address("nom.exemple:5000").second && t64::VoiceLink::address("10.0.0.2:5000").second == 5000,
          "Voice packets only go to a machine");
}

// La liaison nue : mauvais chemin, aller, retour, puis plus rien.
void directLink(const QString &folder) {
    const auto write = [](const QString &path, const QByteArray &data) {
        QFile file(path);
        check(file.open(QIODevice::WriteOnly) && file.write(data) == data.size(), "Fixture written");
    };
    const auto read = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const QByteArray there(3'000'000, 'a'), back(2'500'000, 'b');
    write(folder + "/out", there);
    write(folder + "/back", back);
    t64::DirectLink host, guest;
    const auto code = t64::freshInvitation();
    const auto link = host.serve("127.0.0.1", code, folder + "/out", folder + "/in");
    const auto from = t64::DirectLink::parse(link);
    check(from && !link.isEmpty(), "The host opens a door");
    QSignalSpy refused(&guest, &t64::DirectLink::failed), fetched(&guest, &t64::DirectLink::fetched), sent(&guest, &t64::DirectLink::sent),
        received(&host, &t64::DirectLink::received);
    auto stranger = from;
    stranger.code = t64::freshInvitation();
    guest.fetch(stranger, folder + "/stolen");
    check(until([&] { return !refused.isEmpty(); }) && read(folder + "/stolen").isEmpty(), "Another code gets nothing");
    guest.fetch(from, folder + "/got");
    check(until([&] { return !fetched.isEmpty(); }) && read(folder + "/got") == there, "The bundle arrives whole");
    guest.send(folder + "/back");
    check(until([&] { return !sent.isEmpty() && !received.isEmpty(); }) && read(folder + "/in") == back, "And the answer comes back whole");
    guest.send(folder + "/back");
    check(until([&] { return refused.size() == 2; }), "A second answer is refused");
}

void directSync(const QString &folder) {
    if (t64::homeAddress().isEmpty()) {
        std::cout << "Aucun réseau local : synchronisation directe non vérifiée\n";
        return;
    }
    Controller first(folder + "/one"), second(folder + "/two");
    const auto give = [&](Controller &c, const QString &name) {
        QFile study(folder + "/" + name + ".pgn");
        check(study.open(QIODevice::WriteOnly) && study.write("[Event \"" + name.toUtf8() + "\"]\n\n1.e4 e5 *\n") > 0, "Study written");
        study.close();
        c.importLabeled(QUrl::fromLocalFile(study.fileName()).toString(), name, true);
        check(until([&] { return !c.busy(); }, 20000), "Study imported");
    };
    const auto has = [](const Controller &c, const QString &name) {
        const auto all = c.studyCollections();
        return std::ranges::any_of(all, [&](const auto &row) { return row.toMap()["title"] == name; });
    };
    give(first, "Tours");
    give(second, "Cavaliers");
    auto *host = qobject_cast<t64::DirectSync *>(first.directSync()), *guest = qobject_cast<t64::DirectSync *>(second.directSync());
    const auto stage = [](t64::DirectSync *side) { return side->state()["stage"].toString(); };
    guest->join("trait64:sync/8.8.8.8:80/" + t64::freshInvitation());
    check(stage(guest).isEmpty() && !guest->state()["error"].toString().isEmpty(), "A public address is never called");
    host->open();
    check(until([&] { return stage(host) == "waiting"; }), "The first device shows its code");
    const auto link = host->state()["link"].toString();
    check(!host->state()["image"].toString().isEmpty() && t64::DirectSync::isLink(link), "As a QR code and as a link");
    guest->join(link);
    check(until([&] { return stage(host) == "done" && stage(guest) == "done"; }, 30000), "Both devices finish");
    check(has(first, "Cavaliers") && has(first, "Tours") && has(second, "Tours") && has(second, "Cavaliers"), "Each has the other's studies");
    guest->join(link);
    check(until([&] { return !guest->state()["error"].toString().isEmpty(); }, 25000), "The code works only once");
}

void voice() {
    QByteArray tone(3200, 0);
    for (int i = 0; i < 1600; ++i)
        reinterpret_cast<qint16 *>(tone.data())[i] = qint16(9000 * std::sin(i * .17) + 3000 * std::sin(i * .031));
    const auto packed = t64::packVoice(tone), back = t64::unpackVoice(packed);
    check(packed.size() < tone.size() / 3 && back.size() == tone.size(), "A voice block shrinks four times");
    double noise = 0, power = 0;
    for (int i = 0; i < 1600; ++i) {
        const double a = reinterpret_cast<const qint16 *>(tone.constData())[i], b = reinterpret_cast<const qint16 *>(back.constData())[i];
        noise += (a - b) * (a - b);
        power += a * a;
    }
    check(power / noise > 300, "And keeps its sound");
    check(t64::packVoice({}).isEmpty() && t64::unpackVoice("ab").isEmpty() && t64::unpackVoice(QByteArray(9000, 'x')).isEmpty(), "Broken blocks are silent");

    const auto code = t64::freshInvitation();
    t64::VoiceLink one, two, spy;
    QSignalSpy met(&one, &t64::VoiceLink::connected), metToo(&two, &t64::VoiceLink::connected), heard(&two, &t64::VoiceLink::heard),
        overheard(&spy, &t64::VoiceLink::heard), lost(&two, &t64::VoiceLink::lost), strangers(&spy, &t64::VoiceLink::connected);
    check(one.start(code, {}) && two.start(code, {}) && spy.start(t64::freshInvitation(), {}), "Three ports open");
    one.meet(two.addresses() + spy.addresses());
    two.meet(one.addresses());
    spy.meet(one.addresses());
    check(until([&] { return !met.isEmpty() && !metToo.isEmpty(); }), "The two invited meet");
    one.speak(tone);
    check(until([&] { return !heard.isEmpty(); }) && heard[0][0].toByteArray() == back, "One speaks, the other hears");
    QUdpSocket noiseMaker;
    for (const auto &door : two.addresses())
        noiseMaker.writeDatagram(QByteArray(200, 'z'), t64::VoiceLink::address(door).first, t64::VoiceLink::address(door).second);
    QTest::qWait(300);
    check(heard.size() == 1 && overheard.isEmpty() && strangers.isEmpty(), "Without the invitation, nobody enters");
    one.stop();
    check(until([&] { return !lost.isEmpty(); }, 3000), "Hanging up is heard at once");

    // La réponse d'un serveur STUN : l'adresse y est masquée par un nombre fixe.
    const auto request = QByteArray::fromHex("000100002112a442000102030405060708090a0b");
    const auto reply = QByteArray::fromHex("0101000c2112a442000102030405060708090a0b") + QByteArray::fromHex("002000080001a147e112a643");
    const auto [host, port] = t64::VoiceLink::publicAddress(reply, request);
    check(host == QHostAddress("192.0.2.1") && port == 32853, "The public address is read");
    check(!t64::VoiceLink::publicAddress(reply.left(26), request).second && !t64::VoiceLink::publicAddress(reply, QByteArray(20, 1)).second,
          "A cut or foreign answer is ignored");
}

// Un échiquier dessiné, éclairé de biais, puis déformé comme une photo prise de côté.
QImage photograph(const std::string &fen, int turns, QPolygonF *corners) {
    QImage board(800, 800, QImage::Format_RGB32);
    QPainter p(&board);
    p.setRenderHint(QPainter::Antialiasing);
    int square = 0;
    for (const char c : fen.substr(0, fen.find(' '))) {
        if (c == '/')
            continue;
        const int count = c >= '1' && c <= '8' ? c - '0' : 1;
        for (int i = 0; i < count; ++i, ++square) {
            const QRect cell(square % 8 * 100, square / 8 * 100, 100, 100);
            p.fillRect(cell, (square / 8 + square % 8) % 2 ? QColor(120, 82, 52) : QColor(214, 186, 142));
            if (count > 1 || (c >= '1' && c <= '8'))
                continue;
            const bool black = c >= 'a';
            p.setPen(Qt::NoPen);
            p.setBrush(black ? QColor(42, 34, 30) : QColor(238, 226, 200));
            p.drawEllipse(cell.center(), 34, 34);
            p.setBrush(black ? QColor(84, 72, 66) : QColor(190, 172, 140));
            p.drawEllipse(cell.center() - QPoint(6, 8), 15, 15);
        }
    }
    QLinearGradient light(0, 0, 800, 800);
    light.setColorAt(0, QColor(255, 255, 255, 30));
    light.setColorAt(1, QColor(0, 0, 0, 60));
    p.fillRect(board.rect(), light);
    p.end();
    board = board.transformed(QTransform().rotate(90 * turns));
    const QPolygonF seen{{{260, 120}, {930, 90}, {1080, 820}, {110, 790}}}, flat{{{0, 0}, {800, 0}, {800, 800}, {0, 800}}};
    QTransform map;
    check(QTransform::quadToQuad(flat, seen, map), "Perspective");
    QImage photo(1200, 900, QImage::Format_RGB32);
    photo.fill(QColor(96, 104, 92));
    QPainter scene(&photo);
    scene.setRenderHint(QPainter::SmoothPixmapTransform);
    scene.setTransform(map);
    scene.drawImage(0, 0, board);
    for (const auto &corner : seen)
        *corners << QPointF(corner.x() / 1200, corner.y() / 900);
    return photo;
}

void photo(Controller &c, const QString &folder) {
    c.newGame();
    for (const auto *uci : {"e2e4", "c7c5", "g1f3", "d7d6", "d2d4", "c5d4", "f3d4", "g8f6", "b1c3", "a7a6"})
        c.move(uci);
    std::vector<std::string> fens;
    c.navigate(0);
    for (int i = 0; i <= 10; ++i, c.step(1))
        fens.push_back(c.state()["fen"].toString().toStdString());
    for (const auto &[node, turns] : {std::pair(7, 0), std::pair(5, 2), std::pair(10, 1), std::pair(0, 0)}) {
        QPolygonF corners;
        const auto picture = photograph(fens[size_t(node)], turns, &corners);
        const auto found = t64::matchPhoto(t64::squareTones(t64::straightBoard(picture, corners)), fens);
        check(found.candidate == node, "The photographed position is found in the game");
        const auto path = folder + "/photo.png";
        picture.save(path);
        QVariantList points;
        for (const auto &corner : corners)
            points << corner;
        check(c.readBoardPhoto(QUrl::fromLocalFile(path).toString(), points, 0)["node"].toInt() == node, "From the file too");
        std::swap(points[0], points[1]);
        check(c.readBoardPhoto(QUrl::fromLocalFile(path).toString(), points, 0).isEmpty(), "Crossed corners are refused");
    }
    // Hors de la partie : les cases occupées, avec leur couleur.
    QPolygonF corners;
    const auto tones = t64::squareTones(t64::straightBoard(photograph("8/2k2r2/5p2/1P6/3K4/8/6R1/8 w - - 0 1", 1, &corners), corners));
    check(t64::matchPhoto(tones, fens).candidate < 0, "A foreign position is not forced into the game");
    check(t64::guessedOccupancy(tones, 1).startsWith("8/2p2p2/5p2/1P6/3P4/8/6P1/8 "), "Its occupied squares are found, from the right side");
}

void quiz(Controller &c) {
    c.newGame();
    for (const auto *uci : {"e2e4", "e7e5", "g1f3"})
        c.move(uci);
    c.step(-1);
    c.openNearby("quiz");
    if (!c.nearby()["on"].toBool())
        return;
    const QUrl base(c.nearby()["url"].toString());
    const auto ask = [&](const QString &page, bool post = false) {
        QTcpSocket socket;
        socket.connectToHost(base.host(), quint16(base.port()));
        QByteArray answer;
        QObject::connect(&socket, &QTcpSocket::connected, &socket, [&] {
            socket.write((post ? "POST " : "GET ") + base.path().toUtf8() + page.toUtf8() + " HTTP/1.1\r\nHost: x\r\n\r\n");
        });
        QObject::connect(&socket, &QTcpSocket::readyRead, &socket, [&] { answer += socket.readAll(); });
        check(until([&] { return socket.state() == QAbstractSocket::UnconnectedState && !answer.isEmpty(); }), "The host answers");
        return QJsonDocument::fromJson(answer.mid(answer.indexOf("\r\n\r\n") + 4)).object();
    };
    const QString zoe = "id=aaaaaaaa1111&name=Zo%C3%A9", ali = "id=bbbbbbbb2222&name=Ali";
    c.askQuiz(true, 30);
    check(c.nearby()["quiz"].toMap().isEmpty(), "No question without players");
    ask("state?" + zoe);
    check(!ask("state?" + ali).contains("legal"), "Nothing to answer before the question");
    c.askQuiz(true, 30);
    const auto open = ask("state?" + zoe);
    check(open["legal"].toArray().size() > 20 && open["last"].toString().isEmpty() && !open.contains("answer"), "The question is out, not its answer");
    check(!ask("move?" + zoe + "&uci=a1a8", true)["move"].toString().size(), "An illegal answer does not count");
    ask("move?" + zoe + "&uci=g1f3", true);
    check(!ask("move?" + zoe + "&uci=b1c3", true).contains("legal") && c.nearby()["quiz"].toMap()["answered"] == 1, "One answer each");
    const auto closed = ask("move?" + ali + "&uci=f1c4", true);
    const auto info = c.nearby();
    check(closed["answer"].toString().endsWith("f3") && closed["gained"].toInt() == 0 && ask("state?" + zoe)["gained"].toInt() >= 14, "Everyone has answered: the points are given");
    check(info["race"].toList()[0].toMap()["name"] == "Zoé" && info["quiz"].toMap()["moves"].toList().size() == 2, "Standings and answers are shown");
    check(c.state()["fen"].toString().contains("4p3/4P3"), "The host's board did not move");

    // La course sans l'hôte : il anime, les autres courent.
    c.openNearby("duel");
    c.startNearbyDuel(60, false);
    check(c.nearby()["racing"].toBool() && c.nearby()["race"].toList().size() == 2 && !c.puzzles()["rush"].toMap()["active"].toBool(), "A race without the host");
    check(ask("state?" + ali)["legal"].toArray().size() > 0, "The guests have their puzzle");
    c.closeNearby();
}

void broadcast(Controller &c) {
    using t64::BroadcastPush;
    check(BroadcastPush::roundOf("https://lichess.org/broadcast/open-de-trait64/ronde-1/AbCd1234") == "AbCd1234" &&
              BroadcastPush::roundOf("https://lichess.org/broadcast/a/b/AbCd1234/XyZw5678") == "AbCd1234" &&
              BroadcastPush::roundOf("https://exemple.org/broadcast/a/b/AbCd1234").isEmpty(),
          "A round is read in its address");
    QTcpServer site;
    check(site.listen(QHostAddress::LocalHost), "A site for the test");
    QList<QByteArray> requests;
    QByteArray status = "200 OK";
    QObject::connect(&site, &QTcpServer::newConnection, &site, [&] {
        auto *socket = site.nextPendingConnection();
        QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
            const auto all = socket->peek(1 << 20);
            const auto head = all.indexOf("\r\n\r\n");
            const auto lower = all.left(head).toLower();
            if (head < 0 || all.size() < head + 4 + lower.mid(lower.indexOf("content-length:") + 15).split('\r')[0].trimmed().toInt())
                return;
            requests << socket->readAll();
            socket->write("HTTP/1.1 " + status + "\r\nContent-Length: 27\r\nConnection: close\r\n\r\n{\"games\":[{\"tags\":{}}]}    ");
            socket->disconnectFromHost();
        });
    });
    BroadcastPush push(nullptr, QString("http://127.0.0.1:%1").arg(site.serverPort()));
    push.offer("1. e4 *");
    push.start("AbCd1234", "jeton");
    push.offer("1. e4 *");
    push.offer("1. e4 e5 *");
    check(until([&] { return push.state()["sent"].toInt() == 1; }) && requests.size() == 1 && requests[0].startsWith("POST /api/broadcast/round/AbCd1234/push ") &&
              requests[0].toLower().contains("authorization: bearer jeton") && requests[0].endsWith("1. e4 e5 *"),
          "Close moves leave together");
    push.offer("1. e4 e5 *");
    QTest::qWait(1700);
    check(requests.size() == 1, "Nothing new, nothing sent");
    status = "403 Forbidden";
    push.offer("1. e4 e5 2. Nf3 *");
    check(until([&] { return push.state()["error"].toString().contains("study:write"); }), "A refusal is explained");
    push.stop();
    push.offer("1. d4 *");
    QTest::qWait(1700);
    check(requests.size() == 2 && !push.on(), "Stopped is stopped");
    c.startBroadcastPush("n’importe quoi");
    check(!qobject_cast<BroadcastPush *>(c.broadcastPush())->on(), "A wrong address starts nothing");
}

void round(Controller &c) {
    c.setPreference("nextRound", QVariantMap{{"event", "Open"}, {"opponent", "Durand, Zoé"}, {"round", 4}, {"colour", "white"},
                                             {"when", QDateTime::currentDateTime().addSecs(3600).toString(Qt::ISODate)}});
    const auto sheet = c.roundSheet();
    check(sheet["opponent"] == "Durand, Zoé" && sheet["text"].toStringList().value(1).contains("Durand") && sheet["round"] == 4, "The round has its sheet");
    c.setPreference("nextRound", QVariantMap());
}

// Les fenêtres, remplies, en grand et au format d'un téléphone.
void windows(Controller &c, const QString &data) {
    const auto folder = qEnvironmentVariable("T64_SHOTS");
    c.setPreference("welcomed", true);
    c.setPreference("nextRound", QVariantMap{{"event", "Open de Trait64"}, {"opponent", "Morphy"}, {"round", 4}, {"colour", "black"},
                                             {"when", QDateTime::currentDateTime().addDays(1).toString(Qt::ISODate)}});
    c.openNearby("quiz");
    for (const bool phone : {false, true}) {
        QQmlApplicationEngine view;
        QStringList warnings;
        QObject::connect(&view, &QQmlEngine::warnings, &view, [&](const QList<QQmlError> &list) {
            for (const auto &e : list)
                warnings << e.toString();
        });
        view.rootContext()->setContextProperty("controller", &c);
        view.load(QUrl(phone ? "qrc:/ui/MobileMain.qml" : "qrc:/ui/Main.qml"));
        check(!view.rootObjects().isEmpty(), "The window opens");
        auto *window = qobject_cast<QQuickWindow *>(view.rootObjects().first());
        window->resize(phone ? 390 : 1280, phone ? 844 : 860);
        const auto shot = [&](QQuickWindow *seen, const QString &name) {
            QTest::qWait(folder.isEmpty() ? 60 : 600);
            if (!folder.isEmpty())
                seen->grabWindow().save(folder + "/club-" + name + (phone ? "-tel" : "") + ".png");
        };
        for (const QString name : {"dayDialog", "photoDialog", "syncDialog", "overlayDialog", "togetherDialog", "problemDialog", "nearbyDialog"}) {
            auto *lazy = window->findChild<QObject *>("mobile" + name.left(1).toUpper() + name.mid(1));
            if (phone && !lazy)
                continue;
            if (phone)
                QMetaObject::invokeMethod(lazy, "open");
            else {
                QVariant opened;
                QMetaObject::invokeMethod(window, "openDialog", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, name));
            }
            shot(window, name);
            if (name == "photoDialog")
                if (auto *dialog = window->findChild<QObject *>(phone ? "boardPhoto" : name); dialog) {
                    dialog->setProperty("photo", QUrl::fromLocalFile(data + "/photo.png"));
                    shot(window, name + "2");
                }
            if (name == "nearbyDialog" && !phone) {
                QTcpSocket guest;
                const QUrl base(c.nearby()["url"].toString());
                QObject::connect(&guest, &QTcpSocket::connected, &guest, [&] { guest.write("GET " + base.path().toUtf8() + "state?id=aaaaaaaa1111&name=Zo%C3%A9 HTTP/1.1\r\nHost: x\r\n\r\n"); });
                guest.connectToHost(base.host(), quint16(base.port()));
                check(until([&] { return !c.nearby()["guests"].toList().isEmpty(); }), "A player comes in");
                c.askQuiz(true, 60);
                shot(window, "quiz");
                window->findChild<QObject *>("clubScreenLoader")->setProperty("active", true);
                auto *screen = window->findChild<QObject *>("clubScreenLoader")->property("item").value<QQuickWindow *>();
                check(screen, "The room has its own window");
                shot(screen, "salle");
                c.closeQuiz();
                shot(screen, "salle2");
            }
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
    c.closeNearby();
}
} // namespace

int clubChecks(const QString &folder) {
    addresses();
    directLink(folder);
    voice();
    directSync(folder);
    Controller c(folder + "/club");
    c.installPuzzlePack();
    check(until([&] { return c.puzzles()["total"].toInt() > 1000; }, 30000), "Puzzles ready");
    photo(c, folder);
    quiz(c);
    broadcast(c);
    round(c);
    windows(c, folder);
    std::cout << "Club, direct et photo : tout passe\n";
    return 0;
}

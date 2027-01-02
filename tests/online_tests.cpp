// SPDX-License-Identifier: AGPL-3.0-or-later
#include "biography.h"
#include "portraits.h"
#include "broadcasts.h"
#include "explorer.h"
#include "fide.h"
#include "fiderecord.h"
#include "national.h"
#include "lichess_login.h"
#include "lichess_play.h"
#include "online.h"
#include "puzzles.h"
#include "remotefolder.h"
#include "syzygy.h"
#include "syzygy_download.h"
#include "season.h"
#include "upcoming.h"
#include <QAtomicInt>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QSet>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <QTimer>
#include <QUrlQuery>
#include <cstring>
#include <iostream>
#include <memory>

int checks = 0;
void check(bool ok, const char *message) {
    ++checks;
    if (!ok)
        throw std::runtime_error(message);
}
struct Response {
    int status = 200;
    QByteArray body;
};
class Reply : public QNetworkReply {
  public:
    QByteArray bytes;
    qint64 offset = 0;
    Reply(const QNetworkRequest &request, Response response, QObject *parent)
        : QNetworkReply(parent), bytes(response.body) {
        setRequest(request);
        setUrl(request.url());
        open(QIODevice::ReadOnly | QIODevice::Unbuffered);
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, response.status);
        QTimer::singleShot(0, this, [this] {
            if (isFinished())
                return;
            setFinished(true);
            emit finished();
        });
    }
    void abort() override {
        if (isFinished())
            return;
        setError(OperationCanceledError, "Canceled");
        setFinished(true);
        emit finished();
    }
    qint64 bytesAvailable() const override { return bytes.size() - offset + QNetworkReply::bytesAvailable(); }

  protected:
    qint64 readData(char *data, qint64 max) override {
        const auto n = std::min(max, bytes.size() - offset);
        if (!n)
            return -1;
        memcpy(data, bytes.constData() + offset, n);
        offset += n;
        return n;
    }
};
class Network : public QNetworkAccessManager {
  public:
    QList<Response> responses;
    QList<QNetworkRequest> requests;

  protected:
    QNetworkReply *createRequest(Operation, const QNetworkRequest &r, QIODevice *) override {
        requests << r;
        return new Reply(r, responses.isEmpty() ? Response{500, {}} : responses.takeFirst(), this);
    }
};
QByteArray games(const QString &prefix, int count) {
    QByteArray out;
    for (int i = 1; i <= count; ++i)
        out += QString("[Event \"%1 %2\"]\n[Result \"*\"]\n\n1. e4 {[Event fake]} *\n\n")
                   .arg(prefix)
                   .arg(i)
                   .toUtf8();
    return out;
}
// Runs one fetch and returns (path or error, game count).
std::pair<QString, int> run(t64::OnlineGames &online, const std::function<void()> &start) {
    QSignalSpy done(&online, &t64::OnlineGames::finished), failed(&online, &t64::OnlineGames::failed);
    start();
    for (int i = 0; i < 200 && done.isEmpty() && failed.isEmpty(); ++i)
        QTest::qWait(5);
    if (!failed.isEmpty())
        return {failed.first().first().toString(), -1};
    check(!done.isEmpty(), "Fetch completes");
    return {done.first().first().toString(), done.first().at(1).toInt()};
}

// Deux petits serveurs dans leur propre fil, le temps d'éprouver la synchronisation à
// distance : WebDAV (GET, PUT, MKCOL, ETag) et FTP (canal passif, fichier renommé à la fin).
class RemoteServers : public QThread {
  public:
    QAtomicInt webPort{0}, ftpPort{0};
    QByteArray web, file; // ce que chacun garde
    int version = 1;
    bool folder = false;
    void stop() {
        requestInterruption();
        wait();
    }

  protected:
    void run() override {
        QTcpServer http, ftp;
        http.listen(QHostAddress::LocalHost);
        ftp.listen(QHostAddress::LocalHost);
        webPort = http.serverPort();
        ftpPort = ftp.serverPort();
        while (!isInterruptionRequested()) {
            if (http.waitForNewConnection(20))
                serveWeb(std::unique_ptr<QTcpSocket>(http.nextPendingConnection()));
            if (ftp.waitForNewConnection(20))
                serveFtp(std::unique_ptr<QTcpSocket>(ftp.nextPendingConnection()));
        }
    }

  private:
    void serveWeb(std::unique_ptr<QTcpSocket> s) {
        QByteArray in;
        while (!in.contains("\r\n\r\n") && s->waitForReadyRead(2000))
            in += s->readAll();
        const auto end = in.indexOf("\r\n\r\n");
        const auto head = in.left(end).toLower();
        const auto header = [&](const QByteArray &name) {
            const auto at = head.indexOf("\r\n" + name + ":");
            return at < 0 ? QByteArray() : head.mid(at + name.size() + 3).split('\r')[0].trimmed();
        };
        QByteArray body = in.mid(end + 4);
        while (body.size() < header("content-length").toInt() && s->waitForReadyRead(2000))
            body += s->readAll();
        const auto tag = "\"" + QByteArray::number(version) + "\"";
        QByteArray status = "200 OK", out;
        if (!in.contains("Basic " + QByteArray("moi:secret").toBase64()))
            status = "401 Unauthorized";
        else if (head.startsWith("mkcol")) {
            status = folder ? "405 Method Not Allowed" : "201 Created";
            folder = true;
        } else if (head.startsWith("get")) {
            status = web.isEmpty() ? "404 Not Found" : "200 OK";
            out = web;
        } else if ((!header("if-match").isEmpty() && header("if-match") != tag) ||
                   (header("if-none-match") == "*" && !web.isEmpty()))
            status = "412 Precondition Failed";
        else {
            web = body;
            ++version;
            status = "204 No Content";
        }
        s->write("HTTP/1.1 " + status + "\r\nConnection: close\r\nETag: " + tag +
                 "\r\nContent-Length: " + QByteArray::number(out.size()) + "\r\n\r\n" + out);
        s->disconnectFromHost();
        if (s->state() != QAbstractSocket::UnconnectedState)
            s->waitForDisconnected(2000);
    }
    void serveFtp(std::unique_ptr<QTcpSocket> s) {
        const auto say = [&](const QByteArray &line) {
            s->write(line + "\r\n");
            s->waitForBytesWritten(2000);
        };
        QTcpServer passive;
        QByteArray draft;
        say("220-Bonjour\r\n220 Pret");
        for (;;) {
            while (!s->canReadLine())
                if (!s->waitForReadyRead(2000))
                    return;
            const auto line = s->readLine().trimmed();
            const auto verb = line.split(' ')[0];
            if (verb == "USER") say("331 Mot de passe");
            else if (verb == "PASS") say(line == "PASS secret" ? "230 Entrez" : "530 Non");
            else if (verb == "TYPE" || verb == "DELE") say("200 Oui");
            else if (verb == "CWD") say(folder ? "250 Oui" : "550 Absent");
            else if (verb == "MKD") { folder = true; say("257 Fait"); }
            else if (verb == "EPSV") say("500 Inconnu"); // un vieux serveur : on se rabat sur PASV
            else if (verb == "PASV") {
                passive.close();
                passive.listen(QHostAddress::LocalHost);
                // Une adresse trompeuse, qu'il ne faut pas suivre.
                say("227 Mode passif (10,9,8,7," + QByteArray::number(passive.serverPort() / 256) + "," +
                    QByteArray::number(passive.serverPort() % 256) + ")");
            } else if (verb == "RETR" && file.isEmpty()) say("550 Absent");
            else if (verb == "RETR" || verb == "STOR") {
                if (!passive.waitForNewConnection(2000))
                    return;
                std::unique_ptr<QTcpSocket> data(passive.nextPendingConnection());
                say("150 Allez-y");
                if (verb == "RETR") {
                    data->write(file);
                    data->disconnectFromHost();
                    if (data->state() != QAbstractSocket::UnconnectedState)
                        data->waitForDisconnected(2000);
                } else {
                    draft.clear();
                    do
                        draft += data->readAll();
                    while (data->waitForReadyRead(2000));
                    draft += data->readAll();
                }
                say("226 Fini");
            } else if (verb == "RNFR") say("350 Vers ?");
            else if (verb == "RNTO") { file = draft; say("250 Fait"); }
            else if (verb == "QUIT") { say("221 Au revoir"); return; }
            else say("502 Inconnu");
        }
    }
};

void remoteFolderChecks() {
    using t64::RemoteFolder;
    QString error;
    check(RemoteFolder::checked("http://exemple.org/dav", &error).isEmpty() && !error.isEmpty(),
          "A password never travels in clear over the Internet");
    check(RemoteFolder::checked("http://192.168.1.20/dav", &error).path() == "/dav/", "A home server may use http");
    check(RemoteFolder::checked("https://moi:secret@exemple.org/dav?x=1", &error).toString() == "https://exemple.org/dav/",
          "Credentials do not stay in the address");
    check(RemoteFolder::checked("file:///etc", &error).isEmpty() && !RemoteFolder::isRemote("/home/moi"),
          "Only servers make a remote folder");

    RemoteServers servers;
    servers.start();
    while (!servers.ftpPort)
        QThread::msleep(5);
    QTemporaryDir dir;
    const auto local = dir.filePath("paquet"), back = dir.filePath("retour");
    QByteArray bytes;
    for (int i = 0; i < 300000; ++i)
        bytes += char(i * 7 + i / 251);
    const auto put = [&](const QByteArray &content) {
        QFile f(local);
        return f.open(QIODevice::WriteOnly) && f.write(content) == content.size();
    };
    const auto got = [&] {
        QFile f(back);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    put(bytes);
    for (const auto *scheme : {"http", "ftp"}) {
        servers.folder = false;
        const QUrl url(QString("%1://127.0.0.1:%2/Trait64/").arg(scheme).arg(
            int(*scheme == 'h' ? servers.webPort : servers.ftpPort)));
        bool found = true;
        QFile::remove(back);
        RemoteFolder first(url, "moi", "secret");
        check(first.download("p.t64z", back, &found).isEmpty() && !found, "An empty server folder is not a failure");
        check(first.upload(local, "p.t64z").isEmpty() && servers.folder, "The first bundle creates the folder");
        RemoteFolder second(url, "moi", "secret");
        check(second.download("p.t64z", back, &found).isEmpty() && found && got() == bytes,
              "The bundle comes back byte for byte");
        check(!RemoteFolder(url, "moi", "faux").download("p.t64z", back, &found).isEmpty(), "A wrong password is said");
        if (*scheme == 'h') {
            // Un autre appareil passe entre la lecture et l'écriture : on ne l'écrase pas.
            RemoteFolder other(url, "moi", "secret");
            other.download("p.t64z", back, &found);
            check(other.upload(local, "p.t64z").isEmpty(), "Another device replaces the bundle");
            check(second.upload(local, "p.t64z").contains("autre appareil"), "A bundle changed meanwhile is not overwritten");
        }
    }
    servers.stop();
}

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir dir;
        const auto file = dir.filePath("online.pgn");
        int count = 0;
        check(t64::OnlineGames::lastGames(games("A", 5), 2, &count).startsWith("[Event \"A 4\"]") &&
                  count == 2,
              "Only the newest games are kept, comments are not split");
        {
            // Les tournois de la FIDE : finis, mal formés ou balisés, chacun à sa place.
            const QByteArray listed = "\xEF\xBB\xBF{\"data\":["
                "[\"3\",\"Open d'Aix &amp; Blitz\",\"AIX\",\"s\",\"2027-02-01\",\"2027-02-07\"],"
                "[\"1\",\"<a href=/x>Rapide de Foix</a>\",\"FOIX\",\"t\",\"2027-01-03\",\"<a href=/x>2027-01-03</a>\"],"
                "[\"2\",\"Fini\",\"X\",\"s\",\"2026-12-01\",\"2026-12-02\"],[\"<b>\",\"Faux\",\"\",\"s\",\"2027-01-01\",\"2027-01-02\"],[1]]}";
            const auto rows = t64::upcomingTournaments(listed, QDate(2026, 12, 29));
            const auto first = rows.value(0).toMap(), second = rows.value(1).toMap();
            check(rows.size() == 2 && first["name"] == "Rapide de Foix" && first["cadence"] == "rapid" && first["team"].toBool() &&
                      second["cadence"] == "blitz" && second["days"].toInt() == 7,
                  "Upcoming tournaments are read, soonest first");
            {
                // Un classement recopié d'une page, et la fiche d'un joueur dans un tournoi.
                const auto pasted = t64::pastedRatings("Date\tElo\n01/09/2025\t1710 F\nsept. 2024 : 1650\n2026-01-01 1745 1700\nAoût 2024 1620\nDécembre 2026\nSolde 12,50 1999\n");
                check(pasted.size() == 4 && pasted.first().toMap()["month"] == "2024-08" && pasted.value(1).toMap()["rating"].toInt() == 1650 &&
                          pasted.value(2).toMap()["month"] == "2025-09" && pasted.last().toMap()["rating"].toInt() == 1745,
                      "A pasted rating history is read whatever its layout");
                check(t64::playerSheetAddress("http://chess-results.com/tnr123.aspx?lan=18&art=9&fed=FRA&snr=7") == "https://chess-results.com/tnr123.aspx?lan=1&art=9&snr=7" &&
                          t64::playerSheetAddress("https://chess-results.com.evil.org/tnr1.aspx?snr=7").isEmpty() && t64::playerSheetAddress("https://chess-results.com/tnr1.aspx").isEmpty(),
                      "Only a player's own sheet can be watched");
                const QByteArray sheet = "<h2>Open d&#39;été</h2><table><tr><td>x</td></tr><tr><th>Rd.</th><th>Bo.</th><th>SNo</th><th></th><th>Name</th><th>Rtg</th><th>Pts.</th><th>Res.</th></tr>"
                    "<tr><td>1</td><td>12</td><td>40</td><td></td><td><a href=x>Petit, Paul</a></td><td>1650</td><td>1</td><td><div class=\"FarbewT\"></div></td><td>1</td></tr>"
                    "<tr><td>2</td><td>7</td><td>9</td><td>FM</td><td>Grand, Anne</td><td>2210</td><td>1</td><td><div class=\"FarbesT\"></div></td><td></td></tr></table> Round 2 on 2027/01/02 at 10:10";
                const auto pairing = t64::lastPairing(sheet);
                check(pairing["round"].toInt() == 2 && pairing["board"].toInt() == 7 && pairing["opponent"] == "Grand, Anne" && pairing["elo"].toInt() == 2210 &&
                          pairing["colour"] == "black" && !pairing["done"].toBool() && pairing["event"] == "Open d'été" && pairing["when"] == "2027-01-02T10:10" &&
                          t64::lastPairing("<tr><td>1</td></tr>").isEmpty(),
                      "The next pairing is read from the player's sheet");
            }
            const auto event = t64::tournamentEvent({{"id", "7"}, {"name", "Open d’été, phase 1; " + QString(80, QChar(0xE9))}, {"city", "Agen"},
                                                     {"from", QDate(2027, 1, 30)}, {"to", QDate(2027, 1, 31)}});
            bool folded = true;
            for (const auto &row : event.split('\n'))
                folded &= row.size() <= 76 && QString::fromUtf8(row).toUtf8() == row;
            check(folded && event.contains("DTSTART;VALUE=DATE:20270130\r\nDTEND;VALUE=DATE:20270201\r\n") && event.contains("\\, phase 1\\;"),
                  "A tournament leaves as a calendar event");
            bool refused = false;
            try {
                t64::upcomingTournaments("<html>", QDate(2026, 12, 29));
            } catch (const std::exception &) {
                refused = true;
            }
            check(refused, "A page that is not a list says so");
        }
        {
            // La fiche FIDE : les mois joués, puis le détail d'une fiche.
            const QByteArray chart = "\xEF\xBB\xBF[{\"date_2\":\"2026-Nov\",\"period_games\":\"0\",\"rapid_games\":null},"
                "{\"date_2\":\"2026-Dec\",\"period_games\":\"2\",\"blitz_games\":\"5\"},{\"date_2\":\"2027-Jan\",\"rapid_games\":\"3\"}]";
            check(t64::fideSheets(chart) == QStringList({"2027-01-01/1", "2026-12-01/2", "2026-12-01/0"}), "Only the months played are read");
            const QByteArray sheet = R"(<div class="rtng_line01"><strong>Standard</strong></div><div class="rtng_line01">
                <a href=/report.phtml?event=42&t=0 class=head1>Open d&#039;Aix &amp; Foix</a></b></div><div class="rtng_line02"><strong>Aix FRA</strong>
                <span class="dates_span">2026-11-11</span> <span class="dates_span">2026-11-15</span></div><table>
                <tr bgcolor=#e6e6e6><td >&nbsp;1900</td><td>&nbsp;1823</td><td></td><td></td><td></td><td>&nbsp;1</td><td>&nbsp;2</td><td>0</td><td>&nbsp;20</td><td>1</td></tr>
                <tr bgcolor=#efefef><td class=list4><span class="white_note">&nbsp;</span> Dupont, Anne</td><td>f</td><td>wg</td><td>2047 *</td><td>FRA</td><td>1.00</td><td>1</td><td>0.77</td><td>20</td><td>15.40</td></tr>
                <tr bgcolor=#efefef><td class=list4> Leroy, Luc</td><td></td><td></td><td>1700 </td><td>BEL</td><td>0.00</td><td>1</td><td>-0.66</td><td>20</td><td>-13.20</td></tr></table>)";
            bool valid = false;
            const auto event = t64::fideSheet(sheet, 0, &valid).value(0).toMap();
            const auto rows = event["games"].toList();
            check(valid && event["event"] == "Open d'Aix & Foix" && event["place"] == "Aix FRA" && event["elo"].toInt() == 1823 &&
                      event["end"] == "2026.11.15" && rows.size() == 2 && rows[0].toMap()["opponent"] == "Dupont, Anne" &&
                      rows[0].toMap()["title"] == "FM" && rows[0].toMap()["elo"].toInt() == 2047 && rows[0].toMap()["white"].toBool() && !rows[1].toMap().contains("white") &&
                      rows[1].toMap()["change"].toDouble() == -13.2,
                  "A FIDE sheet gives each rated game");
            check(t64::fideSheet("No records found", 0, &valid).isEmpty() && valid && t64::fideSheet("<title>Technical Info Page</title>", 0, &valid).isEmpty() && !valid,
                  "An error page is not an empty sheet");
            Network site;
            site.responses = {{200, chart}, {200, "No records found"}, {200, ""}, {200, sheet}};
            t64::FideRecord record(nullptr, &site);
            QSignalSpy done(&record, &t64::FideRecord::finished);
            record.fetch("123", {}, QDate(2027, 1, 20));
            check(done.wait(3000) && done[0][1].toInt() == 1, "A silent sheet is counted");
            const auto known = done[0][0].toMap();
            check(known["sheets"].toStringList() == QStringList{"2026-12-01/0"} && known["events"].toMap().size() == 1,
                  "A finished month is kept, the others will be read again");
            site.requests.clear();
            site.responses = {{200, chart}, {200, "No records found"}, {200, "No records found"}};
            record.fetch("123", known, QDate(2027, 1, 20));
            check(done.wait(3000) && site.requests.size() == 3 && done[1][0].toMap()["events"].toMap().size() == 1,
                  "Only new sheets are asked for");
            site.requests.clear();
            site.responses = {{200, chart}, {200, "No records found"}};
            record.fetch("123", {}, QDate(2027, 1, 20), 1);
            check(done.wait(3000) && site.requests.size() == 2, "An opponent's sheets can be limited to the newest");
            const auto ratings = t64::fideRatings("[{\"date_2\":\"2026-Dec\",\"rating\":\"1830\",\"rapid_rtng\":null},{\"date_2\":\"2026-Nov\",\"rating\":\"1810\",\"blitz_rtng\":\"1700\"},{\"date_2\":\"2026-Oct\",\"rating\":\"0\"}]");
            check(ratings.size() == 2 && ratings[0].toMap()["month"] == "2026-11" && ratings[0].toMap()["blitz"].toInt() == 1700 &&
                      ratings[1].toMap()["standard"].toInt() == 1830 && !ratings[1].toMap().contains("rapid"),
                  "The published ratings come month by month, oldest first");
            const auto latest = t64::latestSheet(known);
            check(latest["month"] == "2026-12-01" && latest["rows"].toList().value(0).toMap()["change"].toDouble() == 2.2 &&
                      latest["rows"].toList().value(0).toMap()["games"].toInt() == 2 && t64::latestSheet({}).isEmpty(),
                  "The newest sheet is summed up");
        }
        {
            // Les classements nationaux : une recherche FFE, une fiche, et l'US Chess.
            const QByteArray list = R"(<table><tr class=liste_titre><td>NrFFE</td></tr><tr class=liste_clair><td>Y1</td><td>DUPONT Zo&eacute;</td><td>B</td>
                <td><a href=FicheJoueur.aspx?Id=42><img></a></td><td>1299&nbsp;E</td><td>0</td><td>&nbsp;</td><td>PouF</td><td></td><td>Cavalier d'Aix</td></tr></table>)";
            const auto players = t64::ffePlayers(list);
            const auto first = players.value(0).toMap();
            check(players.size() == 1 && first["id"] == "42" && first["name"] == "DUPONT Zoé" && first["standard"] == "1299 E" && first["rapid"].toString().isEmpty() &&
                      first["club"] == "Cavalier d'Aix",
                  "A national search gives its players");
            const auto sheet = t64::ffePlayer(R"(<span id="ctl00_ContentPlaceHolderMain_LabelNom">Zoé DUPONT</span><span id="ctl00_ContentPlaceHolderMain_LabelElo">1310&nbsp;N</span>)", "42");
            check(sheet["standard"] == "1310 N" && t64::ffePlayer("<html>", "42").isEmpty(), "A national sheet is read");
            const auto member = t64::uscfPlayer(R"({"id":"123","firstName":"Ann","lastName":"Lee","ratings":[{"rating":1500,"ratingSystem":"R","isProvisional":true},{"ratingSystem":"Q"}]})");
            check(member["name"] == "Ann Lee" && member["standard"] == "1500 P" && !member.contains("rapid") && t64::uscfPlayer("[]").isEmpty(), "A US Chess member is read");
        }
        check(t64::OnlineGames::validUser("Magnus_C-1") && !t64::OnlineGames::validUser("a/../b") &&
                  !t64::OnlineGames::validUser("x") && !t64::OnlineGames::validUser("a b"),
              "Usernames cannot change the URL path");

        Network network;
        t64::OnlineGames online(nullptr, &network);
        network.responses = {{200, games("L", 2)}};
        auto [path, lichess] =
            run(online, [&] { online.fetch("lichess", "Simzy", 50, file, 1700000000000); });
        const auto request = network.requests.last();
        const QUrlQuery query(request.url());
        check(path == file && lichess == 2, "Lichess games are saved");
        check(request.url().path() == "/api/games/user/Simzy" && query.queryItemValue("max") == "50" &&
                  query.queryItemValue("since") == "1700000000000" &&
                  request.rawHeader("Accept") == "application/x-chess-pgn" &&
                  !request.rawHeader("User-Agent").contains('@'),
              "Lichess request is incremental and carries no personal data");

        network.requests.clear();
        network.responses = {
            {200,
             R"({"archives":["https://api.chess.com/pub/player/simzy/games/2026/08","https://api.chess.com/pub/player/simzy/games/2026/09","https://api.chess.com/pub/player/simzy/games/2026/10"]})"},
            {200, games("Oct", 2)},
            {200, games("Sep", 2)}};
        auto [chesscom, total] = run(online, [&] { online.fetch("chesscom", "Simzy", 3, file, 0); });
        QFile saved(file);
        check(saved.open(QIODevice::ReadOnly), "Chess.com PGN saved");
        const auto text = saved.readAll();
        // Windows refuse de remplacer un fichier encore ouvert, là où POSIX l'accepte :
        // garder ce descripteur faisait échouer l'écriture de la synchronisation suivante.
        saved.close();
        check(total == 3 && network.requests.size() == 3 &&
                  network.requests[0].url().path() == "/pub/player/simzy/games/archives" &&
                  network.requests[1].url().path().endsWith("/2026/10/pgn") &&
                  text.indexOf("Sep 2") < text.indexOf("Oct 1") && !text.contains("Sep 1"),
              "Chess.com reads the newest months only, oldest game first");

        network.responses = {{200, R"({"archives":["https://evil.example/x"]})"}};
        check(run(online, [&] { online.fetch("chesscom", "simzy", 3, file); }).second == -1,
              "Archive URLs outside api.chess.com are refused");
        network.responses = {{404, {}}};
        check(run(online, [&] { online.fetch("lichess", "nobody", 3, file); }).first.contains("introuvable"),
              "Unknown player is reported");
        {
            QSignalSpy upToDate(&online, &t64::OnlineGames::upToDate);
            network.responses = {{200, {}}};
            online.fetch("lichess", "simzy", 3, file, 1);
            check(upToDate.wait(2000), "An account with no new game is reported as up to date");
            // Chess.com sync: only the months since the last sync are downloaded.
            network.requests.clear();
            network.responses = {
                {200,
                 R"({"archives":["https://api.chess.com/pub/player/simzy/games/2026/08","https://api.chess.com/pub/player/simzy/games/2026/09","https://api.chess.com/pub/player/simzy/games/2026/10"]})"},
                {200, games("Oct", 1)},
                {200, games("Sep", 1)}};
            const qint64 september15 = QDateTime(QDate(2026, 9, 15), QTime(12, 0)).toMSecsSinceEpoch();
            auto [path, count] =
                run(online, [&] { online.fetch("chesscom", "simzy", 50, file, september15); });
            // Trois affirmations distinctes : réunies sous un seul message, un échec ne
            // disait pas laquelle avait cédé, et les valeurs observées restaient muettes.
            if (count != 2 || network.requests.size() != 3)
                std::cout << "Chess.com sync observed " << count << " game(s) over "
                          << network.requests.size() << " request(s), last "
                          << network.requests.last().url().toString().toStdString() << '\n';
            check(network.requests.size() == 3,
                  "Chess.com sync asks for the archive list and the two months since the last sync");
            check(!network.requests.last().url().path().contains("/08/"),
                  "Chess.com sync skips months before the last sync");
            check(count == 2, "Chess.com sync keeps one game from each downloaded month");
            network.responses = {
                {200, R"({"archives":["https://api.chess.com/pub/player/simzy/games/2026/08"]})"}};
            upToDate.clear();
            online.fetch("chesscom", "simzy", 50, file, september15);
            check(upToDate.wait(2000), "Chess.com account without newer months is up to date");
        }
        const int before = int(network.requests.size());
        check(run(online, [&] { online.fetch("lichess", "../x", 3, file); }).second == -1 &&
                  network.requests.size() == before,
              "Invalid username never reaches the network");
        network.responses = {{200, games("L", 1)}};
        check(run(online,
                  [&] {
                      online.fetch("lichess", "simzy", 3, file);
                      online.cancel();
                  })
                  .first.contains("annulé"),
              "A fetch can be canceled");
        {
            const QByteArray csv =
                "PuzzleId,FEN,Moves,Rating,RatingDeviation,Popularity,NbPlays,Themes,GameUrl,OpeningTags\n"
                "00aaa,r5k1/5ppp/8/8/8/8/5PPP/3R2K1 b - - 0 1,a8a7 d1d8,1200,75,95,1000,backRankMate mate "
                "mateIn1 oneMove,https://lichess.org/x#1,\n"
                "00bad,r5k1/5ppp/8/8/8/8/5PPP/3R2K1 b - - 0 1,a8a7 "
                "d1d9,1200,75,95,1000,mate,https://lichess.org/y#1,\n"
                "00hard,r5k1/5ppp/8/8/8/8/5PPP/3RR1K1 b - - 0 1,a8a7 "
                "d1d8,2500,75,90,10,mateIn1,https://lichess.org/z#1,\n";
            t64::PuzzleRecord record;
            check(t64::parseLichessPuzzle(QString::fromUtf8(csv.split('\n')[1]), record) &&
                      record.ref == "lichess:00aaa" &&
                      record.fen == "6k1/r4ppp/8/8/8/8/5PPP/3R2K1 w - - 1 2" && record.solution == "d1d8" &&
                      record.rating == 1200 && record.themes.contains("backRankMate"),
                  "Lichess row: opponent move applied, solver position and solution kept");
            check(!t64::parseLichessPuzzle(QString::fromUtf8(csv.split('\n')[0]), record) &&
                      !t64::parseLichessPuzzle(QString::fromUtf8(csv.split('\n')[2]), record),
                  "Header and illegal rows are skipped");
            QFile plain(dir.filePath("puzzles.csv"));
            check(plain.open(QIODevice::WriteOnly) && plain.write(csv) == csv.size(), "Write puzzle CSV");
            plain.close();
            auto read = [&](const QString &path, int max, int minimum, int maximum) {
                std::vector<t64::PuzzleRecord> all;
                const int n = t64::readLichessPuzzles(
                    path, max, minimum, maximum,
                    [&](std::vector<t64::PuzzleRecord> &&b) { all.insert(all.end(), b.begin(), b.end()); });
                check(n == int(all.size()), "Reader reports what it delivered");
                return all;
            };
            check(read(plain.fileName(), 100, 0, 0).size() == 2 &&
                      read(plain.fileName(), 1, 0, 0).size() == 1 &&
                      read(plain.fileName(), 100, 2000, 3000).front().ref == "lichess:00hard",
                  "Reader honours the maximum and the rating range");
            if (QProcess::execute("gzip", {"-k", plain.fileName()}) == 0)
                check(read(plain.fileName() + ".gz", 100, 0, 0).size() == 2,
                      "Compressed exports are read directly");
            bool refused = false;
            try {
                read(dir.filePath("missing.csv"), 10, 0, 0);
            } catch (const std::exception &) {
                refused = true;
            }
            check(refused, "A missing file is an error, not an empty bank");
        }
        {
            // Lecture des listes FIDE. Le format publié place chaque joueur dans un
            // <player> ; on vérifie surtout qu'une liste énorme se lit par morceaux, car
            // la liste standard dépasse le million de joueurs.
            const QByteArray head = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<playerslist>\n";
            const QByteArray wanted =
                "<player><fideid>1503014</fideid><name>Nom, Prenom</name><country>FRA</country>"
                "<sex>M</sex><title>g</title><rating>2612</rating><games>14</games><k>10</k>"
                "<birthday>1990</birthday></player>\n";
            const QByteArray other =
                "<player><fideid>600001</fideid><name>Autre, Joueur</name><country>NOR</country>"
                "<rating>2100</rating><games>0</games><birthday>1985</birthday></player>\n";
            QByteArray document = head;
            // Le joueur cherché est noyé au milieu, pour qu'un parcours partiel se voie.
            for (int i = 0; i < 500; ++i)
                document += other;
            document += wanted;
            for (int i = 0; i < 500; ++i)
                document += other;
            document += "</playerslist>\n";

            auto source = [&document](int blockSize) {
                auto offset = std::make_shared<int>(0);
                return [&document, offset, blockSize]() -> QByteArray {
                    if (*offset >= document.size())
                        return {};
                    const auto block = document.mid(*offset, blockSize);
                    *offset += block.size();
                    return block;
                };
            };
            const auto found = t64::FideList::findInChunks(source(4096), "1503014");
            check(found.found && found.name == "Nom, Prenom" && found.rating == 2612 &&
                      found.country == "FRA" && found.title == "g" && found.games == 14 &&
                      found.birthYear == 1990,
                  "A player is found in a long rating list");
            // Blocs minuscules : un élément, et même un texte, se retrouve coupé en deux.
            // Le lecteur doit recoller sans perdre de caractères.
            const auto split = t64::FideList::findInChunks(source(7), "1503014");
            check(split.found && split.name == "Nom, Prenom" && split.rating == 2612,
                  "Fields split across blocks are reassembled");
            check(!t64::FideList::findInChunks(source(4096), "999999999").found,
                  "An absent player is reported as absent, not as an error");
            check(t64::FideList::validId("1503014") && !t64::FideList::validId("150a014") &&
                      !t64::FideList::validId(""),
                  "Only a numeric identifier is accepted");
            {
                const auto found = t64::FideList::parseSearch(
                    R"([{"id":1503014,"name":"Carlsen, Magnus","federation":"NOR","year":1990,"title":"GM","standard":2804,"rapid":2792,"blitz":0},{"id":1}])");
                const auto first = found.value(0).toMap();
                check(found.size() == 1 && first["id"] == "1503014" && first["title"] == "GM" && first["standard"] == 2804 &&
                          !first.contains("blitz") && t64::FideList::parseSearch("not json").isEmpty(),
                      "Lichess's FIDE search becomes player cards, without empty ratings");
            }
            check(t64::FideList::listUrl("standard").toString().endsWith("standard_rating_list_xml.zip") &&
                      t64::FideList::listUrl("bullet").isEmpty(),
                  "Only the three published speeds have a list");
            bool refusedXml = false;
            try {
                auto broken = std::make_shared<bool>(false);
                t64::FideList::findInChunks(
                    [broken]() -> QByteArray {
                        if (*broken)
                            return {};
                        *broken = true;
                        return "<playerslist><player><fideid>1</fideid></wrong>";
                    },
                    "1503014");
            } catch (const std::exception &) {
                refusedXml = true;
            }
            check(refusedXml, "Malformed XML is an error, not a silent absence");
        }
        {
            using t64::OpeningExplorer;
            // chessdb.cn note du côté du camp au trait ; l'écran, du côté des Blancs.
            const QString black = "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1";
            const auto book = OpeningExplorer::parseChessdb(
                R"({"status":"ok","moves":[{"uci":"e7e5","san":"e5","score":-12,"winrate":"2.50","drawrate":"90.00","lossrate":"7.50"},
                    {"uci":"e7e4","san":"??","score":0}]})", black);
            const auto rows = book["moves"].toList();
            check(rows.size() == 1 && rows[0].toMap()["san"] == "e5" && rows[0].toMap()["eval"] == "+0.12" &&
                      rows[0].toMap()["white"].toDouble() == 7.5 && rows[0].toMap()["draw"].toDouble() == 90,
                  "chessdb.cn scores are shown from White's side, illegal moves dropped");
            check(OpeningExplorer::parseChessdb(R"({"status":"unknown"})", black)["total"] == 0 &&
                      OpeningExplorer::parseChessdb("oops", black).contains("error"),
                  "An unknown position is not a failure, garbage is");
            check(OpeningExplorer::buildUrl("chessdb", black, {}).host() == "www.chessdb.cn", "chessdb.cn is asked directly");
        }
        {
            // Wikipédia : le bon joueur, pas son homonyme ni le tournoi qui porte son nom.
            const QByteArray body = R"j({"query":{"pages":[
                {"index":2,"title":"Magnus Carlsen","extract":"Magnus Carlsen est un joueur d'\u00e9checs.","fullurl":"https://fr.wikipedia.org/wiki/Magnus_Carlsen"},
                {"index":1,"title":"Carlsen (éditeur)","extract":"Une maison d'édition.","fullurl":"https://fr.wikipedia.org/wiki/Carlsen"}]}})j";
            check(t64::Biography::plainName("Carlsen, Magnus") == "Magnus Carlsen", "Names are turned around for the encyclopedia");
            check(t64::Biography::parse(body, "Carlsen, Magnus", "fr")["title"] == "Magnus Carlsen", "The article is about the player");
            check(t64::Biography::parse(body, "Carlson, M", "fr").isEmpty(), "Another family name finds nothing");
            check(t64::Biography::buildUrl("Carlsen, Magnus", "xx").isEmpty(), "Only known languages make an address");
        }
        {
            // Les portraits : le bon joueur, ou personne.
            const t64::PortraitIndex index("Magnus Carlsen\t1503014\t1990\t\tG\tCarlsen.jpg\n"
                                           "Mads Carlsen\t\t\t\t\t\n"
                                           "Mikhail Tal\t\t1936\t1992\tG\tTal.jpg\n"
                                           "Hikaru Nakamura\t2016192\t1987\t\tG\tNakamura.jpg\n"
                                           "Leinier Dom\u00ednguez\t3503240\t1983\t\tG\tDominguez.jpg\n"
                                           "Ding Liren\t8603677\t1992\t\tG\tDing.jpg\n"
                                           "Garry Kasparov\t\t1963\t\tG\tGarry.jpg\n"
                                           "Sergey Kasparov\t\t1968\t\tG\tSergey.jpg\n"
                                           "Praggnanandhaa\t25059530\t2005\t\tG\tPragg.jpg\n");
            const auto who = [&index](const char *name, int elo = 0, int year = 0, const char *fide = "") {
                return index.find({QString::fromUtf8(name), fide, elo, year});
            };
            check(who("Carlsen,M", 2841) == "Carlsen.jpg" && who("Carlsen, Magnus") == "Carlsen.jpg" &&
                      who("magnus carlsen", 2800) == "Carlsen.jpg" && who("X", 0, 0, "1503014") == "Carlsen.jpg",
                  "A known player is found by name, initial or FIDE id");
            check(who("Carlsen,M").isEmpty() && who("Carlsen, M", 1650).isEmpty() && who("Carlsen, Magnus", 1400).isEmpty() &&
                      who("Carlsen, Mads", 2100).isEmpty() && who("Carlsen").isEmpty() && who("").isEmpty(),
                  "A namesake gets no famous face");
            check(who("Tal, Mihail", 0, 1960) == "Tal.jpg" && who("Tal,M", 0, 1960) == "Tal.jpg" && who("Tal,M", 2600, 2020).isEmpty(),
                  "Spelling and lifetime are taken into account");
            check(who("Nakamura,Hi", 2800) == "Nakamura.jpg" && who("Dominguez Perez,L", 2760) == "Dominguez.jpg" &&
                      who("Ding Liren", 2800) == "Ding.jpg" && who("Ding, Liren", 2800) == "Ding.jpg" &&
                      who("Praggnanandhaa,R", 2750) == "Pragg.jpg",
                  "Database spellings are understood");
            check(who("Kasparov,G", 2800) == "Garry.jpg" && who("Kasparov,S", 2500) == "Sergey.jpg" && who("Kasparov,A", 2600).isEmpty(),
                  "Two players of one family are told apart");
            check(t64::PortraitLoader::parseCredit(R"({"query":{"pages":[{"imageinfo":[{"extmetadata":{
                      "Artist":{"value":"<a href=\"x\">Jane &amp; Co</a>"},"LicenseShortName":{"value":"CC BY-SA 4.0"}}}]}]}})") ==
                          "Jane & Co \u00b7 CC BY-SA 4.0" &&
                      t64::PortraitLoader::parseCredit("oops").isEmpty(),
                  "The photographer and the licence are read");
            check(t64::PortraitLoader::imageUrl("A?b #1.jpg").toString(QUrl::FullyEncoded) ==
                      "https://commons.wikimedia.org/wiki/Special:FilePath/A%3Fb%20%231.jpg?width=250",
                  "Odd file names are escaped");
        }
        remoteFolderChecks();
        {
            // L'explorateur en ligne : l'adresse construite et la réponse lue, sans réseau.
            using t64::OpeningExplorer;
            const auto start = QString("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
            const auto lichess =
                OpeningExplorer::buildUrl("lichess", start,
                                          {{"speeds", QStringList{"blitz", "rapid", "pigeon"}},
                                           {"ratings", QStringList{"2000", "9999"}},
                                           {"since", "2019-01"}});
            check(lichess.host() == "explorer.lichess.ovh" && lichess.path() == "/lichess",
                  "The explorer is asked on its own host");
            const QUrlQuery asked(lichess.query());
            check(asked.queryItemValue("speeds") == "blitz,rapid" &&
                      asked.queryItemValue("ratings") == "2000" && asked.queryItemValue("since") == "2019-01",
                  "Unknown speeds and rating bands are dropped rather than sent");
            const QUrlQuery mastersAsked(
                OpeningExplorer::buildUrl("masters", start, {{"since", "2019-01"}, {"until", "1952"}})
                    .query());
            // Les maîtres comptent en années : un mois y ferait une erreur 400.
            check(!mastersAsked.hasQueryItem("since") && mastersAsked.queryItemValue("until") == "1952" &&
                      !mastersAsked.hasQueryItem("speeds"),
                  "The masters base takes years, and takes no speed filter");
            check(OpeningExplorer::buildUrl("elsewhere", start, {}).isEmpty() &&
                      OpeningExplorer::buildUrl("lichess", "", {}).isEmpty(),
                  "An unknown base and an empty position ask nothing");
            const auto body = QByteArray(R"({"white":10,"draws":4,"black":6,
                "opening":{"eco":"B90","name":"Sicilian Defense: Najdorf"},
                "moves":[{"uci":"e2e4","san":"e4","white":7,"draws":2,"black":3,"averageRating":2310}],
                "topGames":[{"id":"abcd1234","winner":"black","year":1972,"month":7,
                    "white":{"name":"Spassky","rating":2660},"black":{"name":"Fischer","rating":2785}}]})");
            const auto read = OpeningExplorer::parse(body);
            check(read["total"].toInt() == 20 && read["name"] == "B90 Sicilian Defense: Najdorf",
                  "Totals and opening name are read as the library's own report");
            const auto move = read["moves"].toList().first().toMap();
            check(move["san"] == "e4" && move["count"].toInt() == 12 && move["rating"].toInt() == 2310,
                  "A move carries its own total, not the position's");
            const auto top = read["games"].toList().first().toMap();
            check(top["result"] == "0-1" && top["date"] == "1972.07" && top["whiteElo"].toInt() == 2660 &&
                      top["black"] == "Fischer",
                  "A top game reads as players, result and date");
            check(OpeningExplorer::parse("not json").contains("error") &&
                      OpeningExplorer::parse("[]").contains("error"),
                  "A malformed answer is an error, not an empty position");
            // Les tables de finales : sept pièces au plus, et le verdict de chaque coup
            // retourné pour se lire du camp au trait.
            const auto ending = QString("8/8/8/8/8/4k3/4p3/4K3 w - - 0 1");
            check(OpeningExplorer::pieces(ending) == 3 && OpeningExplorer::pieces(start) == 32 &&
                      OpeningExplorer::buildUrl("tablebase", ending, {}).host() == "tablebase.lichess.ovh" &&
                      OpeningExplorer::buildUrl("tablebase", start, {}).isEmpty(),
                  "Tablebases are asked for seven pieces or fewer, and nothing beyond");
            const auto won = OpeningExplorer::parseTablebase(R"({"category":"win","dtz":3,"dtm":17,
                "moves":[{"uci":"h7h8q","san":"h8=Q+","category":"loss","dtz":-2,"dtm":-16},
                         {"uci":"g7g8","san":"Kg8","category":"draw","dtz":0,"dtm":null},
                         {"uci":"g7h8","san":"Kh8","category":"win","dtz":4,"dtm":12}]})");
            const auto lines = won["moves"].toList();
            check(won["verdict"] == "win" && won["dtm"].toInt() == 17 &&
                      lines[0].toMap()["verdict"] == "win" && lines[0].toMap()["dtm"].toInt() == 16 &&
                      lines[1].toMap()["verdict"] == "draw" && !lines[1].toMap()["dtm"].isValid() &&
                      lines[2].toMap()["verdict"] == "loss",
                  "A move that leaves the opponent lost reads as winning for the side to move");
            const auto already = OpeningExplorer::parseTablebase(
                R"({"category":"win","moves":[{"uci":"a1a2","san":"Ra2","category":"win"}]})");
            check(already["moves"].toList()[0].toMap()["verdict"] == "win",
                  "An answer already given from the mover's side is not turned over a second time");
            check(OpeningExplorer::parseTablebase("oops").contains("error"),
                  "A malformed tablebase answer is an error");
            // Le nuage de Lichess : trois lignes au plus, évaluées du côté des Blancs, mises en
            // notation ; un mat garde son nombre de coups.
            const auto cloudUrl = OpeningExplorer::buildUrl("cloud", start, {});
            check(cloudUrl.host() == "lichess.org" && cloudUrl.path() == "/api/cloud-eval" &&
                      QUrlQuery(cloudUrl).queryItemValue("multiPv") == "3" &&
                      QUrlQuery(cloudUrl).queryItemValue("fen", QUrl::FullyDecoded) == start,
                  "The cloud evaluation asks Lichess for three lines");
            const auto cloud = OpeningExplorer::parseCloud(
                R"({"fen":"x","knodes":12000,"depth":40,"pvs":[{"moves":"e2e4 e7e5 g1f3","cp":31},
                {"moves":"d2d4 d7d5","cp":-5},{"moves":"g1f3","mate":-3}]})",
                start);
            const auto cloudLines = cloud["moves"].toList();
            check(cloud["cloud"].toBool() && cloud["depth"].toInt() == 40 && cloudLines.size() == 3 &&
                      cloudLines[0].toMap()["san"] == "e4" &&
                      cloudLines[0].toMap()["line"] == "1. e4 e5 2. Nf3" &&
                      cloudLines[0].toMap()["eval"] == "+0.31" && cloudLines[1].toMap()["eval"] == "-0.05" &&
                      cloudLines[2].toMap()["eval"] == "#-3" && cloudLines[2].toMap()["score"].toDouble() < 0,
                  "Cloud lines read in notation, from White's side, mates kept as mates");
            // L'exemple de la documentation de Lichess : roque écrit du roi vers la tour.
            const auto spanish = OpeningExplorer::parseCloud(
                R"({"fen":"r1bqkbnr/pppp1ppp/2n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R b KQkq - 3 3","knodes":203656,
                "depth":60,"pvs":[{"moves":"g8f6 e1h1 f6e4 f1e1 e4d6 f3e5 c6e5 e1e5 f8e7 b5f1","cp":18},
                {"moves":"a7a6 b5a4 g8f6 e1h1 f8e7 f1e1 b7b5 a4b3 e8h8 a2a4","cp":19}]})",
                "r1bqkbnr/pppp1ppp/2n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R b KQkq - 3 3");
            const auto berlin = spanish["moves"].toList();
            check(berlin.size() == 2 &&
                      berlin[0].toMap()["line"].toString().startsWith("3… Nf6 4. O-O Nxe4 5. Re1") &&
                      berlin[1].toMap()["line"].toString().contains("O-O") &&
                      berlin[1].toMap()["line"].toString().split(' ').size() > 12,
                  "Lichess's king-to-rook castling reads as O-O, to the end of the line");
            check(OpeningExplorer::parseCloud("oops", start).contains("error"),
                  "A malformed cloud answer is an error");
            {
                // Les tables de l'ordinateur, lues par Fathom : KQK, KRK, KPK, KBK, KNK et
                // KQKQ, rangées dans un sous-dossier comme les paquets de Lichess.
                QTemporaryDir home;
                QDir().mkpath(home.filePath("3-4"));
                for (const auto &name : QDir(QString(T64_TEST_DATA) + "/syzygy").entryList(QDir::Files))
                    QFile::copy(QString(T64_TEST_DATA) + "/syzygy/" + name, home.filePath("3-4/" + name));
                const auto tables = t64::syzygy::open(home.path());
                check(tables.files == 6 && tables.largest == 4, "Tables in a subfolder are found and sized");
                // Roi et pion contre roi : seuls les pas de roi de côté gagnent.
                const auto pawn = t64::syzygy::probe("4k3/8/8/8/8/8/4P3/4K3 w - - 0 1");
                const auto rows = pawn["moves"].toList();
                QStringList winning;
                for (const auto &row : rows)
                    if (row.toMap()["verdict"] == "win")
                        winning << row.toMap()["san"].toString();
                winning.sort();
                check(pawn["local"].toBool() && pawn["verdict"] == "win" && rows.size() == 6 &&
                          winning == QStringList{"Kd2", "Kf2"} && rows.last().toMap()["verdict"] == "draw",
                      "King and pawn: the winning king steps come first, the pushes draw");
                const auto defence = t64::syzygy::probe("4k3/8/8/8/8/8/4P3/4K3 b - - 0 1");
                check(defence["verdict"] == "draw" &&
                          defence["moves"].toList().last().toMap()["verdict"] == "loss",
                      "Seen from the defender, the wrong king step loses");
                const auto mate = t64::syzygy::probe("k7/8/1K6/8/8/8/8/7Q b - - 0 1");
                check(mate["verdict"] == "loss" && mate["moves"].toList().size() == 1,
                      "A lost king has its one move");
                const auto mated = t64::syzygy::probe("8/8/8/8/8/1k6/1q6/K7 w - - 0 1");
                check(mated["verdict"] == "loss" && mated["moves"].toList().isEmpty(),
                      "A mated king has no move");
                check(t64::syzygy::probe("8/8/8/4k3/8/8/2RP4/4K3 w - - 0 1").isEmpty() &&
                          t64::syzygy::probe("4k3/8/8/8/8/8/8/R3K2R w KQ - 0 1").isEmpty() &&
                          t64::syzygy::probe("not a fen").isEmpty(),
                      "Five pieces, castling rights or nonsense are left to Lichess");
                OpeningExplorer offline;
                offline.setLocalTables(home.path());
                QSignalSpy answered(&offline, &OpeningExplorer::ready);
                offline.query("tablebase", "4k3/8/8/8/8/8/4P3/4K3 w - - 0 1");
                check(answered.size() == 1 && answered.first().first().toMap()["local"].toBool() &&
                          !offline.busy(),
                      "The explorer answers from the computer's tables without the network");
                // Les noms des paquets : 145 tables jusqu'à cinq pièces, 365 à six, sans doublon,
                // et ceux des fichiers de test en font partie.
                QStringList upToFive;
                for (const int n : {3, 4, 5})
                    upToFive << t64::syzygy::tableNames(n);
                const auto six = t64::syzygy::tableNames(6);
                check(t64::syzygy::tableNames(3).size() == 5 && t64::syzygy::tableNames(4).size() == 30 &&
                          upToFive.size() == 145 &&
                          QSet<QString>(upToFive.cbegin(), upToFive.cend()).size() == 145 &&
                          six.size() == 365 && upToFive.contains("KQvKQ") && upToFive.contains("KBNvK") &&
                          upToFive.contains("KRPvKB") && !upToFive.contains("KBvKQ") &&
                          six.contains("KQRvKQR"),
                      "Table names follow Fathom's order, stronger side first");
                // La somme de contrôle de fin de fichier.
                const auto table = QString(T64_TEST_DATA) + "/syzygy/KQvK.rtbz";
                QFile original(table);
                original.open(QIODevice::ReadOnly);
                const auto good = original.readAll();
                auto broken = good;
                broken[100] = char(broken[100] ^ 1);
                const auto write = [](const QString &path, const QByteArray &bytes) {
                    QFile out(path);
                    return out.open(QIODevice::WriteOnly) && out.write(bytes) == bytes.size();
                };
                check(write(home.filePath("good.rtbz"), good) && write(home.filePath("bad.rtbz"), broken) &&
                          write(home.filePath("short.rtbz"), good.left(good.size() - 10)),
                      "Write checksum samples");
                check(t64::syzygy::intact(home.filePath("good.rtbz")) &&
                          !t64::syzygy::intact(home.filePath("bad.rtbz")) &&
                          !t64::syzygy::intact(home.filePath("short.rtbz")),
                      "A table checks its own checksum: one flipped bit or a cut file is seen");
                check(t64::SyzygyDownload::candidates("6", "KQRvKQR.rtbz")
                              .first()
                              .endsWith("/6-dtz/KQRvKQR.rtbz") &&
                          t64::SyzygyDownload::candidates("3-4-5", "KQvK.rtbw").size() == 3,
                      "Each file has its mirrors");
                // Un téléchargement : tout est là sauf trois fichiers. Le premier manque au
                // premier miroir, le deuxième reprend une partie déjà reçue, le troisième
                // arrive abîmé et s'arrête là.
                QTemporaryDir store;
                const auto pack = QDir(store.path()).filePath("3-4-5");
                QDir().mkpath(pack);
                QStringList wanted;
                for (const auto &name : upToFive)
                    wanted << name + ".rtbw" << name + ".rtbz";
                const QStringList missing{"KQvK.rtbw", "KQvK.rtbz", "KRvK.rtbw"};
                for (const auto &file : wanted)
                    if (!missing.contains(file))
                        write(QDir(pack).filePath(file), QByteArray(80, 'x'));
                const auto fixture = [](const QString &name) {
                    QFile in(QString(T64_TEST_DATA) + "/syzygy/" + name);
                    in.open(QIODevice::ReadOnly);
                    return in.readAll();
                };
                const auto queen = fixture("KQvK.rtbz"), rook = fixture("KRvK.rtbw");
                write(QDir(pack).filePath("KQvK.rtbz.part"), queen.left(100));
                auto damaged = rook;
                damaged[50] = char(damaged[50] ^ 4);
                Network mirrors;
                mirrors.responses = {
                    {404, {}}, {200, fixture("KQvK.rtbw")}, {206, queen.mid(100)}, {200, damaged}};
                t64::SyzygyDownload download(nullptr, &mirrors);
                QSignalSpy ended(&download, &t64::SyzygyDownload::finished);
                download.start(store.path(), "3-4-5");
                for (int i = 0; i < 400 && ended.isEmpty(); ++i)
                    QTest::qWait(5);
                check(ended.size() == 1 && ended.first().first().toString().contains("KRvK.rtbw") &&
                          t64::syzygy::intact(QDir(pack).filePath("KQvK.rtbw")) &&
                          t64::syzygy::intact(QDir(pack).filePath("KQvK.rtbz")) &&
                          !QFile::exists(QDir(pack).filePath("KRvK.rtbw.part")) &&
                          !QFile::exists(QDir(pack).filePath("KRvK.rtbw")),
                      "Files arrive checked, a damaged one is thrown away and stops the download");
                check(mirrors.requests.size() == 4 &&
                          mirrors.requests[1].url().path().contains("3-4-5-wdl") &&
                          mirrors.requests[2].rawHeader("Range") == "bytes=100-",
                      "A missing file is asked of the next mirror, a partial one resumes");
                mirrors.responses = {{200, rook}};
                download.start(store.path(), "3-4-5");
                for (int i = 0; i < 400 && ended.size() < 2; ++i)
                    QTest::qWait(5);
                check(ended.size() == 2 && ended.last().first().toString().isEmpty() &&
                          t64::syzygy::intact(QDir(pack).filePath("KRvK.rtbw")) &&
                          mirrors.requests.size() == 5,
                      "Started again, only the missing file is fetched");
                // Retransmissions : la liste, une ronde, son PGN, sans réseau.
                const QByteArray top =
                    R"({"active":[{"tour":{"id":"t1","name":"Tata Steel Masters","slug":"tata-steel-masters","tier":5},
                    "round":{"id":"abcdefgh","name":"Round 5","slug":"round-5","ongoing":true,"startsAt":1}}],
                    "past":{"currentPageResults":[{"tour":{"name":"Bad","slug":"../x"},"round":{"id":"zz","name":"R","slug":"r"}},
                    {"tour":{"name":"Old Open","slug":"old-open"},"round":{"id":"hgfedcba","name":"Round 9","slug":"round-9","finishedAt":5}}]}})";
                const auto tours = t64::Broadcasts::parseTop(top);
                check(tours.size() == 2 && tours[0].toMap()["ongoing"].toBool() &&
                          tours[0].toMap()["roundId"] == "abcdefgh" && tours[1].toMap()["finished"].toBool(),
                      "Broadcast list: live first, an unsafe slug is dropped");
                const QByteArray roundJson =
                    R"({"round":{"id":"abcdefgh","name":"Round 5","ongoing":true},"tour":{"name":"Tata Steel Masters"},
                    "games":[{"id":"g1","name":"A - B","fen":"rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1","lastMove":"e2e4",
                    "status":"½-½","players":[{"name":"Gukesh D","title":"GM","rating":2783,"fed":"IND","clock":540000},
                    {"name":"Abdusattorov, Nodirbek","title":"GM","rating":2766,"clock":12300}]}]})";
                const auto parsed = t64::Broadcasts::parseRound(roundJson);
                const auto board = parsed["games"].toList().value(0).toMap();
                check(parsed["round"] == "Round 5" && board["status"] == "1/2-1/2" &&
                          board["lastMove"] == "e2e4" && board["white"].toMap()["clock"].toInt() == 5400 &&
                          board["black"].toMap()["name"] == "Abdusattorov, Nodirbek" &&
                          t64::Broadcasts::parseRound("oops").contains("error"),
                      "Broadcast round: players, clocks in seconds, ½-½ read as a draw");
                {
                    Network lichess;
                    lichess.responses = {
                        {200, top}, {200, roundJson}, {200, "[Event \"X\"]\n\n1. e4 *\n"}, {429, {}}};
                    t64::Broadcasts feed(nullptr, &lichess);
                    QSignalSpy listed(&feed, &t64::Broadcasts::listed),
                        ready(&feed, &t64::Broadcasts::roundReady), pgn(&feed, &t64::Broadcasts::pgnReady),
                        failed(&feed, &t64::Broadcasts::failed);
                    feed.list();
                    feed.round("tata-steel-masters", "round-5", "abcdefgh");
                    feed.pgn("abcdefgh");
                    feed.pgn("abcdefgh");
                    feed.round("../etc", "x", "y");
                    for (int i = 0; i < 200 && (listed.isEmpty() || ready.isEmpty() || pgn.isEmpty() ||
                                                failed.size() < 2);
                         ++i)
                        QTest::qWait(5);
                    check(listed.size() == 1 && ready.size() == 1 && pgn.size() == 1 && failed.size() == 2 &&
                              lichess.requests.size() == 4 &&
                              lichess.requests[1].url().path() ==
                                  "/api/broadcast/tata-steel-masters/round-5/abcdefgh" &&
                              lichess.requests[2].url().toString().endsWith(
                                  "/api/broadcast/round/abcdefgh.pgn?clocks=true"),
                          "Broadcasts ask Lichess the right addresses, refuse an unsafe one and report a "
                          "slow-down");
                }
                // La base FFE : la recherche de Lichess, les tournois français, leur PGN entier.
                {
                    const QByteArray found =
                        R"({"currentPage":1,"nextPage":2,"currentPageResults":[
                        {"tour":{"id":"ffe00001","name":"Championnat de France 2026","slug":"cdf-2026",
                         "info":{"location":"Vichy, France"}},"round":{"id":"r1","finished":true}},
                        {"tour":{"id":"ffe00002","name":"Top 12 2026","slug":"top-12"},"round":{"id":"r2"}},
                        {"tour":{"id":"web00003","name":"Open de Cappelle","slug":"cappelle",
                         "info":{"website":"https://www.echecs.asso.fr/FicheTournoi.aspx?Ref=1"}}},
                        {"tour":{"id":"bel00004","name":"Interclubs belges","slug":"ic",
                         "info":{"location":"Bruxelles, Belgique"}}},
                        {"tour":{"id":"../bad","name":"Championnat de France"}}]})";
                    bool more = false;
                    const auto tours = t64::Broadcasts::parseSearch(found, &more);
                    int french = 0;
                    for (const auto &t : tours)
                        french += t64::Broadcasts::isFrench(t.toMap());
                    check(more && tours.size() == 4 && french == 3 && tours[0].toMap()["finished"].toBool() &&
                              !tours[1].toMap()["finished"].toBool(),
                          "FFE: French tournaments are recognised by name, place or federation site");
                    Network lichess;
                    lichess.responses = {{200, found}, {200, "[Event \"CdF\"]\n\n1. d4 *\n"}};
                    t64::Broadcasts feed(nullptr, &lichess);
                    QSignalSpy searched(&feed, &t64::Broadcasts::searched), pgn(&feed, &t64::Broadcasts::tourPgnReady),
                        failed(&feed, &t64::Broadcasts::failed);
                    feed.search("Championnat de France", 2);
                    feed.tourPgn("ffe00001");
                    feed.tourPgn("../etc");
                    for (int i = 0; i < 200 && (searched.isEmpty() || pgn.isEmpty()); ++i)
                        QTest::qWait(5);
                    const auto query = QUrlQuery(lichess.requests.value(0).url());
                    check(searched.size() == 1 && pgn.size() == 1 && failed.size() == 1 &&
                              lichess.requests.size() == 2 &&
                              lichess.requests[0].url().path() == "/api/broadcast/search" &&
                              query.queryItemValue("q", QUrl::FullyDecoded) == "Championnat de France" &&
                              query.queryItemValue("page") == "2" &&
                              lichess.requests[1].url().path() == "/api/broadcast/ffe00001.pgn",
                          "FFE: Lichess is searched page by page and a whole tournament is exported");
                }
                check(t64::syzygy::open({}).largest == 0 &&
                          t64::syzygy::probe("k7/8/1K6/8/8/8/8/7Q b - - 0 1").isEmpty(),
                      "Closing the tables leaves every ending to Lichess");
            }
            Network network;
            OpeningExplorer explorer(nullptr, &network);
            QSignalSpy ready(&explorer, &OpeningExplorer::ready);
            QSignalSpy failed(&explorer, &OpeningExplorer::failed);
            network.responses << Response{200, body};
            explorer.query("masters", start);
            for (int i = 0; i < 200 && ready.isEmpty() && failed.isEmpty(); ++i)
                QTest::qWait(5);
            check(ready.size() == 1 && failed.isEmpty() &&
                      ready.first().first().toMap()["total"].toInt() == 20,
                  "A real asynchronous query hands back the report");
            network.responses << Response{429, "slow down"};
            explorer.query("lichess", start);
            for (int i = 0; i < 200 && failed.isEmpty(); ++i)
                QTest::qWait(5);
            check(failed.size() == 1 && failed.first().first().toString().contains("ralentir"),
                  "Being rate-limited is said plainly");
        }
        {
            // Connexion à Lichess (OAuth2 PKCE, comme En Croissant). Le défi attendu est
            // calculé à part (hashlib de Python) ; le parcours complet passe par un faux
            // Lichess : retour du navigateur sur le port local, échange du code, puis
            // identité du compte.
            check(t64::LichessLogin::challenge("dBjftJeZ4CVP-mJ92K9qPpFHwRnZ8xUMBdGwvTyW-cM") ==
                      "1wHdrIKq_XNdXa0jVUWLQ7ing83pS-ieBtEEvxYtSJM",
                  "The PKCE challenge is the base64url SHA-256 of the verifier");
            Network network;
            network.responses << Response{200, R"({"token_type":"Bearer","access_token":"lip_abcdef123"})"}
                              << Response{200, R"({"id":"simzy","username":"Simzy"})"};
            t64::LichessLogin login(nullptr, &network);
            login.setBase("https://lichess.test");
            QSignalSpy connected(&login, &t64::LichessLogin::connected),
                failed(&login, &t64::LichessLogin::failed);
            check(login.start() && login.running(), "The local sign-in server listens");
            const QUrlQuery asked(login.authorizeUrl());
            const QUrl redirect(asked.queryItemValue("redirect_uri", QUrl::FullyDecoded));
            check(login.authorizeUrl().host() == "lichess.test" &&
                      asked.queryItemValue("code_challenge_method") == "S256" &&
                      redirect.host() == "127.0.0.1" && !asked.queryItemValue("scope").size(),
                  "The browser is sent to Lichess with a PKCE challenge, a loopback redirect and no scope");
            // Une requête étrangère (mauvais état) n'interrompt pas l'attente.
            const auto browse = [&](const QString &query) {
                QTcpSocket browser;
                browser.connectToHost("127.0.0.1", quint16(redirect.port()));
                check(browser.waitForConnected(2000), "The browser reaches the local server");
                browser.write(("GET /?" + query + " HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n").toUtf8());
                browser.flush();
                // Lu au fil de l'eau : le serveur vit dans ce même fil, il faut lui rendre la main.
                QByteArray received;
                for (int i = 0; i < 100 && browser.state() == QAbstractSocket::ConnectedState; ++i) {
                    QTest::qWait(10);
                    received += browser.readAll();
                }
                return received + browser.readAll();
            };
            check(browse("code=forged&state=wrong").contains("200 OK"), "A stray request still gets a page");
            check(login.running() && network.requests.isEmpty(), "A request with the wrong state is ignored");
            const auto page = browse("code=good&state=" + asked.queryItemValue("state"));
            for (int i = 0; i < 200 && connected.isEmpty() && failed.isEmpty(); ++i)
                QTest::qWait(5);
            check(page.contains("200 OK") && !connected.isEmpty() && connected.first().at(0) == "Simzy" &&
                      connected.first().at(1) == "lip_abcdef123" && !login.running(),
                  "The code is exchanged for a token, then the token names its account");
            check(network.requests.size() == 2 && network.requests[0].url().path() == "/api/token" &&
                      network.requests[1].rawHeader("Authorization") == "Bearer lip_abcdef123",
                  "The token exchange and the account lookup go to Lichess, the second with the token");
        }
        {
            // Une partie entière contre un faux Lichess : recherche, coups, pendule, coupure du
            // flux, nulle proposée, abandon adverse.
            QTcpServer site;
            check(site.listen(QHostAddress::LocalHost), "A stand-in for Lichess");
            QPointer<QTcpSocket> events, game, seek;
            QStringList asked;
            QByteArray authorization;
            bool refuseMove = false;
            const auto say = [](QTcpSocket *to, const QByteArray &line) {
                to->write(line + "\n");
                to->flush();
            };
            const auto state = [](const QByteArray &moves, const QByteArray &more = {}) {
                return R"({"type":"gameState","moves":")" + moves +
                       R"(","wtime":600000,"btime":590000,"winc":0,"binc":0,"status":"started")" + more + "}";
            };
            QByteArray played;
            QObject::connect(&site, &QTcpServer::newConnection, [&] {
                auto *socket = site.nextPendingConnection();
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                    const auto text = socket->readAll();
                    const auto target = QString::fromLatin1(text.left(text.indexOf(" HTTP")));
                    if (target.isEmpty() || !(target.startsWith("GET ") || target.startsWith("POST ")))
                        return; // la suite d'une requête déjà lue
                    asked << target;
                    if (const auto at = text.toLower().indexOf("authorization: "); at >= 0)
                        authorization = text.mid(at + 15, text.indexOf('\r', at) - at - 15);
                    const bool stream = target.startsWith("GET ") || target == "POST /api/board/seek";
                    const bool refused = refuseMove && target.contains("/move/");
                    const QByteArray body = refused ? R"({"error":"Not your turn"})" : R"({"ok":true})";
                    socket->write((refused ? QByteArray("HTTP/1.1 400 Bad Request\r\n") : QByteArray("HTTP/1.1 200 OK\r\n")) + "Connection: close\r\n" +
                                  (stream ? QByteArray() : "Content-Length: " + QByteArray::number(body.size()) + "\r\n") + "\r\n");
                    if (target == "GET /api/stream/event")
                        events = socket;
                    else if (target == "POST /api/board/seek")
                        seek = socket;
                    else if (target.startsWith("GET /api/board/game/stream/")) {
                        game = socket;
                        say(socket, R"({"type":"gameFull","id":"abcd1234","rated":false,"createdAt":1796185037532,"white":{"id":"simzy","name":"Simzy","title":null,"rating":1700},"black":{"id":"rival","name":"Rival","title":"FM","rating":2100},"initialFen":"startpos","clock":{"initial":600000,"increment":0},"state":)" +
                                        state(played) + "}");
                    } else {
                        socket->write(body);
                        socket->disconnectFromHost();
                    }
                });
            });
            t64::LichessPlay play;
            play.setBase("http://127.0.0.1:" + QString::number(site.serverPort()));
            play.setAccount("Simzy", "lip_jeu12345");
            const auto until = [](const std::function<bool()> &done) {
                for (int i = 0; i < 1000 && !done(); ++i)
                    QTest::qWait(5);
                return done();
            };
            QSignalSpy started(&play, &t64::LichessPlay::started), finished(&play, &t64::LichessPlay::finished);
            check(t64::LichessPlay::seekable(10, 0) && !t64::LichessPlay::seekable(5, 0) && !t64::LichessPlay::seekable(3, 2),
                  "Public seeks are rapid or slower");
            play.seek(3, 0, false);
            check(play.state()["phase"] == "idle" && asked.isEmpty(), "A blitz seek is never sent");
            play.seek(10, 0, false);
            check(until([&] { return events && seek; }) && play.state()["phase"] == "waiting" && authorization == "Bearer lip_jeu12345",
                  "The account stream opens, then the seek");
            say(events, R"({"type":"challenge","challenge":{"id":"defi0001","challenger":{"name":"Ami","rating":1500},"variant":{"key":"standard"},"rated":true,"timeControl":{"type":"clock","show":"5+3"}}})");
            check(until([&] { return play.state()["challenges"].toList().size() == 1; }) &&
                      play.state()["challenges"].toList()[0].toMap()["clock"] == "5+3",
                  "An incoming challenge is offered");
            say(events, R"({"type":"challengeCanceled","challenge":{"id":"defi0001"}})");
            check(until([&] { return play.state()["challenges"].toList().isEmpty(); }), "A withdrawn challenge goes away");
            say(events, R"({"type":"gameStart","game":{"gameId":"lente123","color":"white","speed":"correspondence","compat":{"board":true}}})");
            say(events, R"({"type":"gameStart","game":{"gameId":"abcd1234","color":"white","speed":"rapid","compat":{"board":true}}})");
            check(until([&] { return play.playing(); }) && started.size() == 1 && play.state()["myWhite"].toBool() &&
                      play.state()["black"].toMap()["title"] == "FM" && asked.filter("lente123").isEmpty(),
                  "The game found opens; a correspondence game does not");
            check(play.targets("e2") == QStringList({"e3", "e4"}) && play.targets("e7").isEmpty() && play.clockMs(true) == 600000,
                  "Only legal moves of my side, and the clock waits for the first moves");
            play.move("e2e5");
            check(asked.filter("/move/").isEmpty(), "An illegal move is not sent");
            play.move("e2e4");
            check(until([&] { return asked.contains("POST /api/board/game/abcd1234/move/e2e4"); }) && play.state()["sent"] == "e2e4",
                  "My move leaves");
            say(game, state("e2e4 c7c5"));
            check(until([&] { return play.state()["moves"].toStringList() == QStringList({"e4", "c5"}); }) && play.state()["myTurn"].toBool(),
                  "The answer is played");
            QTest::qWait(120);
            check(play.clockMs(true) < 599950 && play.clockMs(false) == 590000, "My clock runs, not the other");
            refuseMove = true;
            play.move("g1f3");
            check(until([&] { return play.state()["error"].toString().contains("Not your turn"); }) && play.playing() &&
                      play.state()["sent"].toString().isEmpty(),
                  "A refused move can be tried again");
            refuseMove = false;
            // La liaison tombe : la partie continue, on y revient avec ce qui s'est joué entre-temps.
            played = "e2e4 c7c5 g1f3 d7d6";
            game->disconnectFromHost();
            game.clear();
            check(until([&] { return play.state()["moves"].toStringList().size() == 4; }) && started.size() == 1 &&
                      play.state()["error"].toString().isEmpty(),
                  "A dropped stream reconnects to the same game");
            say(game, state(played, R"(,"bdraw":true)"));
            check(until([&] { return play.state()["drawOffer"].toBool(); }), "A draw offer is shown");
            play.leave();
            check(play.playing(), "A game cannot be left by closing the window");
            say(game, QByteArray(state(played, R"(,"winner":"white")")).replace("started", "resign"));
            check(until([&] { return play.state()["phase"] == "over"; }) && finished.size() == 1 && play.clockMs(true) == 600000, "The end is announced once");
            const auto kept = t64::parsePgn(play.pgn());
            check(kept.size() == 1 && kept[0].nodes.size() == 5 && kept[0].tags.at("Result") == "1-0" &&
                      kept[0].tags.at("BlackElo") == "2100" && kept[0].tags.at("TimeControl") == "600+0" &&
                      kept[0].tags.at("Site") == "https://lichess.org/abcd1234",
                  "The game is ready to analyse");
            play.leave();
            check(play.state()["phase"] == "idle", "Then the window is free again");
        }
        std::cout << checks << " online checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

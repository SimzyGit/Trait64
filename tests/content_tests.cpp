// SPDX-License-Identifier: AGPL-3.0-or-later
#include "bookfile.h"
#include "content.h"
#include "game.h"
#include "syncbundle.h"
#include "uci.h"
#include "unpack.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <archive.h>
#include <archive_entry.h>
#include <iostream>
#include <memory>

void check(bool ok, const char *text) {
    if (!ok)
        throw std::runtime_error(text);
}
template <class F> void rejects(F f) {
    bool rejected = false;
    try {
        f();
    } catch (const std::exception &) {
        rejected = true;
    }
    check(rejected, "Unsafe or invalid package accepted");
}
void zip(const QString &path, const QString &name, const QByteArray &bytes, bool symlink = false) {
    auto *writer = archive_write_new();
    archive_write_set_format_zip(writer);
    check(archive_write_open_filename(writer, QFile::encodeName(path).constData()) == ARCHIVE_OK,
          "Create zip fixture");
    auto *entry = archive_entry_new();
    archive_entry_set_pathname(entry, name.toUtf8().constData());
    archive_entry_set_filetype(entry, symlink ? AE_IFLNK : AE_IFREG);
    archive_entry_set_perm(entry, 0644);
    archive_entry_set_size(entry, symlink ? 0 : bytes.size());
    if (symlink)
        archive_entry_set_symlink(entry, "../../outside");
    check(archive_write_header(writer, entry) == ARCHIVE_OK, "Zip entry");
    if (!symlink)
        check(archive_write_data(writer, bytes.constData(), bytes.size()) == bytes.size(), "Zip content");
    archive_entry_free(entry);
    archive_write_close(writer);
    archive_write_free(writer);
}
bool waitFor(const std::function<bool()> &condition, int timeout = 15000) {
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < timeout)
        QTest::qWait(20);
    return condition();
}
// Le catalogue n'accepte que ses sites en https : l'essai détourne les requêtes vers un
// serveur tenu ici.
class Detour : public QNetworkAccessManager {
  public:
    explicit Detour(quint16 port) : port_(port) {}

  protected:
    QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *data) override {
        auto local = request;
        local.setUrl(QUrl(QString("http://127.0.0.1:%1/file").arg(port_)));
        return QNetworkAccessManager::createRequest(op, local, data);
    }

  private:
    quint16 port_;
};

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    try {
        {
            // Un EPUB à l'écran : ses pages dans l'ordre du sommaire, une image rapportée à son
            // fichier, sans script ni couleur imposée.
            const auto book = dir.path() + "/livre.epub";
            auto *writer = archive_write_new();
            archive_write_set_format_zip(writer);
            check(archive_write_open_filename(writer, QFile::encodeName(book).constData()) == ARCHIVE_OK, "Create the EPUB");
            const auto add = [&](const char *name, const QByteArray &bytes) {
                auto *entry = archive_entry_new();
                archive_entry_set_pathname(entry, name);
                archive_entry_set_filetype(entry, AE_IFREG);
                archive_entry_set_size(entry, bytes.size());
                check(archive_write_header(writer, entry) == ARCHIVE_OK && archive_write_data(writer, bytes.constData(), size_t(bytes.size())) == bytes.size(),
                      "Fill the EPUB");
                archive_entry_free(entry);
            };
            add("META-INF/container.xml", R"(<container><rootfiles><rootfile full-path="OPS/livre.opf"/></rootfiles></container>)");
            add("OPS/livre.opf", R"(<package><manifest><item id="b" href="texte/deux.xhtml"/><item id="a" href="texte/un.xhtml"/><item id="c" href="texte/vide.xhtml"/></manifest>
                                    <spine><itemref idref="a"/><itemref idref="b"/><itemref idref="c"/></spine></package>)");
            add("OPS/texte/un.xhtml", R"(<html><head><title>Un</title><style>p{color:red}</style></head><body style="color:white"><h1>Un</h1><p>1.e4 e5</p><img alt="x" src="../images/d%201.png"/><script>alert(1)</script></body></html>)");
            add("OPS/texte/deux.xhtml", R"(<html><body><p>Deux <img src="../../../../../etc/passwd"/><img src="https://exemple.org/x.png"/></p></body></html>)");
            add("OPS/texte/vide.xhtml", "<html><body><p> </p></body></html>");
            add("OPS/images/d 1.png", "image");
            archive_write_close(writer);
            archive_write_free(writer);
            const auto images = dir.path() + "/images";
            QDir().mkpath(images);
            const auto pages = t64::bookPages(book, images);
            check(pages.size() == 2 && pages[0].contains("1.e4 e5") && pages[1].contains("Deux"), "An EPUB has its pages in reading order, the empty ones left out");
            check(!pages[0].contains("alert") && !pages[0].contains("color") && !pages[0].contains("<title"), "Without script nor imposed colours");
            check(pages[0].contains("<a href=\"file://") && QDir(images).entryList(QDir::Files).size() == 1, "Its image is extracted under a link");
            check(!pages[1].contains("passwd") && !pages[1].contains("https"), "Nothing outside the book is shown");
        }
        {
            // Le paquet de synchronisation : chiffré, il s'ouvre avec sa phrase seulement ;
            // un paquet en clair déposé dans le dossier partagé est refusé.
            const auto bundle = dir.path() + "/sync.t64z";
            check(t64::writeSyncBundle(bundle, {{"settings.json", "{}"}}, "phrase secrète").isEmpty(),
                  "A sync bundle is written encrypted");
            QMap<QString, QByteArray> files;
            check(t64::readSyncBundle(bundle, "phrase secrète", &files).isEmpty() && files.value("settings.json") == "{}",
                  "The sync bundle opens with its passphrase");
            files.clear();
            check(!t64::readSyncBundle(bundle, "mauvaise phrase", &files).isEmpty(),
                  "A wrong passphrase is refused");
            const auto forged = dir.path() + "/forged.t64z";
            {
                std::unique_ptr<struct archive, decltype(&archive_write_free)> writer(archive_write_new(), &archive_write_free);
                archive_write_set_format_zip(writer.get());
                archive_write_open_filename(writer.get(), QFile::encodeName(forged).constData());
                std::unique_ptr<struct archive_entry, decltype(&archive_entry_free)> entry(archive_entry_new(), &archive_entry_free);
                archive_entry_set_pathname(entry.get(), "settings.json");
                archive_entry_set_filetype(entry.get(), AE_IFREG);
                archive_entry_set_perm(entry.get(), 0600);
                archive_entry_set_size(entry.get(), 2);
                archive_write_header(writer.get(), entry.get());
                archive_write_data(writer.get(), "{}", 2);
                archive_write_close(writer.get());
            }
            files.clear();
            check(!t64::readSyncBundle(forged, "phrase secrète", &files).isEmpty() && files.isEmpty(),
                  "An unencrypted bundle dropped in the shared folder is refused");
        }
        const auto chapters = t64::sectionsFromPlainText(
            "Avant-propos\n\nChapitre 1 : Le centre\n\n1.e4 e5 2.Cf3\n\nChapter 2\n\n1.d4 d5", "Livre");
        check(chapters.size() == 3 && chapters[1].title.starts_with("Chapitre 1")
                  && chapters[2].text.find("1.d4") != std::string::npos,
              "Book chapters split on headings");
        const auto page = t64::sectionFromHtml(
            "<html><head><title>T</title></head><body><h2>Partie Est</h2><p>1.e4 <b>e5</b></p><p>Bien.</p></body></html>");
        check(page.title == "Partie Est" && page.text.find("1.e4 e5") != std::string::npos
                  && page.text.find("Bien.") > page.text.find("e5"),
              "Book page read from HTML");
        check(t64::Content::allowedUrl(QUrl("https://github.com/a/b/releases/download/v/file"), true),
              "Official engine host");
        check(!t64::Content::allowedUrl(QUrl("http://github.com/file"), true), "Reject HTTP");
        check(!t64::Content::allowedUrl(QUrl("https://github.com.evil.invalid/file"), true),
              "Reject host suffix");
        check(!t64::Content::allowedUrl(QUrl("https://github.com:8443/file"), true), "Reject alternate port");
        check(!t64::Content::allowedUrl(QUrl("https://user@github.com/file"), true),
              "Reject embedded credentials");
        check(t64::Content::allowedUrl(QUrl("https://lichess.org/api/broadcast/round/abcd1234.pgn"), false),
              "Lichess broadcast PGN allowed for databases");
        check(!t64::Content::allowedUrl(QUrl("https://lichess.org/account/logout"), false),
              "Only the Lichess broadcast API is allowed");
        check(!t64::Content::allowedUrl(QUrl("https://lichess.org/api/broadcast/../account"), false),
              "No escape from the broadcast API");
        check(!t64::Content::allowedUrl(QUrl("https://lichess.org/api/broadcast/round/x.pgn"), true),
              "Lichess never serves an engine");
        check(t64::Content::allowedUrl(QUrl("https://database.lichess.org/broadcast/lichess_db_broadcast_2026-11.pgn.zst"), false)
                  && !t64::Content::allowedUrl(QUrl("https://database.lichess.org/standard/x.pgn.zst"), false),
              "Only the broadcast folder of the Lichess database is allowed");
        {
            // Les séries se déduisent de la date : mois parus, numéros de TWIC, une entrée par an.
            const QVariantMap monthly{{"every", "month"}, {"pattern", "https://x/%1.zst"}, {"first", "2025-11"},
                                      {"bytes", QVariantList{10, 10}}, {"games", QVariantList{1000, 1000}}};
            const QVariantMap base{{"id", "b-{year}"}, {"title", "T {year}"}, {"description", "{first} {last}"}};
            auto recent = base, yearly = base;
            auto series = monthly;
            series["latest"] = 2;
            recent["series"] = series;
            series = monthly;
            series["byYear"] = true;
            yearly["series"] = series;
            const auto early = t64::Content::expand({recent}, QDate(2026, 3, 2)).first().toMap();
            check(early["version"] == "2026-01" && early["urls"].toStringList().size() == 2 && early["approxBytes"] == 20,
                  "A month is offered only once it is published");
            const auto years = t64::Content::expand({yearly}, QDate(2026, 3, 9));
            check(years.size() == 2 && years[0].toMap()["id"] == "b-2026" && years[0].toMap()["version"] == "2026-02"
                      && years[1].toMap()["urls"].toStringList().size() == 2,
                  "A series gives one base per year, the latest first");
            auto weekly = base;
            weekly["series"] = QVariantMap{{"every", "week"}, {"pattern", "https://x/%1"}, {"first", 920}, {"latest", 1}};
            check(t64::Content::expand({weekly}, QDate(2026, 12, 22)).first().toMap()["version"] == "1676",
                  "TWIC issues are numbered from the calendar");
        }
        check(!t64::Content::allowedUrl(QUrl("https://www.pgnmentor.com/engine"), true),
              "Data source cannot supply executable");
        check(!t64::Content::compatible({{"kind", "engine"}, {"minGlibc", "999.0"}}),
              "Reject unavailable runtime");
        const auto canceled = std::make_shared<std::atomic_bool>(false);
        QVariantMap entry{{"id", "fixture"},
                          {"kind", "database"},
                          {"version", "1"},
                          {"format", "zip"},
                          {"title", "Fixture"}};
        const auto archive = dir.path() + "/fixture.zip";
        const QByteArray pgn("[Event \"Test\"]\n1.e4 e5 *\n");
        zip(archive, "Games.pgn", pgn);
        // Une base mensuelle en zip : son PGN est extrait tel quel pour l'import.
        check(t64::extractPgnFromZip(archive, dir.path() + "/extracted.pgn").isEmpty(),
              "A zipped PGN is extracted");
        QFile extracted(dir.path() + "/extracted.pgn");
        check(extracted.open(QIODevice::ReadOnly) && extracted.readAll() == pgn,
              "The extracted PGN is intact");
        check(!t64::extractPgnFromZip(dir.path() + "/missing.zip", dir.path() + "/x.pgn").isEmpty(),
              "A missing archive is reported");
        check(t64::extractPgnFromArchive(archive, dir.path() + "/any.pgn").isEmpty(),
              "Any archive format yields its PGN");
        // Une grande base en plusieurs archives (les numéros de TWIC) : les PGN s'ajoutent.
        {
            const QByteArray second("[Event \"Deux\"]\n1.d4 d5 *\n");
            QTemporaryDir parts;
            zip(parts.path() + "/payload", "a.pgn", pgn);
            zip(parts.path() + "/payload.1", "b.pgn", second);
            auto multi = entry;
            multi["id"] = "multi";
            multi["urls"] = QStringList{"https://theweekinchess.com/zips/twic1g.zip",
                                        "https://theweekinchess.com/zips/twic2g.zip"};
            const auto both = t64::Content::installPackage(multi, parts.path() + "/payload",
                                                           dir.path() + "/multi", canceled);
            QFile merged(both["path"].toString());
            check(merged.open(QIODevice::ReadOnly) && merged.readAll() == pgn + "\n\n" + second,
                  "Every archive of a multi-part base is unpacked in order");
        }
        {
            // Un mois de retransmissions Lichess : un PGN compressé seul, sans nom ni taille.
            const auto packed = dir.path() + "/month.pgn.zst";
            const auto compress = [&](const QString &path) {
                std::unique_ptr<struct archive, decltype(&archive_write_free)> writer(archive_write_new(), &archive_write_free);
                check(archive_write_add_filter_zstd(writer.get()) == ARCHIVE_OK, "zstd is available");
                archive_write_set_format_raw(writer.get());
                archive_write_open_filename(writer.get(), QFile::encodeName(path).constData());
                std::unique_ptr<struct archive_entry, decltype(&archive_entry_free)> item(archive_entry_new(), &archive_entry_free);
                archive_entry_set_filetype(item.get(), AE_IFREG);
                archive_write_header(writer.get(), item.get());
                archive_write_data(writer.get(), pgn.constData(), size_t(pgn.size()));
                archive_write_close(writer.get());
            };
            compress(packed);
            QFile plain(dir.path() + "/month.pgn");
            check(t64::isCompressedPgn(packed) && !t64::isCompressedPgn("base.zst")
                      && t64::extractPgnFromArchive(packed, plain.fileName()).isEmpty()
                      && plain.open(QIODevice::ReadOnly) && plain.readAll() == pgn,
                  "A compressed PGN is unpacked");
            QTemporaryDir parts;
            compress(parts.path() + "/payload");
            compress(parts.path() + "/payload.1");
            auto months = entry;
            months["id"] = "months";
            months["format"] = "pgn.zst";
            months["urls"] = QStringList{"https://database.lichess.org/broadcast/a.pgn.zst",
                                         "https://database.lichess.org/broadcast/b.pgn.zst"};
            const auto both = t64::Content::installPackage(months, parts.path() + "/payload", dir.path() + "/months", canceled);
            QFile merged(both["path"].toString());
            check(merged.open(QIODevice::ReadOnly) && merged.readAll() == pgn + "\n\n" + pgn,
                  "Compressed months are unpacked one after the other");
        }
        auto installed = t64::Content::installPackage(entry, archive, dir.path() + "/data", canceled);
        QFile file(installed["path"].toString());
        check(file.open(QIODevice::ReadOnly), "Installed data accessible");
        check(file.readAll() == pgn && !QFileInfo(file).isExecutable(),
              "PGN stays data, no executable permission");
        file.close();
        const auto again = t64::Content::installPackage(entry, archive, dir.path() + "/data", canceled);
        check(!QFileInfo::exists(installed["path"].toString()) && QFileInfo::exists(again["path"].toString()),
              "Downloading a base again replaces its previous copy");
        entry["sha256"] = QString(64, '0');
        rejects([&] { t64::Content::installPackage(entry, archive, dir.path() + "/bad", canceled); });
        check(!QFileInfo::exists(dir.path() + "/bad/fixture.json"), "Failed digest leaves no receipt");
        entry.remove("sha256");
        zip(archive, "../../escape.pgn", pgn);
        rejects([&] { t64::Content::installPackage(entry, archive, dir.path() + "/bad", canceled); });
        check(!QFileInfo::exists(dir.path() + "/escape.pgn"), "Traversal never writes outside staging");
        zip(archive, "Games.pgn", {}, true);
        rejects([&] { t64::Content::installPackage(entry, archive, dir.path() + "/bad", canceled); });
        zip(archive, "Games.pgn", "<html>Service unavailable</html>");
        rejects([&] { t64::Content::installPackage(entry, archive, dir.path() + "/bad", canceled); });
        zip(archive, "Games.pgn", pgn);
        canceled->store(true);
        rejects([&] { t64::Content::installPackage(entry, archive, dir.path() + "/cancel", canceled); });
        canceled->store(false);
        t64::Content manager(dir.path() + "/catalog");
        auto catalog = manager.catalog();
        check(catalog.size() >= 30, "Compiled catalogue available offline");
        QSet<QString> ids;
        int engines = 0, champions = 0;
        for (const auto &value : catalog) {
            const auto row = value.toMap();
            check(!ids.contains(row["id"].toString()), "Unique catalogue identifiers");
            ids.insert(row["id"].toString());
            check(row["kind"] == "external" ||
                      t64::Content::allowedUrl(QUrl(row["url"].toString()), row["kind"] == "engine"),
                  "Catalogue URL policy");
            for (const auto &part : row["urls"].toStringList())
                check(t64::Content::allowedUrl(QUrl(part), false), "Every part of a multi-file entry is allowed");
            if (row["kind"] == "engine") {
                ++engines;
                check(row["sha256"].toString().size() == 64 && row["bytes"].toLongLong() > 0,
                      "Pinned executable digest and size");
            }
            if (row["category"] == "Champions du monde")
                ++champions;
        }
        check(engines == 10 && champions == 23, "Ten engines (Lc0, five Maia, Fairy-Stockfish), 23 world champions");
        check(ids.contains("pgnmentor-sindarov") && ids.contains("lichess-worldchamp2026"),
              "Sindarov and the 2026 match are in the catalogue");
        {
            // Un téléchargement coupé deux fois reprend où il en était, ou de zéro si le
            // serveur ne sait pas reprendre ; annulé pendant la pause, il s'arrête net.
            QByteArray games;
            for (int i = 0; i < 400; ++i)
                games += "[White \"" + QCryptographicHash::hash(QByteArray::number(i), QCryptographicHash::Sha256).toHex() +
                         "\"]\n\n1. e4 e5 *\n\n";
            const auto packed = dir.path() + "/coupure.zip";
            zip(packed, "Steinitz.pgn", games);
            QFile source(packed);
            check(source.open(QIODevice::ReadOnly), "The archive to serve");
            const auto whole = source.readAll();
            bool resumes = true;
            int cuts = 0;
            QStringList ranges;
            QTcpServer server;
            check(server.listen(QHostAddress::LocalHost), "A local site");
            QObject::connect(&server, &QTcpServer::newConnection, [&] {
                auto *socket = server.nextPendingConnection();
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [&, socket] {
                    const auto head = QString::fromLatin1(socket->readAll()).toLower();
                    const auto mark = head.indexOf("range: bytes=");
                    qsizetype from = mark < 0 ? 0 : head.mid(mark + 13).section('-', 0, 0).toLongLong();
                    ranges << QString::number(from);
                    if (!resumes)
                        from = 0;
                    const auto rest = whole.mid(from);
                    socket->write((from ? "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes " + QByteArray::number(from) + '-' +
                                              QByteArray::number(whole.size() - 1) + '/' + QByteArray::number(whole.size()) + "\r\n"
                                        : QByteArray("HTTP/1.1 200 OK\r\n")) +
                                  "ETag: \"a\"\r\nConnection: close\r\nContent-Length: " + QByteArray::number(rest.size()) + "\r\n\r\n");
                    socket->write(cuts-- > 0 ? rest.first(rest.size() / 2) : rest);
                    socket->disconnectFromHost();
                });
            });
            for (const bool able : {true, false}) {
                t64::Content shaky(dir.path() + (able ? "/reprise" : "/zero"));
                shaky.setNetwork(std::make_unique<Detour>(server.serverPort()));
                QSignalSpy ready(&shaky, &t64::Content::ready);
                resumes = able;
                cuts = 2;
                ranges.clear();
                shaky.install("pgnmentor-steinitz");
                check(waitFor([&] { return !shaky.busy(); }) && ready.size() == 1, "A download survives two cuts");
                QFile got(ready[0][0].toString());
                check(got.open(QIODevice::ReadOnly) && got.readAll().contains(games.last(200).trimmed()) && ranges.size() == 3 &&
                          ranges[1].toInt() > 0,
                      "Nothing is missing and only the rest was asked again");
            }
            t64::Content stopped(dir.path() + "/arret");
            stopped.setNetwork(std::make_unique<Detour>(server.serverPort()));
            cuts = 1000;
            stopped.install("pgnmentor-steinitz");
            check(waitFor([&] { return stopped.status().startsWith("Connexion perdue"); }), "The pause is told");
            stopped.cancel();
            check(!stopped.busy(), "Cancelling during the pause stops at once");
        }
        manager.install("../unknown");
        check(!manager.busy(), "Unknown content never starts network");
        // Explicit opt-in: verify official packages already downloaded into the supplied directory.
        const auto real = qEnvironmentVariable("T64_CONTENT_FIXTURES");
        if (!real.isEmpty())
            for (const auto &value : catalog) {
                const auto row = value.toMap();
                const auto source = real + '/' + QUrl(row["url"].toString()).fileName();
                if (!QFileInfo(source).isFile() || !row["compatible"].toBool())
                    continue;
                auto installed = t64::Content::installPackage(row, source, dir.path() + "/real", canceled);
                if (row["kind"] == "engine") {
                    t64::Uci engine;
                    QSignalSpy failed(&engine, &t64::Uci::failed), best(&engine, &t64::Uci::bestMove);
                    engine.start(installed["path"].toString(), 1, 16, 1, 20);
                    check(waitFor([&] { return engine.ready() || !failed.empty(); }) && engine.ready(),
                          "Official engine handshake");
                    const auto fen = QString::fromStdString(chess::constants::STARTPOS);
                    engine.analyse(fen, "position startpos", true, 200);
                    check(waitFor([&] { return !best.empty() || !failed.empty(); }) && !best.empty(),
                          "Official engine returns move");
                    t64::Game game;
                    game.play(0, best[0][0].toString().toStdString());
                    engine.shutdown();
                } else {
                    QFile pgnFile(installed["path"].toString());
                    check(pgnFile.open(QIODevice::ReadOnly), "Real PGN");
                    check(!t64::parsePgn(pgnFile.readAll().toStdString()).empty(),
                          "Real source games parse legally");
                }
                std::cout << "Verified official fixture: " << row["title"].toString().toStdString() << '\n';
            }
        if (qEnvironmentVariableIsSet("T64_CONTENT_NETWORK")) {
            QSignalSpy ready(&manager, &t64::Content::ready);
            manager.install("pgnmentor-steinitz");
            check(waitFor([&] { return !manager.busy(); }, 120000), "Real network download timeout");
            if (ready.empty())
                std::cerr << manager.status().toStdString() << '\n';
            check(ready.size() == 1, "Real HTTPS download completed");
            auto receipt = ready[0][1].toMap();
            check(receipt["sha256"].toString().size() == 64 && QFileInfo::exists(ready[0][0].toString()),
                  "Network receipt and extracted PGN");
            manager.remove("pgnmentor-steinitz");
            check(!QFileInfo::exists(ready[0][0].toString()), "Remove managed download");
            std::cout << "Verified real Qt HTTPS download and removal\n";
        }
        std::cout << "Content integrity, archive security and catalogue checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

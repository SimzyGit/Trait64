// SPDX-License-Identifier: AGPL-3.0-or-later
// Essais aléatoires guidés (libFuzzer) de tout ce que Trait64 lit et n'a pas écrit : fichiers
// reçus, réponses des sites, lignes d'un moteur. Refuser est permis ; planter, déborder ou
// tourner sans fin ne l'est pas. Mode d'emploi : docs/TESTING.md.
#include "biography.h"
#include "bookfile.h"
#include "broadcasts.h"
#include "chessbase.h"
#include "cql.h"
#include "croissant.h"
#include "ctg.h"
#include "eboard.h"
#include "entrants.h"
#include "explorer.h"
#include "fide.h"
#include "composition.h"
#include "fiderecord.h"
#include "national.h"
#include "game.h"
#include "portraits.h"
#include "puzzles.h"
#include "scid.h"
#include "scoresheet.h"
#include "sealed.h"
#include "syncbundle.h"
#include "uci.h"
#include "unpack.h"
#include "season.h"
#include "upcoming.h"
#include "variant.h"
#include "voice.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <functional>
#include <map>

namespace {
const QString start = QString::fromUtf8(chess::constants::STARTPOS);
QTemporaryDir *work;

QString put(const QString &name, const QByteArray &bytes) {
    const auto path = work->filePath(name);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
        std::abort();
    return path;
}
// Une base tient en plusieurs fichiers : chacun est précédé de sa taille, sur deux octets.
void putAll(const QByteArray &bytes, const QStringList &names) {
    qsizetype at = 0;
    for (const auto &name : names) {
        qsizetype size = 0;
        if (at + 2 <= bytes.size())
            size = uchar(bytes[at]) | uchar(bytes[at + 1]) << 8, at += 2;
        put(name, bytes.mid(at, size));
        at += size;
    }
}
void pgn(const QByteArray &bytes) {
    for (const auto &game : t64::parsePgn(bytes.toStdString(), 200))
        t64::parsePgn(game.pgn(), 2); // ce qu'on écrit doit se relire
}
void book(const QByteArray &bytes, const QString &name) {
    t64::OpeningBook book;
    if (book.open(put(name, bytes).toStdString()))
        book.moves(chess::Board());
}
template <class Export> void base(const QByteArray &bytes, const QStringList &names, const Export &write) {
    putAll(bytes, names);
    QBuffer sink;
    sink.open(QIODevice::WriteOnly);
    write(work->filePath(names.first()), sink);
    t64::parsePgn(sink.data().toStdString(), 200);
}

const std::map<std::string, std::function<void(const QByteArray &)>> readers{
    {"pgn", pgn},
    {"epd", [](const QByteArray &b) { t64::parseEpd(b.toStdString()); }},
    {"fen", [](const QByteArray &b) {
         const auto fen = b.toStdString();
         const auto board = t64::checkedBoard(fen, true);
         t64::positionKey(fen);
         t64::positionHash(fen);
         t64::pawnKey(fen);
         chess::Movelist moves;
         chess::movegen::legalmoves(moves, board);
         for (const auto move : moves)
             chess::uci::moveToSan(board, move);
     }},
    {"composition", [](const QByteArray &b) {
         t64::Stipulation kind;
         int moves = 0;
         t64::readStipulation(b.left(40).toStdString(), kind, moves);
     }},
    {"cql", [](const QByteArray &b) {
         static const auto games = t64::parsePgn("1. e4 e5 (1... c5 2. Nf3) 2. Nf3 Nc6 3. Bb5 a6 4. Bxc6 dxc6 5. O-O *");
         t64::cql::Query(b.toStdString()).matches(games.front());
     }},
    {"variant", [](const QByteArray &b) {
         if (b.isEmpty())
             return;
         const auto kind = t64::variant::Kind(uchar(b[0]) % 4);
         const auto position = t64::variant::parseFen(kind, b.mid(1).toStdString());
         t64::variant::parseFen(kind, t64::variant::toFen(kind, position));
         t64::variant::outcome(kind, position);
         for (const auto &move : t64::variant::legalMoves(kind, position))
             t64::variant::play(kind, position, move);
     }},
    {"sheet", [](const QByteArray &b) { t64::decodeScoresheet(t64::sheetCells(b.left(600).toStdString())); }},
    {"voice", [](const QByteArray &b) { t64::moveFromSpeech(chess::Board(), b.left(300).toStdString(), "fr"); }},
    {"eboard", [](const QByteArray &b) {
         for (const auto kind : {t64::BoardKind::Dgt, t64::BoardKind::Chessnut, t64::BoardKind::Millennium}) {
             t64::ElectronicBoardProtocol board(kind);
             for (qsizetype at = 0; at < b.size(); at += 7)
                 board.feed({b.constData() + at, size_t(std::min<qsizetype>(7, b.size() - at))});
             if (!board.placement().empty())
                 t64::moveTo(chess::Board(), board.placement());
         }
     }},
    {"bin", [](const QByteArray &b) { book(b, "livre.bin"); }},
    {"abk", [](const QByteArray &b) { book(b, "livre.abk"); }},
    {"bkt", [](const QByteArray &b) { book(b, "livre.bkt"); }},
    {"ctg", [](const QByteArray &b) {
         putAll(b, {"livre.ctg", "livre.cto", "livre.ctb"});
         t64::OpeningBook book;
         if (book.open(work->filePath("livre.ctg").toStdString()))
             book.moves(chess::Board());
     }},
    {"si4", [](const QByteArray &b) { base(b, {"b.si4", "b.sg4", "b.sn4"}, [](const QString &p, QIODevice &out) { t64::scid::exportPgn(p, out); }); }},
    {"si5", [](const QByteArray &b) { base(b, {"b.si5", "b.sg5", "b.sn5"}, [](const QString &p, QIODevice &out) { t64::scid::exportPgn(p, out); }); }},
    {"cbh", [](const QByteArray &b) {
         base(b, {"b.cbh", "b.cbg", "b.cba", "b.cbp", "b.cbt", "b.cbc", "b.cbs"}, [](const QString &p, QIODevice &out) { t64::chessbase::exportPgn(p, out); });
     }},
    {"2cbh", [](const QByteArray &b) {
         base(b, {"b.2cbh", "b.2cbg", "b.2cba", "b.2lid"}, [](const QString &p, QIODevice &out) { t64::chessbase::exportPgn(p, out); });
     }},
    {"cbv", [](const QByteArray &b) {
         QBuffer sink;
         sink.open(QIODevice::WriteOnly);
         t64::chessbase::exportPgn(put("b.cbv", b), sink);
     }},
    {"croissant", [](const QByteArray &b) { t64::croissant::movetext(b, start.toStdString()); }},
    {"zip", [](const QByteArray &b) { t64::extractPgnFromZip(put("a.zip", b), work->filePath("a.pgn")); }},
    {"epub", [](const QByteArray &b) { t64::readBookFile(put("a.epub", b)); }},
    {"html", [](const QByteArray &b) { t64::sectionFromHtml(b); }},
    {"text", [](const QByteArray &b) { t64::sectionsFromPlainText(QString::fromUtf8(b), "Livre"); }},
    {"entrants", [](const QByteArray &b) {
         if (!b.isEmpty())
             t64::readEntrants(put(b[0] & 1 ? "liste.csv" : "liste.trf", b.mid(1)));
     }},
    {"sealed", [](const QByteArray &b) { t64::unseal(b, "trait64-essai-essai-essai"); }},
    {"bundle", [](const QByteArray &b) {
         QMap<QString, QByteArray> files;
         t64::readSyncBundle(put("s.t64", b), "essai", &files);
     }},
    {"puzzle", [](const QByteArray &b) {
         t64::PuzzleRecord record;
         t64::parseLichessPuzzle(QString::fromUtf8(b), record);
     }},
    {"uci", [](const QByteArray &b) {
         const auto line = QString::fromUtf8(b);
         t64::Uci::parseInfo(line, start);
         t64::Uci::parseOption(line);
     }},
    // Toutes les réponses JSON d'un site, l'une après l'autre.
    {"json", [](const QByteArray &b) {
         t64::OpeningExplorer::parse(b);
         t64::OpeningExplorer::parseTablebase(b);
         t64::OpeningExplorer::parseCloud(b, start);
         t64::OpeningExplorer::parseChessdb(b, start);
         t64::Broadcasts::parseTop(b);
         t64::Broadcasts::parseRound(b);
         t64::Broadcasts::parseSearch(b);
         t64::FideList::parseSearch(b);
         t64::fideSheet(b, 0);
         t64::fideRatings(b);
         t64::ffePlayers(b);
         t64::ffePlayer(b, "42");
         t64::uscfPlayer(b);
         t64::Biography::parse(b, "Carlsen, Magnus", "fr");
         t64::PortraitLoader::parseCredit(b);
         t64::upcomingTournaments(b, QDate(2026, 12, 31));
         t64::lastPairing(b);
         t64::pastedRatings(QString::fromUtf8(b));
         t64::playerSheetAddress(QString::fromUtf8(b));
     }},
};
const std::function<void(const QByteArray &)> *reader;
} // namespace

extern "C" int LLVMFuzzerInitialize(int *argc, char ***argv) {
    static QCoreApplication app(*argc, *argv);
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &) {});
    static QTemporaryDir folder;
    work = &folder;
    const auto found = readers.find(qgetenv("T64_FUZZ").toStdString());
    if (found == readers.end()) {
        std::fputs("T64_FUZZ :", stderr);
        for (const auto &[name, read] : readers)
            std::fprintf(stderr, " %s", name.c_str());
        std::fputs("\n", stderr);
        std::exit(2);
    }
    reader = &found->second;
    return 0;
}
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
    try {
        (*reader)(QByteArray(reinterpret_cast<const char *>(data), qsizetype(size)));
    } catch (const std::exception &) {
    }
    return 0;
}

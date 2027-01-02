// SPDX-License-Identifier: AGPL-3.0-or-later
#include "database.h"
#include <QCoreApplication>
#include <QDate>
#include <QFile>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
int checks = 0;
void check(bool ok, const char *message) {
    ++checks;
    if (!ok)
        throw std::runtime_error(message);
}
template <class F> void rejects(F action) {
    bool failed = false;
    try {
        action();
    } catch (const std::exception &) {
        failed = true;
    }
    check(failed, "Invalid repertoire operation accepted");
}
QString fen(const t64::Game &game, int node) {
    return QString::fromStdString(game.nodes.at(node).fen);
}

// Apprendre une ligne, mettre les révisions en pause, régler le rythme, chercher un modèle.
void course(const QString &path) {
    t64::Database db(path);
    const auto book = t64::parsePgn("1.e4 e5 (1...c5 2.Nf3 d6 3.d4) 2.Nf3 Nc6 3.Bb5 a6 4.Ba4 *").at(0);
    const auto id = db.createRepertoire("Ouvert", true, book);
    db.addToRepertoire(id, book);
    const auto line = db.lineToLearn(id);
    check(line["fresh"].toInt() == 6 && line["steps"].toList().size() == 7, "The line to learn is the longest unknown one");
    const int sicilian = book.nodes[1].children.at(1);
    const auto branch = db.lineToLearn(id, fen(book, sicilian));
    check(branch["steps"].toList().size() == 3, "A line can be learnt from the position on the board");
    const auto under = db.nextRepertoirePosition(id, false, {}, fen(book, sicilian));
    check(!under.isEmpty() && under["fen"].toString().contains(" w "), "Reviews can stay under one branch");

    check(db.repertoirePace(id) == 0, "A repertoire follows the general pace at first");
    db.setRepertoirePace(id, 95);
    check(db.repertoirePace(id) == 95, "A repertoire keeps its own pace");
    db.setRepertoirePace(id, 0);

    for (int i = 0; i < 3; ++i)
        db.reviewRepertoire(id, fen(book, 0), i == 0);
    check(db.hardPositions(10).size() == 1, "A move missed twice out of three is a hard one");
    db.reviewRepertoire(id, fen(book, 2), true);
    const auto due = [&] {
        for (const auto &row : db.repertoireWeaknesses(id))
            if (row.toMap()["fen"].toString().section(' ', 0, 1) == fen(book, 2).section(' ', 0, 1))
                return row.toMap()["due"].toString();
        return QString();
    };
    const auto before = due();
    db.pauseReviews(14);
    const auto paused = due();
    db.pauseReviews(-14);
    check(due() == before && (before.isEmpty() || QDate::fromString(paused, Qt::ISODate) == QDate::fromString(before, Qt::ISODate).addDays(14)),
          "A pause moves reviews away, and coming back early brings them home");
    rejects([&] { db.pauseReviews(0); });

    db.save(t64::parsePgn("[White \"Maitre\"]\n[Black \"Autre\"]\n[WhiteElo \"2650\"]\n[BlackElo \"2600\"]\n[ECO \"C60\"]\n[Result \"1-0\"]\n\n"
                          "1.e4 e5 2.Nf3 Nc6 3.Bb5 a6 4.Ba4 Nf6 5.O-O Be7 6.Re1 b5 7.Bb3 d6 8.c3 O-O 9.h3 Nb8 10.d4 Nbd7 11.Nbd2 Bb7 12.Bc2 Re8 13.Nf1 Bf8 14.Ng3 g6 15.a4 c5 16.d5 c4 17.Bg5 h6 18.Be3 Nc5 19.Qd2 h5 20.Bg5 Be7 1-0").at(0));
    for (const char *last : {"a6", "Nf6", "d6"})
        db.save(t64::parsePgn(std::string("[White \"Moi\"]\n[Black \"Lui\"]\n[WhiteElo \"1500\"]\n[BlackElo \"1500\"]\n[ECO \"C60\"]\n[Result \"0-1\"]\n\n1.e4 e5 2.Nf3 Nc6 3.Bb5 ") + last + " 0-1").at(0));
    const auto models = db.modelGames({"Moi"}, 5);
    check(models.size() == 1, "A strong winner in an opening I play is a model");
    check(db.modelGames({"Inconnu"}, 5).isEmpty() && db.reviewedLevel({}).isEmpty() && db.reviewedLevel({"Moi"}).isEmpty(),
          "No level and no model without games");
    check(db.winningPuzzles(1000, 1400, "endgame", 5).isEmpty(), "No position to win without puzzles");
}

// Défaire un import, enchaîner des recherches, corriger des dates, changer la profondeur de l'arbre.
void housekeeping(const QString &path, const QString &incoming) {
    t64::Database db(path);
    const auto game = [](const char *white, const char *black, const char *date, const char *result, const char *moves) {
        return QString("[White \"%1\"]\n[Black \"%2\"]\n[Date \"%3\"]\n[ECO \"C60\"]\n[Result \"%4\"]\n\n%5 %4\n\n").arg(white, black, date, result, moves);
    };
    const QString italian = "1.e4 e5 2.Nf3 Nc6 3.Bc4 Bc5 4.c3 Nf6 5.d3 d6 6.O-O O-O 7.Re1 a6 8.Bb3 Ba7 9.h3 h6 10.Nbd2 Re8 11.Nf1 Be6 12.Ng3";
    const auto kept = db.save(t64::parsePgn(game("Moi", "Dupont", "2026.03.04", "0-1", "1.e4 e5 2.Nf3").toStdString()).at(0));
    const auto before = db.importMark();
    QFile file(incoming);
    check(file.open(QIODevice::WriteOnly), "The incoming file is written");
    file.write((game("Dupont", "Moi", "2026.25.12", "1-0", "1.d4 d5 2.c4") + game("Moi", "Durand", "2025.01.02", "1-0", "1.e4 c5 2.Nf3") +
                game("Durand", "Dupont", "2099.01.02", "*", italian.toUtf8().constData())).toUtf8());
    file.close();
    check(db.importPgnFile(incoming, {}, {{"id", "essai"}, {"title", "Arrivage"}}) == 3, "Three games arrive");
    const auto after = db.importMark();

    const auto step = [](const QString &join, const QVariantMap &filters) { return QVariantMap{{"join", join}, {"filters", filters}}; };
    const QVariantMap mine{{"players", QStringList{"Moi"}}}, lost{{"players", QStringList{"Moi"}}, {"outcome", "loss"}}, lostBlack{{"players", QStringList{"Moi"}}, {"outcome", "loss"}, {"side", "black"}};
    check(db.countSearch({{"filters", mine}}) == 3 && db.countSearch({{"filters", lost}}) == 2 && db.countSearch({{"filters", lostBlack}}) == 1,
          "Results are read from the player's side");
    const QVariantList chain{step("", {{"player", "Dupont"}}), step("and", mine), step("not", lostBlack), step("or", {{"player", "Durand"}})};
    check(db.chainSearch(chain) == QList<qint64>{3, 2, 1, 3}, "Searches chain with and, except, or");
    check(db.search({}, {}, false, {}, false, {{"chain", chain}}).size() == 3, "The list shows the end of the chain");

    const auto odd = db.oddities(10);
    check(odd["date"].toMap()["count"].toInt() == 2 && odd["date"].toMap()["fixable"].toInt() == 1 && odd["result"].toMap()["count"].toInt() == 1,
          "Impossible dates and missing results are found");
    check(db.fixSwappedDates() == 1 && db.oddities(10)["date"].toMap()["count"].toInt() == 1, "Day and month written backwards are put right");
    const auto source = db.sources().first().toMap()["id"].toLongLong();
    const auto report = db.baseReport(source);
    check(report["games"].toInt() == 3 && report["years"].toList().size() == 3 && report["doubles"].toInt() == 0, "A base tells its years and results");

    const auto deep = t64::parsePgn(game("A", "B", "2020.01.01", "1-0", italian.toUtf8().constData()).toStdString()).at(0);
    const auto late = fen(deep, deep.mainline().at(21));
    check(db.explorer(late).size() == 1, "The tree knows move eleven");
    db.rebuildIndexes({}, 20);
    check(db.indexPlies() == 20 && db.explorer(late).isEmpty(), "A shorter tree stops at move ten");
    check(db.search({}, {}, false, late).size() == 1, "The position is still found past the tree");
    t64::Database other(path);
    check(other.indexPlies() == 20, "The depth belongs to the library");
    db.rebuildIndexes({}, 60);
    check(db.explorer(late).size() == 1, "A deeper tree knows it again");

    check(db.undoImport(before, after) == 3 && db.stats()["games"].toInt() == 1 && db.sources().isEmpty(), "An import is undone with its base");
    check(db.search({}, {}, true, {}, false).isEmpty() && db.search({}, {}, false, {}, true).size() == 3 && db.load(kept).tags.at("White") == "Moi", "The games wait in the trash");
    check(db.integrity() == "ok", "The library stays sound");
}
} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    try {
        QTemporaryDir dir;
        t64::Database db(dir.filePath("repertoires.sqlite"));
        const auto a = t64::parsePgn("{Plan de départ} 1.Nf3! Nf6 2.g3 g6 3.Bg2 {Fianchetto} *").at(0);
        const auto b = t64::parsePgn("1.g3 g6 2.Nf3 Nf6 3.Bg2 *").at(0);
        auto id = db.createRepertoire("Reti", true, a);
        const auto model = db.save(a);
        db.addToRepertoire(id, a, model);
        db.addToRepertoire(id, b);
        check(db.repertoireMoves(id, fen(a, 0)).size() == 2, "Several planned answers from one position");
        check(db.repertoireMoves(id, fen(a, 4)).size() == 1 &&
                  db.repertoireMoves(id, fen(b, 4)).first().toMap()["note"] == "Fianchetto",
              "Transpositions share continuation and annotations");
        check(db.repertoires().first().toMap()["positions"].toInt() == 4,
              "White training positions are deduplicated across move orders");
        db.addToRepertoire(id, a);
        check(db.repertoireMoves(id, fen(a, 4)).first().toMap()["note"] == "Fianchetto",
              "Repeated merges preserve notes without duplication");
        db.editRepertoireMove(id, fen(a, 0), "g2g3", "Choix principal", true);
        check(db.repertoireMoves(id, fen(a, 0)).first().toMap()["uci"] == "g2g3",
              "Principal continuation can be changed independently of alternatives");
        auto exported = db.exportRepertoire(id);
        auto roundTrip = t64::parsePgn(exported.pgn()).at(0);
        check(roundTrip.nodes[0].comment == "Plan de départ" &&
                  roundTrip.tags.at("Trait64RepertoireSide") == "White",
              "PGN export preserves root note and repertoire side");
        check(roundTrip.nodes[roundTrip.mainline()[1]].uci == "g2g3", "PGN principal move follows selection");
        bool nag = false;
        for (const auto &node : roundTrip.nodes)
            nag |= node.uci == "g1f3" && node.nags == std::vector<int>{1};
        check(nag, "Move annotations survive repertoire export");
        auto copy = db.createRepertoire("Copie", true, roundTrip);
        check(db.repertoireMoves(copy, fen(a, 0)).size() == 2 &&
                  db.repertoireMoves(copy, fen(a, 4)).size() == 1,
              "Exported transposition graph can be imported without losing edges");
        auto card = db.nextRepertoirePosition(id);
        check(!card.empty() && card["answers"].toList().size() > 0, "Due position has actual accepted moves");
        db.reviewRepertoire(id, fen(a, 4), false);
        check(db.repertoireWeaknesses(id).size() == 1 &&
                  db.repertoireWeaknesses(id).first().toMap()["successes"].toInt() == 0,
              "Failed recall is recorded as an observed weakness");
        db.reviewRepertoire(id, fen(b, 4), true);
        const auto weak = db.repertoireWeaknesses(id).first().toMap();
        check(weak["reviews"].toInt() == 2 && weak["successes"].toInt() == 1 &&
                  weak["interval"].toInt() >= 1 &&
                  weak["due"].toString() == QDate::currentDate().addDays(weak["interval"].toInt()).toString(Qt::ISODate),
              "Review schedule belongs to the position across transpositions");
        db.removeRepertoireMove(id, fen(a, 0), "g1f3");
        check(db.repertoireMoves(id, fen(a, 4)).size() == 1 &&
                  db.repertoireWeaknesses(id).first().toMap()["reviews"].toInt() == 2,
              "Deleting one route retains shared positions and their training history");
        rejects([&] { db.editRepertoireMove(id, fen(a, 0), "a2a3", "", true); });
        db.renameRepertoire(id, "Mon répertoire");
        check(db.repertoire(id)["name"] == "Mon répertoire", "Repertoire rename persists");
        rejects([&] { db.renameRepertoire(id, "   "); });
        t64::Game disconnected("8/8/8/8/8/8/4k3/K7 w - - 0 1");
        rejects([&] { db.addToRepertoire(id, disconnected); });
        t64::Game frc(t64::chess960Fen(518), true);
        rejects([&] { db.addToRepertoire(id, frc); });
        auto extension = t64::parsePgn("1.d4 d5 *").at(0);
        rejects([&] { db.importRepertoire(id, {extension, disconnected}); });
        check(db.repertoireMoves(id, fen(a, 0)).size() == 1, "Multi-game import rollback is atomic");
        auto deleted = t64::parsePgn("1.e4 (1.d4 d5) e5 *").at(0);
        deleted.removeVariation(deleted.nodes[0].children[1]);
        auto noOrphans = db.createRepertoire("Sans branche supprimée", true, deleted);
        check(db.repertoireMoves(noOrphans, fen(deleted, 0)).size() == 1,
              "Removed study branches are not added from backing nodes");
        auto black = db.createRepertoire("Noirs", false, a);
        const auto blackCard = db.nextRepertoirePosition(black);
        check(t64::checkedBoard(blackCard["fen"].toString().toStdString()).sideToMove() ==
                  chess::Color::BLACK,
              "Black repertoire trains only Black turns");
        auto cycle = t64::parsePgn("1.Nf3 Nf6 2.Ng1 Ng8 3.Nf3 *").at(0);
        auto circular = db.createRepertoire("Cycle", true, cycle);
        check(db.exportRepertoire(circular).nodes.size() == 5, "Cycle export terminates and retains graph");
        frc.play(0, "e2e4");
        auto variant = db.createRepertoire("960", true, frc);
        check(t64::parsePgn(db.exportRepertoire(variant).pgn()).at(0).chess960,
              "Chess960 repertoire export keeps variant");
        auto sicilian = t64::parsePgn("[Event \"Reference\"]\n1.e4 c5 *").at(0);
        db.save(sicilian);
        auto gaps = db.repertoireGaps(noOrphans);
        check(gaps.size() == 1 && gaps.first().toMap()["uci"] == "c7c5" &&
                  gaps.first().toMap()["count"].toInt() == 1,
              "Coverage identifies an actual missing opponent reply in local reference games");
        {
            // Couverture : 1.e4 préparé, 1...e5 et 1...c5 dans la base, 1...e5 seul préparé.
            t64::Database shelf(dir.path() + "/coverage.sqlite");
            // Des joueurs différents : la même partie enregistrée deux fois serait un doublon.
            const auto game = [](const QString &moves, int n) {
                return t64::parsePgn(QString("[White \"Joueur %1\"]\n%2 *").arg(n).arg(moves).toStdString())
                    .at(0);
            };
            for (int i = 0; i < 6; ++i)
                shelf.save(game("1.e4 e5 2.Nf3", i));
            for (int i = 0; i < 2; ++i)
                shelf.save(game("1.e4 c5 2.Nf3", 10 + i));
            const auto rep =
                shelf.createRepertoire("Couverture", true, t64::parsePgn("1.e4 e5 2.Nf3 *").at(0));
            const auto coverage = shelf.repertoireCoverage(rep);
            check(std::abs(coverage.covered - 0.75) < 1e-9,
                  "Coverage follows the replies' frequencies: 6 of 8 stay in");
            const auto rows = shelf.repertoireGaps(rep);
            check(rows.size() == 1 && rows[0].toMap()["san"] == "c5" &&
                      std::abs(rows[0].toMap()["chance"].toDouble() - 0.25) < 1e-9,
                  "The reply that leaves the repertoire carries its share of the games");
            for (int i = 0; i < 4; ++i)
                shelf.save(game("1.e4 e5 2.Nf3 Nc6", 20 + i));
            check(std::abs(shelf.repertoireCoverage(rep).covered - 10.0 / 12) < 1e-9,
                  "Replies after the end of the preparation do not count against it: 10 of 12 stay in");
            const auto thin = shelf.createRepertoire("Peu de parties", true, t64::parsePgn("1.d4 *").at(0));
            check(shelf.repertoireCoverage(thin).covered == 1.0,
                  "A position with fewer than five games says nothing: nothing is counted as leaking");

            // L'examen : la réponse manquante d'abord, puis ce que dit le moteur.
            const auto kinds = [&] { return shelf.repertoireExam(rep)["counts"].toMap(); };
            check(kinds()["missing"].toInt() == 1 && kinds()["refuted"].toInt() == 0 && shelf.repertoireExam(rep)["moves"].toInt() == 2,
                  "The exam counts one's own moves and finds the missing reply");
            auto todo = shelf.unjudgedMoves(rep, "Essai 1");
            check(todo.size() == 2 && todo[0].uci == "e2e4" && todo[1].uci == "g1f3", "The likeliest moves are judged first");
            for (auto &move : todo) {
                move.engine = "Essai 1";
                move.score = move.uci == "g1f3" ? -1.5 : .3;
                move.best = .4;
                move.bestSan = "Nc3";
                shelf.keepVerdict(rep, move);
            }
            check(shelf.unjudgedMoves(rep, "Essai 1").empty() && kinds()["refuted"].toInt() == 1, "A move the engine dislikes is refuted");
            check(shelf.outdatedVerdicts("Essai 1") == 0 && shelf.outdatedVerdicts("Essai 2") == 2, "A new engine has everything to judge again");
            auto again = todo[0];
            again.engine = "Essai 2";
            again.score = -.6;
            shelf.keepVerdict(rep, again);
            const auto rowsNow = shelf.repertoireExam(rep)["rows"].toList();
            check(kinds()["changed"].toInt() == 1 && std::any_of(rowsNow.begin(), rowsNow.end(), [](const QVariant &row) {
                      return row.toMap()["kind"] == "changed" && row.toMap()["oldEngine"] == "Essai 1" && row.toMap()["san"] == "e4";
                  }), "The new engine's change of mind shows, with the old one's view");

            // Avant la partie : les positions que cet adversaire amène le plus souvent.
            const auto wide = shelf.createRepertoire("Large", true,
                                                     t64::parsePgn("1.e4 e5 (1...c5 2.Nf3 d6 3.d4) 2.Nf3 Nc6 3.Bb5 *").at(0));
            shelf.save(t64::parsePgn("[White \"X\"]\n[Black \"Rival\"]\n1.e4 c5 2.Nf3 d6 *").at(0));
            const auto against = shelf.likelyPositions(wide, {"rival"});
            check(!against.isEmpty() && against[0].toMap()["answers"].toStringList() == QStringList{"d2d4"} &&
                      against[0].toMap()["sans"].toStringList() == QStringList({"e4", "c5", "Nf3", "d6"}) &&
                      against[0].toMap()["chance"].toDouble() > .99,
                  "The opponent's own openings come first");
            const auto anyone = shelf.likelyPositions(wide, {});
            check(anyone.size() == 2 && anyone[0].toMap()["answers"].toStringList() == QStringList{"f1b5"},
                  "Against a stranger, the library's habits decide");

            // Organiser : les lignes par fréquence, le second choix, les autres chemins, l'histoire.
            const auto plan = shelf.repertoirePlan(wide);
            const auto lines = plan["lines"].toList();
            check(lines.size() == 2 && lines[0].toMap()["sans"].toStringList() == QStringList({"e4", "e5", "Nf3", "Nc6", "Bb5"}) &&
                      lines[0].toMap()["chance"].toDouble() > lines[1].toMap()["chance"].toDouble() && !plan["cut"].toBool(),
                  "The lines come from the most played to the rarest");
            shelf.save(t64::parsePgn("1.Nf3 Nc6 2.e4 e5 3.Bb5 *").at(0));
            shelf.save(t64::parsePgn("[White \"Y\"]\n1.Nf3 Nc6 2.e4 e5 3.Bb5 *").at(0));
            const auto orders = shelf.moveOrders(wide);
            check(orders.size() == 1 && orders[0].toMap()["count"].toInt() == 2 && orders[0].toMap()["sans"].toStringList() == QStringList({"Nf3", "Nc6", "e4", "e5"}),
                  "Another way into a prepared position is found");
            const auto root = shelf.repertoire(wide)["root"].toString();
            for (int i = 0; i < 12; ++i)
                shelf.save(t64::parsePgn("[White \"D" + std::to_string(i) + "\"]\n[WhiteElo \"2500\"]\n[BlackElo \"2500\"]\n[Result \"1-0\"]\n1.d4 d5 2.c4 1-0").at(0));
            const auto backup = shelf.backupMoves(wide);
            check(!backup.isEmpty() && backup[0].toMap()["fen"] == root && backup[0].toMap()["second"].toMap()["uci"] == "d2d4" &&
                      backup[0].toMap()["second"].toMap()["score"].toInt() == 100 && !backup[0].toMap()["ready"].toBool(),
                  "The library offers a second choice");
            const auto strong = shelf.strongLine(root, 2400);
            check(strong.size() == 3 && strong[2].toMap()["san"] == "c4" && strong[0].toMap()["total"].toInt() == 12 && shelf.strongLine(root, 2700).isEmpty(),
                  "The strong players' line is followed to its end");
            const auto other = shelf.createRepertoire("Autre", true, t64::parsePgn("1.d4 d5 2.c4 e6 3.Nc3 *").at(0));
            check(shelf.borrowMoves(wide, other, root) == 5 && shelf.repertoirePlan(wide)["lines"].toList().size() == 3 &&
                      shelf.repertoirePlan(wide)["lines"].toList().last().toMap()["reserve"].toBool() && shelf.borrowMoves(wide, other, root) == 0,
                  "Moves taken from another repertoire bring their replies, behind one's own");
            rejects([&] { shelf.borrowMoves(wide, wide, root); });
            shelf.editRepertoireMove(wide, root, "d2d4", "Plus calme", true);
            shelf.removeRepertoireMove(wide, root, "d2d4");
            const auto history = shelf.repertoireHistory(wide);
            check(history.size() == 1 && history[0].toMap()["added"].toInt() == 14 && history[0].toMap()["removed"].toInt() >= 1 && history[0].toMap()["changed"].toInt() == 1 &&
                      history[0].toMap()["changes"].toList()[0].toMap()["san"] == "d4",
                  "The day's changes are written down");

            // Questions libres et parties à montrer.
            const auto asked = shelf.crossStats({"D0", "D1"}, "colour", "length");
            check(asked["rows"].toStringList() == QStringList{"white"} && asked["columns"].toStringList() == QStringList{"020"} && asked["cells"].toList()[0].toList()[0].toMap()["games"].toInt() == 2 &&
                      asked["cells"].toList()[0].toList()[0].toMap()["score"].toDouble() == 100,
                  "Two criteria cross in a table");
            check(shelf.crossStats({"D0"}, "strength", "")["columns"].toStringList() == QStringList{"all"}, "One criterion is enough");
            rejects([&] { shelf.crossStats({"D0"}, "deleted", ""); });
            check(shelf.interestingGames({}).isEmpty(), "Without a review no game is ranked");
        }
        const auto beforeCancel = db.exportRepertoire(id).pgn();
        const auto reviewsBefore = db.repertoireWeaknesses(id);
        int calls = 0;
        rejects([&] { db.addToRepertoire(id, extension, 0, [&](qint64) { return ++calls < 4; }); });
        check(db.exportRepertoire(id).pgn() == beforeCancel && db.repertoireWeaknesses(id) == reviewsBefore,
              "Canceled merge preserves existing moves, annotations and reviews");
        const auto countBefore = db.repertoires().size();
        rejects([&] { db.createRepertoire("Canceled", true, a, [](qint64 n) { return n < 2; }); });
        check(db.repertoires().size() == countBefore, "Canceled creation leaves no empty repertoire");
        rejects([&] { db.exportRepertoire(id, [](qint64 n) { return n < 2; }); });
        check(db.exportRepertoire(id).pgn() == beforeCancel, "Canceled export releases its snapshot");
        const auto overview = db.repertoireOverview(noOrphans);
        check(overview["detail"].toMap()["gaps"] == gaps && overview["detail"].toMap()["gapsLoaded"].toBool(),
              "Overview returns coherent coverage and counts");
        const auto canceled = std::make_shared<std::atomic_bool>(true);
        rejects([&] { db.repertoireOverview(id, canceled); });
        canceled->store(false);
        check(db.repertoireOverview(id, canceled)["detail"].toMap()["id"].toLongLong() == id,
              "Canceled overview releases SQL handler and transaction");
        const auto inputPath = dir.filePath("import.pgn");
        auto writeInput = [&](const QByteArray &bytes) {
            QFile file(inputPath);
            check(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size(), "Write PGN fixture");
        };
        writeInput("1.d4 d5 *\n1.e4 e5 *\n");
        rejects([&] { db.importRepertoireFile(id, inputPath, [](qint64 n) { return n < 4; }); });
        check(db.exportRepertoire(id).pgn() == beforeCancel,
              "Cancellation during a later record rolls back every imported record");
        writeInput("1.d4 d5 *\n1.e4 invalid *\n");
        rejects([&] { db.importRepertoireFile(id, inputPath); });
        check(db.exportRepertoire(id).pgn() == beforeCancel, "Invalid later record rolls back entire file");
        writeInput(QByteArray("1.d4 d5 *\n").repeated(201));
        rejects([&] { db.importRepertoireFile(id, inputPath); });
        check(db.exportRepertoire(id).pgn() == beforeCancel, "Game count limit cannot leave partial imports");
        writeInput(QByteArray(16 * 1024 * 1024 + 1, ' '));
        rejects([&] { db.importRepertoireFile(id, inputPath); });
        writeInput("1.d4 {Imported note} d5 *\n1.e4 e5 *\n");
        qint64 progress = 0;
        bool monotonic = true;
        check(db.importRepertoireFile(id, inputPath,
                                      [&](qint64 n) {
                                          monotonic &= n >= progress;
                                          progress = n;
                                          return true;
                                      }) == 2 &&
                  progress == 6 && monotonic,
              "Streaming import reports monotonically increasing positions across records");
        check(db.exportRepertoire(id).pgn().find("Imported note") != std::string::npos &&
                  db.repertoireWeaknesses(id) == reviewsBefore,
              "Successful streaming import preserves annotations and training history");
        {
            // Les répertoires d'En Croissant et de Pawn Appétit sont du PGN ordinaire dont
            // les variantes s'emboîtent. Les autres jeux d'essai de ce fichier sont plats :
            // rien ne vérifiait qu'une variante imbriquée survivait à l'import.
            writeInput("1.e4 e5 2.Nf3 (2.Bc4 Nf6 (2...Bc5 3.Qh5) 3.d3) 2...Nc6 3.Bb5 *\n");
            const auto nested = db.createRepertoire("Imbriqué", true, t64::Game{});
            check(db.importRepertoireFile(nested, inputPath) == 1, "Nested repertoire file imported");
            const auto pgn = db.exportRepertoire(nested).pgn();
            auto kept = [&](const char *move) { return pgn.find(move) != std::string::npos; };
            check(kept("Bc4"), "Nested import keeps the first-level variation");
            check(kept("Qh5"), "Nested import keeps the variation nested inside it");
            check(kept("d3"), "Nested import keeps the move that follows a nested variation");
            check(kept("Bb5"), "Nested import keeps the mainline continuation");
            db.deleteRepertoire(nested);
        }
        calls = 0;
        rejects([&] {
            t64::parsePgn("1.e4 e5 2.Nf3 Nc6 *", 1, [&] {
                if (++calls == 5)
                    throw std::runtime_error("Canceled parsing");
            });
        });
        check(calls == 5, "PGN parser permits cancellation within a record");
        db.deleteRepertoire(copy);
        db.deleteRepertoire(id);
        check(db.repertoireMoves(id, fen(a, 0)).empty() && db.repertoireWeaknesses(id).empty() &&
                  db.stats()["games"].toInt() == 2 && db.integrity() == "ok",
              "Deleting repertoire cascades its data and preserves model games");
        course(dir.filePath("course.sqlite"));
        housekeeping(dir.filePath("menage.sqlite"), dir.filePath("arrivage.pgn"));
        std::cout << checks << " repertoire checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

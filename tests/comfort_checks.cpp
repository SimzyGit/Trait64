// SPDX-License-Identifier: AGPL-3.0-or-later
// Coup anticipé, offre de nulle, analyse effacée puis rendue, noms proposés, onglets masqués.
#include "controller.h"
#include <QSignalSpy>
#include <QTest>

void check(bool ok, const char *message);

void comfortChecks(Controller &c) {
    const auto until = [](const std::function<bool()> &ready) { return QTest::qWaitFor(ready, 15000); };
    const auto turn = [&c] { return c.state()["fen"].toString().section(' ', 1, 1); };
    if (qEnvironmentVariableIsSet("T64_STOCKFISH")) {
        c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
        c.newGame();
        c.setPreference("moveTime", 700);
        c.playComputer(true);
        c.move("e2e4");
        // Le moteur réfléchit : g1-f3 attend sa réponse.
        c.clickSquare("g1");
        c.clickSquare("f3");
        check(c.state()["premove"].toList() == QVariantList({6, 21}) && turn() == "b",
              "A move played while the engine thinks waits for its answer");
        check(until([&] { return c.state()["fen"].toString().contains("5N2") && turn() == "b"; }),
              "The waiting move is played as soon as the engine has answered");
        c.tryMove("f1", "f5");
        check(c.state()["premove"].toList().isEmpty(), "A bishop cannot be sent along a file");
        c.tryMove("f1", "c4");
        c.clickSquare("a5");
        check(c.state()["premove"].toList().isEmpty(), "A click elsewhere cancels the waiting move");
        check(until([&] { return turn() == "w"; }), "The engine answers");
        QSignalSpy said(&c, &Controller::message);
        c.offerDraw();
        check(c.state()["playing"].toBool() && !said.isEmpty(), "No draw in the opening");
        c.stopPlaying();
        // Une dame de moins : il prend la nulle sans discuter.
        c.newGame();
        c.setPosition("4k3/pp6/8/8/8/8/3PP3/3QK2R w - - 0 1", false);
        c.playComputer(true);
        c.move("d1a4");
        check(until([&] { return turn() == "w" || !c.state()["playing"].toBool(); }), "The engine is worse");
        c.offerDraw();
        check(until([&] { return !c.state()["playing"].toBool(); }) &&
                  c.state()["tags"].toMap()["Result"] == "1/2-1/2",
              "A losing engine accepts the draw");
    }
    c.newGame();
    c.move("e2e4");
    c.setComment("Bon coup [%eval 0.35] [%clk 0:01:00] (0.35 → -2.10) Blunder. d4 was best.");
    c.setNag(4);
    c.clearAnalysis();
    const auto comment = c.state()["comment"].toString();
    check(comment.contains("Bon coup") && !comment.contains("eval") && !comment.contains("Blunder") &&
              !c.studyPgn().contains("$4"),
          "Clearing the analysis keeps the words and drops the scores");
    c.undo();
    check(c.studyPgn().contains("%eval 0.35"), "Undo brings the analysis back");
    c.loadNames();
    check(until([&] { return !c.suggestNames("player", "kasparov g").isEmpty(); }) &&
              c.suggestNames("player", "kasparov g").contains("Kasparov, Garry") && c.suggestNames("nope", "ka").isEmpty(),
          "Well-known players are proposed while typing");
    c.setPreference("hiddenTabs", QVariantList{2, 9, 5, 5, 40});
    check(c.preferences()["hiddenTabs"].toList() == QVariantList{5}, "Home and analysis cannot be hidden");
    c.setPreference("hiddenTabs", QVariantList());
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Coup anticipé, offre de nulle, analyse effacée puis rendue, noms proposés, onglets masqués.
#include "controller.h"
#include <QDateTime>
#include "counted.h"
#include "opening_names.h"
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSignalSpy>
#include <QTest>

void check(bool ok, const char *message);

// Un nombre et son nom s'accordent, et une ouverture se lit dans la langue choisie.
static void wordingChecks() {
    using t64::Counting;
    const auto says = [](const char *text, Counting counting, const char *expected) {
        const auto got = t64::counted(QString::fromUtf8(text), counting);
        check(got == QString::fromUtf8(expected), qPrintable("« " + got + " » is well agreed"));
    };
    says("0 partie(s) trouvée(s)", Counting::ZeroIsOne, "0 partie trouvée");
    says("1 partie(s) trouvée(s) · 3 nulle(s)", Counting::ZeroIsOne, "1 partie trouvée · 3 nulles");
    says("1 001 partie(s)", Counting::ZeroIsOne, "1 001 parties");
    says("0 game(s), 1 loss(es), 2 loss(es)", Counting::Plain, "0 games, 1 loss, 2 losses");
    says("1 partita/e, 2 partita/e", Counting::Plain, "1 partita, 2 partite");
    says("1 posição(ões), 2 posição(ões)", Counting::ZeroIsOne, "1 posição, 2 posições");
    says("1 Zug/Züge, 4 Zug/Züge, 1 Partie(n)", Counting::Germanic, "1 Zug, 4 Züge, 1 Partie");
    says("1 250 positions/s", Counting::ZeroIsOne, "1 250 positions/s");
    says("1 250 pozycji/s", Counting::Plain, "1 250 pozycji/s");
    says("Résultat (blanc) 1/2", Counting::ZeroIsOne, "Résultat (blanc) 1/2");
    check(t64::openingName("Sicilian Defense: Najdorf Variation, English Attack", "fr") ==
              QString::fromUtf8("Défense sicilienne : variante Najdorf, attaque anglaise"),
          "Opening names read in French");
    check(t64::openingName("Sicilian Defense: Najdorf Variation", "en") == "Sicilian Defense: Najdorf Variation",
          "English names stay as they are");
}

// Une ligne part, puis la page change de largeur avant d'avoir été réaffichée : Qt 6.4 lisait
// alors la ligne détruite et le logiciel se fermait. Rows refait la mise en page à temps.
static void vanishingRowChecks(Controller &c) {
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("controller", &c);
    QQmlComponent component(&engine);
    component.setData("import QtQuick\nimport QtQuick.Layouts\n"
                      "ColumnLayout { property var lines: []; width: 300\n"
                      "  Rows { model: parent.lines; Rectangle { required property var modelData; Layout.fillWidth: true; height: 10 } } }",
                      QUrl("qrc:/ui/Essai.qml"));
    const std::unique_ptr<QObject> made(component.create());
    auto *page = qobject_cast<QQuickItem *>(made.get());
    check(page, qPrintable("The list page loads: " + component.errorString()));
    for (int i = 0; i < 200; ++i) {
        page->setProperty("lines", i % 2 ? QVariantList() : QVariantList{1, 2, 3, 4});
        QCoreApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        page->setWidth(200 + i);
    }
    check(page->childItems().size() <= 1, "Rows that left are gone, and resizing never reads them");
}

void comfortChecks(Controller &c) {
    wordingChecks();
    vanishingRowChecks(c);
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
    const auto row = c.preferences()["rowHeight"].toInt();
    c.setPreference("density", "compact");
    check(c.preferences()["rowHeight"].toInt() < row, "The compact density tightens the lists");
    c.setPreference("density", "n'importe quoi");
    check(c.preferences()["density"] == "compact" || c.preferences()["density"] == "comfortable",
          "An unknown density is refused");
    c.setPreference("density", "comfortable");

    // Les commentaires automatiques de Lichess se lisent dans la langue du logiciel ; l'étude n'y perd rien.
    const auto language = c.preferences()["language"];
    c.setPreference("language", "fr");
    check(c.readableComment("Blunder. Nf3 was best.") == "Gaffe. Le meilleur coup était Cf3." &&
              c.readableComment("Mon plan : Nf3, puis e5.") == "Mon plan : Nf3, puis e5.",
          "Automatic Lichess comments are translated, one's own are not");

    // La prochaine ronde : écrite, lue par les widgets, oubliée quand elle est passée.
    const auto soon = QDateTime::currentDateTime().addDays(1);
    c.setPreference("nextRound", QVariantMap{{"when", soon.toString(Qt::ISODate)}, {"round", 4}, {"opponent", "Durand, Zoé"},
                                             {"colour", "white"}, {"event", "Open de Trait64"}});
    const auto round = c.nextRoundText();
    check(round.size() == 2 && round[0].startsWith("Demain") && round[1].contains("Durand, Zoé") && round[1].contains("Blancs"),
          "The next round is announced");
    const auto glance = c.glanceSnapshot().split('\n');
    check(std::count_if(glance.begin(), glance.end(), [](const QString &line) { return line.startsWith("round\t"); }) == 2 &&
              std::all_of(glance.begin(), glance.end(), [](const QString &line) { return line.count('\t') == 3; }),
          "The phone widgets get one line a day");
    c.setPreference("nextRound", QVariantMap{{"when", QDateTime::currentDateTime().addDays(-1).toString(Qt::ISODate)}, {"round", 3}});
    check(c.nextRoundText().isEmpty() && !c.glanceSnapshot().contains("round\t"), "A round already played disappears");
    c.setPreference("nextRound", QVariantMap());

    // La saisie à une main : la pièce, la case, et le dernier coup s'efface sans laisser de variante.
    c.newGame();
    const auto moves = c.legalMoves();
    check(moves.size() == 20 && std::count_if(moves.begin(), moves.end(), [](const QVariant &m) { return m.toMap()["key"] == "N"; }) == 4 &&
              c.pieceLetter("N") == "C" && c.pieceLetter("e") == "e",
          "One-handed entry lists the legal moves by piece");
    for (const auto *move : {"e2e4", "e7e5", "g1f3"})
        c.move(move);
    check(c.playedLine(2) == "e5 2. Cf3", "The last moves are shown");
    c.dropLast();
    c.move("f1c4");
    check(!c.studyPgn().contains("Nf3") && c.studyPgn().contains("Bc4"), "A wrong move leaves no variation behind");

    // Les barres composées soi-même survivent, les inconnues se taisent.
    c.setPreference("toolbar", QStringList{"analyze", "flip"});
    check(c.preferences()["toolbar"].toStringList() == QStringList({"analyze", "flip"}), "One's own toolbar is kept");
    c.setPreference("toolbar", QStringList());
    c.setPreference("language", language.isValid() ? language : "auto");
}

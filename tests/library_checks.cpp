// SPDX-License-Identifier: AGPL-3.0-or-later
// La bibliothèque vue du logiciel : phrases comprises, recherches enchaînées, dossier surveillé,
// import annulé, modes de travail, et chaque fenêtre qui va avec, ouverte pour de vrai.
#include "controller.h"
#include <QDateTime>
#include <QDir>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

void check(bool ok, const char *message);

namespace {
bool until(const std::function<bool()> &ready, int most = 20000) { return QTest::qWaitFor(ready, most); }

QByteArray game(const char *white, const char *black, const char *date, const char *result, const char *moves) {
    return QString("[Event \"Essai\"]\n[White \"%1\"]\n[Black \"%2\"]\n[Date \"%3\"]\n[Result \"%4\"]\n\n%5 %4\n\n").arg(white, black, date, result, moves).toUtf8();
}

// Un répétiteur n'est pas le parent de ses éléments au sens de Qt : on descend l'arbre affiché.
QQuickItem *shown(QQuickItem *from, const QString &name) {
    if (from->objectName() == name)
        return from;
    for (auto *child : from->childItems())
        if (auto *found = shown(child, name))
            return found;
    return nullptr;
}

void phrases(Controller &c) {
    const auto keys = [&](const char *text) {
        QStringList out;
        for (const auto &part : c.understandSearch(QString::fromUtf8(text))["parts"].toList())
            out << part.toMap()["key"].toString();
        out.sort();
        return out.join(' ');
    };
    const QString wanted = "black loss mine since";
    bool missed = false;
    // La même phrase, dans les langues du logiciel.
    for (const char *text : {"mes défaites avec les Noirs depuis 2024", "my losses with Black since 2024", "mis derrotas con negras desde 2024",
                             "meine Niederlagen mit Schwarz seit 2024", "le mie sconfitte con il Nero dal 2024", "as minhas derrotas com as Pretas desde 2024",
                             "mijn verliezen met zwart sinds 2024", "moje porażki czarnymi od 2024", "moje prohry černými od 2024", "мои поражения чёрными с 2024",
                             "мої поразки чорними з 2024", "2024'ten beri siyahla yenilgilerim", "οι ήττες μου με τα Μαύρα από το 2024",
                             "2024 dan beri qora bilan mag‘lubiyatlarim", "2024 年以来我执黑的负局"})
        if (keys(text) != wanted) {
            std::cerr << text << " : " << keys(text).toStdString() << "\n";
            missed = true;
        }
    check(!missed, "The same phrase is understood in the fifteen languages");
    for (const char *text : {"finales de tours", "rook endings", "Turmendspiele", "toreneindspelen", "końcówki wieżowe", "ладейные окончания", "турові закінчення"})
        check(c.understandSearch(text)["filters"].toMap()["endgame"] == "rooks", text);
    const auto read = c.understandSearch("mes défaites avec les Noirs depuis 2024");
    const auto filters = read["filters"].toMap();
    check(filters["players"].toStringList().contains("Moi") && filters["side"] == "black" && filters["outcome"] == "loss" && filters["dateFrom"] == "2024.01.01" &&
              !filters.contains("dateTo"),
          "The phrase becomes filters");
    check(keys("Magnus Carlsen") == "text" && c.understandSearch("Magnus Carlsen")["query"] == "Magnus Carlsen", "A plain name stays a plain search");
    check(keys("parties contre Dupont en 2023") == "against year", "An opponent and a year");
    check(c.understandSearch("finales de tours B20-B99")["filters"].toMap()["endgame"] == "rooks", "Endings and codes");
    check(c.understandSearch("").value("parts").toList().isEmpty() && c.understandSearch(QString(5000, 'x')).contains("query"), "Nothing and too much");
}

void library(Controller &c, const QString &folder) {
    QSignalSpy undoable(&c, &Controller::importUndoable);
    check(c.undoableImport() == 0, "Nothing to undo at first");
    QDir().mkpath(folder);
    c.setWatchedFolder(QUrl::fromLocalFile(folder).toString());
    check(c.watchedFolder() == folder, "The folder is watched");
    QFile file(folder + "/arrivee.pgn");
    check(file.open(QIODevice::WriteOnly), "A file arrives");
    file.write(game("Moi", "Dupont", "2025.03.04", "0-1", "1.e4 e5 2.Nf3") + game("Dupont", "Moi", "2025.05.06", "1-0", "1.d4 d5 2.c4") +
               game("Moi", "Durand", "2026.25.12", "1-0", "1.e4 c5 2.Nf3") + game("Durand", "Moi", "2023.02.01", "1-0", "1.c4 e5 2.Nc3"));
    file.close();
    check(until([&] { return c.undoableImport() == 4 && !c.busy(); }), "The dropped file is imported by itself");

    QSignalSpy chained(&c, &Controller::chainCounted), counted(&c, &Controller::searchCounts), odd(&c, &Controller::odditiesReady);
    const auto step = [&](const char *phrase, const char *join) {
        auto read = c.understandSearch(QString::fromUtf8(phrase));
        return QVariantMap{{"join", join}, {"text", read["query"]}, {"result", 0}, {"filters", read["filters"]}};
    };
    const QVariantList chain{step("mes défaites", "and"), step("avec les Noirs mes parties", "and"), step("depuis 2024", "and")};
    c.countChain(chain);
    check(until([&] { return !chained.isEmpty(); }) && chained.first().first().toList() == QVariantList({3, 2, 1}), "Each step says what is left");
    c.searchLibrary({}, {}, false, false, false, {{"chain", chain}});
    check(until([&] { return !c.librarySearching() && c.games().size() == 1; }), "The list shows the chain");
    c.saveSearch("Chaîne", {{"filters", QVariantMap{{"chain", chain}}}});
    c.countSavedSearches();
    check(until([&] { return !counted.isEmpty(); }) && counted.first().first().toList() == QVariantList{1}, "A saved chain is counted");
    c.removeSearch(0);
    c.searchLibrary({}, {}, false, false, false, {});

    c.requestOddities();
    check(until([&] { return !odd.isEmpty(); }) && odd.first().first().toMap()["date"].toMap()["fixable"] == 1, "The swapped date is seen");
    c.fixSwappedDates();
    check(until([&] { return !c.busy(); }), "And corrected");

    const auto depth = c.treePlies();
    c.setTreePlies(20);
    check(until([&] { return !c.busy() && c.treePlies() == 20; }), "The tree becomes shorter");
    c.setTreePlies(depth);
    check(until([&] { return !c.busy() && c.treePlies() == depth; }), "And long again");

    // Ces lectures se font hors du fil de la fenêtre : la réponse arrive après coup.
    QSignalSpy told(&c, &Controller::message);
    c.playModelGame();
    check(until([&] { return !told.isEmpty(); }) && told.first().value(1).toBool(), "No strong player in these openings: it is said");
    if (const auto engine = qEnvironmentVariable("T64_STOCKFISH"); !engine.isEmpty()) {
        const auto before = c.preferences()["enginePath"];
        c.setPreference("enginePath", engine);
        c.reviewImported(8);
        check(until([&] { return c.analysisQueue()->jobs().size() == 4; }), "The imported games wait for their review");
        c.analysisQueue()->pauseAll();
        check(until([&] { return std::ranges::none_of(c.analysisQueue()->jobs(), [](const QVariant &job) { return job.toMap()["status"] == "running"; }); }), "They can be paused");
        for (const auto &job : c.analysisQueue()->jobs())
            c.analysisQueue()->forget(job.toMap()["id"].toLongLong());
        check(until([&] { return c.analysisQueue()->jobs().isEmpty(); }), "And can be forgotten");
        c.setPreference("enginePath", before);
    }

    c.undoImport();
    check(until([&] { return !c.busy() && c.undoableImport() == 0 && c.stats()["games"].toInt() == 0; }), "The import is undone");
    QTest::qWait(2500);
    check(c.stats()["games"].toInt() == 0, "The watched folder does not bring it back");
    c.setWatchedFolder({});
    check(c.watchedFolder().isEmpty(), "No folder watched any more");

    const auto lines = c.readOpeningLines("1.e4 c5 2.Nf3 d6\n\nd4, Nf6, c4\n1.e5\n");
    check(lines["lines"].toStringList() == QStringList({"e2e4 c7c5 g1f3 d7d6", "d2d4 g8f6 c2c4"}) && lines["bad"].toStringList().size() == 1, "Opening lines are read, the wrong one is told");
}

void windows(Controller &c) {
    const auto shots = qEnvironmentVariable("T64_SHOTS");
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
    const auto shot = [&](const QString &name) {
        QTest::qWait(shots.isEmpty() ? 80 : 600);
        if (!shots.isEmpty())
            window->grabWindow().save(shots + "/base-" + name + ".png");
    };
    const auto item = [&](const char *name) { return window->findChild<QObject *>(name); };
    window->setProperty("page", 1);
    item("librarySearch")->setProperty("text", QString::fromUtf8("mes défaites avec les Noirs depuis 2024"));
    QTest::qWait(400);
    check(item("understoodRow")->property("visible").toBool(), "The list says what it understood");
    shot("comprise");
    QMetaObject::invokeMethod(item("applyUnderstood"), "clicked");
    QTest::qWait(300);
    check(window->property("advanced").value<QVariantMap>()["side"] == "black", "And filters so");
    item("librarySearch")->setProperty("text", "");

    // Chaque mode garde ses panneaux, et la concentration cache les barres.
    const auto dock = [&] { return c.preferences()["dockLayout"].toString(); };
    const auto before = dock();
    for (const char *mode : {"preparation", "training", "tournament", "analysis"}) {
        QMetaObject::invokeMethod(window, "enterMode", Q_ARG(QVariant, QString(mode)));
        shot(QString("mode-") + mode);
        check(c.preferences()["workMode"] == mode, "The mode is kept");
    }
    check(dock().isEmpty() == before.isEmpty() || dock().contains("engine"), "The analysis panels come back");
    window->setProperty("focused", true);
    check(!window->property("showRibbon").toBool() && !window->property("showSidebar").toBool(), "Focus hides the bars");
    shot("concentration");
    window->setProperty("focused", false);

    for (const QString name : {"cleanupDialog", "baseReportDialog", "chainDialog", "shareDialog", "tournamentDialog", "settingsDialog", "appearanceDialog", "layoutsDialog"}) {
        QVariant opened;
        QMetaObject::invokeMethod(window, "openDialog", Q_RETURN_ARG(QVariant, opened), Q_ARG(QVariant, name));
        QTest::qWait(200);
        if (name == "chainDialog") {
            item("chainPhrase")->setProperty("text", QString::fromUtf8("mes défaites"));
            QMetaObject::invokeMethod(item("chainAdd"), "clicked");
            QTest::qWait(300);
        }
        if (name == "shareDialog")
            for (int shape = 0; shape < 3; ++shape) {
                item("shareDialog")->setProperty("shape", shape);
                item("shareDialog")->setProperty("palettePick", shape + 1);
                shot(name + QString::number(shape));
            }
        if (name == "settingsDialog") {
            // L'apparence a sa propre recherche, du même nom.
            auto *dialog = item("settingsDialog")->property("contentItem").value<QQuickItem *>();
            shown(dialog, "settingsSearch")->setProperty("text", "memoire");
            QTest::qWait(400);
            auto *hit = shown(dialog, "settingsHit_0");
            check(hit, "A setting is found without its accent");
            // Changer d'ambiance depuis cette fenêtre la laissait dans les anciennes couleurs.
            for (const char *mood : {"Nuit", "Atelier"}) {
                c.applyAmbiance(mood);
                QTest::qWait(60);
                const auto base = shown(dialog, "settingsSearch")->property("palette").value<QObject *>()->property("base").value<QColor>();
                check(base.name() == c.preferences()["panel"].value<QColor>().name(), "An open window follows the new colours");
            }
            QMetaObject::invokeMethod(hit, "clicked");
        }
        shot(name);
        QList<QPointer<QObject>> open;
        for (auto *child : window->findChildren<QObject *>())
            open << child;
        for (const auto &dialog : std::as_const(open))
            if (dialog && dialog->inherits("QQuickPopup") && dialog->property("visible").toBool() && dialog->property("modal").toBool())
                QMetaObject::invokeMethod(dialog, "close");
        QTest::qWait(150);
    }
    for (const auto &warning : std::as_const(warnings))
        qWarning("%s", qPrintable(warning));
    check(warnings.isEmpty(), "No warning from the new windows");
}
} // namespace

int libraryChecks(const QString &path) {
    Controller c(path + "/bibliotheque");
    c.setPreference("language", "fr");
    c.addProfile("Moi");
    phrases(c);
    library(c, path + "/arrivages");
    windows(c);
    return 0;
}

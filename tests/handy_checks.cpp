// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qui sert autour des parties : feuilles à imprimer, bilan d'un lot, finales jouées contre
// les tables, copie sur clé, économie, et le panneau des paramètres.
#include "controller.h"
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStorageInfo>
#include <QTest>
#include <QUrl>
#include <iostream>
#include <memory>

extern int checks;
void check(bool ok, const char *message);

namespace {
bool until(const std::function<bool()> &ready, int ms = 15000) { return QTest::qWaitFor(ready, ms); }
bool isPdf(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) && file.read(5) == "%PDF-" && file.size() > 1500;
}
QString url(const QString &path) { return QUrl::fromLocalFile(path).toString(); }

// Trois parties au même début, une autre à part.
constexpr auto games = R"([Event "Open d'essai"]
[Date "2026.05.01"]
[White "Essai, Ana"]
[Black "Rival, Bo"]
[Result "1-0"]
[ECO "C65"]

1. e4 e5 2. Nf3 Nc6 3. Bb5 Nf6 4. O-O Nxe4 5. d4 Nd6 1-0

[Event "Open d'essai"]
[Date "2026.05.02"]
[White "Essai, Ana"]
[Black "Tiers, Cy"]
[Result "0-1"]
[ECO "C65"]

1. e4 e5 2. Nf3 Nc6 3. Bb5 Nf6 4. d3 Bc5 5. c3 O-O 0-1

[Event "Open d'essai"]
[Date "2026.05.03"]
[White "Quart, Di"]
[Black "Essai, Ana"]
[Result "1/2-1/2"]
[ECO "D30"]

1. d4 d5 2. c4 e6 3. Nf3 Nf6 4. Nc3 Be7 1/2-1/2
)";

void batches(Controller &c, const QString &folder) {
    c.importText(games);
    check(until([&] { return !c.busy() && c.games().size() == 3; }), "Its three games are read");
    c.requestBatch();
    check(until([&] { return c.batch()["games"].toInt() == 3; }), "The games shown become one report");
    const auto batch = c.batch();
    check(batch["white"].toInt() == 1 && batch["black"].toInt() == 1 && batch["draws"].toInt() == 1, "It counts the results");
    check(batch["from"] == "2026.05.01" && batch["to"] == "2026.05.03", "And knows its dates");
    check(batch["openings"].toList().first().toMap()["eco"] == "C65", "The opening met twice comes first");
    c.exportBatch(url(folder + "/lot.pdf"), "Mai <2026>");
    check(isPdf(folder + "/lot.pdf"), "The report fits on a printed page");
    // Plus d'une page de résultats : le lot se lit jusqu'au bout.
    Controller many(folder + "/many");
    QString pgn;
    for (int i = 0; i < 1203; ++i)
        pgn += QString("[White \"A%1\"]\n[Black \"B\"]\n[Result \"1-0\"]\n\n1. e4 e5 2. Nf3 1-0\n\n").arg(i);
    many.importText(pgn);
    check(until([&] { return !many.busy() && !many.games().isEmpty(); }, 30000), "A large batch is read");
    many.requestBatch();
    check(until([&] { return many.batch()["games"].toInt() == 1203; }), "A batch longer than one page is counted in full");
    check(!many.batch()["capped"].toBool(), "And is not said to be cut");
}

void lines(Controller &c, const QString &folder) {
    QVariantMap surprise;
    bool told = false;
    QObject::connect(&c, &Controller::surpriseReady, &c, [&](const QVariantMap &position) { surprise = position, told = true; });
    c.requestSurprise();
    check(until([&] { return told; }) && surprise.isEmpty(), "Without a repertoire there is nothing to ask");
    c.newGame();
    for (const char *uci : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "g8f6", "e1g1"})
        c.move(uci);
    c.createRepertoire("Espagnole", true);
    check(until([&] { return !c.repertoires().isEmpty(); }), "A repertoire is created");
    const auto id = c.repertoires()[0].toMap()["id"].toLongLong();
    c.addStudyToRepertoire(id);
    check(until([&] { return !c.busy() && c.repertoires()[0].toMap()["positions"].toInt() > 2; }), "A small repertoire exists");
    told = false;
    c.requestSurprise();
    check(until([&] { return told; }) && surprise["id"].toLongLong() == id && surprise["white"].toBool() && surprise["answers"].toList().size() == 1,
          "A position of it is drawn, with its answer");
    c.exportPocketRepertoire(id, url(folder + "/poche.pdf"));
    check(until([&] { return isPdf(folder + "/poche.pdf"); }), "The pocket repertoire is printed");
    // Mettre de côté : rien ne se perd, tout passe dans un second répertoire.
    const auto before = c.repertoires()[0].toMap()["positions"].toInt();
    c.navigate(4);
    c.setRepertoireAside(id, c.fenAt(4), "f1b5");
    check(until([&] { return c.repertoires().size() == 2; }), "A line set aside makes its own repertoire");
    int kept = 0, aside = 0;
    for (const auto &each : c.repertoires())
        (each.toMap()["id"].toLongLong() == id ? kept : aside) = each.toMap()["positions"].toInt();
    check(kept < before && aside >= before - kept, "Every position is in one or the other");
    check(c.fenAt(-1).isEmpty() && c.fenAt(9999).isEmpty(), "An unknown move has no position");
}

void paper(Controller &c, const QString &folder) {
    c.exportLesson(url(folder + "/seance.pdf"), {{"title", "Clouages"}, {"goal", "Voir <b>et</b> jouer"}, {"minutes", 60}, {"solutions", true},
                                                 {"items", QVariantList{QVariantMap{{"fen", "4k3/8/8/8/8/8/3Q4/4K3 w - - 0 1"}, {"solution", "d2d7"}, {"text", "Blancs"}}}}});
    check(isPdf(folder + "/seance.pdf"), "A lesson is printed");
    c.createClubTournament("Open du club", "swiss", 2, "Ana 1850\nBo 1720\nCy 1600\nDi 1500");
    c.pairClubRound(0);
    c.exportResultSlips(0, 0, url(folder + "/feuillets.pdf"));
    check(isPdf(folder + "/feuillets.pdf"), "Result slips are printed");
    c.setClubResult(0, 0, 0, 1);
    c.exportDiplomas(0, {{"first", 3}}, url(folder + "/diplomes.pdf"));
    check(isPdf(folder + "/diplomes.pdf"), "So are the diplomas");
    c.exportTravelFile(url(folder + "/dossier.pdf"), {{"name", "Open"}, {"city", "Lyon"}, {"from", "2026-05-01"}, {"to", "2026-05-03"}, {"schedule", "9 h : pointage"},
                                                      {"opponents", QStringList{"Rival, Bo"}}, {"repertoires", QVariantList{c.repertoires()[0].toMap()["id"]}}});
    check(until([&] { return isPdf(folder + "/dossier.pdf"); }), "The travel file gathers it all");
}

// Dame contre roi nu, avec les petites tables du dépôt : jamais le moteur, même absent, jamais Internet.
void tables(Controller &c) {
    const auto engine = c.preferences()["enginePath"];
    c.setPreference("enginePath", "/aucun/moteur");
    c.setPreference("syzygyPath", QString(T64_TEST_DATA) + "/syzygy");
    c.setPreference("endgameTables", true);
    c.startEndgame("essai", "8/8/8/4k3/8/8/8/3QK3 w - - 0 1", true, "win", 40);
    c.move("d1d3");
    check(until([&] { return c.state()["node"].toInt() == 2 && c.tablePlay().contains("verdict"); }), "The table answers in place of the engine");
    check(c.tablePlay()["verdict"].toInt() == 1 && !c.tablePlay()["slip"].toBool(), "And says the game is still won");
    // La dame donnée : la table le dit aussitôt.
    c.startEndgame("essai", "8/8/8/8/3k4/8/8/K2Q4 b - - 0 1", false, "draw", 40);
    check(c.state()["playing"].toBool(), "No engine is needed for that");
    c.finishTraining();
    c.setPreference("endgameTables", false);
    c.setPreference("enginePath", engine);
    c.newGame();
}

void economy(Controller &c) {
    c.setPreference("multiPV", 4);
    c.setPreference("hash", 256);
    c.setPreference("economy", true);
    check(c.preferences()["multiPV"].toInt() == 1 && c.preferences()["threads"].toInt() == 1 && c.preferences()["reduceMotion"].toBool(), "Economy asks little of the machine");
    c.setPreference("economy", false);
    check(c.preferences()["multiPV"].toInt() == 4 && c.preferences()["hash"].toInt() == 256 && !c.preferences()["reduceMotion"].toBool(), "And gives every setting back");
}

// Une clé, pour l'essai, c'est un autre volume : /dev/shm en est un sous Linux.
void stick(Controller &c, const QString &folder) {
    c.chooseUsbFolder(url(folder));
    check(c.usbBackup().isEmpty(), "The disk that holds the library is no backup");
    const QString memory = "/dev/shm";
    if (!QFileInfo(memory).isWritable() || QStorageInfo(memory).rootPath() == QStorageInfo(folder).rootPath())
        return;
    QTemporaryDir key(memory + "/trait64-XXXXXX");
    c.chooseUsbFolder(url(key.path()));
    check(until([&] { return QDir(key.path()).entryList({"trait64-*.sqlite"}).size() == 1 && !c.usbBackup()["running"].toBool(); }), "The library is copied as soon as the key is there");
    check(c.usbBackup()["present"].toBool() && c.usbBackup()["error"].toString().isEmpty(), "And the panel says so");
    for (int day = 1; day < 8; ++day)
        QFile::copy(key.filePath(QDir(key.path()).entryList({"trait64-*.sqlite"}).first()), key.filePath(QString("trait64-2020010%1-120000.sqlite").arg(day)));
    c.copyToUsb();
    check(until([&] { return !c.usbBackup()["running"].toBool() && QDir(key.path()).entryList({"trait64-*.sqlite"}).size() <= 5; }), "Only the last five copies stay");
    c.chooseUsbFolder("");
    check(c.usbBackup().isEmpty(), "It can be given up");
}

void courses(Controller &c) {
    const auto before = c.courses().size();
    c.courseFromMistakes("Mes fautes", {});
    check(c.courses().size() == before, "No mistake, no course");
    c.courseFromMistakes("Mes fautes", {QVariantMap{{"tag", "fork"}, {"title", "Fourchettes"}}, QVariantMap{{"tag", "pin"}, {"title", "Clouages"}}});
    check(c.courses().size() == before + 1 && c.courses().last().toMap()["steps"].toList().size() == 2, "Each theme of one's mistakes is a step");
}

QQuickItem *shown(QQuickItem *root, const QString &name) {
    if (!root || !root->isVisible())
        return nullptr;
    if (root->objectName() == name)
        return root;
    for (auto *child : root->childItems())
        if (auto *found = shown(child, name))
            return found;
    return nullptr;
}

// Le panneau : chaque onglet s'ouvre, tient dans sa largeur, et la recherche les fouille tous.
void panel(Controller &c, bool phone) {
    qputenv("T64_MOBILE", phone ? "1" : "0"); // les commandes à la taille du doigt
    // La plus large des polices proposées, agrandie : ce qui tient avec elle tient avec celles du système.
    const auto family = c.preferences()["fontFamily"];
    c.setPreference("fontFamily", "OpenDyslexic");
    check(c.preferences()["fontFamily"] == "OpenDyslexic", "The widest font is chosen");
    c.setPreference("fontScale", 1.15);
    QStringList warnings;
    QQmlApplicationEngine view;
    QObject::connect(&view, &QQmlEngine::warnings, &view, [&](const QList<QQmlError> &found) {
        for (const auto &each : found)
            warnings << each.toString();
    });
    view.rootContext()->setContextProperty("controller", &c);
    view.setInitialProperties({{"preloadDialogs", !phone}});
    view.load(QUrl(phone ? "qrc:/ui/MobileMain.qml" : "qrc:/ui/Main.qml"));
    check(!view.rootObjects().isEmpty(), "The window opens");
    auto *window = qobject_cast<QQuickWindow *>(view.rootObjects().first());
    phone ? window->resize(360, 740) : window->resize(1280, 860);
    const auto folder = qEnvironmentVariable("T64_SHOTS");
    const auto shot = [&](const QString &name) {
        QTest::qWait(folder.isEmpty() ? 60 : 500);
        if (!folder.isEmpty())
            window->grabWindow().save(folder + (phone ? "/telephone-" : "/reglages-") + name + ".png");
    };
    if (phone)
        QMetaObject::invokeMethod(window, "open", Q_ARG(QVariant, "settings"));
    else
        QMetaObject::invokeMethod(window, "openSettings", Q_ARG(QVariant, "general"));
    check(until([&] { auto *found = window->findChild<QObject *>("settingsDialog"); return found && found->property("opened").toBool(); }), "The settings open");
    auto *dialog = window->findChild<QObject *>("settingsDialog");
    auto *content = dialog->property("contentItem").value<QQuickItem *>();
    bool fits = true;
    const auto visit = [&](const QString &language, int tab) {
        dialog->setProperty("tab", tab);
        if (language == "fr")
            shot(QString::number(tab));
        else
            QTest::qWait(40);
        auto *page = shown(content, "settingsPage");
        check(page && page->property("contentHeight").toDouble() > 200, "Each tab shows its page");
        // Rien ne dépasse à droite : au téléphone, un réglage hors de l'écran est un réglage perdu.
        double edge = 0;
        QStringList over;
        const std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
            if (!item->isVisible())
                return;
            const bool cut = item->inherits("QQuickText") && item->property("elide").toInt() == Qt::ElideNone && item->width() > 0 &&
                             item->property("paintedWidth").toDouble() > item->width() + 1;
            const double beyond = item->mapToScene({item->width(), 0}).x() - edge;
            if (item->property("text").isValid() && item->width() > 0 && (cut || beyond > 0))
                over << QString("%1, onglet %2 : « %3 » dépasse de %4").arg(language).arg(tab).arg(item->property("text").toString().left(60)).arg(beyond);
            if (!item->clip() || item == page || item->parentItem() == page)
                for (auto *child : item->childItems())
                    walk(child);
        };
        // Une machine lente finit sa mise en page après l'ouverture : seul ce qui reste dehors compte.
        const bool settled = until([&] {
            over.clear();
            edge = page->mapToScene({page->width(), 0}).x() + 1;
            walk(page);
            return over.isEmpty();
        }, 3000);
        for (const auto &each : std::as_const(over))
            qWarning("%s", qPrintable(each));
        fits = fits && settled;
    };
    for (const char *language : {"el", "ru", "de", "uk", "es", "nl", "pt", "it", "pl", "cs", "tr", "uz", "zh", "en", "fr"}) {
        c.setPreference("language", language);
        QTest::qWait(60);
        for (int tab = 0; tab < 8; ++tab)
            visit(language, tab);
    }
    check(fits, "Every setting fits in the panel, in every language");
    // Des mots d'un autre onglet, et la recherche y mène.
    dialog->setProperty("tab", 0);
    for (const auto &[word, tab] : {std::pair{"coordonnees", 2}, std::pair{"cloud lichess nuage", -1}, std::pair{"sauvegardes automatiques", 7}, std::pair{"gaffes", 6}}) {
        auto *field = shown(content, "settingsSearch");
        field->setProperty("text", word);
        QTest::qWait(300);
        auto *hit = shown(content, "settingsHit_0");
        check(!!hit == (tab >= 0), "The search looks into every tab");
        if (hit) {
            QMetaObject::invokeMethod(hit, "clicked");
            QTest::qWait(150);
            check(dialog->property("tab").toInt() == tab, "And opens the right one");
        }
    }
    shot("recherche");
    QMetaObject::invokeMethod(dialog, "close");
    if (!phone)
        for (const char *name : {"twinsDialog", "batchDialog", "twoPlayersDialog", "surpriseAlone", "upcomingDialog", "travelDialog"}) {
            auto *found = window->findChild<QObject *>(name);
            check(found && QMetaObject::invokeMethod(found, "open"), name);
            shot(name);
            if (qstrcmp(name, "upcomingDialog") != 0)
                QMetaObject::invokeMethod(found, "close");
        }
    c.setPreference("fontFamily", family);
    c.setPreference("fontScale", 1.0);
    qunsetenv("T64_MOBILE");
    for (const auto &warning : std::as_const(warnings))
        qWarning("%s", qPrintable(warning));
    check(warnings.isEmpty(), "No warning from these windows");
}

// Un écran qui change de coup pendant qu'on lui annonce le précédent : la fiche de la position
// était remplacée au milieu de sa lecture, et le programme se fermait.
void impatient(Controller &c) {
    c.newGame();
    for (const char *move : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6"})
        c.move(move);
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("controller", &c);
    QQmlComponent component(&engine);
    component.setData(R"(import QtQml
Connections {
    property int left: 60
    target: controller.state
    function onCommentChanged() { onNodeChanged() }
    function onNodeChanged() { if (left > 0) { --left; controller.navigate(left % 6) } }
    function onFenChanged() { onNodeChanged() }
})", QUrl());
    const std::unique_ptr<QObject> screen(component.create());
    check(screen != nullptr, "The impatient screen opens");
    for (int node : {5, 2, 4, 1, 6, 3})
        c.navigate(node);
    const auto now = c.stateObject();
    check(screen->property("left").toInt() == 0 && now->value("fen").toString() == c.fenAt(now->value("node").toInt()),
          "A screen may move on while it is being told");
    c.newGame();
}
} // namespace

int handyChecks(const QString &folder) {
    QFontDatabase::addApplicationFont(QString(T64_TEST_DATA) + "/../assets/fonts/OpenDyslexic-Regular.otf");
    Controller c(folder + "/pratique");
    QObject::connect(&c, &Controller::message, [](const QString &text, bool error) { if (error) qInfo("erreur : %s", qPrintable(text)); });
    c.setPreference("reviewAfterGame", false);
    c.setPreference("language", "fr");
    batches(c, folder);
    lines(c, folder);
    paper(c, folder);
    tables(c);
    economy(c);
    stick(c, folder);
    courses(c);
    impatient(c);
    for (const bool phone : {false, true})
        panel(c, phone);
    std::cout << checks << " handy checks passed\n";
    return 0;
}

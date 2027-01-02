// SPDX-License-Identifier: AGPL-3.0-or-later
// Le profileur de Valgrind, sous Linux seulement ; ailleurs, les marques ne font rien.
#if __has_include(<valgrind/callgrind.h>)
#include <valgrind/callgrind.h>
#else
#define CALLGRIND_START_INSTRUMENTATION
#define CALLGRIND_STOP_INSTRUMENTATION
#endif
#include "accessibility.h"
#include "annotations.h"
#include "controller.h"
#include "extension_worker.h"
#include "hardware.h"
#include "diagram_reader.h"
#include "local_network.h"
#include <QQmlComponent>
#include <QTcpServer>
#include "discovery.h"
#include "move_notation.h"
#include "sounds.h"
#include "syncbundle.h"
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QClipboard>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <ctime>
#include <random>
#include <QNetworkProxy>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSettings>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QThreadPool>
#include <QWheelEvent>
#include <QXmlStreamReader>
#include <QtConcurrent>
#include <functional>
#include <future>
#include <iostream>
#include <limits>

int checks = 0;
void check(bool ok, const char *message) {
    ++checks;
    if (!ok)
        throw std::runtime_error(message);
}
// Bounded wait that reports whether the condition really came true, so a test
// can fail on the spot instead of carrying on with an assumption the machine
// never met. Loaded runners reach these states much later than idle ones.
bool waitUntil(const std::function<bool()> &ready, int timeoutMs) {
    QElapsedTimer timer;
    timer.start();
    while (!ready() && timer.elapsed() < timeoutMs)
        QTest::qWait(10);
    return ready();
}
QQuickItem *visualItem(QQuickItem *parent, const QString &name) {
    if (parent->objectName() == name)
        return parent;
    for (auto *child : parent->childItems())
        if (auto *found = visualItem(child, name))
            return found;
    return nullptr;
}
#include "explorer_probe.h"
#include "import_gui_probe.h"
#include "move_notebook_probe.h"
#include "showcase_probe.h"
#include "ui_layout_probe.h"
// Hold the global pool so the queued verification cannot finish before we
// exercise the UI and request cancellation. Release safely on assertion failure.
class PoolGate {
  public:
    PoolGate() : oldMaximum_(QThreadPool::globalInstance()->maxThreadCount()) {
        QThreadPool::globalInstance()->setMaxThreadCount(1);
        std::promise<void> ready;
        auto started = ready.get_future();
        auto release = release_.get_future();
        worker_ = QtConcurrent::run([ready = std::move(ready), release = std::move(release)]() mutable {
            ready.set_value();
            release.wait();
        });
        started.wait();
    }
    void open() {
        if (!opened_) {
            release_.set_value();
            opened_ = true;
        }
    }
    ~PoolGate() {
        open();
        worker_.waitForFinished();
        QThreadPool::globalInstance()->setMaxThreadCount(oldMaximum_);
    }

  private:
    int oldMaximum_;
    bool opened_ = false;
    std::promise<void> release_;
    QFuture<void> worker_;
};
int handyChecks(const QString &folder);    // handy_checks.cpp
int workshopChecks(const QString &folder); // workshop_checks.cpp
int trainingChecks(const QString &folder); // training_checks.cpp
int libraryChecks(const QString &path);
int playChecks(const QString &folder);     // play_checks.cpp
int clubChecks(const QString &folder);     // club_checks.cpp
int readingChecks(const QString &folder);  // reading_checks.cpp
int absurdChecks(const QString &folder);   // absurd_checks.cpp
int randomClicks(const QString &folder);   // absurd_checks.cpp

int main(int argc, char **argv) {
    if (t64::isExtensionWorker(argc, argv))
        return t64::extensionWorker(argc, argv);
    QGuiApplication app(argc, argv);
    app.setOrganizationName("Trait64Tests");
    app.setApplicationName("Desktop");
    QTemporaryDir dir;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    // Le guide s'ouvre de lui-même au premier lancement : pas pendant les tests, où il
    // couvrirait la fenêtre que l'on clique. Il est vérifié à part.
    QSettings().setValue("guide/offered", true);
    t64::usePlainLabels();
    try {
        if (app.arguments().contains("--move-notebook"))
            return moveNotebookProbe(dir.path());
        if (app.arguments().contains("--handy"))
            return handyChecks(dir.path());
        if (app.arguments().contains("--workshop"))
            return workshopChecks(dir.path());
        if (app.arguments().contains("--reading"))
            return readingChecks(dir.path());
        if (app.arguments().contains("--absurd"))
            return absurdChecks(dir.path());
        if (app.arguments().contains("--random-clicks"))
            return randomClicks(dir.path());
        if (app.arguments().contains("--library"))
            return libraryChecks(dir.path());
        if (app.arguments().contains("--club"))
            return clubChecks(dir.path());
        if (app.arguments().contains("--play"))
            return playChecks(dir.path());
        if (app.arguments().contains("--training"))
            return trainingChecks(dir.path());
        if (app.arguments().contains("--ui-layout"))
            return uiLayoutProbe(dir.path());
        // Le plus long gel de la fenêtre pendant les gestes courants, sur une vraie grande
        // bibliothèque : --library-walk <dossier>
        if (const int at = int(app.arguments().indexOf("--library-walk")); at > 0) {
            Controller c(app.arguments().value(at + 1));
            QObject::connect(&c, &Controller::message, [](const QString &text) { qInfo("message : %s", qPrintable(text)); });
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(1440, 900);
            QTest::qWait(2000);
            QElapsedTimer beat;
            qint64 worst = 0;
            QTimer pulse;
            QObject::connect(&pulse, &QTimer::timeout, [&] { worst = std::max(worst, beat.restart()); });
            pulse.start(2);
            const auto gesture = [&](const char *label, const std::function<void()> &work) {
                QElapsedTimer total;
                total.start();
                beat.start();
                worst = 0;
                work();
                (void)QTest::qWaitFor([&] { return !c.busy() && !c.librarySearching(); }, 600000);
                const auto done = total.elapsed();
                QTest::qWait(1200);
                qInfo("%-34s fini en %6lld ms, gel le plus long %5lld ms", label, done, worst);
            };
            QVariantList ids;
            for (const auto &base : c.sources())
                ids << base.toMap()["id"];
            for (int page = 0; page < 10; ++page)
                gesture(qPrintable("page " + QString::number(page)), [&] { window->setProperty("page", page); });
            window->setProperty("page", 1);
            for (const auto &id : ids)
                gesture("ouvrir une base", [&] { QMetaObject::invokeMethod(window, "openBase", Q_ARG(QVariant, id)); });
            gesture("ouvrir toutes les bases", [&] { QMetaObject::invokeMethod(window, "openBases", Q_ARG(QVariant, QVariant(ids))); });
            gesture("chercher un joueur", [&] { c.searchLibrary("Carlsen", "", false, false, false, {{"sourceIds", ids}}); });
            gesture("position de départ", [&] { c.searchLibrary("", "", false, true, false, {{"sourceIds", ids}}); });
            gesture("trier par Elo", [&] { c.searchLibrary("", "", false, false, false, {{"sourceIds", ids}, {"sort", "elo"}}); });
            gesture("préparation", [&] {
                c.preparePosition({{"sourceIds", ids}, {"colour", "both"}});
                (void)QTest::qWaitFor([&] { return !c.preparation()["running"].toBool(); }, 60000);
            });
            gesture("fusionner", [&] { c.mergeBases("Tout", ids, true); });
            gesture("supprimer la fusion", [&] { c.removeBase(c.sources().last().toMap()["id"].toLongLong()); });
            gesture("sauvegarder", [&] {
                c.automaticBackup(true);
                (void)QTest::qWaitFor([&] { return !c.backups().isEmpty(); }, 600000);
            });
            gesture("restaurer", [&] { c.restoreBackup(c.backups().value(0).toMap()["file"].toString()); });
            if (const auto pgn = app.arguments().value(at + 2); !pgn.isEmpty())
                gesture("importer", [&] { c.importFile(pgn); });
            return 0;
        }
        // Une base du catalogue téléchargée pour de vrai, puis importée : hors de ctest, le
        // réseau étant requis. --download-walk <dossier> <identifiant>… ; un import resté en plan reprend d’abord.
        if (const int at = int(app.arguments().indexOf("--download-walk")); at > 0) {
            Controller c(app.arguments().value(at + 1));
            auto *content = qobject_cast<t64::Content *>(c.content());
            QObject::connect(&c, &Controller::message, [](const QString &text) { qInfo("message : %s", qPrintable(text)); });
            for (const auto &job : c.importJobs())
                if (job.toMap()["status"] != "completed") {
                    c.resumeImport(job.toMap()["id"].toLongLong());
                    (void)QTest::qWaitFor([&] { return !c.busy(); }, 3600000);
                }
            for (const auto &id : app.arguments().mid(at + 2)) {
                QElapsedTimer clock;
                clock.start();
                content->install(id);
                (void)QTest::qWaitFor([&] { return !content->busy(); }, 3600000);
                qInfo("%s : reçue en %.1f s (%s)", qPrintable(id), double(clock.restart()) / 1000, qPrintable(content->status()));
                (void)QTest::qWaitFor([&] { return !c.busy(); }, 3600000);
                qInfo("%s : importée en %.1f s (%s)", qPrintable(id), double(clock.elapsed()) / 1000, qPrintable(content->status()));
            }
            for (const auto &base : c.sources())
                qInfo("%s : %d parties", qPrintable(base.toMap()["title"].toString()), base.toMap()["games"].toInt());
            return 0;
        }
        // Sans souris ni écran : chaque fenêtre nomme ses commandes, et Tab en fait le tour.
        if (app.arguments().contains("--keyboard-walk")) {
            Controller c(dir.path() + "/keyboard");
            c.setPreference("language", qEnvironmentVariable("T64_LANGUAGE", "fr"));
            c.addProfile("Un joueur");
            c.importText("[White \"Morphy\"]\n[Black \"Duc\"]\n[Result \"1-0\"]\n\n1. e4 e5 2. Nf3 d6 3. d4 Bg4 1-0\n");
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            engine.setInitialProperties({{"preloadDialogs", false}});
            engine.load(QUrl("qrc:/ui/Main.qml"));
            check(!engine.rootObjects().empty(), "The window opens for the keyboard");
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(1280, 800);
            window->requestActivate();
            QAccessible::setActive(true);
            QStringList faults;
            const auto shots = qEnvironmentVariable("T64_SHOTS"); // une image de chaque, pour les relire
            const auto listen = [&](const QString &name) {
                QTest::qWait(shots.isEmpty() ? 60 : 400);
                if (!shots.isEmpty())
                    window->grabWindow().save(shots + '/' + name + ".png");
                // Une liste se remplit en plusieurs images : ne compte que ce qui reste muet.
                auto silent = silentControls(window);
                for (int left = 10; left > 0 && !silent.isEmpty(); --left) {
                    QTest::qWait(200);
                    silent = silentControls(window);
                }
                for (const auto &control : silent)
                    faults << name + " se tait : " + control;
                if (const auto stuck = keyboardTrap(window); !stuck.isEmpty())
                    faults << name + " : " + stuck;
            };
            for (int page = 0; page < 12; ++page) {
                window->setProperty("page", page);
                listen("page " + QString::number(page));
            }
            int opened = 0;
            for (auto *lazy : window->findChildren<QObject *>()) {
                if (!QString(lazy->metaObject()->className()).startsWith("LazyDialog"))
                    continue;
                QVariant made;
                QMetaObject::invokeMethod(lazy, "load", Q_RETURN_ARG(QVariant, made));
                auto *dialog = made.value<QObject *>();
                if (!dialog || !dialog->inherits("QQuickPopup") || dialog->inherits("QQuickMenu"))
                    continue;
                QMetaObject::invokeMethod(dialog, "open");
                ++opened;
                listen(dialog->objectName().isEmpty() ? QString(dialog->metaObject()->className()).section('_', 0, 0) : dialog->objectName());
                QMetaObject::invokeMethod(dialog, "close");
                QTest::qWait(20);
            }
            QAccessible::setActive(false);
            faults.removeDuplicates();
            if (!faults.isEmpty())
                std::cerr << faults.join('\n').toStdString() << '\n';
            check(opened > 60, "Every window of the computer was visited");
            check(faults.isEmpty(), "The keyboard and the screen reader reach everything");
            std::cout << opened << " windows walked with the keyboard\n";
            return 0;
        }
        // Les fenêtres de l'ordinateur ouvertes à la largeur d'un téléphone : rien ne doit
        // sortir de l'écran. Avec un dossier en argument, une image de chacune.
        if (const int at = int(app.arguments().indexOf("--mobile-walk")); at > 0) {
            qputenv("T64_MOBILE", "1"); // les commandes à la taille du doigt
            QSettings().setValue("onlineAccounts", QVariantList{QVariantMap{{"site", "lichess"}, {"user", "Un-pseudo-assez-long"}, {"games", 1234}}});
            Controller c(dir.path() + "/mobile");
            c.addProfile("Un joueur");
            c.createClubTournament("Open du club", "swiss", 3, "Dupont Marie 1850 ; Nord\nMartin Paul 1720 ; Sud\nLeroy Anne\nPetit Jean 1500");
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            QSignalSpy warnings(&engine, &QQmlEngine::warnings);
            engine.load(QUrl("qrc:/ui/MobileMain.qml"));
            check(!engine.rootObjects().empty(), "The phone interface loads");
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(360, 740);
            int out = 0;
            QAccessible::setActive(true);
            QStringList silent;
            const auto inspect = [&](const QString &name) {
                QTest::qWait(300);
                for (const auto &control : silentControls(window))
                    silent << name.section('-', 0, 0) + ": " + control;
                if (at + 1 < app.arguments().size())
                    window->grabWindow().save(app.arguments()[at + 1] + "/" + name + ".png");
                const std::function<void(QQuickItem *)> visit = [&](QQuickItem *item) {
                    if (!item->isVisible() || item->opacity() == 0)
                        return;
                    if (item->inherits("QQuickFlickable") && item->property("contentWidth").toReal() > item->width() + 1 &&
                        item->property("flickableDirection").toInt() == 1)
                        return; // une rangée de filtres qui défile sous le doigt
                    if (item->inherits("QQuickAbstractButton") || item->inherits("QQuickTextField") || item->inherits("QQuickComboBox") || item->inherits("QQuickSpinBox")) {
                        const auto box = item->mapRectToScene(QRectF(0, 0, item->width(), item->height()));
                        if (box.left() < -1 || box.right() > window->width() + 1) {
                            ++out;
                            qInfo("%s : « %s » (%s) de %.0f à %.0f px", qPrintable(name), qPrintable(item->property("text").toString()),
                                  item->metaObject()->className(), box.left(), box.right());
                        }
                    }
                    for (auto *child : item->childItems())
                        visit(child);
                };
                visit(window->contentItem());
                // Une fenêtre trop pleine pour un petit écran débordait sur son bouton « Fermer ».
                for (auto *popup : window->findChildren<QObject *>()) {
                    if (!popup->inherits("QQuickDialog") || !popup->property("opened").toBool())
                        continue;
                    auto *content = popup->property("contentItem").value<QQuickItem *>();
                    // Ce qui dépasse une fois peut n'être pas encore posé : seul le second regard compte.
                    bool settled = false, doubt = false;
                    const std::function<void(QQuickItem *, bool)> fits = [&](QQuickItem *item, bool scrolls) {
                        if (!item->isVisible() || item->opacity() == 0)
                            return;
                        const bool text = item->inherits("QQuickText");
                        if (text || item->inherits("QQuickControl")) {
                            const auto box = item->mapRectToItem(content, QRectF(0, 0, item->width(), item->height()));
                            const bool below = !scrolls && item != content && item->height() > 0 && box.bottom() > content->height() + 2;
                            // Un mot en italique au bout d'une ligne penche de quelques pixels sur la marge.
                            const int slant = item->property("textFormat").toInt() == Qt::MarkdownText ? 5 : 2;
                            const bool cut = text && item->property("elide").toInt() == 3 && item->property("text").toString() != "" &&
                                             item->property("contentWidth").toReal() + item->property("leftPadding").toReal() > item->width() + slant;
                            if (below || cut) {
                                doubt = true;
                                if (!settled)
                                    return;
                                ++out;
                                qInfo("%s : « %s » (%s) %s %.0f px", qPrintable(name), qPrintable(item->property("text").toString().left(60)),
                                      item->metaObject()->className(), below ? "sous le bord," : "coupé,",
                                      below ? box.bottom() - content->height() : item->property("contentWidth").toReal() - item->width());
                                return;
                            }
                        }
                        for (auto *child : item->childItems())
                            fits(child, scrolls || item->clip());
                    };
                    fits(content, false);
                    if (doubt) {
                        QTest::qWait(250);
                        settled = true;
                        fits(content, false);
                    }
                }
            };
            // Une petite bibliothèque, pour que les pages aient quelque chose à montrer.
            c.importText("[White \"Morphy\"]\n[Black \"Duc\"]\n[WhiteElo \"2600\"]\n[BlackElo \"1800\"]\n[Result \"1-0\"]\n\n1. e4 e5 2. Nf3 d6 3. d4 Bg4 4. dxe5 Bxf3 5. Qxf3 dxe5 6. Bc4 Nf6 7. Qb3 Qe7 8. Nc3 c6 1-0\n");
            QTest::qWait(400);
            const auto dialogs = window->findChildren<QObject *>(QRegularExpression("^mobile\\w+Dialog$"));
            check(dialogs.size() > 40, "The phone reaches every window");
            // Changer de langue, page par page : les listes traduites se relisent sans se reconstruire.
            for (const char *language : {"fr", "es", "en"})
                for (int page = 0; page < 5; ++page) {
                    window->setProperty("page", page);
                    QTest::qWait(30);
                    c.setPreference("language", language);
                    // L'appareil tourne juste après : aucune mise en page ne doit garder un élément détruit.
                    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
                    window->resize(page % 2 ? QSize(360, 740) : QSize(740, 360));
                    QTest::qWait(30);
                }
            c.setPreference("language", "fr");
            QTest::qWait(60);
            check(visualItem(window->contentItem(), "phoneTool_play")->property("title").toString() == "Jouer",
                  "Open pages follow the language");
            c.setPreference("language", "en");
            QTest::qWait(60);
            check(visualItem(window->contentItem(), "phoneTool_play")->property("title").toString() == "Play",
                  "Open pages follow the language back");
            // La suite de la visite, dans la langue demandée : les textes longs s'y voient.
            c.setPreference("language", qEnvironmentVariable("T64_LANGUAGE", "en"));
            QTest::qWait(60);
            // Clair puis sombre, debout puis couché : chaque page, puis chaque fenêtre une fois.
            const std::pair<QSize, bool> looks[]{{{360, 740}, true}, {{740, 360}, false}, {{820, 1100}, true}};
            for (const auto &[size, light] : looks) {
                window->resize(size);
                c.setPreference("lightTheme", light);
                const auto suffix = QString("-%1").arg(size.width());
                for (int page = 0; page < 5; ++page) {
                    window->setProperty("page", page);
                    inspect("page" + QString::number(page) + suffix);
                }
                if (size.width() > 700)
                    continue;
                for (auto *lazy : dialogs) {
                    const auto name = lazy->objectName();
                    if (name.contains("Summary") || name.contains("Tools"))
                        continue;
                    check(QMetaObject::invokeMethod(lazy, "open"), "A phone dialog opens");
                    inspect(name);
                    if (name.contains("Club")) {
                        lazy->property("item").value<QObject *>()->setProperty("selected", 0);
                        inspect("club-ronde");
                    }
                    QMetaObject::invokeMethod(lazy, "close");
                    QTest::qWait(60);
                }
            }
            QAccessible::setActive(false);
            silent.removeDuplicates();
            for (const auto &control : silent)
                qInfo("muet : %s", qPrintable(control));
            check(silent.isEmpty(), "A screen reader names every control on the phone");
            // Une promotion se choisit : sans la fenêtre, le pion restait bloqué en septième.
            window->resize(360, 740);
            c.setFen("8/P6k/8/8/8/8/7K/8 w - - 0 1");
            window->setProperty("page", 2);
            c.tryMove("a7", "a8");
            QTest::qWait(200);
            auto *promote = visualItem(window->contentItem(), "promote_n");
            if (at + 1 < app.arguments().size())
                window->grabWindow().save(app.arguments()[at + 1] + "/promotion.png");
            check(promote && promote->isVisible(), "The phone asks which piece to promote to");
            QMetaObject::invokeMethod(promote, "clicked");
            check(c.state()["fen"].toString().startsWith("N7/"), "The phone promotes to the chosen piece");
            // Un message se voit.
            emit c.message("Couleur invalide : utilisez #RRGGBB.", true);
            QTest::qWait(100);
            check(window->findChild<QObject *>("toast")->property("visible").toBool(), "The phone shows messages");
            // Un partage reçu d'une autre application ouvre la partie.
            QDir().mkpath(dir.path() + "/inbox");
            qputenv("T64_INBOX", (dir.path() + "/inbox").toUtf8());
            QFile sent(dir.path() + "/inbox/incoming.txt");
            check(sent.open(QIODevice::WriteOnly) && sent.write("[White \"Partage\"]\n\n1. d4 d5 *\n") > 0, "A shared game is written");
            sent.close();
            QMetaObject::invokeMethod(window, "answer");
            QTest::qWait(300);
            check(c.state()["whiteName"].toString() == "Partage" && !sent.exists(), "A shared game opens once");
            // L'exercice du jour mène à l'échiquier, avec ses boutons.
            QFile bank(dir.path() + "/puzzles.csv");
            check(bank.open(QIODevice::WriteOnly) &&
                      bank.write("PuzzleId,FEN,Moves,Rating,RatingDeviation,Popularity,NbPlays,Themes,GameUrl,OpeningTags\n"
                                 "p1,6k1/5ppp/8/8/8/8/r4PPP/1R4K1 b - - 0 1,a2a7 b1b8,1500,75,95,1000,backRankMate mateIn1,u,\n") > 0,
                  "A puzzle bank is written");
            bank.close();
            c.importPuzzles(bank.fileName(), 100, 0, 0);
            QTest::qWait(600);
            window->setProperty("page", 0);
            c.startDailyPuzzle();
            QTest::qWait(200);
            check(c.puzzles()["active"].toBool(), "The daily puzzle starts");
            {
                check(window->property("page").toInt() == 2, "A puzzle shows the board");
                inspect("puzzle");
                c.finishTraining();
            }
            for (const auto &w : warnings)
                qInfo() << w;
            check(out == 0 && warnings.isEmpty(), "Every phone window fits a 360 px screen");
            qInfo("téléphone : tout tient dans l'écran");
            return 0;
        }
        // Les calculs demandés par l'interface sur une grande bibliothèque : tout ce qui dépasse
        // une image (16 ms) dans le fil principal se sent.
        if (app.arguments().contains("--scale-timing")) {
            const int count = qEnvironmentVariableIsSet("T64_GAMES") ? qEnvironmentVariableIntValue("T64_GAMES") : 12000;
            const auto folder = dir.path() + "/scale";
            QDir().mkpath(folder);
            { Controller create(folder); }
            {
                t64::Database db(folder + "/" + QDir(folder).entryList({"*.sqlite*", "*.db"}, QDir::Files).value(0));
                std::mt19937 random(64);
                std::vector<t64::Game> games;
                for (int g = 0; g < count; ++g) {
                    t64::Game game;
                    int node = 0;
                    for (int ply = 0; ply < 70; ++ply) {
                        const auto board = game.boardAt(node);
                        chess::Movelist moves;
                        chess::movegen::legalmoves(moves, board);
                        if (moves.empty())
                            break;
                        // Peu de choix au début : des ouvertures partagées, comme dans une vraie base.
                        const auto pick = random() % std::min<size_t>(moves.size(), ply < 12 ? 2 : moves.size());
                        node = game.play(node, chess::uci::moveToUci(moves[int(pick)]));
                    }
                    const bool mine = g % 4 == 0;
                    game.tags["White"] = mine && g % 8 ? "Moi" : "J" + std::to_string(g % 900);
                    game.tags["Black"] = mine && g % 8 == 0 ? "Moi" : "K" + std::to_string(g % 700);
                    game.tags["Result"] = g % 3 == 0 ? "1-0" : g % 3 == 1 ? "0-1" : "1/2-1/2";
                    game.tags["Date"] = "2025." + QString::number(1 + g % 12).rightJustified(2, '0').toStdString() + ".10";
                    game.tags["WhiteElo"] = std::to_string(1700 + g % 600);
                    game.tags["BlackElo"] = std::to_string(1650 + g % 500);
                    game.tags["Event"] = "Open " + std::to_string(g / 200);
                    game.tags["Round"] = std::to_string(1 + g % 9);
                    games.push_back(std::move(game));
                }
                QElapsedTimer m;
                m.start();
                db.importGames(games);
                qInfo("import : %d parties en %lld ms", count, m.elapsed());
                for (int r = 0; r < 6; ++r) {
                    const auto id = db.createRepertoire("R" + QString::number(r), r % 2 == 0, games[size_t(r)]);
                    db.importRepertoire(id, std::vector<t64::Game>(games.begin() + r * 100, games.begin() + r * 100 + 100));
                }
            }
            Controller c(folder);
            c.addProfile("Moi");
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(1440, 900);
            window->setProperty("page", 2);
            c.reloadRepertoires();
            QTest::qWaitFor([&] { return c.repertoires().size() == 6 && !c.busy() && !c.librarySearching(); }, 20000);
            QTest::qWait(500);
            const auto time = [&](const char *label, const std::function<void()> &work) {
                QElapsedTimer m;
                m.start();
                work();
                qInfo("%-28s %8.1f ms", label, m.nsecsElapsed() / 1e6);
            };
            c.loadGame(1);
            c.navigate(0);
            time("60 pas avec répertoires", [&] {
                CALLGRIND_START_INSTRUMENTATION;
                for (int i = 0; i < 60; ++i)
                    c.step(1);
                CALLGRIND_STOP_INSTRUMENTATION;
            });
            if (qEnvironmentVariableIsSet("T64_PLAY_ONLY"))
                return 0;
            time("sortie de répertoire", [&] { c.repertoireExit(); });
            time("style de jeu (demande)", [&] { c.requestStyle(0); });
            time("statistiques (demande)", [&] { c.requestStats(0); });
            {
                QSignalSpy ready(&c, &Controller::statsReady);
                time("statistiques (réponse)", [&] { ready.wait(30000); });
            }
            time("tableau de bord", [&] {
                QSignalSpy ready(&c, &Controller::skillsReady);
                c.requestSkills(0);
                ready.wait(30000);
            });
            time("performances FIDE", [&] {
                QSignalSpy ready(&c, &Controller::performancesReady);
                c.requestPerformances(0);
                ready.wait(30000);
            });
            time("journal des tournois", [&] {
                QSignalSpy ready(&c, &Controller::tournamentsReady);
                c.requestTournaments(0);
                ready.wait(30000);
            });
            time("structure (demande)", [&] { c.requestFormation(0, 0); });
            {
                QSignalSpy ready(&c, &Controller::formationReady);
                time("structure (réponse)", [&] { ready.wait(30000); });
            }
            time("arbre des variantes", [&] { c.variationTree(); });
            time("répertoire de mes parties", [&] { c.buildRepertoireFromGames(0, true, 12, 3); });
            QTest::qWaitFor([&] { return !c.busy(); }, 30000);
            time("recherche (retour)", [&] { c.searchLibrary("Moi", "", false, false, false, {}); });
            return 0;
        }
        // Le coût d'un coup parcouru sur une longue partie annotée, variantes comprises.
        if (app.arguments().contains("--navigation-timing")) {
            Controller c(dir.path() + "/timing");
            QString pgn = "[White \"A\"]\n[Black \"B\"]\n\n";
            const QStringList cycle{"g1f3", "g8f6", "f3g1", "f6g8"};
            QStringList moves;
            for (int i = 0; i < 400; ++i)
                moves << cycle[i % 4];
            c.newGame();
            for (const auto &m : moves)
                c.move(m);
            // Une variante tous les deux coups, de quatre coups chacune.
            for (int node = 2; node < 400; node += 2) {
                c.navigate(node);
                c.move("b1c3");
                c.move("b8c6");
                c.move("c3b1");
                c.move("c6b8");
            }
            c.navigate(0);
            QElapsedTimer t;
            t.start();
            for (int i = 0; i < 200; ++i)
                c.step(1);
            qInfo("navigation: %.2f ms par coup parcouru (400 coups, 199 variantes)",
                  t.nsecsElapsed() / 1e6 / 200);
            return 0;
        }
        // Le coût d'un réglage changé, l'interface entière chargée : tout ce qui lit les
        // préférences se réévalue.
        if (app.arguments().contains("--settings-timing")) {
            Controller c(dir.path() + "/settings-timing");
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(1440, 900);
            window->setProperty("page", 2);
            QTest::qWait(300);
            const auto measure = [&](const char *label) {
                QElapsedTimer t;
                t.start();
                for (int i = 0; i < 20; ++i) {
                    c.setEngineLines(3 + i % 2 * 5);
                    QCoreApplication::processEvents();
                }
                qInfo("réglage (%s) : %.2f ms par changement du nombre de lignes", label,
                      t.nsecsElapsed() / 1e6 / 20);
            };
            measure("analyse");
            if (qEnvironmentVariableIsSet("T64_SETTINGS_DETAIL")) {
                window->setProperty("page", 0);
                QTest::qWait(100);
                measure("bases");
                c.setPreference("interfaceStyle", "croissant");
                QTest::qWait(100);
                measure("classique, bases");
                c.setPreference("interfaceStyle", "chessbase");
            }
            QElapsedTimer read;
            read.start();
            for (int i = 0; i < 1000; ++i)
                c.preferences();
            qInfo("préférences : %.1f µs par lecture", read.nsecsElapsed() / 1e3 / 1000);
            return 0;
        }
        // L'analyse en parcourant une partie : combien de temps l'affichage reste vide à
        // chaque coup, et à quelle profondeur il repart.
        if (app.arguments().contains("--engine-walk")) {
            Controller c(dir.path() + "/engine-walk");
            c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH", "/usr/games/stockfish"));
            c.newGame();
            for (const auto *m : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6"})
                c.move(m);
            c.navigate(0);
            c.toggleAnalysis();
            QTest::qWait(1500);
            for (int step = 0; step < 6; ++step) {
                c.step(step < 3 ? 1 : -1);
                QElapsedTimer t;
                t.start();
                qint64 emptyFor = 0, firstAt = -1;
                int depth = 0;
                while (t.elapsed() < 1500) {
                    const auto lines = c.engineLines();
                    if (lines.isEmpty())
                        emptyFor = t.elapsed();
                    else {
                        if (firstAt < 0)
                            firstAt = t.elapsed();
                        depth = lines.first().toMap()["depth"].toInt();
                    }
                    QTest::qWait(5);
                }
                qInfo("coup %d : vide jusqu'à %lld ms, premières lignes à %lld ms, profondeur %d après 1,5 s",
                      step, emptyFor, firstAt, depth);
            }
            return 0;
        }
        // Ce que l'interface consomme pendant que le moteur analyse, moteur exclu : le
        // temps processeur du seul programme, fenêtre chargée et dessinée.
        if (app.arguments().contains("--analysis-cpu")) {
            Controller c(dir.path() + "/analysis-cpu");
            c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH", "/usr/games/stockfish"));
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(1440, 900);
            window->setProperty("page", 2);
            c.newGame();
            for (const auto *m : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6"})
                c.move(m);
            c.toggleAnalysis();
            QTest::qWait(1000);
            // std::clock : le temps processeur du programme, portable (sys/resource.h manque sous Windows).
            const auto cpu = [] { return 1000.0 * double(std::clock()) / CLOCKS_PER_SEC; };
            const double before = cpu();
            QTest::qWait(10000);
            qInfo("interface pendant l'analyse : %.0f ms de processeur pour 10 s", cpu() - before);
            return 0;
        }
        // Le coût d'un coup parcouru, l'interface entière chargée et dessinée : ce que
        // l'utilisateur sent quand il tient la flèche enfoncée.
        if (app.arguments().contains("--step-timing")) {
            Controller c(dir.path() + "/step-timing");
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(1440, 900);
            window->setProperty("page", 2);
            c.newGame();
            const QStringList cycle{"g1f3", "g8f6", "f3g1", "f6g8"};
            for (int i = 0; i < 120; ++i)
                c.move(cycle[i % 4]);
            c.navigate(0);
            QTest::qWait(500);
            int frames = 0;
            QObject::connect(window, &QQuickWindow::frameSwapped, [&] { ++frames; });
            QElapsedTimer t;
            t.start();
            for (int i = 0; i < 60; ++i) {
                QTest::keyClick(window, Qt::Key_Right);
                QCoreApplication::processEvents();
            }
            const double perKey = t.nsecsElapsed() / 1e6 / 60;
            QTest::qWait(200);
            qInfo("pas : %.2f ms par coup (clavier, interface entière), %d images", perKey, frames);
            const auto measure = [&](const char *label) {
                c.navigate(0);
                QTest::qWait(200);
                QElapsedTimer m;
                m.start();
                const int steps = qEnvironmentVariableIntValue("T64_STEPS") > 0 ? qEnvironmentVariableIntValue("T64_STEPS") : 60;
                for (int i = 0; i < steps; ++i)
                    c.step(i % 120 == 119 ? -2 : 1);
                qInfo("pas (%s) : %.2f ms par coup", label, m.nsecsElapsed() / 1e6 / steps);
            };
            measure("analyse");
            {
                // Jouer des coups nouveaux : chacun crée un nœud, joue son son, enregistre
                // l'annulation et republie l'état.
                c.newGame();
                QTest::qWait(200);
                QElapsedTimer m;
                m.start();
                CALLGRIND_START_INSTRUMENTATION;
                for (int i = 0; i < 60; ++i) {
                    c.move(cycle[i % 4]);
                    QCoreApplication::processEvents();
                }
                CALLGRIND_STOP_INSTRUMENTATION;
                qInfo("jouer : %.2f ms par coup", m.nsecsElapsed() / 1e6 / 60);
                if (qEnvironmentVariableIsSet("T64_PLAY_ONLY"))
                    return 0;
            }
            if (qEnvironmentVariableIsSet("T64_STEPS"))
                return 0;
            window->setProperty("page", 0);
            QTest::qWait(200);
            measure("page des bases");
            window->setProperty("page", 2);
            for (const char *panel : {"notation", "tree", "notes", "engine", "graph"}) {
                QMetaObject::invokeMethod(window, "togglePanel", Q_ARG(QVariant, QString(panel)));
                QTest::qWait(100);
                measure((QString("sans ") + panel).toUtf8().constData());
                QMetaObject::invokeMethod(window, "togglePanel", Q_ARG(QVariant, QString(panel)));
                QTest::qWait(100);
            }
            return 0;
        }
        if (app.arguments().contains("--explorer-walk"))
            return explorerProbeMain(dir.path());
        if (app.arguments().contains("--board-walk"))
            return boardProbeMain(dir.path());
        if (const int i = int(app.arguments().indexOf("--showcase")); i > 0 && i + 1 < app.arguments().size())
            return showcaseProbe(dir.path(), app.arguments()[i + 1]);
        if (app.arguments().contains("--benchmark-import"))
            return importGuiProbe(app, dir.path());
        {
            // Le modèle de la notation : un coup ajouté insère une ligne, rien n'est recréé.
            RowsModel rows;
            const auto row = [](int n) { return QVariant(QVariantMap{{"n", n}}); };
            rows.setRows({row(0), row(1)});
            QSignalSpy inserted(&rows, &QAbstractItemModel::rowsInserted),
                removed(&rows, &QAbstractItemModel::rowsRemoved), changed(&rows, &QAbstractItemModel::dataChanged),
                reset(&rows, &QAbstractItemModel::modelReset);
            rows.setRows({row(0), row(1), row(2)});
            check(inserted.size() == 1 && changed.isEmpty() && rows.rowCount() == 3, "Appending a move inserts one row");
            rows.setRows({row(0), row(9), row(2)});
            check(changed.size() == 1 && inserted.size() == 1 && removed.isEmpty(), "A changed row is updated in place");
            rows.setRows({row(2)});
            check(removed.size() == 1 && rows.rowCount() == 1 &&
                      rows.data(rows.index(0), Qt::UserRole) == row(2) && reset.isEmpty(),
                  "Removed rows go without a reset");
        }
        {
            using t64::BoardSound;
            check(Controller::ecoName("A40") == "Queen's Pawn Game" && Controller::ecoName("b20") == "Sicilian Defense" &&
                      Controller::ecoName("Z99").isEmpty(),
                  "An ECO code is named after its most general line");
            check(t64::soundFor("e4") == BoardSound::Move && t64::soundFor("Nf3") == BoardSound::Move,
                  "A quiet move sounds like a move");
            check(t64::soundFor("exd5") == BoardSound::Capture, "A capture has its own sound");
            check(t64::soundFor("O-O") == BoardSound::Castle &&
                      t64::soundFor("O-O-O") == BoardSound::Castle &&
                      t64::soundFor("exd8=Q") == BoardSound::Promote,
                  "Castling and promotion have their own sounds");
            check(t64::soundFor("Qxf7#") == BoardSound::Mate && t64::soundFor("Bb5+") == BoardSound::Check &&
                      t64::soundFor("O-O+") == BoardSound::Check &&
                      t64::soundFor("e8=Q#") == BoardSound::Mate,
                  "Mate, then check, take precedence over everything else");
            check(!t64::playSound(BoardSound::Move) && !t64::playSound(BoardSound::Move, "bois", 0),
                  "Without a screen, or at zero volume, nothing is played");
            bool every = true;
            for (const auto &theme : t64::soundThemes())
                for (int sound = 0; sound <= int(BoardSound::Mate); ++sound)
                    every &= t64::soundClip(BoardSound(sound), theme, 100).size() > 1000;
            check(every && t64::soundThemes().size() == 13,
                  "Every sound of every theme is built into the program");
            // Le volume met les échantillons à l'échelle : à 50 %, le pic est divisé par deux.
            const auto peak = [](const QByteArray &wav) {
                int top = 0;
                for (qsizetype i = 44; i + 1 < wav.size(); i += 2)
                    top = std::max(top, std::abs(int(qint16(quint8(wav[i]) | (quint8(wav[i + 1]) << 8)))));
                return top;
            };
            const int full = peak(t64::soundClip(BoardSound::Move, "bois", 100)),
                      half = peak(t64::soundClip(BoardSound::Move, "bois", 50));
            check(full > 20000 && std::abs(half * 2 - full) <= 2 &&
                      t64::soundClip(BoardSound::Move, "inconnu", 100) ==
                          t64::soundClip(BoardSound::Move, "bois", 100),
                  "Volume scales the samples, and an unknown theme falls back to wood");
            // Un dossier personnel : ses WAV 16 bits remplacent les sons, sous les noms de
            // Trait64 ou de Lichess ; le reste, et un fichier illisible, restent en bois.
            QTemporaryDir mine;
            const auto wood = [](const char *name) {
                QFile in(QString(":/assets/sounds/feutre/%1.wav").arg(name));
                in.open(QIODevice::ReadOnly);
                return in.readAll();
            };
            const auto put = [&](const QString &name, const QByteArray &bytes) {
                QFile out(mine.filePath(name));
                out.open(QIODevice::WriteOnly);
                out.write(bytes);
            };
            put("Move.wav", wood("move"));
            put("Checkmate.WAV", wood("mate"));
            put("capture.wav", "RIFF pas un son");
            const auto folder = mine.path();
            check(t64::soundClip(BoardSound::Move, folder, 100) == wood("move") &&
                      t64::soundClip(BoardSound::Mate, folder, 100) == wood("mate") &&
                      t64::soundClip(BoardSound::Castle, folder, 100) == wood("move") &&
                      t64::soundClip(BoardSound::Capture, folder, 100) ==
                          t64::soundClip(BoardSound::Capture, "bois", 100),
                  "A folder of one's own sounds replaces them, wood filling the gaps");
            // Les noms et le MP3 de Chess.com : « move-self.mp3 » sert au coup, et, faute
            // de mieux, à l'échec et au roque.
            QTemporaryDir chesscom;
            QFile::copy(QString(T64_TEST_DATA) + "/sounds/move-self.mp3", chesscom.filePath("move-self.mp3"));
            const auto mp3 = t64::soundClip(BoardSound::Move, chesscom.path(), 100);
            check(mp3.startsWith("RIFF") && mp3.mid(8, 4) == "WAVE" && mp3.size() > 2000 && peak(mp3) > 2000 &&
                      t64::soundClip(BoardSound::Check, chesscom.path(), 100) == mp3 &&
                      t64::soundClip(BoardSound::Castle, chesscom.path(), 100) == mp3,
                  "A Chess.com or Lichess MP3 is decoded and stands in under its own name");
        }
        {
            // Trouver un moteur déjà installé : par son nom, dans les dossiers du système
            // et là où l'on dépose un téléchargement, sans rien lancer.
            check(t64::looksLikeEngine("stockfish") && t64::looksLikeEngine("Stockfish-17-avx2") &&
                      t64::looksLikeEngine("stockfish-windows-x86-64.exe") && t64::looksLikeEngine("lc0") &&
                      !t64::looksLikeEngine("stockfish.zip") &&
                      !t64::looksLikeEngine("stockfish-17.tar.gz") &&
                      !t64::looksLikeEngine("nn-1111cefa1111.nnue") && !t64::looksLikeEngine("README.md") &&
                      !t64::looksLikeEngine("stockfish.desktop") && !t64::looksLikeEngine("firefox"),
                  "An engine is recognised by its name, and an archive or a network file is not");
            QTemporaryDir machine;
            const auto place = [&](const QString &relative, bool executable) {
                const auto path = machine.path() + "/" + relative;
                QDir().mkpath(QFileInfo(path).absolutePath());
                QFile file(path);
                check(file.open(QIODevice::WriteOnly) && file.write("#!/bin/sh\n") > 0,
                      "Write a fake program");
                file.close();
                file.setPermissions(executable ? QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner
                                               : QFile::ReadOwner | QFile::WriteOwner);
                return path;
            };
            const auto games = place("usr/games/stockfish", true);
            const auto unpacked = place(
                "home/Downloads/stockfish-ubuntu-x86-64-avx2/stockfish/stockfish-ubuntu-x86-64-avx2", true);
            place("home/Downloads/stockfish-ubuntu-x86-64-avx2.tar", true);
            place("home/Downloads/stockfish-notes", false); // porte le nom, mais ne se lance pas
            const auto leela = place("home/.local/bin/lc0", true);
            place("home/.local/bin/firefox", true);
            const auto folders =
                t64::engineSearchFolders(machine.path() + "/home", machine.path() + "/usr/games");
            check(folders.contains(machine.path() + "/usr/games") &&
                      folders.contains(machine.path() + "/home/Downloads") && folders.contains("/usr/games"),
                  "The search covers the PATH, the package folders and where downloads land");
            QStringList mine;
            for (const auto &path : t64::findEngines(folders))
                if (path.startsWith(machine.path()))
                    mine << path;
            check(mine.size() == 3 && mine.contains(games) && mine.contains(unpacked) && mine.contains(leela),
                  "Installed and unpacked engines are found; archives, notes and other programs are not");
            check(mine.indexOf(leela) > mine.indexOf(games) && mine.indexOf(leela) > mine.indexOf(unpacked),
                  "Stockfish comes before the others");
            check(t64::findEngines({machine.path() + "/nowhere"}).isEmpty(),
                  "A missing folder yields nothing");
            const auto installed = t64::engineSearchFolders(machine.path() + "/home", machine.path() + "/usr/games", {}, false);
            check(installed.contains(machine.path() + "/usr/games") && !installed.contains(machine.path() + "/home/Downloads"),
                  "A program merely downloaded is never chosen on its own");
        }
        {
            // Ce qui vient d'une page web ou d'un fichier reçu ne commande rien.
            char program[] = "trait64", plugin[] = "-platformpluginpath", place[] = "/tmp/x", link[] = "trait64://fen/x";
            char *hostile[] = {program, plugin, place, link, nullptr}, *plain[] = {program, plugin, place, nullptr};
            check(Controller::trustedArguments(4, hostile) == 2 && hostile[1] == link && Controller::trustedArguments(3, plain) == 3,
                  "A web link brings no option with it");
            check(!Controller::openLink(QUrl("file:///etc/passwd")) && !Controller::openLink(QUrl("smb://host/share")) &&
                      !Controller::openLink(QUrl("javascript:alert(1)")) && !Controller::openLink(QUrl("https:")),
                  "Only web addresses open outside");
            using Net = t64::LocalOnlyNetwork;
            check(Net::allowed(QUrl("qrc:/ui/Main.qml")) && Net::allowed(QUrl("file:///home/x.png")) && !Net::allowed(QUrl("file://server/share/x.png")) &&
                      !Net::allowed(QUrl("https://example.org/x.png")),
                  "The interface reads nothing over the network, Windows shares included");
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData("import QtQuick.Controls\nLabel { text: '<img src=\"file:///etc/hostname\"> <b>Nom</b>' }", {});
            const std::unique_ptr<QObject> label(component.create());
            check(label && label->property("textFormat").toInt() == Qt::PlainText, "A name that looks like HTML is shown as it is written");
        }
        if (!qEnvironmentVariable("T64_STOCKFISH").isEmpty()) {
            {
                // Un moteur installé après le premier lancement est trouvé au suivant : la
                // recherche n'avait lieu qu'une fois, et un chemin vide restait vide.
                const auto path = dir.path() + "/late-engine";
                {
                    Controller first(path);
                    first.setPreference("enginePath", "");
                }
                Controller second(path);
                check(QFileInfo(second.preferences()["enginePath"].toString()).isExecutable(),
                      "An engine installed after the first launch is found at the next one");
                // Parcourir une partie analysée : le panneau ne se vide jamais, et une
                // position déjà creusée reprend à sa profondeur au lieu de repartir de zéro.
                second.newGame();
                second.move("e2e4");
                second.move("e7e5");
                second.navigate(1);
                second.toggleAnalysis();
                const auto deep = [&](int depth) {
                    return QTest::qWaitFor(
                        [&] {
                            const auto l = second.engineLines();
                            return !l.isEmpty() && l.first().toMap()["fen"] == second.engineFen() &&
                                   second.engineFen() == second.state()["fen"] &&
                                   l.first().toMap()["depth"].toInt() >= depth;
                        },
                        10000);
                };
                check(deep(12), "The engine analyses the position shown");
                const int reached = second.engineLines().first().toMap()["depth"].toInt();
                second.step(1);
                const bool kept = !second.engineLines().isEmpty();
                check(kept && deep(1), "Stepping forward keeps the panel filled until the new lines arrive");
                second.step(-1);
                check(!second.engineLines().isEmpty() &&
                          second.engineLines().first().toMap()["fen"] == second.state()["fen"] &&
                          second.engineLines().first().toMap()["depth"].toInt() >= reached,
                      "Coming back to an analysed position shows its depth at once");
                second.toggleAnalysis();
                second.setPreference("enginePath", dir.path() + "/gone/stockfish");
                check(!second.useDetectedEngine().isEmpty() &&
                          QFileInfo(second.preferences()["enginePath"].toString()).isExecutable(),
                      "Detecting replaces a path that no longer exists");
            }
            {
                // Restauration : une sauvegarde de la liste remplace la bibliothèque, et la
                // bibliothèque remplacée devient elle-même une sauvegarde.
                Controller vault(dir.path() + "/vault");
                // Des coups différents : la même partie enregistrée deux fois serait un doublon.
                const auto saveOne = [&](const char *white, const char *first) {
                    vault.newGame();
                    vault.setTags({{"White", white}});
                    vault.move(first);
                    vault.saveGame();
                };
                saveOne("Premier", "e2e4");
                QDir().mkpath(dir.path() + "/vault/annotations");
                const auto book = dir.path() + "/vault/annotations/" + QString(40, 'b') + ".json";
                const auto annotate = [&](const QByteArray &text) {
                    QFile file(book);
                    return file.open(QIODevice::WriteOnly) && file.write("{\"version\":1,\"annotations\":[],\"essai\":\"" + text + "\"}") > 0;
                };
                const auto annotated = [&](const QByteArray &text) {
                    QFile file(book);
                    return file.open(QIODevice::ReadOnly) && file.readAll().contains(text);
                };
                check(annotate("avant"), "A book is annotated before the backup");
                vault.automaticBackup(true);
                // La liste des parties se recharge en arrière-plan : on attend le nombre voulu.
                const auto settle = [&](qsizetype games) {
                    QElapsedTimer wait;
                    wait.start();
                    while (vault.games().size() != games && wait.elapsed() < 10000)
                        QTest::qWait(20);
                    return vault.games().size();
                };
                QElapsedTimer wait;
                wait.start();
                while (vault.backups().isEmpty() && wait.elapsed() < 10000)
                    QTest::qWait(20);
                QTest::qWait(100);
                saveOne("Deuxième", "d2d4");
                saveOne("Troisième", "c2c4");
                const auto list = vault.backups();
                const auto saved = settle(3);
                check(list.size() == 1 && list[0].toMap()["kind"] == "auto" &&
                          list[0].toMap()["games"] == 1 && saved == 3,
                      "The backup list shows the automatic backup and its game count");
                const auto stray = dir.path() + "/stray.sqlite";
                QFile::copy(list[0].toMap()["file"].toString(), stray);
                // La restauration refuse de partir pendant un traitement : sous les
                // vérificateurs mémoire, le classement qui suit les enregistrements dure.
                (void)QTest::qWaitFor([&] { return !vault.busy(); }, 20000);
                vault.restoreBackup(stray);
                check(settle(3) == 3, "A file outside the list is not restored");
                // Une sauvegarde automatique ou l'analyse de fond peut encore tourner : la
                // restauration est alors refusée par un message d'erreur, on la retente.
                QSignalSpy refusals(&vault, &Controller::message);
                const auto restore = [&](const QString &file) {
                    for (int attempt = 0; attempt < 100; ++attempt) {
                        (void)QTest::qWaitFor([&] { return !vault.busy(); }, 20000);
                        refusals.clear();
                        vault.restoreBackup(file);
                        (void)QTest::qWaitFor([&] { return !vault.busy(); }, 20000);
                        if (refusals.isEmpty() || !refusals.last()[1].toBool())
                            return;
                        QTest::qWait(200);
                    }
                };
                {
                    // La liste relue pendant que la sauvegarde se termine : les annotations
                    // doivent quand même se trouver dans le fichier, pas dans son journal.
                    const auto watched = dir.path() + "/watched.sqlite", alone = dir.path() + "/alone.sqlite";
                    QFile::copy(list[0].toMap()["file"].toString(), watched);
                    {
                        auto reader = QSqlDatabase::addDatabase("QSQLITE", "reader");
                        reader.setDatabaseName(watched);
                        check(reader.open() && !reader.exec("SELECT COUNT(*) FROM games").lastError().isValid(), "A backup is being listed");
                        check(annotate("pendant"), "A book is annotated meanwhile");
                        t64::Annotations::enclose(watched, dir.path() + "/vault");
                        QFile::copy(watched, alone);
                        check(annotate("après") && t64::Annotations::unpack(alone, dir.path() + "/vault", true) == 1 && annotated("pendant"),
                              "A backup listed while it ends keeps its annotations");
                    }
                    QSqlDatabase::removeDatabase("reader");
                }
                check(annotate("après"), "And annotated again after it");
                restore(list[0].toMap()["file"].toString());
                check(annotated("avant"), "Restoring brings the book annotations back too");
                const auto after = vault.backups();
                check(settle(1) == 1, "Restoring brings the library back to the backup");
                check(after.size() == 2 && after[0].toMap()["kind"] == "restore" &&
                          after[0].toMap()["games"] == 3,
                      "The replaced library is kept as a backup, newest first");
                restore(after[0].toMap()["file"].toString());
                check(settle(3) == 3, "A restore can be undone by restoring the copy it made");
                check(annotated("après"), "Undoing the restore keeps the later annotations");
            }
            {
                // Analyse assistée avec le moteur, des deux côtés : la dame en prise en d5 se
                // prend, et la case de la prise devient « meilleur coup ».
                Controller helped(dir.path() + "/assisted");
                helped.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
                helped.setPreference("hash", 16);
                helped.setPreference("assistedAnalysis", true);
                for (const auto &[fen, from] : {std::pair{"4k3/8/8/3q4/8/8/8/3QK3 w - - 0 1", "d1"},
                                                std::pair{"3qk3/8/8/3Q4/8/8/8/4K3 b - - 0 1", "d8"}}) {
                    // Une nouvelle position coupe l'analyse, comme tout changement de partie.
                    helped.setFen(fen);
                    helped.toggleAnalysis();
                    helped.clickSquare(from);
                    QElapsedTimer wait;
                    wait.start();
                    QString verdict;
                    while (wait.elapsed() < 20000) {
                        for (const auto &cell : helped.squares())
                            if (cell.toMap()["square"] == "d5")
                                verdict = cell.toMap()["assist"].toString();
                        if (verdict == "best")
                            break;
                        QTest::qWait(50);
                    }
                    check(verdict == "best", ("Assisted analysis marks the engine's best move green, " +
                                              std::string(from[1] == '1' ? "White" : "Black") + " to move")
                                                 .c_str());
                    helped.clickSquare(from);
                    helped.toggleAnalysis();
                }
                helped.setPreference("assistedAnalysis", false);
            }
            {
                // L'exercice de Stoyko : deux variantes depuis la position, chacune jugée au
                // bout par le moteur, et le départ avec le coup du moteur.
                Controller trainee(dir.path() + "/stoyko");
                trainee.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
                trainee.setFen("4k3/8/8/3q4/8/8/8/3QK3 w - - 0 1");
                trainee.move("d1d5");
                trainee.navigate(0);
                trainee.move("d1d2");
                trainee.navigate(0);
                trainee.startStoyko();
                QElapsedTimer wait;
                wait.start();
                while (trainee.stoyko()["running"].toBool() && wait.elapsed() < 30000)
                    QTest::qWait(50);
                const auto st = trainee.stoyko();
                const auto evals = st["evals"].toMap();
                double won = 0, lost = 0;
                for (const auto &line : st["lines"].toList()) {
                    const auto l = line.toMap();
                    (l["text"].toString().contains("Qxd5") ? won : lost) =
                        evals[l["fen"].toString()].toMap()["score"].toDouble();
                }
                check(st["lines"].toList().size() == 2 && evals.contains(st["start"].toString()) && won > 5 &&
                          lost < won &&
                          evals[st["start"].toString()].toMap()["best"].toString().contains("Qxd5"),
                      "Each written line is judged at its end, and the engine's own move is shown");
                trainee.stopStoyko();
            }
            {
                // Les échiquiers d'une ronde en direct reçoivent chacun l'évaluation du
                // moteur local, du point de vue des Blancs.
                Controller watcher(dir.path() + "/live");
                watcher.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
                const QString up = "4k3/8/8/8/8/8/8/3QK3 w - - 0 1", down = "3qk3/8/8/8/8/8/8/4K3 w - - 0 1";
                watcher.liveShowRound(
                    {{"games", QVariantList{QVariantMap{{"fen", up}}, QVariantMap{{"fen", down}}}}});
                QElapsedTimer wait;
                wait.start();
                while (watcher.live()["evals"].toMap().size() < 2 && wait.elapsed() < 20000)
                    QTest::qWait(50);
                const auto evals = watcher.live()["evals"].toMap();
                check(evals[up].toMap()["score"].toDouble() > 5 &&
                          evals[down].toMap()["score"].toDouble() < -5,
                      "Each live board gets its own engine evaluation, from White's side");
                watcher.liveShowRound({{"games", QVariantList{QVariantMap{{"fen", up}}}}});
                check(watcher.live()["evals"].toMap().size() == 1 &&
                          watcher.live()["evals"].toMap().contains(up),
                      "A new round keeps the evaluations of unchanged boards and drops the others");
                watcher.liveClose();
            }
            // La barre d'évaluation retombait à l'équilibre à chaque coup : le moteur vide
            // ses lignes dès qu'il change de position, et rien ne gardait la dernière
            // évaluation reçue le temps que la suivante arrive.
            Controller bar(dir.path() + "/evalbar");
            bar.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
            bar.setPreference("hash", 16);
            bar.toggleAnalysis();
            QElapsedTimer engineWait;
            engineWait.start();
            while (bar.engineLines().isEmpty() && engineWait.elapsed() < 20000)
                QTest::qWait(20);
            check(!bar.engineLines().isEmpty(), "The engine reports a line on the starting position");
            const auto first = bar.heldEvaluation();
            check(first.contains("eval"), "The held evaluation carries what the bar displays");
            bar.move("e2e4");
            // Le moteur vide ses lignes en repartant. L'invariant qui tient la barre :
            // tant que l'analyse tourne, il reste toujours une évaluation à montrer.
            bool everEmpty = false;
            engineWait.restart();
            while (engineWait.elapsed() < 2500) {
                everEmpty = everEmpty || bar.heldEvaluation().isEmpty();
                QTest::qWait(5);
            }
            check(!everEmpty, "A played move never leaves the bar without an evaluation to show");
            check(bar.heldEvaluation() != first, "The evaluation of the new position replaces it");
            bar.toggleAnalysis();
            check(bar.heldEvaluation().isEmpty(),
                  "Stopping the analysis forgets the evaluation rather than showing a stale one");
            {
                // La profondeur : avec une limite, le moteur s'y arrête ; sans, il creuse
                // tant qu'on regarde la position. C'était 24 d'office, qu'une machine
                // d'aujourd'hui atteint en quelques secondes pour ne plus rien faire.
                Controller deep(dir.path() + "/depth");
                deep.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
                deep.setPreference("hash", 16);
                deep.setPreference("multiPV", 1);
                check(deep.preferences()["analysisDepth"].toInt() == 0,
                      "Analysis has no depth limit by default");
                const auto depthNow = [&deep] {
                    return deep.engineLines().isEmpty() ? 0
                                                        : deep.engineLines().first().toMap()["depth"].toInt();
                };
                // Une finale simple : le moteur y descend très vite.
                deep.setFen("8/8/8/4k3/8/8/4P3/4K3 w - - 0 1");
                deep.setPreference("analysisDepth", 6);
                deep.toggleAnalysis();
                engineWait.restart();
                while (depthNow() < 6 && engineWait.elapsed() < 20000)
                    QTest::qWait(20);
                QTest::qWait(600);
                check(depthNow() == 6, "A depth limit stops the engine exactly there");
                deep.toggleAnalysis();
                deep.setPreference("analysisDepth", 0);
                deep.toggleAnalysis();
                engineWait.restart();
                while (depthNow() <= 24 && engineWait.elapsed() < 30000)
                    QTest::qWait(20);
                check(depthNow() > 24, "Without a limit the engine goes past the old ceiling of 24");
                // Et il s'arrête proprement quand la position change : la nouvelle
                // analyse repart, au lieu d'attendre une fin qui ne viendra pas. On le
                // reconnaît au coup proposé — celui des Noirs, dont la seule pièce est le
                // roi en e5 — et non à la profondeur : sur une finale aussi simple un
                // moteur récent retrouve la sienne avant qu'on ait eu le temps de regarder.
                const auto firstMove = [&deep] {
                    return deep.engineLines().isEmpty()
                               ? QString()
                               : deep.engineLines().first().toMap()["uci"].toString().left(2);
                };
                check(firstMove() != "e5", "Before the move, the line is White's");
                deep.move("e2e4");
                engineWait.restart();
                while (firstMove() != "e5" && engineWait.elapsed() < 10000)
                    QTest::qWait(10);
                check(firstMove() == "e5", "An unlimited search yields to the next position at once");
                // La menace : la même position, le trait passé. Les Noirs sont au trait,
                // la ligne devient celle des Blancs (roi e1 ou pion e4).
                deep.toggleThreat();
                engineWait.restart();
                while (firstMove() != "e1" && firstMove() != "e4" && engineWait.elapsed() < 10000)
                    QTest::qWait(10);
                check(deep.state()["threat"].toBool() && (firstMove() == "e1" || firstMove() == "e4"),
                      "Showing the threat analyses the position with the move passed");
                const auto nodesBefore = deep.moveFlow().size();
                deep.addEngineLine(0);
                check(deep.moveFlow().size() == nodesBefore,
                      "A threat cannot be inserted as a line of the game");
                deep.step(-1);
                check(!deep.state()["threat"].toBool(), "Leaving the position ends the threat display");
                deep.setFen("4k3/8/8/8/8/8/4R3/4K3 b - - 0 1");
                deep.toggleThreat();
                check(!deep.state()["threat"].toBool(), "In check there is no move to pass, so no threat");
                deep.setFen("rnb1kbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
                check(deep.state()["takenByWhite"] == "♛" && deep.state()["takenByBlack"] == "" &&
                          deep.state()["materialLead"] == 9,
                      "A missing black queen shows as taken by White, nine points ahead");
                deep.setFen("4k3/8/8/8/8/8/4P3/4K3 w - - 0 1");
                check(deep.state()["takenByBlack"].toString().count("♟") == 7 &&
                          deep.state()["materialLead"] == 1,
                      "Taken pieces are listed from queen to pawn, with the lead in points");
                {
                    // Ctrl+V : une FEN pose la position, une partie seule s'ouvre sur l'échiquier.
                    const auto before = QGuiApplication::clipboard()->text();
                    QGuiApplication::clipboard()->setText("4k3/8/8/8/8/8/4P3/4K3 w - - 0 1");
                    deep.pasteClipboard();
                    check(deep.state()["fen"].toString().startsWith("4k3/8/8/8/8/8/4P3/4K3"), "A pasted FEN sets the position");
                    QGuiApplication::clipboard()->setText("[White \"A\"]\n[Black \"B\"]\n\n1. e4 e5 2. Nf3 *");
                    deep.pasteClipboard();
                    deep.step(2);
                    check(deep.state()["fen"].toString().startsWith("rnbqkbnr/pppp1ppp/8/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R b"),
                          "A pasted game opens on the board");
                    QGuiApplication::clipboard()->setText(before);
                }
                deep.toggleAnalysis();
            }
            {
                // Les anciens réglages par défaut, écrits dans les préférences, sont
                // relevés une fois ; un réglage choisi par l'utilisateur ne l'est pas.
                const auto path = dir.path() + "/unleash";
                {
                    Controller before(path);
                    before.setPreference("analysisDepth", 24);
                }
                QSettings().remove("engine/unleashed");
                {
                    // Le quart de la mémoire pris d'office redevient raisonnable, une fois.
                    QSettings old;
                    old.remove("engine/balanced");
                    old.setValue("threads", t64::recommendedThreads(t64::EngineShare::Full));
                    old.setValue("hash", t64::recommendedHashMb(t64::EngineShare::Full));
                    old.sync();
                    Controller calm(path + "-calme");
                    check(calm.preferences()["effort"] == "balanced", "An engine left at its former defaults becomes balanced");
                    calm.setEffort("full");
                    Controller chosen(path + "-choix");
                    check(chosen.preferences()["effort"] == "full", "The maximum chosen afterwards is kept");
                    chosen.setEffort("balanced");
                }
                QSettings().remove("engine/unleashed");
                {
                    Controller after(path);
                    check(after.preferences()["analysisDepth"].toInt() == 0,
                          "The old default depth of 24 is lifted on the first start");
                    after.setPreference("analysisDepth", 24);
                }
                {
                    Controller again(path);
                    check(again.preferences()["analysisDepth"].toInt() == 24,
                          "A depth chosen afterwards is kept: the lift happens once");
                    again.setPreference("analysisDepth", 0);
                }
            }
            Controller c(dir.path() + "/tournament");
            c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
            c.setPreference("hash", 16);
            c.saveEngineProfile("Stockfish A");
            c.saveEngineProfile("Stockfish B");
            // Book with two short lines: every tournament opening must come from it.
            const chess::Board start;
            chess::Board e4, d4;
            e4.makeMove(chess::uci::uciToMove(e4, "e2e4"));
            d4.makeMove(chess::uci::uciToMove(d4, "d2d4"));
            QFile book(dir.path() + "/tournament-book.bin");
            check(book.open(QIODevice::WriteOnly), "Tournament book written");
            std::vector<std::tuple<quint64, int, int>> rows{
                {start.hash(), 12, 28}, {start.hash(), 11, 27}, {e4.hash(), 52, 36}, {d4.hash(), 51, 35}};
            std::sort(rows.begin(), rows.end());
            for (auto [key, from, to] : rows)
                for (quint64 part : {key, quint64(to | from << 6) << 48 | quint64(1) << 32})
                    for (int shift = 56; shift >= 0; shift -= 8)
                        book.putChar(char(part >> shift & 0xff));
            book.close();
            c.setPreference("bookPath", book.fileName());
            QSignalSpy messages(&c, &Controller::message);
            c.startTournament({0}, 2, 100, 30, true);
            check(!c.tournament()->running() && messages.size() == 1, "A tournament needs two profiles");
            c.startTournament({0, 1}, 2, 100, 30, true);
            check(c.tournament()->running(), "Tournament starts from saved profiles");
            QElapsedTimer wait;
            wait.start();
            while ((c.tournament()->running() || c.busy() || c.librarySearching()) && wait.elapsed() < 60000)
                QTest::qWait(20);
            const auto games = c.games();
            check(games.size() == 2, "Both tournament games reach the library");
            bool tagged = false;
            for (const auto &value : c.sources())
                tagged |= value.toMap()["title"].toString().startsWith("Tournoi de moteurs");
            check(tagged, "Tournament games are filed under their own source");
            for (const auto &value : games) {
                c.loadGame(value.toMap()["id"].toLongLong());
                const auto pgn = c.state()["pgn"].toString();
                const auto moves = c.moveRows();
                check(moves.size() > 2, "Tournament game has moves");
                const auto first = moves[1].toMap();
                const auto line = first["white"].toMap()["text"].toString() + " " +
                                  first["black"].toMap()["text"].toString();
                check(line == "e4 e5" || line == "d4 d5", "Tournament openings come from the Polyglot book");
            }
            // Settings are shared by every controller in this process: leave them as found.
            c.setPreference("bookPath", "");
            c.removeEngineProfile(1);
            c.removeEngineProfile(0);
            c.setPreference("hash", 128);
            c.setPreference("enginePath", "");
            check(c.preferences()["engineProfiles"].toList().isEmpty(),
                  "Tournament test leaves no profile behind");
        }
        {
            // Un PGN d'études importé sous une étiquette : il devient un recueil de l'onglet
            // Études, ses chapitres n'entrent pas dans les joueurs, et il se supprime.
            Controller shelf(dir.path() + "/labels");
            QFile course(dir.path() + "/cours.pgn");
            check(course.open(QIODevice::WriteOnly), "Write the course PGN");
            course.write(
                "[White \"Chapitre 1\"]\n[Black \"Chapitre 2\"]\n1.e4 *\n\n"
                "[Event \"Finales / Tours\"]\n\n1.d4 {Voir [[Finales / Pions]], la règle du carré} *\n");
            course.close();
            shelf.importLabeled(QUrl::fromLocalFile(course.fileName()).toString(), "Cours de finales", true);
            QElapsedTimer wait;
            wait.start();
            while (shelf.busy() && wait.elapsed() < 20000)
                QTest::qWait(10);
            qint64 collection = 0;
            for (const auto &row : shelf.studyCollections())
                if (row.toMap()["title"] == "Cours de finales")
                    collection = row.toMap()["id"].toLongLong();
            check(collection > 0 && shelf.players().isEmpty(),
                  "A labelled study becomes a collection, its chapter names stay out of the players");
            shelf.setTags("base", collection, "Finales, finales ,  Tours, ");
            QStringList tags;
            for (const auto &row : shelf.studyCollections())
                if (row.toMap()["id"].toLongLong() == collection)
                    tags = row.toMap()["tags"].toStringList();
            check(tags == QStringList{"Finales", "Tours"} &&
                      shelf.allTags() == QStringList{"Finales", "Tours"},
                  "A collection takes tags, tidied and without duplicates");
            QSignalSpy refusals(&shelf, &Controller::message);
            shelf.setTags("base", collection, "");
            check(shelf.allTags().isEmpty(), "And loses them all");
            shelf.setTags("base", collection, "Finales, Tours");
            shelf.setBaseFolder({collection}, "Cours/Tours");
            shelf.setBaseFolder({collection}, "");
            shelf.addBookmark("Le départ");
            check(refusals.isEmpty() ||
                      std::none_of(refusals.begin(), refusals.end(), [](const auto &told) { return told[1].toBool(); }),
                  "A base leaves its folder and the starting position takes a bookmark");
            const auto hits = shelf.searchStudyComments("règle du carré");
            check(hits.size() == 1 && hits.first().toMap()["excerpt"].toString().contains("règle du carré"),
                  "Comment text is searched across studies, with an excerpt");
            QSignalSpy linkMessages(&shelf, &Controller::message);
            shelf.openStudyLink("Tours");
            check(linkMessages.isEmpty() &&
                      shelf.state()["savedId"].toLongLong() == hits.first().toMap()["id"].toLongLong(),
                  "A study link opens the chapter it names, sub-chapter title included");
            shelf.openStudyLink("Nulle part");
            check(!linkMessages.isEmpty() && linkMessages.last()[1].toBool(), "A dead study link says so");
            const auto report = dir.path() + "/report.pdf";
            shelf.exportStudyPdf(report, {{"headers", false}, {"variations", false}, {"diagrams", "every"}});
            QFile reportFile(report);
            check(reportFile.open(QIODevice::ReadOnly) && reportFile.read(5) == "%PDF-",
                  "A composed PDF report is written");
            shelf.setStudyPurpose(collection, false);
            check(shelf.players().size() == 2, "Marked as played games, its names count as players");
            shelf.newGame();
            shelf.removeStudyCollection(collection);
            check(shelf.studyCollections().isEmpty() && shelf.stats()["games"].toInt() == 0,
                  "The collection is removed and its game goes to the trash");
            // Une base de parties ordinaire (sans étiquette d'étude) se supprime de même,
            // depuis la liste des bases de la bibliothèque.
            shelf.importLabeled(QUrl::fromLocalFile(course.fileName()).toString(), "Ma base", false);
            wait.restart();
            while (shelf.busy() && wait.elapsed() < 20000)
                QTest::qWait(10);
            qint64 base = 0;
            for (const auto &row : shelf.sources())
                if (row.toMap()["title"] == "Ma base")
                    base = row.toMap()["id"].toLongLong();
            check(base > 0 && shelf.stats()["games"].toInt() == 2, "A game database appears among the bases");
            shelf.removeBase(base);
            check(QTest::qWaitFor([&] { return !shelf.busy(); }, 10000), "Deleting a base ends");
            bool gone = true;
            for (const auto &row : shelf.sources())
                gone = gone && row.toMap()["id"].toLongLong() != base;
            check(gone && shelf.stats()["games"].toInt() == 0,
                  "Deleting a base trashes its games and drops it");
        }
        {
            // L'explorateur de plans : une partie de la bibliothèque sur la structure d4-d5.
            Controller planner(dir.path() + "/plans");
            for (const auto *uci : {"d2d4", "d7d5", "g1f3", "g8f6", "c2c4"})
                planner.move(uci);
            planner.saveGame();
            planner.navigate(2);
            planner.explorePlans();
            QElapsedTimer wait;
            wait.start();
            while (planner.plans()["running"].toBool() && wait.elapsed() < 20000)
                QTest::qWait(10);
            const auto rows = planner.plans()["white"].toList();
            check(planner.plans()["games"].toInt() == 1 && rows.size() == 2 &&
                      QStringList{"Nf3", "Cf3"}.contains(rows.first().toMap()["text"].toString()) &&
                      rows.last().toMap()["rupture"].toBool(),
                  "The plan explorer shows the knight's development, then the c4 break");
            // Les positions semblables, depuis 1.d4 d5 2.Nc3 au lieu de 2.Nf3 (b1, c3, g1, f3) : la partie
            // enregistrée sort, et un clic l'ouvre sur sa position la plus proche.
            planner.newGame();
            for (const auto *uci : {"d2d4", "d7d5", "b1c3"})
                planner.move(uci);
            planner.findSimilar();
            wait.restart();
            while (planner.similar()["running"].toBool() && wait.elapsed() < 20000)
                QTest::qWait(10);
            const auto similar = planner.similar()["rows"].toList();
            check(similar.size() == 1 && similar.first().toMap()["distance"].toInt() == 4,
                  "Similar positions find the saved game, the other knight out (four squares)");
            if (!similar.isEmpty()) {
                const auto hit = similar.first().toMap();
                planner.openSimilar(hit["id"].toLongLong(), hit["node"].toInt());
                check(planner.state()["fen"].toString() == hit["fen"].toString(),
                      "Opening a similar position lands on it in its game");
            }
        }
        {
            // Des mats tirés de la bibliothèque : le mat du berger en un coup ; 1...e5 n'est
            // pas le seul coup qui mate en deux (1...e6 aussi), il n'en fait pas un.
            Controller c(dir.path() + "/harvest");
            for (const auto *uci : {"f2f3", "e7e5", "g2g4", "d8h4"})
                c.move(uci);
            c.saveGame();
            c.harvestLibraryMates();
            QElapsedTimer wait;
            wait.start();
            while (c.busy() && wait.elapsed() < 20000)
                QTest::qWait(10);
            check(c.puzzles()["library"].toInt() == 1, "The library's final mate becomes a single puzzle");
            c.startPuzzle("mateIn1", "library");
            check(c.puzzles()["active"].toBool(), "A library mate starts like any puzzle");
            c.move("d8h4");
            check(c.state()["trainingComplete"].toBool(), "Playing the mate solves it");
            c.finishTraining();
        }
        {
            Controller c(dir.path() + "/puzzles");
            QFile csv(dir.path() + "/puzzles.csv");
            check(csv.open(QIODevice::WriteOnly), "Puzzle file written");
            // Two rooks: the stored solution is d1d8, but e1e8 mates as well.
            csv.write(
                "PuzzleId,FEN,Moves,Rating,RatingDeviation,Popularity,NbPlays,Themes,GameUrl,OpeningTags\n"
                "p1,r5k1/5ppp/8/8/8/8/5PPP/3RR1K1 b - - 0 1,a8a7 d1d8,1500,75,95,1000,backRankMate "
                "mateIn1,u,Sicilian_Defense Sicilian_Defense_Najdorf_Variation\n"
                "p2,r5k1/5ppp/8/8/8/8/5PPP/3R2K1 b - - 0 1,a8a7 d1d8,1520,75,95,1000,backRankMate "
                "mateIn1,u,French_Defense\n");
            csv.close();
            c.importPuzzles(csv.fileName(), 100, 0, 0);
            QElapsedTimer wait;
            wait.start();
            while (c.busy() && wait.elapsed() < 10000)
                QTest::qWait(10);
            check(c.puzzles()["total"].toInt() == 2, "Puzzle bank imported");
            {
                // Ratings 1500 and 1520 are in the daily range: the widget shows the position after
                // the opponent's first move, with Black's rook already on a7.
                const auto lines = c.widgetSnapshot().split('\n');
                check(lines.size() == 5 && lines[0].startsWith("6k1/r4ppp/") && lines[0].contains(" w ") &&
                          lines[4] == QDate::currentDate().toString(Qt::ISODate) && !c.takeWidgetRequest(),
                      "The Android widget gets today's puzzle, solver to move");
                // L'interface téléphone se charge, avec son onglet d'entraînement.
                QQmlApplicationEngine mobile;
                mobile.rootContext()->setContextProperty("controller", &c);
                QSignalSpy mobileWarnings(&mobile, &QQmlEngine::warnings);
                mobile.load(QUrl("qrc:/ui/MobileMain.qml"));
                check(!mobile.rootObjects().empty(), "The phone interface loads");
                auto *phone = mobile.rootObjects().first();
                phone->setProperty("page", 4);
                QTest::qWait(30);
                auto *training = phone->findChild<QQuickItem *>("mobilePuzzles");
                check(training && training->isVisible() && training->width() > 200 && mobileWarnings.isEmpty(),
                      "The phone training tab offers the puzzles, without QML warnings");
            }
            const auto study = c.state()["fen"];
            const int before = c.puzzles()["rating"].toInt();
            c.startPuzzle("mateIn1", "lichess");
            check(c.puzzles()["active"].toBool() && c.state()["training"].toBool(),
                  "Puzzle starts in training mode");
            const auto first = c.puzzles()["current"].toMap()["id"];
            const bool twoRooks = c.state()["fen"].toString().startsWith("6k1/r4ppp/8/8/8/8/5PPP/3RR1K1");
            c.move("d1d2");
            check(!c.state()["trainingComplete"].toBool(), "A wrong move does not finish the puzzle");
            c.finishTraining();
            check(c.state()["fen"] == study, "Leaving a puzzle restores the study");
            c.startPuzzle("mateIn1", "lichess");
            const bool rooks = c.state()["fen"].toString().startsWith("6k1/r4ppp/8/8/8/8/5PPP/3RR1K1");
            c.move(rooks ? "e1e8" : "d1d8");
            check(c.state()["trainingComplete"].toBool(), "Any mate solves the last move");
            check(c.puzzles()["rating"].toInt() > before && c.puzzles()["solved"].toInt() == 1,
                  "Solving raises the rating and counts the puzzle");
            {
                // Une tentative manquée puis une réussie, chacune comptée pour les deux thèmes.
                QMap<QString, QVariantMap> byTheme;
                for (const auto &row : c.puzzles()["themes"].toList())
                    byTheme[row.toMap()["tag"].toString()] = row.toMap();
                check(byTheme.size() == 2 &&
                          byTheme["mateIn1"]["attempts"] == byTheme["backRankMate"]["attempts"] &&
                          byTheme["mateIn1"]["attempts"].toInt() >= 1 &&
                          byTheme["mateIn1"]["success"].toInt() ==
                              100 / byTheme["mateIn1"]["attempts"].toInt(),
                      "Results are kept per theme, every attempt counting for each theme of its puzzle");
            }
            c.nextPuzzle();
            const auto second = c.puzzles()["current"].toMap();
            check(c.puzzles()["active"].toBool() && second["id"] != (rooks ? QVariant(1) : QVariant(2)) &&
                      !second.isEmpty(),
                  "The next puzzle is one not yet solved");
            const int beforeHint = c.puzzles()["rating"].toInt();
            c.puzzleHint();
            c.move("d1d8");
            check(c.state()["trainingComplete"].toBool() && c.puzzles()["rating"].toInt() < beforeHint,
                  "A hint makes the attempt count as a failure");
            c.nextPuzzle();
            check(c.puzzles()["active"].toBool(), "Unsolved puzzles stay available");
            c.finishTraining();
            // Woodpecker : les deux puzzles, en cycle ; le classement ne bouge pas.
            const int woodRating = c.puzzles()["rating"].toInt();
            c.startWoodpecker(10, "mateIn1", "lichess");
            for (int i = 0; i < 2; ++i) {
                check(c.puzzles()["woodpecker"].toMap()["active"].toBool() &&
                          c.puzzles()["woodpecker"].toMap()["index"].toInt() == i,
                      "Woodpecker serves the series in order");
                c.move("d1d8");
                c.nextPuzzle();
            }
            const auto wood = c.puzzles()["woodpecker"].toMap();
            check(wood["count"].toInt() == 2 && wood["cycle"].toInt() == 2 && wood["index"].toInt() == 0 &&
                      wood["cycles"].toList().size() == 1 &&
                      wood["cycles"].toList()[0].toMap()["solved"].toInt() == 2 &&
                      c.puzzles()["rating"].toInt() == woodRating,
                  "A Woodpecker cycle ends with its score and leaves the rating alone");
            c.startPuzzle("mateIn1", "lichess");
            check(!c.puzzles()["woodpecker"].toMap()["active"].toBool() &&
                      c.puzzles()["woodpecker"].toMap()["cycle"].toInt() == 2,
                  "A normal puzzle pauses the series without losing it");
            c.stopWoodpecker();
            check(!c.puzzles().contains("woodpecker"), "The series can be abandoned");
            c.finishTraining();
            {
                // La course : un puzzle résolu, une erreur, puis plus rien à servir.
                const int rushRating = c.puzzles()["rating"].toInt();
                c.startRush(0);
                const auto rush = [&c] { return c.puzzles()["rush"].toMap(); };
                check(rush()["active"].toBool() && c.puzzles()["active"].toBool(), "A puzzle rush starts");
                const auto firstRush = c.puzzles()["current"].toMap()["id"];
                c.move("d1d8");
                check(rush()["score"].toInt() == 1, "A solved puzzle scores in the rush");
                check(QTest::qWaitFor([&] { return c.puzzles()["current"].toMap()["id"] != firstRush; }, 3000),
                      "The next rush puzzle comes by itself, never the same one");
                c.move("d1d2");
                check(rush()["errors"].toInt() == 1, "A wrong move costs a life");
                check(QTest::qWaitFor([&] { return !rush()["active"].toBool(); }, 3000) &&
                          rush()["best"].toMap()["survival"].toInt() == 1 &&
                          rush()["history"].toList().size() == 1 && c.puzzles()["rating"].toInt() == rushRating,
                      "The rush ends when no puzzle is left, keeps its record and leaves the rating alone");
                c.finishTraining();
            }
            {
                // Puzzles par ouverture, puzzle du jour.
                const auto families = c.puzzleOpenings();
                check(families.size() == 2 && families[0].toMap()["count"].toInt() == 1,
                      "Puzzle openings are listed by family");
                c.startWoodpecker(10, "opening:French_Defense", "");
                check(c.state()["fen"].toString().startsWith("6k1/r4ppp/8/8/8/8/5PPP/3R2K1"),
                      "An opening draws its own puzzles");
                c.finishTraining();
                c.stopWoodpecker();
                c.startDailyPuzzle();
                check(c.puzzles()["active"].toBool(), "The daily puzzle starts");
                c.move("d1d8");
                const auto daily = c.puzzles()["daily"].toMap();
                check(daily["done"].toBool() && daily["success"].toBool() && daily["streak"].toInt() == 1,
                      "The daily puzzle starts a streak");
                c.finishTraining();
            }
            {
                // Calcul de tête, duel et finales, sur une banque à part.
                Controller q(dir.path() + "/quiz");
                QFile bank(dir.path() + "/quiz.csv");
                check(bank.open(QIODevice::WriteOnly), "Quiz bank written");
                bank.write("PuzzleId,FEN,Moves,Rating,RatingDeviation,Popularity,NbPlays,Themes,GameUrl,OpeningTags\n"
                           "q1,6k1/5ppp/8/8/8/8/5PPP/R5K1 b - - 0 1,g8f8 a1a8 f8e7 a8a7,1500,75,95,10,long,u,\n");
                bank.close();
                q.importPuzzles(bank.fileName(), 10, 0, 0);
                QTest::qWaitFor([&] { return !q.busy(); }, 10000);
                const auto seen = q.visualisationQuiz(1);
                const QMap<QString, QString> after{{"a1", ""}, {"a8", "wR"}, {"f8", ""}, {"e7", "bK"}};
                check(seen["moves"].toStringList().size() == 2 && after.contains(seen["square"].toString()) &&
                          after[seen["square"].toString()] == seen["answer"].toString(),
                      "The visualisation question matches the position after the moves");
                const auto plan = q.planQuiz();
                const auto choices = plan["choices"].toList();
                check(choices.size() == 3 &&
                          choices[plan["answer"].toInt()].toMap()["uci"].toString() == "a1a8" &&
                          choices[plan["answer"].toInt()].toMap()["text"].toString().contains("a8"),
                      "The plan quiz hides the puzzle move among three described ideas");
                {
                    // Exercices tirés de la bibliothèque et du puzzle, puis leurs écrans.
                    q.importText("[White \"A\"]\n[Black \"B\"]\n[Date \"2020.01.01\"]\n[Result \"1-0\"]\n\n"
                                 "1. e4 e5 2. Nf3 Nc6 3. Bb5 a6 4. Ba4 Nf6 5. O-O Be7 6. Re1 b5 7. Bb3 d6 8. c3 O-O "
                                 "9. h3 Nb8 10. d4 Nbd7 11. Nbd2 Bb7 12. Bc2 Re8 13. Nf1 Bf8 14. Ng3 g6 15. a4 c5 "
                                 "16. d5 c4 17. Bg5 h6 18. Be3 Nc5 19. Qd2 h5 20. Bg5 Be7 1-0");
                    QTest::qWaitFor([&] { return !q.busy(); }, 10000);
                    const auto remembered = q.memoryQuiz(3);
                    check(remembered["pieces"].toInt() >= 19 && remembered["seconds"].toInt() >= 6, "A full position to remember");
                    for (int i = 0; i < 12; ++i) {
                        const auto guard = q.defenceQuiz();
                        check(!guard["answer"].toStringList().isEmpty(), "Every defence question has an answer");
                    }
                    const auto follow = q.followQuiz();
                    const auto steps = follow["steps"].toList();
                    check(steps.size() == 40 && follow["questions"].toMap().size() == 4 && follow["title"] == "A – B, 2020",
                          "A game to follow asks a question every ten plies");
                    const auto far = q.stepsQuiz(1);
                    check(far["moves"].toStringList().size() == 2 && far["target"] == seen["fen"] &&
                              q.judgeTyped(far["target"].toString(), "a1a8", far["answer"].toString()) == 1 &&
                              q.judgeTyped(far["target"].toString(), "a1a2", far["answer"].toString()) == 0 &&
                              q.judgeTyped(far["target"].toString(), "zz", far["answer"].toString()) == -1,
                          "A distant puzzle is judged from the typed move");
                    QQmlApplicationEngine view;
                    view.rootContext()->setContextProperty("controller", &q);
                    view.loadData("import QtQuick\nimport QtQuick.Controls\nApplicationWindow{width:900;height:700;visible:true\n"
                                  "MindTraining{objectName:'mind';backend:controller;Component.onCompleted:open()}}", QUrl("qrc:/ui/MindProbe.qml"));
                    check(!view.rootObjects().isEmpty(), "The exercises open");
                    auto *mind = view.rootObjects().first()->findChild<QObject *>("mind");
                    for (int mode = 0; mode < 6; ++mode) {
                        QMetaObject::invokeMethod(mind, "choose", Q_ARG(QVariant, mode));
                        QTest::qWait(qEnvironmentVariableIsSet("T64_SHOTS") ? 700 : 60);
                        check(mind->property("started").toBool(), "Each exercise starts");
                        if (const auto folder = qEnvironmentVariable("T64_SHOTS"); !folder.isEmpty())
                            qobject_cast<QQuickWindow *>(view.rootObjects().first())->grabWindow().save(folder + QString("/mind%1.png").arg(mode));
                        auto *drill = mind->property("drill").value<QObject *>();
                        if (!drill)
                            continue;
                        if (mode == 2) {
                            drill->setProperty("remaining", 0);
                            drill->setProperty("placed", drill->property("truth"));
                            QMetaObject::invokeMethod(drill, "check");
                        } else if (mode == 3) {
                            drill->setProperty("picked", drill->property("quiz").value<QJSValue>().toVariant().toMap()["answer"]);
                            QMetaObject::invokeMethod(drill, "check");
                        } else if (mode == 4) {
                            for (int i = 0; i < 10; ++i)
                                QMetaObject::invokeMethod(drill, "advance");
                            const auto asked = drill->property("quiz").value<QJSValue>().toVariant().toMap()["questions"].toMap()["10"].toMap();
                            QMetaObject::invokeMethod(drill, "answer", Q_ARG(QVariant, asked["answer"]));
                        } else {
                            drill->findChild<QObject *>("stepsTyped")->setProperty("text", "a1a8");
                            QMetaObject::invokeMethod(drill, "check", Q_ARG(QVariant, false));
                        }
                        check(mind->property("score").toInt() == 1 && mind->property("asked").toInt() == 1,
                              "The right answer scores a point");
                    }
                }
                q.startDuel(0, "Ana", "Bob");
                const auto duel = [&q] { return q.puzzles()["rush"].toMap(); };
                check(duel()["active"].toBool() && duel()["duel"].toMap()["names"].toStringList().size() == 2,
                      "A duel starts with the first player");
                q.move("a1a2");
                check(QTest::qWaitFor([&] { return !duel()["active"].toBool(); }, 3000) &&
                          duel()["duel"].toMap()["turn"].toInt() == 1,
                      "The first turn ends and the second player is next");
                q.continueDuel();
                check(duel()["active"].toBool() &&
                          q.puzzles()["current"].toMap()["fen"] == seen["fen"],
                      "The second player gets the same puzzles");
                q.move("a1a2");
                check(QTest::qWaitFor([&] { return !duel()["active"].toBool(); }, 3000) &&
                          duel()["duel"].toMap()["scores"].toList().size() == 2,
                      "The duel ends after both turns");
                q.finishTraining();
                q.startEndgame("test", "7k/5Q2/6K1/8/8/8/8/8 w - - 0 1", true, "win", 10);
                q.move("f7g7");
                const auto result = q.endgameResults()["test"].toMap();
                check(result["tries"].toInt() == 1 && result["wins"].toInt() == 1 && result["best"].toInt() == 1,
                      "A won endgame keeps its record");
                // Variantes à deux, puis contre Fairy-Stockfish s'il est installé.
                const auto cell = [&q](const char *name) {
                    return q.variantGame()["cells"].toList()[(7 - (name[1] - '1')) * 8 + name[0] - 'a'].toString();
                };
                const auto playAll = [&q](std::initializer_list<const char *> moves) {
                    for (const auto *m : moves)
                        if (!q.variantMove(m))
                            return false;
                    return true;
                };
                q.startVariant("crazyhouse", true, 0, 1);
                check(playAll({"e2e4", "d7d5", "e4d5", "d8d5"}) && q.variantTargets(-1).size() == 33 &&
                          q.variantMove("P@e6") && cell("e6") == "wP" && !q.variantMove("P@e1"),
                      "A captured pawn is dropped back in crazyhouse");
                check(q.variantPgn().contains("[Variant \"Crazyhouse\"]") && q.variantPgn().contains("P@e6"),
                      "The crazyhouse game exports as PGN");
                q.variantTakeBack();
                check(cell("e6").isEmpty() && q.variantGame()["moves"].toList().size() == 4, "A drop is taken back");
                q.startVariant("atomic", true, 0, 1);
                check(playAll({"e2e4", "d7d5", "e4d5"}) && cell("d5").isEmpty() && cell("d7").isEmpty(),
                      "An atomic capture removes both pawns");
                q.startVariant("kingofthehill", true, 0, 1);
                check(playAll({"e2e4", "a7a6", "e1e2", "a6a5", "e2d3", "a5a4", "d3d4"}) &&
                          q.variantGame()["result"] == "1-0" && !q.variantMove("a4a3"),
                      "A king on the hill wins");
                if (const auto fairy = q.fairyPath(); !fairy.isEmpty()) {
                    q.startVariant("3check", true, 1, 1);
                    check(q.variantMove("e2e4") &&
                              QTest::qWaitFor([&] { return q.variantGame()["moves"].toList().size() == 2; }, 15000),
                          "Fairy-Stockfish answers in three-check");
                }
                q.stopVariant();
                // Un répertoire tiré de ses propres parties.
                q.addProfile("Moi");
                QFile mine(dir.path() + "/mine.pgn");
                check(mine.open(QIODevice::WriteOnly), "Own games written");
                for (int i = 0; i < 3; ++i)
                    mine.write(QString("[White \"Moi\"]\n[Black \"B%1\"]\n[Result \"1-0\"]\n\n1.e4 c5 2.Nf3 d6 1-0\n\n").arg(i).toUtf8());
                mine.close();
                q.importOtbFile(0, QUrl::fromLocalFile(mine.fileName()).toString());
                QTest::qWaitFor([&] { return !q.busy(); }, 10000);
                q.buildRepertoireFromGames(0, true, 4, 2);
                check(QTest::qWaitFor([&] {
                          for (const auto &r : q.repertoires())
                              if (r.toMap()["white"].toBool() && r.toMap()["positions"].toInt() >= 2)
                                  return true;
                          return false;
                      }, 10000),
                      "A repertoire is built from one's own games");
                {
                    QSignalSpy stats(&q, &Controller::statsReady);
                    q.requestStats(0);
                    q.requestStats(0, {{"side", -1}}); // pendant le premier calcul : seul ce filtre compte
                    q.requestStats(7);
                    check(QTest::qWaitFor([&] { return stats.size() == 2; }, 10000) &&
                              !stats[0][1].toMap()["ready"].toBool() && stats[1][0].toInt() == 0 &&
                              stats[1][1].toMap()["ready"].toBool() && !stats[1][1].toMap().contains("clock"),
                          "Statistics are measured in the background, for the last filter asked");
                }
                {
                    QSignalSpy style(&q, &Controller::styleReady);
                    q.requestStyle(0);
                    q.requestStyle(7); // profil inconnu : réponse immédiate
                    check(QTest::qWaitFor([&] { return style.size() == 2; }, 10000) &&
                              !style[0][1].toMap()["ready"].toBool() && style[1][0].toInt() == 0 &&
                              style[1][1].toMap()["games"].toInt() == 3,
                          "The playing style is measured in the background");
                }
                // En exercice, la suite prévue ne doit pas s'afficher : ce serait la réponse.
                q.newGame();
                q.move("e2e4");
                const bool shown = !q.repertoireExit().isEmpty();
                const auto mineId = [&] {
                    for (const auto &r : q.repertoires())
                        if (r.toMap()["white"].toBool())
                            return r.toMap()["id"].toLongLong();
                    return qint64(0);
                }();
                q.startRepertoireTraining(mineId, true);
                check(shown && q.state()["training"].toBool() && q.repertoireExit().isEmpty(),
                      "The repertoire hint stays silent during training");
                q.finishTraining();
                q.removeProfile(0); // les réglages sont partagés entre contrôleurs : on laisse la place nette
            }
            {
                // Tournoi de club : un suisse à cinq, deux rondes saisies, classement et PGN.
                check(!c.createClubTournament("Open", "swiss", 3, "A 2000\nB 1900\nA 1800").isEmpty(),
                      "A player entered twice is refused");
                check(c.createClubTournament("Open du club", "swiss", 3, "A 2000\nB 1900\nC 1800\nD 1700\nE") ==
                          QString(), "A Swiss tournament is created");
                auto club = c.clubTournaments().first().toMap();
                check(club["pairings"].toList().size() == 1 && club["pairings"].toList()[0].toList().size() == 3,
                      "Round 1 is paired at once, with a bye");
                check(!c.pairClubRound(0).isEmpty(), "The next round waits for every result");
                for (int round = 0; round < 2; ++round) {
                    const auto boards = c.clubTournaments().first().toMap()["pairings"].toList()[round].toList();
                    for (int b = 0; b < boards.size(); ++b)
                        c.setClubResult(0, round, b, 1);
                    if (round == 0)
                        check(c.pairClubRound(0).isEmpty(), "The next round is paired once results are in");
                }
                club = c.clubTournaments().first().toMap();
                const auto table = c.clubStandings(0);
                double total = 0;
                for (const auto &row : table)
                    total += row.toMap()["score"].toDouble();
                check(club["current"].toInt() == 2 && table.size() == 5 && total == 6,
                      "The standings count every point, the byes included");
                check(c.clubPgn(0).count("[Event \"Open du club\"]") == 4, "Played games export to PGN");
                const auto trf = c.clubTrf(0).split('\n');
                check(trf.value(0) == "012 Open du club" && trf.filter(QRegularExpression("^001 ")).size() == 5 &&
                          trf.filter(QRegularExpression("^001 ")).first().size() == 89 + 2 * 10 &&
                          trf.filter(QRegularExpression("^001 ")).first().mid(48, 4) == "2000",
                      "The tournament exports to FIDE TRF with fixed columns, one block per round");
                c.exportClubPdf(0, 1, QUrl::fromLocalFile(dir.path() + "/round.pdf").toString());
                QFile pdf(dir.path() + "/round.pdf");
                check(pdf.open(QIODevice::ReadOnly) && pdf.read(5) == "%PDF-", "A round prints to PDF");
                {
                    c.createClubTournament("Remise 50 %3", "swiss", 1, "Un %1 1800\nDeux %2 1700\nTrois 1600");
                    const int at = [&] {
                        const auto all = c.clubTournaments();
                        for (int i = 0; i < all.size(); ++i)
                            if (all[i].toMap()["name"] == "Remise 50 %3")
                                return i;
                        return -1;
                    }();
                    check(at >= 0, "A tournament name may hold a percent sign");
                    c.setClubResult(at, 0, 0, 1);
                    const auto pgn = c.clubPgn(at);
                    check(pgn.contains("[Event \"Remise 50 %3\"]") && pgn.contains("[Round \"1.1\"]") &&
                              pgn.contains("\"Un %1\"") && pgn.contains("\"Deux %2\"") &&
                              c.clubTrf(at).contains("Un %1 ") && c.clubTrf(at).contains("Deux %2 "),
                          "Names holding a percent sign export untouched");
                    c.removeClubTournament(at);
                }
                check(c.clubPlayerHistory("a").size() == 1 && c.clubPlayerHistory("a").first().toMap()["tournament"] == "Open du club",
                      "A member's card lists their club tournaments");
                c.removeClubTournament(0);
                {
                    // Ses tournois retenus, la ronde guettée, l'Elo national recopié, la fiche d'un tournoi.
                    c.keepTournament({{"id", "42"}, {"name", "Open"}, {"from", QDate(2027, 4, 2)}, {"to", QDate(2027, 4, 5)}, {"entry", 60}, {"travel", -5}});
                    c.keepTournament({{"id", "42"}, {"name", "Open d'avril"}, {"from", QDate(2027, 4, 2)}, {"to", QDate(2027, 4, 1)}, {"lodging", 90}, {"registered", true}});
                    c.keepTournament({{"name", "Sans date"}});
                    const auto kept = c.myTournaments();
                    check(kept.size() == 1 && kept[0].toMap()["name"] == "Open d'avril" && kept[0].toMap()["to"].toDate() == QDate(2027, 4, 2) &&
                              kept[0].toMap()["lodging"].toInt() == 90,
                          "A kept tournament replaces itself");
                    c.dropTournament("42");
                    check(c.myTournaments().isEmpty(), "A kept tournament can be dropped");
                    check(!c.watchPairings("https://example.org/tnr1.aspx?snr=2").isEmpty() && c.pairingWatch()["url"].toString().isEmpty(),
                          "Only chess-results sheets are watched");
                    const auto sheet = [&](const char *rows) {
                        QFile file(dir.path() + "/sheet.html");
                        check(file.open(QIODevice::WriteOnly) && file.write(QByteArray("<h2>Open</h2><table><tr><th>Rd.</th><th>Bo.</th><th>Name</th><th>Rtg</th><th>Res.</th></tr>") + rows) > 0, "A sheet to read");
                    };
                    sheet("<tr><td>3</td><td>4</td><td>Rival, Jean</td><td>1900</td><td><div class='FarbesT'></div></td><td></td></tr>");
                    qputenv("T64_PAIRINGS", QUrl::fromLocalFile(dir.path() + "/sheet.html").toEncoded());
                    QStringList told;
                    const auto heard = QObject::connect(&c, &Controller::roundPaired, [&](const QString &text) { told << text; });
                    check(c.watchPairings("https://chess-results.com/tnr1.aspx?lan=18&snr=2").isEmpty(), "A player's sheet is watched");
                    check(waitUntil([&] { return c.pairingWatch()["round"].toInt() == 3; }, 5000) && told.size() == 1 && told[0].contains("Rival, Jean (1900)") &&
                              c.nextRoundText().value(1).contains("Rival, Jean"),
                          "A new pairing becomes the next round");
                    c.stopWatchingPairings();
                    c.setPreference("nextRound", QVariantMap());
                    QObject::disconnect(heard);
                    qunsetenv("T64_PAIRINGS");
                    check(c.pairingWatch()["url"].toString().isEmpty(), "The watch stops");
                    {
                        QSettings profiles;
                        profiles.setValue("profiles", QVariantList{QVariantMap{{"name", "Moi"}}});
                        check(!c.pasteNationalHistory(0, "rien du tout").isEmpty() && c.pasteNationalHistory(0, "01/09/2026 1710\n01/10/2026 1735").isEmpty() &&
                                  c.profiles().first().toMap()["nationalHistory"].toList().size() == 2 && c.pasteNationalHistory(0, "").isEmpty() &&
                                  !c.profiles().first().toMap().contains("nationalHistory"),
                              "A pasted national history joins the profile, and leaves it");
                        profiles.remove("profiles");
                    }
                    c.exportTournamentSheet(0, {{"event", "Open <été>"}, {"start", "2027.04.02"}, {"end", "2027.04.05"}, {"score", 1.5}, {"games", 2}, {"wins", 1}, {"draws", 1}, {"performance", 1900},
                                                {"change", -3.2}, {"rounds", QVariantList{QVariantMap{{"round", "1"}, {"opponent", "A & B"}, {"points", .5}, {"id", 1}, {"white", true}, {"colored", true}}}}},
                                            QUrl::fromLocalFile(dir.path() + "/tournoi.pdf").toString());
                    check(waitUntil([&] { return QFileInfo(dir.path() + "/tournoi.pdf").size() > 2000; }, 5000), "A tournament prints on one page");
                }
                check(c.createClubTournament("Coupe", "knockout", 0, "A 2000\nB 1900\nC 1800\nD 1700\nE 1600").isEmpty() &&
                          c.clubTournaments().first().toMap()["rounds"].toInt() == 3,
                      "A cup has the rounds its field needs");
                for (int r = 0; r < 3; ++r) {
                    const auto boards = c.clubTournaments().first().toMap()["pairings"].toList()[r].toList();
                    for (int b = 0; b < boards.size(); ++b) {
                        c.setClubResult(0, r, b, .5); // refusé : il faut un qualifié
                        c.setClubResult(0, r, b, 1, b == 0);
                    }
                    if (r < 2)
                        check(c.pairClubRound(0).isEmpty(), "The winners go through");
                }
                check(c.clubTournaments().first().toMap()["finished"].toBool() && c.clubTrf(0).contains('+') && !c.clubRanking().isEmpty(),
                      "A forfeit shows in the FIDE file, and the club ladder is there");
                c.removeClubTournament(0);
                check(c.createClubTournament("Absents", "swiss", 2, "A 2000\nB 1900\nC 1800\nD 1700").isEmpty(), "A small Swiss");
                c.setClubResult(0, 0, 0, 1);
                c.setClubResult(0, 0, 1, 1);
                c.setClubAway(0, 0, "half");
                check(c.pairClubRound(0).isEmpty() && c.clubTrf(0).contains("0000 - H") &&
                          c.clubTournaments().first().toMap()["players"].toList()[0].toMap()["away"].toString().isEmpty(),
                      "A requested bye lasts one round");
                c.removeClubTournament(0);
                check(c.createClubTournament("Équipes", "robin", 0, "A 2000 ; Nord\nB ; Sud\nC ; Nord") == QString(),
                      "Players can be entered with their team");
                c.setClubResult(0, 0, 0, 1);
                const auto teams = c.clubTeams(0);
                check(teams.size() == 2 && teams[0].toMap()["players"].toInt() + teams[1].toMap()["players"].toInt() == 3,
                      "Teams are ranked on their players' points");
                {
                    // La saisie liée : une partie de la ronde, enregistrée, reporte son résultat.
                    Controller linked(dir.path() + "/club");
                    const auto board = linked.clubTournaments().first().toMap()["pairings"].toList()[0].toList();
                    int open = -1;
                    for (int b = 0; b < board.size(); ++b)
                        if (board[b].toMap()["black"].toInt() >= 0 && board[b].toMap()["result"].toDouble() < 0)
                            open = b;
                    if (open < 0) { // le seul échiquier joué a déjà son résultat : on l'efface
                        for (int b = 0; b < board.size(); ++b)
                            if (board[b].toMap()["black"].toInt() >= 0)
                                open = b;
                        linked.setClubResult(0, 0, open, -1);
                    }
                    linked.playClubGame(0, 0, open);
                    check(linked.state()["title"].toString().contains(
                              linked.clubTournaments().first().toMap()["players"].toList()[board[open].toMap()["white"].toInt()].toMap()["name"].toString()),
                          "A paired game starts with the tournament's headers");
                    linked.move("e2e4");
                    linked.setTags(QVariantMap{{"Result", "0-1"}});
                    linked.saveGame();
                    check(linked.clubTournaments().first().toMap()["pairings"].toList()[0].toList()[open].toMap()["result"].toDouble() == 0,
                          "Saving the game reports its result in the pairings");
                }
                c.removeClubTournament(0);
                check(c.clubTournaments().isEmpty(), "A tournament can be removed");
            }
            c.importText(
                "[Event \"x\"]\n\n1. e4 e5 *\n\n[Event \"y\"]\n\n1. d4 d5 *\n\n[Event \"z\"]\n\n1. c4 e5 *");
            wait.restart();
            while ((c.busy() || c.librarySearching()) && wait.elapsed() < 10000)
                QTest::qWait(10);
            const int jobs = c.analysisQueue()->jobs().size();
            c.searchLibrary("", "", false, false, false, {});
            wait.restart();
            while (c.librarySearching() && wait.elapsed() < 5000)
                QTest::qWait(10);
            // Le moteur de la machine est maintenant trouvé d'office : le cas « sans
            // moteur » se demande explicitement.
            c.setPreference("enginePath", "");
            QSignalSpy refused(&c, &Controller::message);
            c.enqueueLibrary(100, 2);
            check(refused.size() == 1 && refused.first().at(1).toBool() &&
                      c.analysisQueue()->jobs().size() == jobs,
                  "Batch analysis without an engine fails once, clearly");
            if (!qEnvironmentVariable("T64_STOCKFISH").isEmpty()) {
                c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
                c.enqueueLibrary(100, 2);
                wait.restart();
                while (c.analysisQueue()->jobs().size() < jobs + 2 && wait.elapsed() < 5000)
                    QTest::qWait(10);
                check(c.analysisQueue()->jobs().size() == jobs + 2,
                      "Library games are queued for analysis up to the limit");
                c.setPreference("nightGames", 3);
                const int night = c.runNightAnalysis();
                wait.restart();
                while (c.analysisQueue()->jobs().size() < jobs + 2 + night && wait.elapsed() < 5000)
                    QTest::qWait(10);
                const int second = c.runNightAnalysis();
                // Les trois parties de la bibliothèque du test : le second passage n'a rien de neuf.
                check(night == 3 && c.analysisQueue()->jobs().size() == jobs + 5 && second == 0,
                      "The night analysis queues the next new games, never the same twice");
                c.analysisQueue()->pauseAll();
                c.setPreference("enginePath", "");
            }
            c.newGame();
            c.move("e2e4");
            c.move("c7c5");
            c.findNovelty();
            check(c.state()["node"].toInt() == 2, "Novelty search jumps to the first unplayed move");
            {
                const auto words = c.describePosition(false);
                check(words.contains("e4") && words.contains("c5") && words.contains("e1") && words.count('.') >= 3,
                      "The position can be read out, piece by piece, with the side to move");
            }
            for (const auto &style : {QString("cburnett"), QString("merida"), QString("unicode")}) {
                // Refusée tant qu'un traitement court encore : les flèches de l'étude
                // précédente seraient alors effacées au lieu d'être tracées.
                check(QTest::qWaitFor([&] { return !c.busy(); }, 30000), "The library is idle again");
                c.newGame();
                c.setPreference("pieceStyle", style);
                c.toggleAnnotation("e2", "e4", "G");
                c.toggleAnnotation("d4", "d4", "R");
                const auto svgPath = dir.path() + "/diagram-" + style + ".svg";
                c.exportDiagram(svgPath);
                QFile svg(svgPath);
                check(svg.open(QIODevice::ReadOnly), "SVG diagram written");
                const auto bytes = svg.readAll();
                QXmlStreamReader xml(bytes);
                while (!xml.atEnd())
                    xml.readNext();
                check(!xml.hasError(), "SVG diagram is well-formed XML");
                check(style == "unicode" ? bytes.count("<text") >= 32
                                         : bytes.count("<svg") == 1 && bytes.count("<g transform") == 32,
                      "Every piece is in the SVG");
                check(bytes.contains("<polygon") && bytes.contains("<circle"), "Arrows and circles are kept");
                QImageReader reader(svgPath);
                const auto image = reader.read();
                check(!image.isNull() && image.width() == 832, "SVG diagram renders");
                if (!qEnvironmentVariable("T64_DIAGRAM_OUT").isEmpty())
                    image.save(qEnvironmentVariable("T64_DIAGRAM_OUT") + "/diagram-" + style + ".png");
            }
            c.setPreference("pieceStyle", "cburnett");
            Q_UNUSED(first);
            Q_UNUSED(twoRooks);
        }
        {
            // Online import: the download step is covered by online_tests; here the result
            // goes through the real controller, library, source registry and sync bookmark.
            // Nothing here may reach lichess.org or chess.com. The accounts below carry
            // plausible names, and a real reply landing between two checks imports games the
            // test never asked for: that is what makes this test come and go. Send every
            // request to a dead local port so each fetch fails at once and the only outcomes
            // are the ones the test emits itself.
            const auto realProxy = QNetworkProxy::applicationProxy();
            QNetworkProxy::setApplicationProxy(
                QNetworkProxy(QNetworkProxy::HttpProxy, QStringLiteral("127.0.0.1"), 1));
            const auto restoreProxy = qScopeGuard([&] { QNetworkProxy::setApplicationProxy(realProxy); });
            Controller c(dir.path() + "/online-import");
            auto *online = c.findChild<t64::OnlineGames *>();
            QSignalSpy messages(&c, &Controller::message);
            c.importOnline("lichess", "a/../b", 10);
            check(messages.size() == 1 && !online->busy(),
                  "Invalid online username is refused before any request");
            c.importOnline("lichess", "Simzy", 10);
            check(c.busy() && c.onlineFetching(), "Online fetch marks the application busy");
            online->cancel();
            QElapsedTimer wait;
            wait.start();
            while (c.onlineFetching() && wait.elapsed() < 5000)
                QTest::qWait(10);
            check(!c.busy(), "Canceled fetch releases the application");
            const auto file = dir.path() + "/online-import/downloads/online-lichess-simzy.pgn";
            QFile pgn(file);
            check(pgn.open(QIODevice::WriteOnly) &&
                      pgn.write("[Event \"Rated blitz\"]\n[White \"Simzy\"]\n[Black \"X\"]\n[Result "
                                "\"1-0\"]\n\n1. e4 e5 1-0\n\n"
                                "[Event \"Rated blitz\"]\n[White \"Y\"]\n[Black \"Simzy\"]\n[Result "
                                "\"0-1\"]\n\n1. d4 d5 0-1\n") > 0,
                  "Downloaded PGN fixture written");
            pgn.close();
            emit online->finished(file, 2);
            wait.restart();
            while ((c.busy() || c.librarySearching()) && wait.elapsed() < 10000)
                QTest::qWait(10);
            QSettings settings;
            check(c.games().size() == 2 && !QFile::exists(file) &&
                      settings.value("onlineSync/lichess/simzy").toLongLong() > 0,
                  "Online games reach the library, the temporary file is removed and the next sync is "
                  "incremental");
            bool tagged = false;
            for (const auto &value : c.sources())
                tagged |= value.toMap()["title"].toString() == "Lichess — simzy";
            check(tagged, "Online games are filed under their player source");
            // Saved accounts: sync queue, up-to-date bookkeeping, failures that do not block the queue.
            auto settle = [&] {
                QElapsedTimer w;
                w.start();
                while ((c.busy() || c.librarySearching()) && w.elapsed() < 10000)
                    QTest::qWait(10);
                QTest::qWait(20);
            };
            // Le jeton du livre Lichess : refusé s'il ne ressemble pas à un jeton (il partirait
            // dans un en-tête HTTP), gardé sinon, retiré par une chaîne vide.
            c.setLichessToken("lip_abc\r\nX-Evil: 1");
            check(!c.hasLichessToken(), "A malformed Lichess token is refused");
            c.setLichessToken("  lip_AbCdEf123456  ");
            check(c.hasLichessToken(), "A Lichess token is kept, trimmed");
            c.setLichessToken("");
            check(!c.hasLichessToken(), "An empty Lichess token removes it");
            messages.clear();
            c.addOnlineAccount("lichess", "../x");
            check(c.onlineAccounts().isEmpty() && messages.size() == 1, "Invalid account names are refused");
            c.addOnlineAccount("lichess", "Kim");
            check(c.onlineAccounts().size() == 1 && c.onlineAccounts()[0].toMap()["syncing"].toBool(),
                  "Adding an account syncs it at once");
            emit online->upToDate();
            settle();
            online->cancel();
            // Un jeton collé se lie à un compte Lichess existant ; l'interface apprend qu'il
            // est connecté, jamais le jeton lui-même.
            c.setAccountToken(0, "lip_KimToken123");
            check(c.onlineAccounts()[0].toMap()["connected"].toBool() &&
                      !c.onlineAccounts()[0].toMap().contains("token") && c.hasLichessToken(),
                  "A pasted token links to an existing account and never reaches the interface");
            {
                // Le journal de diagnostic dit l'essentiel et ne livre jamais un jeton.
                const auto report = c.diagnosticReport();
                check(report.contains("Version") && report.contains("lichess (connecté)") &&
                          !report.contains("lip_KimToken123"),
                      "The diagnostic log describes the setup without any token");
                emit c.message(QDir::homePath() + "/parties de Kim, kim@exemple.org", false);
                const auto told = c.problemReport(" La fenêtre se fige. ");
                check(told.startsWith("La fenêtre se fige.\n") && told.contains("Version") && !told.contains(QDir::homePath()) &&
                          !told.contains(QRegularExpression("\\bKim\\b", QRegularExpression::CaseInsensitiveOption)) && !told.contains("exemple.org"),
                      "The problem report names nobody");
                check(Controller::problemUrl(told.repeated(20)).toEncoded().size() < 8000, "Its address stays short enough for a browser");
            }
            c.setAccountToken(0, "");
            check(!c.onlineAccounts()[0].toMap()["connected"].toBool() && !c.hasLichessToken(),
                  "Disconnecting an account removes its token");
            {
                // Une partie où Kim (le compte enregistré) a les Noirs s'ouvre de son côté.
                c.importText("[White \"Ann\"]\n[Black \"Kim\"]\n\n1. e4 e5 *\n\n"
                             "[White \"kim\"]\n[Black \"Bob\"]\n\n1. d4 d5 *\n");
                settle();
                qint64 asBlack = 0, asWhite = 0;
                for (const auto &row : c.games()) {
                    if (row.toMap()["black"] == "Kim")
                        asBlack = row.toMap()["id"].toLongLong();
                    if (row.toMap()["white"] == "kim")
                        asWhite = row.toMap()["id"].toLongLong();
                }
                check(asBlack && asWhite, "Both games of the account are in the library");
                c.loadGame(asBlack);
                const bool flippedForBlack = c.state()["flipped"].toBool();
                c.loadGame(asWhite);
                check(flippedForBlack && !c.state()["flipped"].toBool(),
                      "An account's games open from its own side of the board");
                // La page affichée fondue en une étude : un onglet de plus, des variantes.
                const auto tabs = c.tabs().size();
                c.mergeShownGames();
                check(c.tabs().size() == tabs + 1 && c.state()["title"].toString().contains("Fusion"),
                      "The games shown merge into a new study");
            }
            settle();
            const auto kim = c.onlineAccounts()[0].toMap();
            check(kim["lastSync"].toLongLong() > 0 && !kim["syncing"].toBool(),
                  "An up-to-date account records its sync");
            c.addOnlineAccount("lichess", "kim");
            check(c.onlineAccounts().size() == 1, "The same account is not added twice");
            c.addOnlineAccount("chesscom", "Kim");
            online->cancel();
            settle();
            check(c.onlineAccounts().size() == 2 &&
                      c.onlineAccounts()[1].toMap()["lastSync"].toLongLong() == 0,
                  "A failed sync does not pretend to be up to date");
            // Demandée pendant un traitement (ici une vérification de la base), la
            // synchronisation attend, puis part seule quand la voie est libre.
            c.verifyDatabase();
            c.syncOnlineAccount(1);
            check(c.busy() && !c.onlineFetching(), "A sync asked during a task waits for it");
            // Hors ligne, la requête échoue vite : on retient qu'elle est partie, au lieu
            // d'espérer la voir en cours au moment d'un sondage (raté sous charge).
            bool fetched = false;
            const auto watch = QObject::connect(&c, &Controller::busyChanged, [&] { fetched |= c.onlineFetching(); });
            check(waitUntil([&] { return fetched || c.onlineFetching(); }, 10000),
                  "The waiting sync starts by itself once the task ends");
            QObject::disconnect(watch);
            online->cancel();
            settle();
            c.syncAllAccounts();
            for (int i = 0; i < 2; ++i) {
                waitUntil([&] { return c.onlineFetching(); }, 3000);
                online->cancel();
                settle();
            }
            check(!c.busy() && !c.onlineAccounts()[0].toMap()["syncing"].toBool() &&
                      !c.onlineAccounts()[1].toMap()["syncing"].toBool(),
                  "Sync all goes through every account even when one fails");
            c.removeOnlineAccount(1);
            c.removeOnlineAccount(0);
            // Deux parties des comptes, deux de l'essai d'orientation plus haut.
            check(c.onlineAccounts().isEmpty() && c.games().size() == 4,
                  "Removing accounts keeps their games");
            // Profils : un utilisateur rassemble ses comptes sous un seul nom. Le
            // rattachement se fait par nom, donc renommer et retirer doivent suivre.
            messages.clear();
            c.addProfile("  Sïmzy  ");
            check(c.profiles().size() == 1 && c.profiles()[0].toMap()["name"] == "Sïmzy",
                  "A profile is created with its name tidied up");
            // La comparaison ignore la casse, pas les diacritiques : « sïmzy » est le
            // même nom, « Simzy » en est un autre, et c'est voulu — un accent distingue
            // deux prénoms réels aussi sûrement qu'une lettre différente.
            c.addProfile("sïmzy");
            check(c.profiles().size() == 1 && messages.size() == 1,
                  "The same name in another case is not added twice");
            c.addProfile("Simzy");
            check(c.profiles().size() == 2, "A different spelling is a different profile");
            c.removeProfile(1);
            c.addProfile("");
            check(c.profiles().size() == 1 && messages.size() == 2, "A nameless profile is refused");
            // Objectifs : gardés dans le profil, suivis sur huit semaines, retirés à zéro.
            c.setProfileGoal(0, "blunders", 1.5);
            {
                QSignalSpy measured(&c, &Controller::goalsReady);
                c.requestGoals();
                measured.wait(10000);
                const auto report = measured.value(0).value(0).toList();
                const auto goal = report.value(0).toMap()["goals"].toList().value(0).toMap();
                check(report.size() == 1 && goal["metric"] == "blunders" && goal["target"].toDouble() == 1.5 &&
                          goal["lower"].toBool() && goal["values"].toList().size() == 8,
                      "A weekly goal is kept in the profile and followed over eight weeks");
            }
            c.setProfileGoal(0, "inconnu", 3);
            c.setProfileGoal(0, "blunders", 0);
            QSignalSpy emptied(&c, &Controller::goalsReady);
            c.requestGoals();
            check((!emptied.isEmpty() || emptied.wait(10000)) && emptied.last()[0].toList().isEmpty() && messages.size() == 3, "An unknown goal is refused, a zero target removes one");
            // Étude Lichess : sans jeton, rien ne part ; au-delà de 63 chapitres, une seconde étude.
            c.sendToLichessStudy("unlisted");
            check(messages.size() == 4, "Sending to Lichess without a token is refused");
            {
                const auto batches = Controller::lichessStudyBatches(QStringList(70, "1. e4 *"));
                check(batches.size() == 2 && batches[0].count("e4") == 63 && batches[1].count("e4") == 7,
                      "A study is split every 63 chapters");
            }
            // Voix : la phrase entendue joue le coup ; une phrase floue ne joue rien ; la
            // première écoute demande le téléchargement.
            {
                c.newGame();
                const auto before = messages.size();
                c.playSpoken("e4");
                check(c.state()["fen"].toString().startsWith("rnbqkbnr/pppppppp/8/8/4P3/"), "A spoken move is played");
                c.playSpoken("dame z9");
                check(messages.size() == before + 1 && c.state()["fen"].toString().contains("/4P3/"),
                      "A phrase that names no move plays nothing");
                QSignalSpy asked(&c, &Controller::voiceDownloadNeeded);
                c.toggleVoiceInput();
                check(asked.size() == 1 || c.voice()->state() == "unsupported", "Voice input asks for its download first");
                messages.clear();
            }
            c.addOnlineAccount("lichess", "Kim");
            online->cancel();
            settle();
            c.setAccountProfile(0, "Sïmzy");
            check(c.profiles()[0].toMap()["accounts"].toList().size() == 1 &&
                      c.onlineAccounts()[0].toMap()["profile"] == "Sïmzy",
                  "An account joins a profile");
            c.renameProfile(0, "Simon");
            check(c.profiles()[0].toMap()["accounts"].toList().size() == 1 &&
                      c.onlineAccounts()[0].toMap()["profile"] == "Simon",
                  "Renaming a profile keeps its accounts attached");
            // Autant de comptes qu'on veut pour un profil : un compte connu est rattaché,
            // un nouveau est créé ; le même pseudo n'est pas compté deux fois.
            c.addProfileAccount(0, "chesscom", "Kim_cc");
            online->cancel();
            settle();
            c.addProfileAccount(0, "chesscom", "Kim_blitz");
            online->cancel();
            settle();
            c.addProfileAccount(0, "lichess", "kim");
            check(c.profiles()[0].toMap()["accounts"].toList().size() == 3 && c.onlineAccounts().size() == 3,
                  "A profile gathers as many online accounts as wanted, without duplicates");
            c.setAccountProfile(2, "");
            check(c.profiles()[0].toMap()["accounts"].toList().size() == 2,
                  "An account can be detached from a profile");
            c.setAccountProfile(2, "Simon");
            // Analyser un profil qui n'existe pas doit le dire une fois, clairement,
            // plutôt que de parcourir la base pour ne rien trouver.
            const int before = messages.size();
            c.reviewProfile(42, 18);
            check(messages.size() == before + 1, "Reviewing an unknown profile reports exactly one error");
            c.setFideDetails(0, "1503014", "Nom, Prénom", 2100, 0, 1950);
            const auto fide = c.profiles()[0].toMap();
            // Titre et fédération se saisissent à la main : télécharger la liste mensuelle
            // pour le seul titre coûterait des dizaines de mégaoctets.
            c.setFideDetails(0, "1503014", "Nom, Prénom", 2100, 0, 1950, "gm", "fra");
            const auto titled = c.profiles()[0].toMap();
            check(titled["fideTitle"] == "GM" && titled["fideCountry"] == "FRA",
                  "A typed title and federation are kept, in upper case");
            c.setFideDetails(0, "1503014", "Nom, Prénom", 2100, 0, 1950);
            check(c.profiles()[0].toMap()["fideTitle"].toString().isEmpty(),
                  "Leaving the title empty clears it rather than keeping a stale one");
            check(fide["fideId"] == "1503014" && fide["fideStandard"].toInt() == 2100 &&
                      !fide["fideRapid"].isValid() && fide["fideBlitz"].toInt() == 1950,
                  "FIDE details are kept, and an unrated speed stays empty rather than zero");
            {
                // Le portrait est recopié réduit dans le dossier de données : le profil
                // ne doit pas dépendre d'un fichier que l'on peut déplacer ou effacer.
                QTemporaryDir pictures;
                const auto original = pictures.filePath("moi.png");
                check(QImage(900, 600, QImage::Format_RGB32).save(original, "PNG"),
                      "Write a portrait to choose");
                c.setProfilePhoto(0, QUrl::fromLocalFile(original).toString());
                const auto stored = c.profiles()[0].toMap()["photo"].toString();
                check(QFileInfo(stored).isFile() && stored != original,
                      "The portrait is copied into the data folder, not merely pointed at");
                const QImage thumbnail(stored);
                check(thumbnail.width() == 256 && thumbnail.height() > 0 &&
                          thumbnail.height() < thumbnail.width(),
                      "The copy is scaled down and keeps its proportions");
                c.setProfilePhoto(0, QUrl::fromLocalFile(original).toString());
                const auto replaced = c.profiles()[0].toMap()["photo"].toString();
                check(replaced != stored && !QFileInfo::exists(stored),
                      "Choosing again replaces the copy instead of piling them up");
                QSignalSpy refused(&c, &Controller::message);
                const auto broken = pictures.filePath("cassee.png");
                QFile junk(broken);
                check(junk.open(QIODevice::WriteOnly) && junk.write("pas une image") > 0,
                      "Write a file that is not an image");
                junk.close();
                c.setProfilePhoto(0, QUrl::fromLocalFile(broken).toString());
                check(refused.count() == 1 && refused.first().at(1).toBool() &&
                          c.profiles()[0].toMap()["photo"] == replaced,
                      "An unreadable file is refused and leaves the portrait in place");
                c.setProfilePhoto(0, "");
                check(!c.profiles()[0].toMap().contains("photo") && !QFileInfo::exists(replaced),
                      "Clearing the portrait removes both the setting and the copy");
            }
            // Une cadence cherchée sans y trouver le joueur garde son chiffre, marqué
            // douteux ; une cadence non demandée n'apprend rien et reste intacte.
            c.setFideDetails(0, "1503014", "Nom, Prénom", 2100, 1800, 1950);
            c.applyFideRatings(0, {"standard", "rapid"},
                               {{"found", true}, {"name", "Nom Officiel"}, {"standard", 2150}});
            const auto marked = c.profiles()[0].toMap();
            check(marked["fideStandard"].toInt() == 2150 && !marked["fideStandardStale"].toBool(),
                  "A confirmed rating is updated and trusted");
            check(marked["fideRapid"].toInt() == 1800 && marked["fideRapidStale"].toBool(),
                  "A rating the list no longer confirms is kept and flagged");
            check(marked["fideBlitz"].toInt() == 1950 && !marked["fideBlitzStale"].toBool(),
                  "A speed that was never asked for stays untouched");
            check(marked["fideName"] == "Nom Officiel", "The published name replaces the typed one");
            c.setFideDetails(0, "1503014", "Nom, Prénom", 2100, 1800, 1950);
            check(!c.profiles()[0].toMap()["fideRapidStale"].toBool(),
                  "Typing a rating by hand clears the doubt");
            messages.clear();
            c.setFideDetails(0, "12a", {}, 0, 0, 0);
            check(c.profiles()[0].toMap()["fideId"] == "1503014" && messages.size() == 1,
                  "A FIDE identifier that is not a number is refused");
            c.removeProfile(0);
            const auto left = c.onlineAccounts();
            check(c.profiles().isEmpty() && left.size() == 3 &&
                      std::ranges::all_of(
                          left, [](const QVariant &a) { return a.toMap()["profile"].toString().isEmpty(); }),
                  "Removing a profile detaches its accounts without deleting them");
            c.removeOnlineAccount(0);
        }
        {
            Controller c(dir.path() + "/integrity-ui");
            c.move("e2e4");
            const auto original = c.state();
            QSignalSpy messages(&c, &Controller::message);
            {
                PoolGate gate;
                c.verifyDatabase();
                check(c.busy() && c.taskStatus().contains("Vérification"),
                      "Integrity check returns immediately with a visible verification status");
                bool eventHandled = false;
                QTimer::singleShot(0, &c, [&] { eventHandled = true; });
                QTest::qWait(20);
                check(eventHandled && c.busy(), "GUI events run while verification is pending");
                c.verifyDatabase();
                check(c.busy() && messages.last()[1].toBool(), "Overlapping maintenance is rejected");
                c.cancelTask();
                gate.open();
            }
            QElapsedTimer wait;
            wait.start();
            while (c.busy() && wait.elapsed() < 5000)
                QTest::qWait(5);
            // Le message dépend de la langue depuis qu'il passe par la traduction.
            check(!c.busy() && messages.last()[0].toString() == c.uiText("Vérification interrompue.") &&
                      !messages.last()[1].toBool(),
                  "Canceled verification finishes without claiming integrity success");
            check(c.state()["fen"] == original["fen"] && c.state()["dirty"] == original["dirty"],
                  "Read-only maintenance preserves the unsaved study");
            c.verifyDatabase();
            wait.restart();
            while (c.busy() && wait.elapsed() < 5000)
                QTest::qWait(5);
            check(!c.busy() && messages.last()[0].toString() == c.uiText("Vérification SQLite : ") + "ok" &&
                      !messages.last()[1].toBool(),
                  "A new verification succeeds after cancellation");
            messages.clear();
            bool restarted = false;
            const auto restart = QObject::connect(&c, &Controller::busyChanged, &c, [&] {
                if (!c.busy() && !restarted) {
                    restarted = true;
                    c.verifyDatabase();
                }
            });
            {
                PoolGate gate;
                c.verifyDatabase();
                c.cancelTask();
                gate.open();
            }
            wait.restart();
            while (c.busy() && wait.elapsed() < 5000)
                QTest::qWait(5);
            QObject::disconnect(restart);
            check(restarted && !c.busy() && messages.size() == 2 &&
                      messages[0][0].toString() == c.uiText("Vérification interrompue.") &&
                      messages[1][0].toString() == c.uiText("Vérification SQLite : ") + "ok",
                  "Reentrant restart retains the distinct results of both verifications");
        }
        {
            // Synchronisation par un dossier partagé : un appareil dépose, l'autre reçoit.
            // Les réglages partagés par les contrôleurs du test sont remis en l'état après.
            QVariantMap saved;
            for (const auto *key : {"profiles", "pieceStyle", "onlineAccounts", "layouts"})
                saved[key] = QSettings().value(key);
            const auto restore = qScopeGuard([&] {
                QSettings settings;
                for (auto it = saved.cbegin(); it != saved.cend(); ++it)
                    it.value().isValid() ? settings.setValue(it.key(), it.value())
                                         : settings.remove(it.key());
                for (const auto *key : {"sync/folder", "sync/passphrase", "sync/atStartup",
                                        "sync/lastApplied", "sync/last", "sync/device"})
                    settings.remove(key);
            });
            const auto shared = dir.path() + "/shared";
            QDir().mkpath(shared);
            const auto settle = [](Controller &c) {
                QElapsedTimer wait;
                wait.start();
                QTest::qWait(20);
                while ((c.busy() || c.syncState()["running"].toBool()) && wait.elapsed() < 20000)
                    QTest::qWait(10);
            };
            {
                Controller first(dir.path() + "/device-a");
                QFile study(dir.path() + "/finales.pgn");
                check(study.open(QIODevice::WriteOnly) &&
                          study.write("[Event \"Finales / Tours\"]\n\n1.e4 {la règle} *\n") > 0,
                      "Study fixture written");
                study.close();
                first.importLabeled(QUrl::fromLocalFile(study.fileName()).toString(), "Finales", true);
                settle(first);
                first.setPreference("pieceStyle", "merida");
                first.addProfile("Moi");
                QDir().mkpath(dir.path() + "/device-a/annotations");
                QFile notes(dir.path() + "/device-a/annotations/" + QString(40, 'a') + ".json");
                check(notes.open(QIODevice::WriteOnly) && notes.write("{\"version\":1,\"annotations\":[]}") > 0, "An annotated book");
                notes.close();
                first.configureSync(QUrl::fromLocalFile(shared).toString(), "court", false);
                check(!first.syncState()["ready"].toBool(), "A short passphrase is refused");
                first.configureSync(QUrl::fromLocalFile(shared).toString(), "phrase secrète", false);
                first.syncNow();
                settle(first);
                check(QFile::exists(shared + "/trait64-sync.t64z") &&
                          !first.syncState()["status"].toString().isEmpty(),
                      "A device leaves an encrypted bundle in the shared folder");
                QFile bundle(shared + "/trait64-sync.t64z");
                check(bundle.open(QIODevice::ReadOnly) && !bundle.readAll().contains("Finales / Tours"),
                      "The bundle is unreadable without the passphrase");
            }
            // Les contrôleurs d'un test partagent leurs réglages : chaque « appareil » reçoit
            // ici son propre identifiant, comme sur deux machines.
            QSettings().remove("sync/device");
            {
                Controller second(dir.path() + "/device-b");
                second.configureSync(QUrl::fromLocalFile(shared).toString(), "phrase secrète", false);
                second.syncNow();
                settle(second);
                bool received = false;
                for (const auto &row : second.studyCollections())
                    received = received || row.toMap()["title"] == "Finales";
                bool profile = false;
                for (const auto &row : second.profiles())
                    profile = profile || row.toMap()["name"] == "Moi";
                check(received, "The other device receives the studies");
                const auto book = QString(40, 'a') + ".json";
                const auto carried = t64::Annotations::collect(dir.path() + "/device-b");
                check(carried.contains(book) && t64::Annotations::merge(dir.path() + "/device-a", carried) == 0,
                      "And the annotations of the books, which do not travel back unchanged");
                check(t64::Annotations::merge(dir.path() + "/device-b", {{"../../evil.json", carried[book]}}) == 0 &&
                          !QFile::exists(dir.path() + "/evil.json"),
                      "A bundle writes nowhere else");
                QMap<QString, QByteArray> files;
                check(t64::readSyncBundle(shared + "/trait64-sync.t64z", "phrase secrète", &files).isEmpty(),
                      "The bundle opens with the passphrase");
                const auto settings = QJsonDocument::fromJson(files.value("settings.json")).object();
                check(settings["pieceStyle"] == "merida" && settings["profiles"].toArray().size() >= 1 &&
                          files.value("studies.json").contains("Finales"),
                      "Settings, profiles and studies travel in the bundle");
            }
            QSettings().remove("sync/device");
            {
                Controller third(dir.path() + "/device-c");
                QSignalSpy messages(&third, &Controller::message);
                third.configureSync(QUrl::fromLocalFile(shared).toString(), "mauvaise phrase", false);
                third.syncNow();
                settle(third);
                check(!messages.isEmpty() && messages.last()[1].toBool() &&
                          third.studyCollections().isEmpty(),
                      "A wrong passphrase is refused and leaves the bundle alone");
            }
        }
        {
            // Préparer un joueur depuis la bibliothèque : base à son nom, arbre, ligne, PDF.
            Controller c(dir.path() + "/opponent");
            QString pgn;
            for (int i = 0; i < 6; ++i)
                pgn += QString("[White \"Rival, Jean\"]\n[Black \"X%1\"]\n[Result \"0-1\"]\n[ECO \"C50\"]\n\n"
                               "1.e4 e5 2.Nf3 Nc6 3.Bc4 0-1\n\n")
                           .arg(i);
            pgn += "[White \"Y\"]\n[Black \"Jean Rival\"]\n[Result \"1-0\"]\n\n1.d4 d5 1-0\n\n";
            c.importText(pgn);
            QElapsedTimer wait;
            wait.start();
            while (c.busy() && wait.elapsed() < 10000)
                QTest::qWait(10);
            c.prepareOpponent("library", "Rival, Jean");
            const auto info = c.opponent();
            check(info["status"] == "ready" && info["games"].toInt() == 7 &&
                      info["whiteGames"].toInt() == 6 && info["source"].toLongLong() > 0,
                  "Preparing a library player gathers every spelling into a preparation base");
            const auto tree = c.opponentTree(true, {"e2e4"});
            check(!tree["hisTurn"].toBool() && tree["moves"].toList().first().toMap()["san"] == "e5",
                  "The opponent tree follows a line");
            check(c.opponentWeaknesses().size() == 1, "His weak opening is listed");
            {
                c.planOpponent(false, {});
                check(QTest::qWaitFor([&] { return c.opponentPlan().contains("scenarios"); }, 10000), "The plan against him arrives");
                const auto first = c.opponentPlan()["scenarios"].toList().value(0).toMap();
                check(first["line"].toString().startsWith("1.e4 e5 2.") && first["path"].toStringList().value(0) == "e2e4" && !first["fen"].toString().isEmpty(),
                      "Its first scenario can be read and opened");
                c.keepPlan(false, first["path"].toStringList(), first["line"].toString());
                c.setOpponentNotes("Joue vite");
                check(c.planOutcome()["waiting"].toBool(), "A kept plan waits for the game");
                c.joinOpponentAccount("library", "X1");
                check(c.opponent()["name"] == "Rival, Jean" && c.opponent()["names"].toStringList().contains("X1") &&
                          c.opponent()["notes"] == "Joue vite" && c.opponent()["accounts"].toList().size() == 1,
                      "Another account joins his file");
                c.dropOpponentAccount(0);
                check(!c.opponent()["names"].toStringList().contains("X1") && c.opponent()["status"] == "ready", "And leaves it");
            }
            c.openLine({"e2e4", "e7e5"});
            check(c.state()["node"].toInt() == 2, "A line of his tree opens on the board");
            {
                // Jouer contre lui : tant que la partie suit les siennes, ses coups à lui.
                c.setPreference("playStyle", "human");
                c.setPreference("playPersona", "Jean Rival");
                // Les tests précédents laissent des onglets ouverts : au seizième, « Nouvelle
                // partie » est refusée et la ligne précédente resterait sur l'échiquier.
                // Fermer une étude attend la fin du traitement en cours (la base de préparation).
                QTest::qWaitFor([&] { return !c.busy(); }, 30000);
                for (int i = int(c.tabs().size()) - 1; i >= 0; --i)
                    if (i != c.state()["activeTab"].toInt())
                        c.closeTab(i);
                // « Nouvelle partie » est refusée tant qu'un traitement court encore : on insiste
                // jusqu'à l'échiquier vide, sinon le moteur continuerait la ligne précédente.
                check(QTest::qWaitFor([&] {
                          if (c.state()["node"].toInt() != 0 && !c.busy())
                              c.newGame();
                          return c.state()["node"].toInt() == 0;
                      }, 30000),
                      "A new game starts from the initial position");
                c.playComputer(false);
                const bool opened = QTest::qWaitFor([&] { return c.state()["node"].toInt() == 1; }, 15000) &&
                                    c.state()["fen"].toString().startsWith("rnbqkbnr/pppppppp/8/8/4P3/");
                if (!opened) // l'échec est rare : on garde de quoi le comprendre
                    std::cerr << "persona: node " << c.state()["node"].toInt() << ", tabs " << c.tabs().size()
                              << ", fen " << c.state()["fen"].toString().toStdString() << '\n';
                check(opened, "The imitated player opens with his own first move");
                c.move("e7e5");
                check(QTest::qWaitFor([&] { return c.state()["node"].toInt() == 3; }, 5000) &&
                          c.state()["fen"].toString().contains("5N2"),
                      "He keeps following his games");
                c.stopPlaying();
                c.setPreference("playStyle", "engine");
                c.setPreference("playPersona", "");
                // Une ouverture choisie par son nom : la partie part du bout de la ligne.
                const auto choices = c.openingChoices("french advance");
                check(!choices.isEmpty() && choices.first().toMap()["name"].toString().contains("Advance") &&
                          c.openingChoices("c02").size() > 1 && c.openingChoices("zzz").isEmpty(),
                      "Openings are found by name or code");
                const auto line = choices.first().toMap();
                check(c.openOpening(line["eco"].toString(), line["name"].toString(), line["moves"].toString()) &&
                          c.state()["fen"].toString().startsWith("rnbqkbnr/ppp2ppp/4p3/3pP3/3P4/"),
                      "The board stands at the end of the chosen line");
            }
            {
                // Le sparring : lancé depuis la préparation, sans réglage à toucher.
                const auto plan = c.sparPlan();
                check(plan["name"] == "Rival, Jean" && plan["elo"].toInt() == 0 &&
                          plan["engineName"] == "Maia-3",
                      "The sparring plan names him, and Maia plays when his rating is unknown");
                c.sparOpponent(false, 0, 0);
                check(QTest::qWaitFor([&] { return c.state()["node"].toInt() == 1; }, 5000) &&
                          c.state()["fen"].toString().startsWith("rnbqkbnr/pppppppp/8/8/4P3/") &&
                          c.state()["tags"].toMap()["White"] == "Rival, Jean",
                      "In sparring he opens with his own move and sits at the board");
                c.move("e7e5");
                check(QTest::qWaitFor([&] { return c.state()["node"].toInt() == 3; }, 5000) &&
                          c.state()["fen"].toString().contains("5N2"),
                      "In sparring he follows his games");
                c.stopPlaying();
                check(c.preferences()["playStyle"] == "engine" && c.preferences()["playElo"].toInt() == 0,
                      "Sparring leaves the play settings untouched");
            }
            // Base de référence : un fichier importé rejoint sa base, sans doublon.
            QFile reference(dir.path() + "/elite.pgn");
            check(reference.open(QIODevice::WriteOnly) &&
                      reference.write("[White \"E1\"]\n[Black \"E2\"]\n[Result \"1-0\"]\n\n1.c4 1-0\n\n") > 0,
                  "Elite fixture written");
            reference.close();
            c.importReferenceFile(reference.fileName(), "elite");
            wait.restart();
            while (c.busy() && wait.elapsed() < 10000)
                QTest::qWait(10);
            bool elite = false;
            for (const auto &row : c.sources())
                elite =
                    elite || (row.toMap()["slug"] == "reference:elite" && row.toMap()["games"].toInt() == 1);
            check(elite && c.reference()["last"].toLongLong() > 0,
                  "A reference file joins its reference base");
            const auto pdf = dir.path() + "/opponent.pdf";
            c.exportOpponentPdf(pdf);
            QFile out(pdf);
            check(out.open(QIODevice::ReadOnly) && out.read(5) == "%PDF-",
                  "The preparation file is saved as a PDF");
        }
        {
            // Panneau « Parties » : les parties passées par la position, les mieux classées
            // d'abord, et l'ouverture sur le coup où la position est atteinte.
            Controller c(dir.path() + "/position-games");
            c.importText("[White \"Fort\"]\n[Black \"Fort\"]\n[WhiteElo \"2700\"]\n[BlackElo "
                         "\"2700\"]\n[Result \"1-0\"]\n\n"
                         "1.d4 d5 2.e4 1-0\n\n"
                         "[White \"Club\"]\n[Black \"Club\"]\n[WhiteElo \"1500\"]\n[BlackElo "
                         "\"1500\"]\n[Result \"0-1\"]\n\n"
                         "1.d4 d5 2.c4 0-1\n\n"
                         "[White \"Autre\"]\n[Black \"Autre\"]\n[Result \"1/2-1/2\"]\n\n1.e4 e5 1/2-1/2\n\n");
            QElapsedTimer wait;
            wait.start();
            while (c.busy() && wait.elapsed() < 10000)
                QTest::qWait(10);
            c.move("d2d4");
            c.move("d7d5");
            const auto fen = c.state()["fen"].toString();
            c.requestPositionGames();
            wait.restart();
            while ((c.positionGames()["running"].toBool() || c.positionGames()["fen"] != fen) &&
                   wait.elapsed() < 10000)
                QTest::qWait(10);
            const auto rows = c.positionGames()["games"].toList();
            check(rows.size() == 2 && rows.first().toMap()["white"] == "Fort",
                  "The games panel lists the games through the position, strongest first");
            c.loadGameAt(rows.first().toMap()["id"].toLongLong(), fen);
            check(c.state()["node"].toInt() == 2 && c.state()["fen"] == fen,
                  "A game opens on the move where it reaches the position");
        }
        {
            // Fusion des doublons puis réparation, de bout en bout.
            Controller c(dir.path() + "/maintenance");
            QSignalSpy messages(&c, &Controller::message);
            const auto twice =
                QString("[White \"A\"]\n[Black \"B\"]\n[Result \"1-0\"]\n\n1.e4 {note} e5 1-0\n\n"
                        "[White \"A\"]\n[Black \"B\"]\n[Result \"1-0\"]\n[Event \"Club\"]\n\n"
                        "1.e4 e5 1-0\n\n");
            c.importText(twice);
            QElapsedTimer wait;
            const auto settle = [&] {
                wait.start();
                while ((c.busy() || c.analysisQueue()->state()["running"].toBool()) && wait.elapsed() < 60000)
                    QTest::qWait(5);
            };
            settle();
            // Sur une machine chargée, un traitement de fond peut repartir juste après settle() :
            // la fusion est alors refusée (« Attendez… »). On la relance jusqu'à ce qu'elle parte.
            const auto refused = [&] { return !messages.isEmpty() && messages.last()[1].toBool(); };
            for (int attempt = 0; attempt < 20; ++attempt) {
                messages.clear();
                c.mergeDuplicates();
                if (!refused())
                    break;
                // Un refus vient d'une tâche encore en cours : on attend qu'elle finisse,
                // et l'essai suivant dira s'il a réussi.
                (void)QTest::qWaitFor([&] { return !c.busy(); }, 5000);
                QTest::qWait(100);
            }
            const bool merged =
                QTest::qWaitFor([&] { return !c.busy() && c.stats()["games"].toInt() == 1; }, 60000);
            if (!merged && !messages.isEmpty())
                qWarning() << "Dernier message :" << messages.last()[0].toString();
            check(merged, "Merging duplicates leaves one game");
            c.repairDatabase();
            settle();
            check(!messages.isEmpty() && !messages.last()[1].toBool() && c.stats()["games"].toInt() == 1 &&
                      QDir(dir.path() + "/maintenance/backups")
                              .entryList({"before-repair-*"}, QDir::Dirs)
                              .size() == 1,
                  "Repair swaps in a sound copy and keeps the original among the backups");
        }
        {
            Controller closing(dir.path() + "/integrity-close");
            closing.verifyDatabase(); // Destructor cancels and joins the worker before releasing state.
        }
        {
            // Hors des tests, une fenêtre secondaire n'existe qu'à sa première ouverture, et
            // s'ouvre alors centrée, sans avertissement QML.
            Controller c(dir.path() + "/lazy");
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            engine.setInitialProperties({{"preloadDialogs", false}});
            QSignalSpy warnings(&engine, &QQmlEngine::warnings);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(1200, 800);
            check(!window->findChild<QObject *>("reviewDialog") && !window->findChild<QObject *>("guideDialog"),
                  "Secondary windows are not built at startup");
            QQmlExpression open(qmlContext(window), window, "reviewDialog.open(); reviewDialog.shown");
            check(open.evaluate().toBool(), "A lazy dialog opens on first use");
            QTest::qWait(300);
            auto *review = window->findChild<QObject *>("reviewDialog");
            const double x = review ? review->property("x").toDouble() : -1,
                         w = review ? review->property("width").toDouble() : 0;
            check(review && std::abs(x + w / 2 - 600) < 20, "A lazy dialog opens centred in the window");
            QQmlExpression play(qmlContext(window), window, "reviewDialog.close(); playDialog.open(); playDialog.shown");
            check(play.evaluate().toBool(), "An inline lazy dialog opens on first use");
            QTest::qWait(200);
            QQmlExpression closePlay(qmlContext(window), window, "playDialog.close(); playDialog.shown");
            check(!closePlay.evaluate().toBool() || QTest::qWaitFor([&] {
                      return !QQmlExpression(qmlContext(window), window, "playDialog.shown").evaluate().toBool();
                  }), "An inline lazy dialog closes");
            // La langue change fenêtre fermée : rouverte, aucun bouton ne garde l'ancienne largeur.
            const auto homework = [&](const char *script) { return QQmlExpression(qmlContext(window), window, script).evaluate().toBool(); };
            homework("homeworkDialog.open()");
            QTest::qWait(200);
            homework("homeworkDialog.close()");
            check(QTest::qWaitFor([&] { return !homework("homeworkDialog.shown"); }), "The homework window closes");
            c.setPreference("language", "cs");
            QTest::qWait(50);
            homework("homeworkDialog.open()");
            QTest::qWait(200);
            bool whole = false;
            for (auto *item : window->findChild<QObject *>("homeworkDialog")->findChildren<QQuickItem *>())
                if (item->inherits("QQuickButton") && item->property("text") == c.uiText("Ouvrir un devoir…"))
                    whole = item->width() >= item->implicitWidth();
            check(whole, "A window reopened in another language fits its new words");
            check(warnings.isEmpty(), "Lazy dialogs load without QML warnings");
        }
        QString expectedFen;
        qint64 savedId = 0;
        {
            Controller c(dir.path());
            QSignalSpy errors(&c, &Controller::message);
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            QSignalSpy warnings(&engine, &QQmlEngine::warnings);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            check(!engine.rootObjects().empty(), "QML failed to load");
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(1440, 940);
            window->setProperty("page", 2);
            QTest::qWait(100);
            auto *board = window->findChild<QQuickItem *>("chessboard");
            check(board && board->width() > 300, "Board geometry");
            auto center = [&](int col, int row) {
                return board
                    ->mapToScene(QPointF((col + 0.5) * board->width() / 8, (row + 0.5) * board->width() / 8))
                    .toPoint();
            };
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(4, 6));
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center(4, 4));
            check(c.state()["node"].toInt() == 1 && !c.state()["whiteTurn"].toBool(), "Click e2-e4");
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, center(4, 1));
            QTest::mouseMove(window, center(4, 3), 30);
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, center(4, 3));
            check(c.state()["node"].toInt() == 2 && c.state()["whiteTurn"].toBool(), "Drag e7-e5");
            // Au clavier : le curseur part de e2, Cg1-f3 se joue aux flèches et à Entrée.
            board->forceActiveFocus();
            for (auto key : {Qt::Key_Right, Qt::Key_Right, Qt::Key_Down, Qt::Key_Return, Qt::Key_Up,
                             Qt::Key_Up, Qt::Key_Left, Qt::Key_Return})
                QTest::keyClick(window, key);
            check(c.state()["node"].toInt() == 3 && board->property("cursorName") == "f3",
                  "A move is played from the keyboard on the board");
            c.undo();
            check(c.state()["node"].toInt() == 2, "The keyboard move is undone");
            {
                // Un panneau détaché suit l'étude ; une disposition enregistrée se réapplique.
                QVariant detached;
                QMetaObject::invokeMethod(window, "detach", Q_RETURN_ARG(QVariant, detached),
                                          Q_ARG(QVariant, "board"));
                auto *panel = qobject_cast<QQuickWindow *>(detached.value<QObject *>());
                QTest::qWait(50);
                check(panel && panel->isVisible() && panel->findChild<QQuickItem *>("detachedBoard"),
                      "The board opens in its own window");
                if (panel)
                    panel->close();
                QVariant layout;
                QMetaObject::invokeMethod(window, "currentLayout", Q_RETURN_ARG(QVariant, layout),
                                          Q_ARG(QVariant, "Essai"));
                c.saveLayout(layout.toMap());
                check(c.layouts().size() == 1 && c.layouts().first().toMap()["name"] == "Essai" &&
                          c.layouts().first().toMap()["dock"].toString().contains("notation"),
                      "A work layout is saved with the panel sizes");
                // Deux échiquiers côte à côte : le second montre l'autre étude ouverte.
                c.newGame(); // vierge : changer d'onglet n'enregistre ainsi aucune partie
                QMetaObject::invokeMethod(window, "showSideBySide");
                QTest::qWait(80);
                auto *second = visualItem(window->contentItem(), "secondBoard");
                check(second && second->isVisible() && c.tabs().size() >= 2,
                      "A second board shows another open study beside the main one");
                const int active = c.state()["activeTab"].toInt();
                QMetaObject::invokeMethod(visualItem(window->contentItem(), "swapBoards"), "clicked");
                QTest::qWait(30);
                check(c.state()["activeTab"].toInt() != active,
                      "The second board becomes the active one on request");
                c.switchTab(active);
                c.closeTab(active);
                QMetaObject::invokeMethod(window, "resetDock");
                QTest::qWait(50);
                // Glisser l'onglet « Moteur » sur le bord gauche : il ouvre une colonne à gauche.
                auto *engineTab = visualItem(window->contentItem(), "engineTab");
                auto *split = visualItem(window->contentItem(), "analysisSplit");
                check(engineTab && split, "The engine panel has a draggable tab");
                if (engineTab && split) {
                    const auto from =
                        engineTab->mapToScene(QPointF(engineTab->width() / 2, engineTab->height() / 2))
                            .toPoint();
                    const auto to = split->mapToScene(QPointF(12, split->height() / 2)).toPoint();
                    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
                    for (int step = 1; step <= 12; ++step)
                        QTest::mouseMove(window, from + (to - from) * step / 12, 15);
                    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
                    QTest::qWait(80);
                    const auto dock =
                        QJsonDocument::fromJson(c.preferences()["dockLayout"].toString().toUtf8()).object();
                    check(dock["left"].toArray().size() == 1 &&
                              dock["left"].toArray().first().toObject()["panels"].toArray().first() ==
                                  "engine" &&
                              visualItem(window->contentItem(), "leftDock")->isVisible(),
                          "Dragging a panel tab to the left edge opens a left column with it");
                }
                QMetaObject::invokeMethod(window, "applyLayout", Q_ARG(QVariant, c.layouts().first()));
                QTest::qWait(30);
                check(!visualItem(window->contentItem(), "leftDock")->isVisible(),
                      "Applying the saved layout puts the panel back");
                // La poignée de l'échiquier, comme sur Lichess : tirer le coin vers l'intérieur
                // le réduit, et la taille est retenue ; un double-clic rend la pleine taille.
                {
                    auto *board = visualItem(window->contentItem(), "chessboard");
                    auto *grip = visualItem(window->contentItem(), "boardResizeGrip");
                    check(grip && grip->isVisible(), "The board has a resize grip");
                    if (grip) {
                        const auto before = board->width();
                        const auto from = grip->mapToScene(QPointF(grip->width() / 2, grip->height() / 2)).toPoint();
                        const auto to = from - QPoint(int(before * .3), int(before * .3));
                        QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, from);
                        for (int step = 1; step <= 10; ++step)
                            QTest::mouseMove(window, from + (to - from) * step / 10, 10);
                        QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, to);
                        QTest::qWait(60);
                        const double scale = c.preferences()["boardScale"].toDouble();
                        check(board->width() < before * .85 && scale < .9 && scale >= .5,
                              "Dragging the grip inwards shrinks the board and keeps its size");
                        const auto at = grip->mapToScene(QPointF(grip->width() / 2, grip->height() / 2)).toPoint();
                        QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, at);
                        QTest::qWait(60);
                        check(c.preferences()["boardScale"].toDouble() == 1.0 && std::abs(board->width() - before) < 2,
                              "Double-clicking the grip gives the board its full size back");
                    }
                }

                c.removeLayout(0);
                check(c.layouts().isEmpty(), "A work layout is removed");
            }
            auto *note = visualItem(window->contentItem(), "positionNote");
            check(note != nullptr, "Note editor exists");
            note->forceActiveFocus();
            note->setProperty("text", "Plan: develop the knight");
            QTest::qWait(20);
            check(c.state()["comment"].toString() == "Plan: develop the knight", "Note binding saves text");
            c.navigate(1);
            check(c.state()["comment"].toString().isEmpty(),
                  "Navigating with note focus must not overwrite next position");
            c.move("c7c5");
            c.setComment("Sicilian branch");
            c.navigate(2);
            check(c.state()["comment"].toString() == "Plan: develop the knight",
                  "Previous note remains intact");
            // Une bifurcation, comme sur Lichess : ↓ choisit le second coup, → le joue.
            c.navigate(1);
            QTest::qWait(30);
            auto *fork = visualItem(window->contentItem(), "forkChooser");
            check(c.state()["fork"].toList().size() == 2 && fork && fork->isVisible(),
                  "A fork shows the moves that follow");
            auto *chessboard = visualItem(window->contentItem(), "chessboard");
            check(chessboard && chessboard->property("forkArrows").toList().size() == 2,
                  "Each move of the fork is drawn as an arrow on the board");
            if (const auto dir = qEnvironmentVariable("T64_PROBE_SHOTS"); !dir.isEmpty()) {
                auto grab = window->contentItem()->grabToImage();
                QSignalSpy ready(grab.data(), &QQuickItemGrabResult::ready);
                if (ready.wait(3000))
                    grab->saveToFile(dir + "/fork-arrows.png");
            }
            c.stepVariation(1);
            check(c.state()["node"].toInt() == 1 && c.state()["forkChoice"].toInt() == 1,
                  "Down picks the next move of a fork without leaving the position");
            c.step(1);
            check(c.state()["fen"].toString().startsWith("rnbqkbnr/pp1ppppp/8/2p5/4P3"),
                  "Right plays the move chosen at the fork");
            c.navigate(2);
            // Les symboles d'annotation : un par famille pour le coup et la position, les
            // autres s'ajoutent et s'ôtent ; tous passent dans la notation et le PGN.
            {
                const auto nags = [&] {
                    QList<int> list;
                    for (const auto &v : c.state()["nags"].toList())
                        list << v.toInt();
                    return list;
                };
                c.setNag(1);
                c.setNag(16);
                c.setNag(3);
                c.setNag(146);
                check(nags() == QList<int>{3, 16, 146}, "A move takes one move symbol, one evaluation and ideas");
                c.setNag(146);
                check(nags() == QList<int>{3, 16}, "An idea symbol is removed by a second click");
                check(c.moveRows().size() > 1 && c.moveRows()[1].toMap()["black"].toMap()["text"].toString().endsWith("!! ±"),
                      "The notation shows the move symbol joined and the evaluation apart");
                c.copyText("pgn");
                check(QGuiApplication::clipboard()->text().contains("$3 $16"), "The symbols are written to the PGN");
                c.setNag(0);
                check(nags().isEmpty(), "Clear removes every symbol");
                QTest::qWait(30);
                check(visualItem(window->contentItem(), "nag146") != nullptr, "The annotation palette offers the novelty");
            }
            auto *save = window->findChild<QQuickItem *>("saveStudy");
            check(save != nullptr, "Save button exists");
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                              save->mapToScene(QPointF(save->width() / 2, save->height() / 2)).toPoint());
            check(c.stats()["games"].toInt() == 1 && !c.state()["dirty"].toBool(),
                  "Save button persists game");
            window->resize(1366, 768); // Resize immediately after refreshing library/statistics.
            QTest::qWait(30);
            savedId = c.state()["savedId"].toLongLong();
            c.navigate(1);
            c.move("c7c5");
            expectedFen = c.state()["fen"].toString();
            c.createCard("Sicilian"); // No continuation here: rejected without altering data.
            check(c.cards().empty(), "Empty training sequence rejected");
            c.navigate(0);
            c.createCard("Opening");
            check(c.cards().size() == 1, "Create training card");
            auto cardId = c.cards()[0].toMap()["id"].toLongLong();
            c.startCard(cardId);
            check(c.state()["training"].toBool(), "Start training");
            c.move("d2d4");
            check(c.state()["node"].toInt() == 0, "Wrong training move not applied");
            {
                // Le parcours après l'erreur : le coup tenté reste fléché avec une phrase, puis
                // « Réessayer » l'efface ; un bon coup ensuite l'efface aussi.
                const auto mistake = c.state()["mistake"].toMap();
                check(mistake["move"] == "d2d4" && mistake["marks"].toList().size() == 1 &&
                          mistake["note"].toString().contains("d4"),
                      "A wrong training move is shown with what it allows");
                c.retryTraining();
                check(c.state()["mistake"].toMap().isEmpty(), "Trying again clears the mistake marks");
                c.move("d2d4");
            }
            c.move("e2e4");
            check(c.state()["trainingComplete"].toBool() && c.state()["mistake"].toMap().isEmpty(),
                  "Training plays opponent reply and completes");
            check(c.stats()["reviews"].toInt() == 1 && c.stats()["successes"].toInt() == 0,
                  "Training error counted");
            c.move("e2e4");
            check(c.stats()["reviews"].toInt() == 1, "Completed exercise cannot be scored twice");
            c.finishTraining();
            c.navigate(1);
            c.move("c7c5");
            // Rendering all pages and dialogs must produce no QML warnings.
            for (int i = 0; i < 7; ++i) {
                window->setProperty("page", i);
                QTest::qWait(20);
            }
            for (const auto *name : {"engineCatalog", "advancedDialog", "settingsDialog"}) {
                auto *dialog = window->findChild<QObject *>(name);
                check(dialog != nullptr, "New feature dialog exists");
                QMetaObject::invokeMethod(dialog, "open");
                QTest::qWait(80);
                if (QString(name) == "engineCatalog")
                    check(dialog->findChild<QObject *>("engineList")->property("count").toInt() == 10, "The catalogue of engines holds only engines");
                QMetaObject::invokeMethod(dialog, "close");
                QTest::qWait(10);
            }
            // Les bases à télécharger vivent dans la page des bases.
            QMetaObject::invokeMethod(window, "downloadBase", Q_ARG(QVariant, "reference"));
            QTest::qWait(60);
            auto *references = window->findChild<QObject *>("referenceShelf");
            check(references && references->property("visible").toBool(), "The reference databases have their shelf with the others");
            auto *bases = window->findChild<QObject *>("basesPage");
            for (const auto &[shelf, least, most] : {std::tuple("Grandes bases", 7, 7), std::tuple("Bases par année", 28, 999),
                                                     std::tuple("Champions du monde", 23, 23)}) {
                QMetaObject::invokeMethod(bases, "download", Q_ARG(QVariant, QString::fromUtf8(shelf)));
                QTest::qWait(30);
                auto *list = window->findChild<QObject *>("contentList");
                check(list && list->property("count").toInt() >= least && list->property("count").toInt() <= most, "Each shelf shows its databases");
            }
            bases->setProperty("category", "all");
            check(warnings.empty(), "QML warnings encountered");
        }
        {
            Controller restored(dir.path());
            check(restored.state()["fen"].toString() == expectedFen, "Session restores branch position");
            check(restored.state()["comment"].toString() == "Sicilian branch",
                  "Session restores branch comment");
            check(restored.state()["savedId"].toLongLong() == savedId, "Session preserves library identity");
            restored.newGame();
            check(restored.stats()["games"].toInt() == 1, "Switching study updates existing game");
        }
        {
            // Saisie des coups au clavier.
            Controller typed(dir.path() + "/typed");
            const auto language = QSettings().value("language");
            typed.setPreference("language", "en");
            const auto sans = [&typed](const QString &text) {
                QStringList found;
                for (const auto &row : typed.typedMoves(text))
                    found << row.toMap()["uci"].toString();
                found.sort();
                return found;
            };
            check(sans("Nf3") == QStringList{"g1f3"} && sans("nf3") == QStringList{"g1f3"} &&
                      sans("e2e4") == QStringList{"e2e4"} &&
                      sans("N") == QStringList{"b1a3", "b1c3", "g1f3", "g1h3"} && sans("Ke2").isEmpty() &&
                      sans("").isEmpty(),
                  "Typed moves: SAN, lowercase pieces, UCI, prefixes, and illegal ones refused");
            check(!typed.playTyped("N") && typed.playTyped("e4") && typed.playTyped("e5") &&
                      typed.playTyped("Nf3") && typed.playTyped("Nc6") && typed.playTyped("Bc4") &&
                      typed.playTyped("Nf6") && typed.playTyped("0-0") && typed.state()["node"].toInt() == 7,
                  "Enter plays a move only when one answers, castling written 0-0 included");
            typed.setPreference("language", "fr");
            check(sans("Cg4") == QStringList{"f6g4"} && sans("Fb4") == QStringList{"f8b4"} &&
                      sans("Nh5") == QStringList{"f6h5"},
                  "French letters: C for the knight, F for the bishop");
            check(typed.playTyped("Cg4") && typed.playTyped("d4") && typed.playTyped("Cxf2") &&
                      typed.playTyped("Txf2") && typed.playTyped("Fxf2") == false,
                  "French captures, T for the rook; a bishop that cannot reach is refused");
            // Une manœuvre se tape comme un coup : lettres françaises ou anglaises, tirets ou espaces.
            const auto french = t64::parseManeuver("Cf3-d2-f1", t64::FrenchLetters),
                       english = t64::parseManeuver("Rh1 h3 e3", t64::EnglishLetters),
                       king = t64::parseManeuver("Re1-e2", t64::FrenchLetters);
            check(french["piece"] == "N" &&
                      french["squares"].toStringList() == QStringList{"f3", "d2", "f1"} &&
                      english["piece"] == "R" && english["squares"].toStringList().size() == 3 &&
                      king["piece"] == "K" && t64::parseManeuver("f3-d2", 0)["piece"] == "" &&
                      t64::parseManeuver("Cf3", 1).isEmpty() && t64::parseManeuver("xyz", 0).isEmpty(),
                  "A manoeuvre reads its piece in the chosen notation and needs two squares");
            typed.setPreference("language", language.isValid() ? language.toString() : QString("fr"));
        }
        {
            // Le mode entraîneur : 2.Cf3 à trouver, avec énoncé, indice et retour ; 2.d4,
            // écrit en variante, accepté pour 2 points ; 2.Dh5, autre variante commentée,
            // expliqué à l'élève avec sa réfutation.
            Controller coach(dir.path() + "/coach");
            const auto coachLanguage = QSettings().value("language");
            coach.setPreference("language", "fr"); // les coups s’affichent en lettres françaises
            check(coach.moveLabel("Nf3 exd8=Q+ Bb5 O-O") == "Cf3 exd8=D+ Fb5 O-O", "A whole engine line follows the notation");
            for (const auto *uci : {"e2e4", "e7e5", "g1f3", "b8c6"})
                coach.move(uci);
            coach.navigate(2);
            coach.move("d1h5");
            coach.setComment("Prématuré");
            coach.move("b8c6");
            coach.navigate(2);
            coach.move("d2d4");
            coach.navigate(3);
            auto editor = coach.questionEditor();
            check(!editor["marked"].toBool() && editor["move"] == "Nf3" && editor["others"].toList().size() == 2,
                  "The question editor lists the move to find and the other moves written as variations");
            QVariantList others;
            for (const auto &row : editor["others"].toList()) {
                auto other = row.toMap();
                other["accepted"] = other["uci"] == "d2d4";
                other["points"] = 2;
                if (other["uci"] == "d1h5")
                    other["feedback"] = "La dame sort trop tôt";
                others << other;
            }
            coach.setQuestion({{"marked", true}, {"text", "Développez"}, {"hint1", "Le cavalier"},
                               {"points", 3}, {"feedback", "Bravo"}, {"others", others}});
            editor = coach.questionEditor();
            check(editor["marked"].toBool() && editor["text"] == "Développez" && editor["hint1"] == "Le cavalier" &&
                      editor["feedback"] == "Bravo" && editor["others"].toList()[1].toMap()["accepted"].toBool(),
                  "The coach's question is written and reads back in the editor");
            coach.startQuestions();
            check(coach.state()["coach"].toMap()["text"] == "Développez" &&
                      coach.state()["coach"].toMap()["points"].toInt() == 3,
                  "The student sees the question and the points at stake");
            QSignalSpy said(&coach, &Controller::message);
            coach.move("d1h5");
            check(!said.isEmpty() && said.last().at(0).toString().contains("La dame sort trop tôt.") &&
                      said.last().at(0).toString().contains("Réfutation : Cc6"),
                  "A wrong move is explained by the coach's words, then by the study's refutation");
            coach.questionHint();
            check(coach.state()["coach"].toMap()["hints"].toStringList() == QStringList{"Le cavalier"} &&
                      coach.state()["coach"].toMap()["points"].toInt() == 1,
                  "A hint is shown and costs a point, like the missed try");
            coach.move("d2d4");
            check(coach.state()["trainingComplete"].toBool() && coach.state()["guessFound"].toInt() == 0 &&
                      coach.state()["guessAsked"].toInt() == 3 &&
                      std::ranges::any_of(said, [](const QList<QVariant>& m) { return m.at(0).toString().contains("Cf3"); }),
                  "Another accepted answer scores its own points and the study goes on with the main move");
            coach.finishTraining();
            coach.navigate(3);
            coach.setQuestion({{"marked", false}});
            check(!coach.state()["question"].toBool(), "The coach can take the question off");
            coach.setPreference("language", coachLanguage.isValid() ? coachLanguage.toString() : QString("fr"));
        }
        {
            // Questions d'entraînement : 2.Cf3 marqué à trouver ; un faux essai, puis le bon
            // (deux points sur trois), le reste de la partie se joue seul.
            Controller quiz(dir.path() + "/questions");
            for (const auto *uci : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5"})
                quiz.move(uci);
            quiz.navigate(3);
            quiz.toggleQuestion();
            check(quiz.state()["question"].toBool(), "A move can be marked as a training question");
            quiz.startQuestions();
            check(quiz.state()["questions"].toBool() && quiz.state()["node"].toInt() == 2 &&
                      !quiz.state()["trainingComplete"].toBool(),
                  "The questions start right before the move to find");
            quiz.move("d2d4");
            check(quiz.state()["node"].toInt() == 2, "A wrong try leaves the position as it is");
            quiz.move("g1f3");
            check(quiz.state()["trainingComplete"].toBool() && quiz.state()["guessFound"].toInt() == 2 &&
                      quiz.state()["guessAsked"].toInt() == 3 && quiz.state()["node"].toInt() == 5,
                  "Found at the second try: two points of three, and the game plays on to its end");
            quiz.finishTraining();
            quiz.navigate(3);
            check(quiz.state()["question"].toBool() && !quiz.state()["questions"].toBool(),
                  "The study comes back with its question");
            quiz.toggleQuestion();
            check(!quiz.state()["question"].toBool(), "The mark comes off again");
            // Un diagramme après 2.Cf3 : dans la notation en table et en continu, et le
            // symbole du coup peut changer sans l'emporter.
            quiz.toggleDiagram();
            quiz.setNag(1);
            bool tableDiagram = false, flowDiagram = false;
            for (const auto &row : quiz.moveRows())
                tableDiagram = tableDiagram || !row.toMap()["white"].toMap()["diagram"].toString().isEmpty();
            for (const auto &token : quiz.moveFlow())
                flowDiagram = flowDiagram || token.toMap()["kind"] == "diagram";
            check(quiz.state()["diagram"].toBool() && quiz.state()["nag"].toInt() == 1 && tableDiagram &&
                      flowDiagram,
                  "A diagram follows the move in both notations and survives a new symbol");
            quiz.toggleDiagram();
            check(!quiz.state()["diagram"].toBool(), "The diagram comes off again");
            // Un titre de rubrique avant 2.Cf3 : sur sa ligne dans les deux notations, gardé
            // à part du commentaire, et retiré par un texte vide.
            quiz.setMoveTitle("Le développement [rapide]");
            bool tableTitle = false, flowTitle = false;
            for (const auto &row : quiz.moveRows())
                tableTitle =
                    tableTitle || row.toMap()["white"].toMap()["title"] == "Le développement (rapide)";
            for (const auto &token : quiz.moveFlow())
                flowTitle = flowTitle || (token.toMap()["kind"] == "heading" &&
                                          token.toMap()["text"] == "Le développement (rapide)");
            check(tableTitle && flowTitle && quiz.state()["moveTitle"] == "Le développement (rapide)" &&
                      quiz.state()["comment"].toString().isEmpty(),
                  "A section heading shows before its move in both notations, apart from the comment");
            quiz.setMoveTitle("");
            check(quiz.state()["moveTitle"].toString().isEmpty(), "An empty heading removes it");
            // Écrire une annotation garde le titre, que l'éditeur ne montre pas.
            quiz.setMoveTitle("Rubrique");
            quiz.setComment("Un plan");
            check(quiz.state()["comment"] == "Un plan" && quiz.state()["moveTitle"] == "Rubrique",
                  "Editing the annotation keeps the hidden heading");
            quiz.setMoveTitle("");
            quiz.setComment("");
            const auto qr = quiz.positionQr();
            check(qr["url"].toString().startsWith("https://lichess.org/analysis/standard/") &&
                      qr["image"].toString().startsWith("data:image/png;base64,"),
                  "The current position has a Lichess link and its QR code");
        }
        {
            // Pièces en prise : marquées seulement si on le demande.
            Controller hang(dir.path() + "/hanging");
            hang.move("e2e4");
            hang.move("d7d5");
            const auto marked = [&hang] {
                QStringList squares;
                for (const auto &cell : hang.squares())
                    if (cell.toMap()["hanging"].toBool())
                        squares << cell.toMap()["square"].toString();
                return squares;
            };
            check(marked().isEmpty(), "Hanging pieces are not shown by default");
            hang.setPreference("showHanging", true);
            check(marked() == QStringList{"e4"},
                  "Shown, the undefended pawn is circled and the defended one is not");
            hang.setPreference("showHanging", false);
            // Analyse assistée, sans moteur : le matériel seul. Après 1.e4 e5 2.Cf3, la dame
            // noire choisie en d8 : en g5 et h4 le cavalier la prend.
            Controller assist(dir.path() + "/assist");
            for (const auto *uci : {"e2e4", "e7e5", "g1f3"})
                assist.move(uci);
            assist.clickSquare("d8");
            const auto colours = [&assist] {
                QMap<QString, QString> found;
                for (const auto &cell : assist.squares())
                    if (cell.toMap()["legal"].toBool())
                        found[cell.toMap()["square"].toString()] = cell.toMap()["assist"].toString();
                return found;
            };
            check(colours().value("g5").isEmpty() && colours().contains("g5"),
                  "Assisted analysis is off by default: targets are plain");
            assist.setPreference("assistedAnalysis", true);
            const auto on = colours();
            check(on.value("g5") == "bad" && on.value("h4") == "bad" && on.value("f6").isEmpty() &&
                      on.value("e7").isEmpty(),
                  "Assisted analysis reddens the squares where the queen would be taken");
            assist.setPreference("assistedAnalysis", false);
            // Relations d'attaque : le pion e5 attaqué par le cavalier f3, le cavalier b8
            // défendu par la tour a8 (la dame, derrière le fou, ne le défend pas).
            const auto relations = [&assist] {
                QStringList found;
                for (const auto &r : assist.state()["relations"].toList())
                    found << r.toMap()["from"].toString() + (r.toMap()["defend"].toBool() ? "+" : "-");
                found.sort();
                return found;
            };
            assist.clickSquare("e5");
            check(relations().isEmpty(), "Attack relations are not shown by default");
            assist.setPreference("showAttacks", true);
            check(relations() == QStringList{"f3-"}, "The attacked pawn gets a red arrow from its attacker");
            assist.clickSquare("b8");
            check(relations() == QStringList{"a8+"}, "The knight gets a green arrow from its defender");
            assist.setPreference("showAttacks", false);
        }
        {
            Controller c(dir.path() + "/features");
            QSignalSpy errors(&c, &Controller::message);
            check(!(QFileInfo(QSettings().fileName()).permissions() & (QFileDevice::ReadOther | QFileDevice::ReadGroup)),
                  "Settings holding the tokens are readable by their owner only");
            t64::LocalOnlyNetworkFactory localOnly;
            QQmlApplicationEngine engine;
            engine.setNetworkAccessManagerFactory(&localOnly);
            engine.rootContext()->setContextProperty("controller", &c);
            {
                // Un nom de joueur piégé (« <img src=http://…> ») ne fait partir aucune
                // requête : le moteur QML ne lit que les ressources et fichiers locaux.
                QTcpServer spy;
                check(spy.listen(QHostAddress::LocalHost), "Local spy server listens");
                QQmlComponent text(&engine);
                text.setData(QString("import QtQuick\nText { text: '<b>X</b><img src=\"http://127.0.0.1:%1/p.png\">' }")
                                 .arg(spy.serverPort()).toUtf8(), QUrl("qrc:/probe.qml"));
                std::unique_ptr<QObject> item(text.create());
                QTest::qWait(300);
                check(item && !spy.hasPendingConnections(), "Rich text from a PGN never reaches the network");
            }
            QSignalSpy warnings(&engine, &QQmlEngine::warnings);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            check(!engine.rootObjects().empty(), "Feature QML loaded");
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(1440, 940);
            {
                // Un clic sur l'en-tête Blancs trie de A à Z, un second de Z à A.
                c.importText("[White \"Morphy\"]\n[Black \"X\"]\n\n1. e4 *\n\n"
                             "[White \"Anand\"]\n[Black \"X\"]\n\n1. d4 *\n\n"
                             "[White \"Tal\"]\n[Black \"X\"]\n\n1. c4 *\n");
                const auto whites = [&c] {
                    QStringList names;
                    for (const auto &row : c.games())
                        names << row.toMap()["white"].toString();
                    return names;
                };
                const auto sortBy = [&](const char *key) {
                    QMetaObject::invokeMethod(window, "sortLibrary", Q_ARG(QVariant, QString(key)));
                    QElapsedTimer settle;
                    settle.start();
                    QTest::qWait(20);
                    while (c.librarySearching() && settle.elapsed() < 10000)
                        QTest::qWait(10);
                };
                sortBy("white");
                // Sous charge, la recherche peut démarrer après l'attente : on attend le résultat.
                check(QTest::qWaitFor([&] { return whites() == QStringList{"Anand", "Morphy", "Tal"}; }, 10000), "A click on White sorts A to Z");
                sortBy("white");
                check(QTest::qWaitFor([&] { return whites() == QStringList{"Tal", "Morphy", "Anand"}; }, 10000), "A second click reverses it");
                sortBy("updated");
                // Les meilleures parties d'une position : la bibliothèque filtrée et triée.
                QMetaObject::invokeMethod(window, "bestGamesHere");
                QElapsedTimer best;
                best.start();
                QTest::qWait(20);
                while (c.librarySearching() && best.elapsed() < 10000)
                    QTest::qWait(10);
                const auto advanced = window->property("advanced").toMap();
                check(window->property("page").toInt() == 1 && advanced["sort"] == "elo" &&
                          !c.games().isEmpty(),
                      "Best games of the position: the library, filtered on the board, by Elo");
                // Recherches enregistrées : celle à l'écran, sous un nom ; le même nom la remplace.
                QVariant current;
                QMetaObject::invokeMethod(window, "currentSearch", Q_RETURN_ARG(QVariant, current));
                const auto saved = c.savedSearches().size();
                c.saveSearch("  Par Elo ici  ", current.toMap());
                c.saveSearch("Par Elo ici", current.toMap());
                const auto entry = c.savedSearches().value(int(saved)).toMap();
                check(c.savedSearches().size() == saved + 1 && entry["name"] == "Par Elo ici" &&
                          entry["position"].toBool() && entry["filters"].toMap()["sort"] == "elo" &&
                          !entry["filters"].toMap().contains("cursor"),
                      "A search is saved under its name, the same name replaces it");
                if (auto *filter = visualItem(window->contentItem(), "positionFilter"))
                    filter->setProperty("checked", false);
                QMetaObject::invokeMethod(window, "applySearch", Q_ARG(QVariant, QVariant(entry)));
                check(visualItem(window->contentItem(), "positionFilter")->property("checked").toBool() &&
                          window->property("advanced").toMap()["sort"] == "elo",
                      "Applying a saved search restores its filters");
                c.removeSearch(int(saved));
                check(c.savedSearches().size() == saved, "A saved search can be deleted");
                QMetaObject::invokeMethod(window, "sortLibrary", Q_ARG(QVariant, QString("updated")));
            }
            {
                // Ctrl + molette sur la liste : la taille du texte, bornée.
                window->setProperty("page", 1);
                auto *list = visualItem(window->contentItem(), "libraryResults");
                for (int i = 0; i < 100 && !(list && list->isVisible() && list->height() > 0); ++i)
                    QTest::qWait(20);
                QTest::qWait(100);
                check(list, "The library list is reachable");
                const auto scale = c.preferences()["fontScale"].toDouble();
                const auto wheel = [&](int delta, Qt::KeyboardModifiers modifiers) {
                    // La liste ne répond pas pendant une recherche, et le tri ci-dessus en lance une.
                    check(QTest::qWaitFor([&] { return list->isEnabled(); }, 10000), "The list answers once searched");
                    const QPointF at = list->mapToScene(QPointF(list->width() / 2, list->height() / 2));
                    QWheelEvent event(at, window->mapToGlobal(at.toPoint()), {}, {0, delta}, Qt::NoButton,
                                      modifiers, Qt::NoScrollPhase, false);
                    QCoreApplication::sendEvent(window, &event);
                    QTest::qWait(10);
                };
                wheel(120, Qt::ControlModifier);
                // Sur un exécuteur chargé, la préférence peut se poser un peu après l'événement.
                for (int i = 0; i < 50 && c.preferences()["fontScale"].toDouble() == scale; ++i)
                    QTest::qWait(20);
                const auto bigger = c.preferences()["fontScale"].toDouble();
                wheel(120, Qt::NoModifier);
                check(list && std::abs(bigger - scale - .05) < 1e-6 &&
                          c.preferences()["fontScale"].toDouble() == bigger,
                      "Ctrl + wheel over a list enlarges the text, the wheel alone does not");
                for (int i = 0; i < 30; ++i)
                    wheel(-120, Qt::ControlModifier);
                check(std::abs(c.preferences()["fontScale"].toDouble() - .9) < 1e-6,
                      "The text never shrinks below 90 %");
                c.setPreference("fontScale", scale);
            }
            {
                // Le tableau du tournoi s'ouvre depuis une partie de la liste.
                QString pgn;
                const QStringList names{"Carlsen", "Caruana", "Ding", "Nepomniachtchi", "Gukesh", "Firouzja"};
                int round = 0;
                for (int i = 0; i < names.size(); ++i)
                    for (int j = i + 1; j < names.size(); ++j) {
                        ++round;
                        const char *result = (i + j) % 3 == 0 ? "1/2-1/2" : (i + j) % 3 == 1 ? "1-0" : "0-1";
                        pgn += QString("[Event \"Mémorial\"]\n[Date \"2026.03.%1\"]\n[Round \"%2\"]\n[White "
                                       "\"%3\"]\n"
                                       "[Black \"%4\"]\n[Result \"%5\"]\n[WhiteElo \"%6\"]\n[BlackElo "
                                       "\"%7\"]\n\n1. e4 {%8} %5\n\n")
                                   .arg(10 + round % 9)
                                   .arg((round - 1) / 3 + 1)
                                   .arg(names[i], names[j], result)
                                   .arg(2800 - 15 * i)
                                   .arg(2800 - 15 * j)
                                   .arg(round);
                    }
                c.importText(pgn);
                QElapsedTimer settle;
                settle.start();
                while ((c.busy() || c.librarySearching()) && settle.elapsed() < 10000)
                    QTest::qWait(10);
                qint64 memorial = 0;
                for (const auto &row : c.games())
                    if (row.toMap()["event"] == "Mémorial")
                        memorial = row.toMap()["id"].toLongLong();
                auto *dialog = window->findChild<QObject *>("crosstableDialog");
                QMetaObject::invokeMethod(dialog, "show", Q_ARG(QVariant, memorial));
                QTest::qWait(100);
                check(memorial > 0 && dialog->property("visible").toBool() &&
                          dialog->property("rows").toList().size() == 6 &&
                          dialog->property("matrix").toBool(),
                      "The crosstable opens from a game, six players in a square table");
                if (const auto shot = qEnvironmentVariable("T64_CROSSTABLE_SCREENSHOT"); !shot.isEmpty())
                    window->grabWindow().save(shot);
                QMetaObject::invokeMethod(dialog, "close");
                // La fenêtre des bases : une icône par base, un double-clic ouvre sa liste.
                {
                    // Une base de référence, pour avoir une icône à ouvrir.
                    QFile twic(dir.path() + "/twic-bases.pgn");
                    check(twic.open(QIODevice::WriteOnly) &&
                              twic.write("[White \"T1\"]\n[Black \"T2\"]\n[Result \"0-1\"]\n\n1.d4 0-1\n\n") > 0,
                          "TWIC fixture written");
                    twic.close();
                    c.importReferenceFile(twic.fileName(), "twic");
                    (void)QTest::qWaitFor([&] { return !c.busy() && !c.sources().isEmpty(); }, 10000);
                    window->setProperty("page", 0);
                    QTest::qWait(80);
                    auto *grid = visualItem(window->contentItem(), "basesGrid");
                    check(grid && grid->property("count").toInt() == int(c.sources().size()) && !c.sources().isEmpty(),
                          "The bases window shows one icon per base");
                    if (const auto shot = qEnvironmentVariable("T64_BASES_SCREENSHOT"); !shot.isEmpty())
                        window->grabWindow().save(shot);
                    QQuickItem *tile = nullptr;
                    if (grid)
                        QMetaObject::invokeMethod(grid, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, tile), Q_ARG(int, 0));
                    check(tile != nullptr, "A base icon is drawn");
                    if (tile) {
                        const auto at = tile->mapToScene(QPointF(tile->width() / 2, tile->height() / 2)).toPoint();
                        QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, at);
                        // La souris s'écarte : rien ne reste survolé quand la page change.
                        QTest::mouseMove(window, QPoint(2, window->height() - 2));
                        QTest::qWait(150);
                        check(window->property("page").toInt() == 1 &&
                                  window->property("selectedBaseId").toDouble() ==
                                      c.sources().first().toMap()["id"].toDouble(),
                              "Double-clicking a base opens its game list");
                        if (const auto shot = qEnvironmentVariable("T64_LIBRARY_SCREENSHOT"); !shot.isEmpty())
                            window->grabWindow().save(shot);
                        window->setProperty("selectedBaseId", 0);
                        QMetaObject::invokeMethod(window, "filterLibrary");
                        QTest::qWait(80);
                        // Deux bases choisies au Ctrl-clic s'ouvrent ensemble, puis fusionnent.
                        QFile more(dir.path() + "/more-bases.pgn.gz");
                        {
                            // Deux parties (M1-M2, et T1-T2 annotée) compressées en gzip.
                            const auto packed = QByteArray::fromBase64(
                                "H4sIAAAAAAAC/4sOz8gsSVVQ8jVUiuWKdspJTM4GcoxAnKDU4tKcEgUlQ10DIJfLUC/ZRAHI5uKKhuoJQdYTgqLHQNcQoifFRKE6MS8vv+TwytRaBaAwFxcA/aDMpXMAAAA=");
                            check(more.open(QIODevice::WriteOnly) && more.write(packed) == packed.size(),
                                  "Compressed fixture written");
                            more.close();
                        }
                        const int before = int(c.sources().size());
                        // Traitée comme une grande base : extraite, puis importée par lots.
                        qputenv("T64_LARGE_IMPORT", "1");
                        c.importFile(more.fileName());
                        (void)QTest::qWaitFor([&] { return !c.busy() && c.sources().size() > before; }, 10000);
                        check(c.sources().size() == before + 1, "A compressed PGN becomes a base of its own");
                        qunsetenv("T64_LARGE_IMPORT");
                        check(c.importJobs().first().toMap()["status"] == "completed", "A large base is imported in batches");
                        check(QDir(dir.path() + "/imports").entryList({"*.pgn"}, QDir::Files).isEmpty(),
                              "The unpacked PGN is removed once imported");
                        qint64 twicId = 0, moreId = 0;
                        for (const auto &value : c.sources()) {
                            const auto base = value.toMap();
                            if (base["title"] == "more-bases")
                                moreId = base["id"].toLongLong();
                            else if (base["slug"].toString().startsWith("reference:"))
                                twicId = base["id"].toLongLong();
                        }
                        check(twicId && moreId, "Both bases are known");
                        window->setProperty("page", 0);
                        QTest::qWait(120);
                        grid = visualItem(window->contentItem(), "basesGrid");
                        for (int i = 0, seen = 0; i < c.sources().size(); ++i) {
                            const auto id = c.sources()[i].toMap()["id"].toLongLong();
                            if (id != twicId && id != moreId)
                                continue;
                            QQuickItem *icon = nullptr;
                            QMetaObject::invokeMethod(grid, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, icon), Q_ARG(int, i));
                            check(icon != nullptr, "Both base icons are drawn");
                            QTest::mouseClick(window, Qt::LeftButton, seen++ ? Qt::ControlModifier : Qt::NoModifier,
                                              icon->mapToScene(QPointF(icon->width() / 2, icon->height() / 2)).toPoint());
                            QTest::qWait(50);
                        }
                        auto *basesPage = window->findChild<QObject *>("basesPage");
                        check(basesPage && basesPage->property("several").toBool(), "Ctrl-click picks several bases");
                        if (const auto shot = qEnvironmentVariable("T64_PICKED_SCREENSHOT"); !shot.isEmpty())
                            window->grabWindow().save(shot);
                        QMetaObject::invokeMethod(visualItem(window->contentItem(), "openSelectedBase"), "clicked");
                        QTest::qWait(300);
                        (void)QTest::qWaitFor([&] { return c.games().size() == 3; }, 5000);
                        check(window->property("page").toInt() == 1 && c.games().size() == 3,
                              "Two bases opened together list the games of both");
                        c.mergeBases("Réunion", {twicId, moreId}, true);
                        (void)QTest::qWaitFor([&] { return !c.busy(); }, 10000);
                        QVariantMap merged;
                        int intact = 0;
                        for (const auto &value : c.sources()) {
                            const auto base = value.toMap();
                            if (base["title"] == "Réunion")
                                merged = base;
                            intact += base["id"] == twicId || base["id"] == moreId ? base["games"].toInt() : 0;
                        }
                        check(merged["games"].toInt() == 2 && intact == 3,
                              "Merging makes a new base without duplicates and keeps the originals");
                        check(window->property("selectedBaseId").toLongLong() == merged["id"].toLongLong(),
                              "The merged base opens");
                        auto *mergeDialog = window->findChild<QObject *>("mergeBasesDialog");
                        QMetaObject::invokeMethod(mergeDialog, "ask", Q_ARG(QVariant, QVariant(QVariantList{twicId, moreId})));
                        QTest::qWait(120);
                        if (const auto shot = qEnvironmentVariable("T64_MERGE_SCREENSHOT"); !shot.isEmpty())
                            window->grabWindow().save(shot);
                        check(mergeDialog->property("ready").toBool(), "Two ticked bases and a name are enough to merge");
                        QMetaObject::invokeMethod(mergeDialog, "close");
                        c.removeBase(merged["id"].toLongLong());
                        check(QTest::qWaitFor([&] { return !c.busy(); }, 10000), "The merged base is deleted");
                        c.removeBase(moreId);
                        check(QTest::qWaitFor([&] { return !c.busy(); }, 10000), "The imported base is deleted");
                        window->setProperty("selectedBaseId", 0);
                        QMetaObject::invokeMethod(window, "filterLibrary");
                        QTest::qWait(80);
                    }
                }
                // Retrouvé depuis la liste des tournois.
                auto *finder = window->findChild<QObject *>("tournamentFinder");
                QMetaObject::invokeMethod(finder, "open");
                settle.restart();
                QTest::qWait(30);
                while (c.tournamentList()["running"].toBool() && settle.elapsed() < 10000)
                    QTest::qWait(10);
                bool listed = false;
                for (const auto &row : c.tournamentList()["rows"].toList())
                    listed =
                        listed || (row.toMap()["event"] == "Mémorial" && row.toMap()["players"].toInt() == 6);
                check(listed, "The tournament finder lists the Mémorial with its six players");
                QMetaObject::invokeMethod(finder, "close");
                // Les graphiques de la sélection : le Mémorial et le reste de la bibliothèque.
                auto *charts = window->findChild<QObject *>("libraryChartsDialog");
                QMetaObject::invokeMethod(charts, "open");
                settle.restart();
                QTest::qWait(30);
                while (c.librarySummary()["running"].toBool() && settle.elapsed() < 10000)
                    QTest::qWait(10);
                const auto summary = c.librarySummary();
                const auto results = summary["results"].toMap();
                check(summary["total"].toLongLong() > 0 &&
                          results["white"].toLongLong() + results["draws"].toLongLong() +
                                  results["black"].toLongLong() + results["unfinished"].toLongLong() ==
                              summary["total"].toLongLong() &&
                          !summary["years"].toList().isEmpty(),
                      "The selection charts count every game once, by result and by year");
                QMetaObject::invokeMethod(charts, "close");
                // Une médaille sur la partie du Mémorial, retrouvée par le filtre.
                check(window->findChild<QObject *>("medalMenu") != nullptr, "Games have a medal menu");
                c.setMedals(memorial, 1 << 3);
                c.searchLibrary({}, {}, false, false, false, {{"medal", 1 << 3}});
                settle.restart();
                QTest::qWait(30);
                while ((c.busy() || c.librarySearching()) && settle.elapsed() < 10000)
                    QTest::qWait(10);
                check(c.games().size() == 1 && c.games().first().toMap()["medals"].toInt() == 1 << 3,
                      "The novelty medal finds its game");
                c.setMedals(memorial, 0);
                c.searchLibrary({}, {}, false, false, false, {});
            }
            {
                // Corriger les noms : le Mémorial a été saisi avec « Ding » ; on ajoute
                // « Ding, Liren » et « Liren Ding », et on unifie.
                c.importText("[White \"Ding, Liren\"]\n[Black \"Y\"]\n\n1. h3 *\n\n"
                             "[White \"Liren Ding\"]\n[Black \"Y\"]\n\n1. h4 *\n");
                QElapsedTimer settle;
                settle.start();
                QTest::qWait(20);
                while (c.busy() && settle.elapsed() < 10000)
                    QTest::qWait(10);
                auto *names = window->findChild<QObject *>("namesDialog");
                QMetaObject::invokeMethod(names, "open");
                QTest::qWait(20);
                while (c.nameVariants()["running"].toBool() && settle.elapsed() < 10000)
                    QTest::qWait(10);
                QTest::qWait(50);
                if (const auto shot = qEnvironmentVariable("T64_NAMES_SCREENSHOT"); !shot.isEmpty())
                    window->grabWindow().save(shot);
                const auto groups = c.nameVariants()["groups"].toList();
                check(groups.size() == 1 && groups.first().toMap()["names"].toList().size() == 2,
                      "Two spellings of Liren Ding are grouped, Ding alone has no initial");
                c.unifyNames("player", {"Liren Ding"}, "Ding, Liren");
                // Le recensement des graphies repart en arrière-plan : sur une machine chargée,
                // il n'a pas encore commencé 20 ms plus tard. On attend son résultat.
                check(QTest::qWaitFor(
                          [&] {
                              return !c.busy() && !c.nameVariants()["running"].toBool() &&
                                     !c.librarySearching() && c.nameVariants()["groups"].toList().isEmpty();
                          },
                          10000),
                      "Once unified, nothing is left to fix");
                QMetaObject::invokeMethod(names, "close");
            }
            window->setProperty("page", 2);
            QTest::qWait(50);
            {
                // Une réfutation de bilan s'affiche sous l'échiquier sans le rétrécir.
                {
                    auto *board = visualItem(window->contentItem(), "chessboard");
                    const auto before = board->width();
                    c.stateObject()->insert(
                        "mistake",
                        QVariantMap{{"note", "Erreur : 12...Cxe4 perd une pièce après 13.Fxf7+ Rxf7 "
                                             "14.Dd5+ et les Blancs reprennent le cavalier."}});
                    QTest::qWait(80);
                    auto *note = visualItem(window->contentItem(), "reviewNote");
                    check(note && note->isVisible() && std::abs(board->width() - before) < 0.5,
                          "A review refutation leaves the board its size");
                    c.stateObject()->insert("mistake", QVariant());
                    QTest::qWait(30);
                }
                // L'animation : chaque coup parcouru fait glisser la pièce jouée, et elle seule.
                // Déclenchée par la FEN, elle lisait les pièces d'avant le coup : rien ne
                // glissait, puis la pièce du coup précédent glissait au coup suivant.
                {
                    auto *board = visualItem(window->contentItem(), "chessboard");
                    c.newGame();
                    c.move("e2e4");
                    c.move("e7e5");
                    c.navigate(0);
                    QTest::qWait(30);
                    const auto slid = [&] {
                        QStringList codes;
                        for (const auto &v : board->property("sliders").toList())
                            if (auto *piece = v.value<QObject *>())
                                codes << piece->property("code").toString() + ":" +
                                             QString::number(piece->property("from").toInt()) + ">" +
                                             QString::number(piece->property("to").toInt());
                        return codes;
                    };
                    c.step(1);
                    QTest::qWait(20);
                    const auto first = slid();
                    c.step(1);
                    QTest::qWait(20);
                    const auto second = slid();
                    check(first.size() == 1 && first[0].startsWith("w") && second.size() == 1 &&
                              second[0].startsWith("b"),
                          "Each move slides the piece just played, and only it");
                    c.closeTab(c.state()["activeTab"].toInt());
                    QTest::qWait(30);
                }
                // L'échiquier seul : le panneau d'analyse s'efface et l'échiquier grandit.
                auto *board = visualItem(window->contentItem(), "chessboard");
                auto *panel = visualItem(window->contentItem(), "boardPanel");
                const auto before = panel->width();
                window->setProperty("boardOnly", true);
                QTest::qWait(80);
                const auto centre = board->mapToScene(QPointF(board->width() / 2, 0)).x();
                const auto middle = panel->mapToScene(QPointF(panel->width() / 2, 0)).x();
                check(!visualItem(window->contentItem(), "analysisPanel")->isVisible() &&
                          panel->width() > before && std::abs(centre - middle) < panel->width() * .05,
                      "Board only hides the analysis panel and centres the board in the whole width");
                if (const auto shot = qEnvironmentVariable("T64_BOARDONLY_SCREENSHOT"); !shot.isEmpty())
                    window->grabWindow().save(shot);
                window->setProperty("boardOnly", false);
                QTest::qWait(50);
            }
            {
                // Double clic gauche sur l'échiquier : flèches et cercles effacés, et la pièce
                // du premier clic n'est pas restée sélectionnée.
                c.toggleAnnotation("g1", "f3", "G");
                c.toggleAnnotation("d4", "d4", "R");
                auto *board = visualItem(window->contentItem(), "chessboard");
                const auto flipped = c.state()["flipped"].toBool();
                const double cell = board->width() / 8;
                // e2, côté Blancs en bas.
                const QPointF local(cell * (flipped ? 3.5 : 4.5), cell * (flipped ? 1.5 : 6.5));
                const auto at = board->mapToScene(local).toPoint();
                QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, at);
                QTest::qWait(30);
                check(c.state()["arrows"].toList().isEmpty() && c.state()["selected"].toInt() < 0,
                      "A left double click clears arrows and circles and selects nothing");
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, at);
                QTest::qWait(30);
                check(c.state()["selected"].toInt() == 12,
                      "The same spot clicked once selects the pawn on e2");
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, at);
                QTest::qWait(30);
            }
            for (const auto &pack : QStringList{"merida", "spatial", "pixel", "fantasy", "celtic", "chessnut", "rhosgfx",
                                                "kiwen-suwi", "mpchess", "totoy", "papercut", "cburnett"}) {
                for (QChar color : QString("wb"))
                    for (QChar piece : QString("KQRBNP")) {
                        QImageReader drawing(":/assets/pieces/" + pack + "/" + color + piece + ".svg");
                        drawing.setScaledSize({96, 96});
                        check(!drawing.read().isNull(), "Every piece SVG renders");
                    }
                c.setPreference("pieceStyle", pack);
                QTest::qWait(10);
            }
            c.applyBoardPreset("Océan");
            c.setPreference("backgroundColor", "#243257");
            c.setPreference("boardLight", "#badbad");
            check(c.preferences()["background"].toString() == "#243257" &&
                      c.preferences()["boardLight"].toString() == "#badbad",
                  "Custom colors applied");
            c.setPreference("boardLight", "invalid");
            check(c.preferences()["boardLight"].toString() == "#badbad",
                  "Invalid color cannot corrupt settings");
            c.move("e2e4");
            c.move("e7e5");
            check(!c.state()["opening"].toString().isEmpty(), "Offline ECO dictionary available");
            auto endFen = c.state()["fen"].toString();
            c.undo();
            check(c.state()["node"].toInt() == 1, "Undo move");
            c.redo();
            check(c.state()["fen"].toString() == endFen, "Redo move");
            c.toggleAnnotation("e2", "e4", "R");
            c.toggleAnnotation("e4", "e4", "B");
            check(c.state()["arrows"].toList().size() == 2, "Persistent arrow and circle");
            c.saveGame();
            auto studyId = c.state()["savedId"].toLongLong();
            c.newGame();
            check(c.tabs().size() == 2, "New study creates tab");
            c.move("d2d4");
            c.switchTab(0);
            check(c.state()["fen"].toString() == endFen && c.state()["arrows"].toList().size() == 2,
                  "Tab preserves position and annotations");
            c.loadGame(studyId);
            check(c.tabs().size() == 2, "Opening existing tab avoids duplicate tab");
            c.clearAnnotations();
            check(c.state()["arrows"].toList().empty(), "Clear annotations");
            c.undo();
            check(c.state()["arrows"].toList().size() == 2, "Undo restores annotations");
            c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH", "/usr/games/stockfish"));
            // Le nombre de fils dépend désormais de la machine : comparer à la valeur
            // observée, et non à une constante, sinon le test suit le matériel du runner.
            const int threads = c.preferences()["threads"].toInt();
            c.saveEngineProfile("Test");
            c.setPreference("threads", threads == 1 ? 2 : 1);
            c.loadEngineProfile(0);
            check(c.preferences()["threads"].toInt() == threads, "Engine profile restores settings");
            if (QFileInfo(c.preferences()["enginePath"].toString()).isExecutable()) {
                QElapsedTimer optionsTimer;
                optionsTimer.start();
                while (c.engineOptions().isEmpty() && optionsTimer.elapsed() < 5000)
                    QTest::qWait(20);
                check(!c.engineOptions().isEmpty(), "Controller exposes UCI options");
                c.setEngineOption("UCI_Elo", 1500);
                c.saveEngineProfile("Test");
                c.setEngineOption("UCI_Elo", 2000);
                c.setPreference("hash", 16);
                c.setPreference("analysisDepth", 8);
                c.saveEngineProfile("Second test");
                c.loadEngineProfile(0);
                check(c.preferences()["uciOptions"].toMap()["UCI_Elo"].toInt() == 1500,
                      "First profile preserves custom option");
                c.loadEngineProfile(1);
                check(c.preferences()["uciOptions"].toMap()["UCI_Elo"].toInt() == 2000,
                      "Second profile has independent custom option");
                c.compareEngines({0, 1});
                QElapsedTimer comparisonTimer;
                comparisonTimer.start();
                while (comparisonTimer.elapsed() < 7000) {
                    const auto rows = c.comparison()->rows();
                    if (rows.size() == 2 && !rows[0].toMap()["lines"].toList().empty() &&
                        !rows[1].toMap()["lines"].toList().empty())
                        break;
                    QTest::qWait(20);
                }
                check(c.comparison()->running() &&
                          !c.comparison()->rows().last().toMap()["lines"].toList().empty(),
                      "Controller starts independent engine profiles");
                auto *compareDialog = window->findChild<QObject *>("compareDialog");
                QMetaObject::invokeMethod(compareDialog, "open");
                QTest::qWait(80);
                QMetaObject::invokeMethod(compareDialog, "close");
                c.comparison()->stop();
                c.analyseGame(100);
                QElapsedTimer timer;
                timer.start();
                while (c.reviewState()["running"].toBool() && timer.elapsed() < 12000)
                    QTest::qWait(20);
                if (c.reviewState()["running"].toBool() || c.review().size() != 2)
                    qWarning() << "Review state" << c.reviewState() << "rows" << c.review().size()
                               << "messages" << errors;
                check(!c.reviewState()["running"].toBool() && c.review().size() == 2,
                      "Full game review completes with Stockfish");
                check(c.reviewState()["passes"] == 2 && c.reviewState()["done"] == c.reviewState()["total"] &&
                          c.reviewState()["total"].toInt() == 2 * (c.review().size() + 1),
                      "Review runs a forward pass, then a backward pass");
                bool backward = true;
                for (const auto &row : c.review())
                    backward &= row.toMap()["pass"] == 2;
                check(backward, "Final evaluations come from the end-to-start pass");
                c.analyseGame(100, false);
                timer.restart();
                while (c.reviewState()["running"].toBool() && timer.elapsed() < 12000)
                    QTest::qWait(20);
                check(c.reviewState()["passes"] == 1 && c.review().size() == 2 &&
                          c.review()[0].toMap()["pass"] == 1,
                      "A single forward pass stays available");
                // Bilan à profondeur visée : le moteur va jusqu'à elle, et l'état dit la
                // profondeur réellement atteinte.
                c.analyseGame(5000, true, 12);
                timer.restart();
                while (c.reviewState()["running"].toBool() && timer.elapsed() < 30000)
                    QTest::qWait(20);
                check(c.review().size() == 2 && c.reviewState()["depth"] == 12 &&
                          c.reviewState()["reachedDepth"].toDouble() >= 12,
                      "A depth-targeted review reaches the requested depth and reports it");
#ifdef Q_OS_UNIX
                {
                    // Un second moteur, reconnaissable à son nom : il juge la partie sans prendre
                    // la place de celui de l'analyse, puis la prend quand on le demande.
                    const auto own = c.preferences()["enginePath"].toString();
                    const auto other = dir.path() + "/doublure";
                    QFile script(other);
                    check(script.open(QIODevice::WriteOnly), "The stand-in engine can be written");
                    script.write("#!/bin/sh\n'" + own.toUtf8() +
                                 "' | while IFS= read -r l; do case \"$l\" in 'id name'*) l='id name Doublure';; esac; "
                                 "printf '%s\\n' \"$l\"; done\n");
                    script.close();
                    script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
                    c.setPreference("enginePath", other);
                    c.saveEngineProfile("Doublure");
                    c.loadEngineProfile(1);
                    const auto key = [&](const QString &name) {
                        for (const auto &entry : c.engineChoices())
                            if (entry.toMap()["name"] == name)
                                return entry.toMap()["key"].toString();
                        return QString();
                    };
                    const auto current = [&] {
                        QStringList names;
                        for (const auto &entry : c.engineChoices())
                            if (entry.toMap()["current"].toBool())
                                names << entry.toMap()["name"].toString();
                        return names;
                    };
                    const auto reviewedBy = [&] {
                        c.analyseGame(100, false);
                        timer.restart();
                        while (c.reviewState()["running"].toBool() && timer.elapsed() < 12000)
                            QTest::qWait(20);
                        return c.review().isEmpty() ? QString() : c.review()[0].toMap()["engine"].toString();
                    };
                    check(current() == QStringList{"Second test"}, "The engine list marks the one in use, options included");
                    c.setPreference("reviewEngine", key("Doublure"));
                    check(reviewedBy() == "Doublure" && c.preferences()["enginePath"] == own,
                          "A review uses the engine chosen for it and leaves the analysis engine alone");
                    c.useEngine(key("Doublure"));
                    check(c.preferences()["enginePath"] == other && current() == QStringList{"Doublure"},
                          "The analysis engine changes from the list");
                    c.useEngine(key("Second test"));
                    check(c.preferences()["uciOptions"].toMap()["UCI_Elo"].toInt() == 2000 &&
                              c.preferences()["engineProfiles"].toList().size() == 3,
                          "Coming back restores the engine's options without piling up profiles");
                    // Le moteur choisi a disparu : le bilan revient à celui de l'analyse.
                    c.removeEngineProfile(2);
                    check(reviewedBy().contains("Stockfish"), "A missing review engine falls back to the analysis engine");
                    c.setPreference("reviewEngine", "");
                    reviewedBy();
                }
#endif
                {
                    // Une gaffe montrée sur l'échiquier : 2…Dh4 offre la dame, Cxh4 la prend.
                    // Le coup joué, le meilleur coup et la réfutation y sont fléchés, et une
                    // phrase les nomme.
                    c.newGame();
                    for (const char *uci : {"e2e4", "e7e5", "g1f3", "d8h4"})
                        c.move(uci);
                    c.analyseGame(5000, false, 10);
                    timer.restart();
                    while (c.reviewState()["running"].toBool() && timer.elapsed() < 30000)
                        QTest::qWait(20);
                    int blunder = -1;
                    for (const auto &row : c.review())
                        if (row.toMap()["played"] == "d8h4")
                            blunder = row.toMap()["node"].toInt();
                    const auto spot = c.reviewMarks(blunder);
                    const auto marks = spot["marks"].toList();
                    check(blunder > 0 && marks.size() == 3 && marks[0].toMap()["from"] == "d8" &&
                              marks[2].toMap()["from"] == "f3" && marks[2].toMap()["to"] == "h4" &&
                              spot["note"].toString().contains("Nxh4"),
                          "A blunder is shown with the move played, the best move and its refutation");
                    // Un coup jugé bon n'a pas de flèches. À cette profondeur, le moteur peut trouver
                    // un des premiers coups imprécis : on suit son avis, sans le supposer.
                    int sound = 0;
                    for (const auto &row : c.review()) {
                        const auto label = row.toMap()["label"].toString();
                        const bool fault = QStringList{"Imprécision", "Erreur", "Gaffe", "Occasion manquée"}.contains(label);
                        sound += !fault;
                        check(c.reviewMarks(row.toMap()["node"].toInt()).isEmpty() != fault, "Only faults carry review marks");
                    }
                    check(sound > 0, "A sound move carries no review marks");
                    // Les Blancs ne prennent pas la dame et jouent une autre gaffe : occasion manquée.
                    c.newGame();
                    for (const char *uci : {"e2e4", "e7e5", "g1f3", "d8h4", "f1a6"})
                        c.move(uci);
                    c.analyseGame(5000, false, 10);
                    timer.restart();
                    while (c.reviewState()["running"].toBool() && timer.elapsed() < 30000)
                        QTest::qWait(20);
                    bool missed = false;
                    for (const auto &row : c.review())
                        missed |=
                            row.toMap()["played"] == "f1a6" && row.toMap()["label"] == "Occasion manquée";
                    check(missed, "Answering a blunder with another blunder is a missed chance");
                }
                c.analyseGame(100, false);
                timer.restart();
                while (c.reviewState()["running"].toBool() && timer.elapsed() < 12000)
                    QTest::qWait(20);
                // Les explications sont traduites : on les lit ici en français, la langue des
                // textes attendus, quelle que soit celle de la machine de test.
                c.setPreference("language", "fr");
                const auto reviewBeforeExplanation = c.review();
                const auto beforeExplanation = c.state();
                const auto actual = c.explainReview(0, false);
                const auto alternative = c.explainReview(0, true);
                check(actual["available"].toBool() && alternative["available"].toBool() &&
                          !actual["steps"].toList().empty() && !alternative["steps"].toList().empty() &&
                          actual["steps"].toList().first().toMap()["uci"] == c.review()[0].toMap()["played"],
                      "Real Stockfish review explains played move and pre-move alternative legally");
                check(!actual["why"].toString().isEmpty() && actual["why"] == alternative["why"],
                      "Every explained move carries a verdict drawn from both lines");
                check(!c.explainReview(-1)["available"].toBool() &&
                          !c.explainReview(999)["available"].toBool(),
                      "Unavailable review rows cannot fabricate explanations");
                {
                    // Guide : mêmes sections en français et en anglais, ouvert depuis Aide.
                    const auto titles = [&] {
                        QStringList list;
                        for (const auto &line : c.userGuide().split('\n'))
                            if (line.startsWith("## "))
                                list << line;
                        return list;
                    };
                    const auto language = c.preferences()["language"];
                    c.setPreference("language", "fr");
                    const auto french = titles();
                    c.setPreference("language", "en");
                    const auto english = titles();
                    c.setPreference("language", language);
                    check(french.size() >= 10 && french.size() == english.size() &&
                              french.first() == "## Premiers pas" && english.first() == "## Getting started",
                          "The user guide has the same sections in French and English");
                    auto *guide = window->findChild<QObject *>("guideDialog");
                    QMetaObject::invokeMethod(guide, "openAt", Q_ARG(QVariant, 2));
                    QTest::qWait(100);
                    check(guide->property("visible").toBool() && guide->property("current") == 2 &&
                              !guide->property("section").value<QJSValue>().property("blocks").property(0).property("text").toString().isEmpty(),
                          "The guide opens at the requested section, with its text");
                    {
                        // Les questions telles qu'on les tape, faute de frappe comprise, et le titre
                        // que l'on doit trouver dans les trois premiers résultats.
                        const auto answers = [&](const char *question) {
                            QVariant found;
                            QMetaObject::invokeMethod(guide, "search", Q_RETURN_ARG(QVariant, found), Q_ARG(QVariant, QString::fromUtf8(question)));
                            QStringList titles;
                            for (const auto &row : found.toList().mid(0, 3))
                                titles << row.toMap()["title"].toString();
                            return titles.join(" | ");
                        };
                        const auto expect = [&](const char *question, const char *title) {
                            const auto got = answers(question);
                            check(got.contains(QString::fromUtf8(title)), (std::string("The guide answers: ") + question + " -> " + got.toStdString()).c_str());
                        };
                        const auto spoken = c.preferences()["language"];
                        c.setPreference("language", "fr");
                        expect("tuto pour régler stockfish", "Bien régler son moteur");
                        expect("mon ordinateur est lent", "rame");
                        expect("ordi qui chauffe", "chauffe");
                        expect("stokfish", "moteur");
                        expect("comment ouvrir un pgn", "PGN");
                        expect("importer mes parties chess.com", "Chess.com");
                        expect("surligner un pdf", "PDF");
                        expect("changer la langue", "langue");
                        expect("j'ai perdu mes parties", "disparu");
                        expect("télécharger une base de données", "maîtres");
                        expect("installer sur windows", "Windows");
                        expect("texte trop petit", "petit");
                        expect("nouvel ordinateur", "nouvel ordinateur");
                        expect("sans internet", "Internet");
                        expect("écran noir", "noire");
                        c.setPreference("language", "en");
                        expect("my computer is slow", "slow");
                        expect("how do I open a pgn file", "PGN");
                        expect("highlight a pdf", "PDF");
                        expect("install on mac", "Mac");
                        c.setPreference("language", spoken);
                        check(answers("xylophone").isEmpty(), "A word the guide never uses finds nothing");
                    }
                    QMetaObject::invokeMethod(guide, "close");
                    QTest::qWait(100);
                    QSettings().remove("guide/offered");
                    check(c.firstLaunch() && !c.firstLaunch(),
                          "The guide is offered once, at the very first launch");
                }
                {
                    // Raccourcis : on capte une combinaison, une combinaison prise est refusée.
                    const auto keys = [&] { return c.preferences()["shortcuts"].toMap(); };
                    check(keys()["flip"] == "F" && keys()["back"] == "Left" && keys().size() == 24 &&
                              keys()["typeMove"] == "Ctrl+L" && keys()["boardOnly"] == "Ctrl+B" &&
                              keys()["fullScreen"] == "F11" && keys()["presentation"] == "F5",
                          "Every shortcut has its default");
                    check(c.keyName(Qt::Key_Shift, Qt::ShiftModifier).isEmpty() &&
                              c.keyName(Qt::Key_F, int(Qt::ControlModifier | Qt::ShiftModifier)) ==
                                  "Ctrl+Shift+F",
                          "A pressed key is named, a lone modifier is not");
                    auto *dialog = window->findChild<QObject *>("shortcutsDialog");
                    QMetaObject::invokeMethod(dialog, "open");
                    QTest::qWait(150);
                    dialog->setProperty("listening", "flip");
                    if (auto *catcher = window->findChild<QQuickItem *>("shortcutCatcher"))
                        catcher->forceActiveFocus();
                    QTest::keyClick(window, Qt::Key_J, Qt::ControlModifier);
                    QTest::qWait(50);
                    check(keys()["flip"] == "Ctrl+J" && dialog->property("listening").toString().isEmpty(),
                          "Pressing a combination in the dialog assigns it");
                    QMetaObject::invokeMethod(dialog, "assign", Q_ARG(QVariant, "flip"),
                                              Q_ARG(QVariant, "Left"));
                    check(keys()["flip"] == "Ctrl+J" &&
                              dialog->property("problem").toString().contains("Left"),
                          "A combination already used elsewhere is refused, and said so");
                    QMetaObject::invokeMethod(dialog, "close");
                    QTest::qWait(150);
                    window->setProperty("page", 2);
                    QTest::qWait(50);
                    const bool before = c.state()["flipped"].toBool();
                    QTest::keyClick(window, Qt::Key_J, Qt::ControlModifier);
                    QTest::qWait(50);
                    const bool turned = c.state()["flipped"].toBool() != before;
                    QTest::keyClick(window, Qt::Key_F);
                    QTest::qWait(50);
                    check(turned && c.state()["flipped"].toBool() != before,
                          "The new combination flips the board, and the old one no longer does");
                    c.setShortcut("flip", "");
                    check(keys()["flip"] == "F" && !c.setShortcut("nope", "X").isEmpty(),
                          "Default restores the original; unknown actions are refused");
                    c.resetShortcuts();
                }
                {
                    auto *coordinates = window->findChild<QObject *>("coordinatesDialog");
                    check(coordinates && QMetaObject::invokeMethod(coordinates, "open") &&
                              QMetaObject::invokeMethod(coordinates, "start"),
                          "The coordinates exercise opens and starts");
                    QTest::qWait(50);
                    const auto target = coordinates->property("target").toString();
                    QVariant right, wrong, name;
                    QMetaObject::invokeMethod(coordinates, "answer", Q_RETURN_ARG(QVariant, wrong),
                                              Q_ARG(QVariant, target == "a1" ? "h8" : "a1"));
                    QMetaObject::invokeMethod(coordinates, "answer", Q_RETURN_ARG(QVariant, right),
                                              Q_ARG(QVariant, target));
                    check(target.size() == 2 && !wrong.toBool() && right.toBool() &&
                              coordinates->property("score") == 1 && coordinates->property("errors") == 1 &&
                              coordinates->property("target").toString() != target,
                          "A right square scores and asks another; a wrong one counts as a mistake");
                    QMetaObject::invokeMethod(coordinates, "stop");
                    coordinates->setProperty("blackSide", true);
                    QMetaObject::invokeMethod(coordinates, "squareName", Q_RETURN_ARG(QVariant, name),
                                              Q_ARG(QVariant, 0));
                    check(coordinates->property("best") == 1 && name == "h1" &&
                              !coordinates->property("running").toBool(),
                          "Stopping keeps the best run, and Black's view starts from h1");
                    const auto known = c.coordinateStats();
                    check(known[target].toMap()["n"] == 1 && known[target].toMap()["errors"] == 1,
                          "The exercise remembers how each square went");
                    coordinates->setProperty("blackSide", false);
                    QMetaObject::invokeMethod(coordinates, "close");
                    QTest::qWait(50);
                }
                auto *reviewDialog = window->findChild<QObject *>("reviewDialog");
                QMetaObject::invokeMethod(reviewDialog, "open");
                QMetaObject::invokeMethod(reviewDialog, "explain", Q_ARG(QVariant, 0));
                QTest::qWait(80);
                auto *explanationDialog = window->findChild<QObject *>("reviewExplanationDialog");
                check(explanationDialog && explanationDialog->property("visible").toBool() &&
                          explanationDialog->property("details").toMap()["available"].toBool(),
                      "Explanation dialog opens with real analysis facts");
                if (qEnvironmentVariableIsSet("T64_EXPLANATION_SCREENSHOT")) {
                    window->resize(960, 640);
                    QTest::qWait(100);
                    check(window->grabWindow().save(qEnvironmentVariable("T64_EXPLANATION_SCREENSHOT")),
                          "Explanation screenshot saved");
                }
                auto *lineChoice = window->findChild<QObject *>("reviewLineChoice");
                lineChoice->setProperty("currentIndex", 1);
                QTest::qWait(30);
                check(explanationDialog->property("details").toMap()["uci"] == alternative["uci"],
                      "Changing the explanation choice displays the pre-move engine line");
                lineChoice->setProperty("currentIndex", 0);
                QTest::qWait(30);
                int originalTab = 0;
                for (int i = 0; i < c.tabs().size(); ++i)
                    if (c.tabs()[i].toMap()["active"].toBool())
                        originalTab = i;
                const auto originalTabs = c.tabs().size();
                auto *openLine = window->findChild<QQuickItem *>("openReviewLineButton");
                check(openLine && openLine->isVisible() && openLine->isEnabled(),
                      "Review line button is accessible");
                QTest::mouseClick(
                    window, Qt::LeftButton, Qt::NoModifier,
                    openLine->mapToScene(QPointF(openLine->width() / 2, openLine->height() / 2)).toPoint());
                QTest::qWait(60);
                check(c.tabs().size() == originalTabs + 1 && !explanationDialog->property("visible").toBool(),
                      "Clicking the review line button opens an independent study and closes the dialog");
                c.step(2);
                check(c.state()["fen"] == actual["steps"].toList().last().toMap()["fen"],
                      "Opened study reaches the exact explained terminal position");
                c.switchTab(originalTab);
                check(c.state()["fen"] == beforeExplanation["fen"] && c.review() == reviewBeforeExplanation,
                      "Returning to original study preserves position and review results");
                c.closeTab(originalTabs);
                // The first played move is known, independent of Stockfish's chosen reply.
                const QStringList motifFens{"4k3/5q2/8/8/2N5/8/8/4K3 w - - 0 1",
                                            "4k3/4n3/8/8/8/8/8/K1R5 w - - 0 1"};
                const QStringList motifMoves{"c4d6", "c1e1"};
                const QStringList motifLabels{"Fourchette", "Clouage au roi"};
                const QStringList motifMarks{"[%cal Gd6e8,Gd6f7]", "[%csl Ye1,Ye7,Ye8]"};
                for (int fixture = 0; fixture < motifFens.size(); ++fixture) {
                    const int fixtureTab = c.tabs().size();
                    c.setPosition(motifFens[fixture], false);
                    c.move(motifMoves[fixture]);
                    c.setComment("Original tactical study");
                    const auto fixtureFen = c.state()["fen"];
                    c.analyseGame(100);
                    timer.restart();
                    while (c.reviewState()["running"].toBool() && timer.elapsed() < 12000)
                        QTest::qWait(20);
                    check(!c.reviewState()["running"].toBool() && c.review().size() == 1,
                          "Stockfish completes the tactical fixture review");
                    const auto fixtureReview = c.review();
                    const auto details = c.explainReview(0, false);
                    const auto steps = details["steps"].toList();
                    check(details["available"].toBool() && !steps.empty(), "Tactical explanation available");
                    const auto first = steps.first().toMap();
                    check(first["facts"].toString().contains(motifLabels[fixture]) &&
                              first["facts"].toString().contains("aucun gain matériel forcé") &&
                              first["marks"].toString() == motifMarks[fixture],
                          "Played tactical move has exact marks and cautious explanation");
                    window->resize(960, 640);
                    QMetaObject::invokeMethod(reviewDialog, "open");
                    QMetaObject::invokeMethod(reviewDialog, "explain", Q_ARG(QVariant, 0));
                    QTest::qWait(100);
                    if (fixture == 0 && qEnvironmentVariableIsSet("T64_TACTICS_SCREENSHOT"))
                        check(window->grabWindow().save(qEnvironmentVariable("T64_TACTICS_SCREENSHOT")),
                              "Small-screen tactical explanation screenshot saved");
                    check(openLine->isVisible() && openLine->isEnabled(),
                          "Tactical copy button accessible at 960x640");
                    const int copyTab = c.tabs().size();
                    QTest::mouseClick(
                        window, Qt::LeftButton, Qt::NoModifier,
                        openLine->mapToScene(QPointF(openLine->width() / 2, openLine->height() / 2))
                            .toPoint());
                    QTest::qWait(80);
                    check(c.tabs().size() == copyTab + 1 && !explanationDialog->property("visible").toBool(),
                          "Real click creates tactical copy");
                    c.navigate(1);
                    const auto marks = c.state()["arrows"].toList();
                    check(c.state()["comment"].toString().contains(motifLabels[fixture]) &&
                              c.state()["comment"].toString().contains(motifMarks[fixture]) &&
                              marks.size() == (fixture == 0 ? 2 : 3),
                          "Copy displays tactical text and parsed board marks");
                    for (const auto &mark : marks) {
                        const auto m = mark.toMap();
                        check(fixture == 0 ? m["color"] == "G" && m["from"] == "d6" &&
                                                 (m["to"] == "e8" || m["to"] == "f7")
                                           : m["color"] == "Y" && m["from"] == m["to"],
                              "Attacks are arrows and pin alignments are square marks");
                    }
                    QTest::qWait(50);
                    if (fixture == 0 && qEnvironmentVariableIsSet("T64_TACTICS_BOARD_SCREENSHOT"))
                        check(window->grabWindow().save(qEnvironmentVariable("T64_TACTICS_BOARD_SCREENSHOT")),
                              "Tactical board screenshot saved");
                    const auto exportPath = dir.path() + "/tactical-" + QString::number(fixture) + ".pgn";
                    c.exportFile(exportPath);
                    QFile exported(exportPath);
                    check(exported.open(QIODevice::ReadOnly), "Tactical copy exported");
                    const auto restored = t64::parsePgn(exported.readAll().toStdString());
                    check(restored.size() == 1 && restored[0].nodes[1].comment.find(
                                                      motifMarks[fixture].toStdString()) != std::string::npos,
                          "Exported tactical copy retains graphical annotations");
                    c.switchTab(fixtureTab);
                    check(c.state()["fen"] == fixtureFen && c.review() == fixtureReview &&
                              c.state()["comment"] == "Original tactical study" &&
                              c.state()["arrows"].toList().empty(),
                          "Original tactical study and its review remain untouched");
                    c.closeTab(copyTab);
                    c.switchTab(originalTab);
                    c.closeTab(fixtureTab);
                }
                {
                    // Le pourquoi : un cavalier posé là où un pion le prend.
                    const int whyTab = c.tabs().size();
                    c.setPosition("4k3/ppp5/3p4/8/8/5N2/PPP5/4K3 w - - 0 1", false);
                    c.move("f3e5");
                    c.analyseGame(5000, false, 8); // une profondeur, pas un temps : la suite ne dépend pas de la machine
                    timer.restart();
                    while (c.reviewState()["running"].toBool() && timer.elapsed() < 12000)
                        QTest::qWait(20);
                    const auto details = c.explainReview(0, false);
                    const auto why = details["why"].toString();
                    if (!why.contains("cavalier en e5"))
                        qWarning("explication reçue : %s", qPrintable(why));
                    check(why.contains("en prise") && why.contains("cavalier en e5") &&
                              why.contains("dxe5") && why.contains("de matériel"),
                          "The review says why: the knight was left en prise and the pawn takes it");
                    const auto first = details["steps"].toList().value(0).toMap();
                    check(first["facts"].toString().contains("Pièce en prise") &&
                              first["marks"].toString() == "[%cal Rd6e5]",
                          "The hanging piece is named in the steps and drawn in red");
                    check(!why.contains("Sur l’échiquier"),
                          "A knight move that changes no pawn says nothing of structure");
                    check(c.explainReview(0, true)["why"] == details["why"],
                          "The verdict is the same whichever line is displayed");
                    c.switchTab(originalTab);
                    c.closeTab(whyTab);
                }
                c.setPreference("language", "en");
                check(c.explainReview(0, false)["steps"].toList().value(0).toMap()["side"] == "White",
                      "Explanations follow the interface language");
                // L'espagnol : son catalogue, les boutons standard de Qt, et le guide anglais.
                c.setPreference("language", "es");
                check(c.uiText("Bibliothèque") == "Biblioteca" && c.uiText("Close") == "Cerrar" &&
                          c.explainReview(0, false)["steps"].toList().value(0).toMap()["side"] == "Blancas" &&
                          c.userGuide().startsWith("## Getting started"),
                      "Spanish: its catalogue, Qt's buttons, and the English guide");
                // Les langues ajoutées : leur catalogue, leurs boutons, l'anglais à défaut.
                for (const auto &[code, library, close] :
                     {std::tuple{"de", "Bibliothek", "Schließen"}, {"it", "Libreria", "Chiudi"},
                      {"pt", "Biblioteca", "Fechar"}, {"nl", "Bibliotheek", "Sluiten"},
                      {"pl", "Biblioteka", "Zamknij"}, {"cs", "Knihovna", "Zavřít"}}) {
                    c.setPreference("language", code);
                    check(c.uiText("Bibliothèque") == library && c.uiText("Close") == close,
                          QString("Language %1: its catalogue and Qt's buttons").arg(code).toUtf8().constData());
                }
                c.setPreference("language", "auto");
                window->resize(1440, 940);
                c.annotateReview();
                check(c.state()["comment"].toString().contains("[%eval"),
                      "Review annotations persist to PGN");
                {
                    const auto report = dir.filePath("report.pdf");
                    c.exportReviewPdf(QUrl::fromLocalFile(report).toString());
                    QFile pdf(report);
                    check(pdf.open(QIODevice::ReadOnly) && pdf.read(5) == "%PDF-" && pdf.size() > 20000,
                          "The analysis report is written as a PDF with its graph");
                }
                c.analyseGame(500);
                c.newGame();
                QTest::qWait(80);
                check(!c.reviewState()["running"].toBool() && c.review().empty(),
                      "Changing study cancels review and clears stale results");
                {
                    // Finales : chaque position est légale et s'installe pour le bon camp.
                    auto *endgames = window->findChild<QObject *>("endgamesDialog");
                    const auto list = endgames ? endgames->property("positions").toList() : QVariantList();
                    bool legal = list.size() >= 8;
                    for (const auto &value : list) {
                        const auto entry = value.toMap();
                        try {
                            const auto board = t64::checkedBoard(entry["fen"].toString().toStdString());
                            legal &= (board.sideToMove() == chess::Color::WHITE) == entry["white"].toBool() &&
                                     !board.inCheck();
                        } catch (const std::exception &) {
                            legal = false;
                        }
                    }
                    check(legal,
                          "Every endgame is a legal position, with the player to move and not in check");
                    // Handicap : la tour a du moteur (Blancs) disparaît, et son grand roque avec.
                    QMetaObject::invokeMethod(window, "applyOdds", Q_ARG(QVariant, 3), Q_ARG(QVariant, true));
                    check(c.state()["fen"].toString() == "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/1NBQKBNR w Kkq - 0 1",
                          "Rook odds remove the engine's rook and its castling");
                    const auto savedEngine = c.preferences()["enginePath"];
                    c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
                    if (!c.preferences()["enginePath"].toString().isEmpty()) {
                        QMetaObject::invokeMethod(endgames, "start", Q_ARG(QVariant, 6));
                        check(c.state()["playing"].toBool() && c.state()["flipped"].toBool() &&
                                  c.state()["fen"].toString().startsWith("4k3/8/8/4P3/4K3/8/8/8 b"),
                              "Starting an endgame sets the position and plays the engine, board turned for "
                              "Black");
                        c.stopPlaying();
                        c.closeTab(c.tabs().size() - 1);
                    }
                    c.setPreference("enginePath", savedEngine);
                }
                c.move("e2e4");
                c.move("e7e5");
                c.navigate(1);
                c.move("c7c5");
                c.setComment("Before queue snapshot");
                c.enqueueAnalysis(true, 100);
                c.move("g1f3");
                c.setComment("Study edited while analysis runs");
                const auto editingFen = c.state()["fen"];
                timer.restart();
                while (timer.elapsed() < 10000 &&
                       (c.analysisQueue()->jobs().empty() ||
                        c.analysisQueue()->jobs().first().toMap()["status"] == "queued" ||
                        c.analysisQueue()->jobs().first().toMap()["status"] == "running"))
                    QTest::qWait(20);
                check(!c.analysisQueue()->jobs().empty() &&
                          c.analysisQueue()->jobs().first().toMap()["status"] == "completed" &&
                          c.analysisQueue()->jobs().first().toMap()["total"].toInt() == 4 &&
                          c.state()["fen"] == editingFen &&
                          c.state()["comment"] == "Study edited while analysis runs",
                      "Background branch analysis leaves the current study intact");
                auto *queueDialog = window->findChild<QObject *>("analysisQueueDialog");
                const auto previousSize = window->size();
                window->resize(960, 720);
                // L'écran lui-même avant d'ouvrir quoi que ce soit : c'est la seule façon
                // de juger sa mise en page autrement qu'en la relisant.
                const auto screen = qEnvironmentVariable("T64_BOARD_SCREENSHOT");
                if (!screen.isEmpty()) {
                    auto board = window->contentItem()->grabToImage();
                    check(bool(board), "Prepare analysis screen capture");
                    QSignalSpy drawn(board.data(), &QQuickItemGrabResult::ready);
                    check(drawn.wait(3000) && board->saveToFile(screen), "Capture the analysis screen");
                }
                QMetaObject::invokeMethod(queueDialog, "open");
                QTest::qWait(80);
                const auto screenshot = qEnvironmentVariable("T64_ANALYSIS_SCREENSHOT");
                if (!screenshot.isEmpty()) {
                    auto capture = window->contentItem()->grabToImage();
                    check(bool(capture), "Prepare populated analysis capture");
                    QSignalSpy ready(capture.data(), &QQuickItemGrabResult::ready);
                    check(ready.wait(3000) && capture->saveToFile(screenshot),
                          "Capture populated background analysis dialog");
                }
                QMetaObject::invokeMethod(queueDialog, "close");
                window->resize(previousSize);
                c.closeTab(c.state()["activeTab"].toInt());
                c.switchTab(0);
            }
            c.exportStudyPdf(dir.path() + "/study.pdf");
            QFile pdf(dir.path() + "/study.pdf");
            check(pdf.open(QIODevice::ReadOnly) && pdf.read(5) == "%PDF-", "PDF study exported");
            c.exportDiagram(dir.path() + "/diagram.png");
            QImage diagram(dir.path() + "/diagram.png");
            check(!diagram.isNull() && diagram.size() == QSize(832, 832), "Styled PNG diagram exported");
            {
                // Une partie animée en GIF : une image par coup, et la dernière se relit.
                Controller animator(dir.path() + "/gif");
                for (const char *uci : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6"})
                    animator.move(uci);
                animator.exportGif(dir.path() + "/game.gif", 50);
                QImageReader gif(dir.path() + "/game.gif");
                const int frames = gif.imageCount();
                QImage last;
                for (int i = 0; i < frames; ++i)
                    last = gif.read();
                check(frames == 7 && !last.isNull() && last.width() == last.height(), "Game animated as a GIF");
                check(t64::readDiagram(last).startsWith("r1bqkbnr/1ppp1ppp/p1n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R"),
                      "The last GIF frame shows the final position");
            }
            {
                // Un diagramme exporté se relit, quel que soit le jeu de pièces et le sens.
                Controller reader(dir.path() + "/diagram-reader");
                QStringList misread;
                QSignalSpy readerMessages(&reader, &Controller::message);
                for (const auto *fen : {"r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N2N2/PP2BPPP/R2QKB1R w KQ - 0 1",
                                        "8/5pk1/6p1/3R4/1r5P/6P1/5PK1/8 w - - 0 1"}) {
                    reader.setFen(fen);
                    for (const bool flipped : {false, true}) {
                        if (flipped)
                            reader.flip();
                        for (const auto *set : {"cburnett", "merida", "pixel", "spatial"}) {
                            reader.setPreference("pieceStyle", set);
                            reader.exportDiagram(dir.path() + "/read.png");
                            const auto read = reader.readDiagramImage(dir.path() + "/read.png");
                            if (read.section(' ', 0, 0) != QString(fen).section(' ', 0, 0))
                                misread << QString("%1 %2 %3: %4 %5")
                                               .arg(fen, set, flipped ? "flipped" : "", read,
                                                    readerMessages.isEmpty()
                                                        ? QString()
                                                        : readerMessages.last()[0].toString());
                        }
                        if (flipped)
                            reader.flip();
                    }
                }
                if (!misread.isEmpty())
                    qWarning() << misread;
                check(misread.isEmpty(), "An exported diagram is read back into the same position");
                // Une capture d'écran entière : l'échiquier est trouvé au milieu du reste.
                QStringList missed;
                for (const auto *set : {"cburnett", "merida"})
                    for (const QPoint at : {QPoint(300, 140), QPoint(37, 251)}) {
                        reader.setPreference("pieceStyle", set);
                        reader.setPosition("r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N2N2/PP2BPPP/R2QKB1R w KQ - 0 1", false);
                        reader.exportDiagram(dir.path() + "/screen.png");
                        QImage screen(1500, 1000, QImage::Format_RGB32);
                        screen.fill(QColor("#262421"));
                        QPainter painter(&screen);
                        painter.fillRect(1100, 0, 400, 1000, QColor("#3a3733"));
                        painter.setPen(Qt::white);
                        painter.setFont(QFont("DejaVu Sans", 18));
                        for (int line = 0; line < 12; ++line)
                            painter.drawText(1120, 60 + line * 40, QString("%1. Nf3 d5 c4 e6 Nc3").arg(line + 1));
                        painter.drawImage(QRect(at, QSize(700, 700)), QImage(dir.path() + "/screen.png"));
                        painter.end();
                        const auto read = t64::readDiagram(screen);
                        if (!read.startsWith("r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N2N2/PP2BPPP/R2QKB1R"))
                            missed << QString("%1 %2,%3: %4").arg(set).arg(at.x()).arg(at.y()).arg(read);
                    }
                if (!missed.isEmpty())
                    qWarning() << missed;
                check(missed.isEmpty(), "The board is found inside a whole screenshot");
            }
            c.identifyOpening();
            check(!c.state()["tags"].toMap()["ECO"].toString().isEmpty(), "Opening tags persisted");
            c.newChess960(518);
            check(c.state()["chess960"].toBool(), "Create Chess960 study");
            c.setPosition("k7/8/8/8/8/8/8/6KR w H - 0 1", true);
            c.clickSquare("g1");
            c.clickSquare("h1");
            check(c.state()["node"].toInt() == 1, "Chess960 castle by clicking own rook");
            c.newGame();
            c.startLocalGame(std::numeric_limits<int>::max(), std::numeric_limits<int>::max(), 0, true);
            check(c.state()["tags"].toMap()["TimeControl"] == "10800+120",
                  "Clock metadata uses bounded values without integer overflow");
            c.stopPlaying();
            c.startLocalGame(1, 2, 0, true);
            // Sur une machine chargée, un coup prend parfois plus d'une seconde : on compare la
            // pendule au temps réellement passé, pas à une valeur fixe.
            QElapsedTimer thinking;
            thinking.start();
            QTest::qWait(150);
            check(c.state()["clockRunning"].toBool(), "Local clock starts");
            c.move("e2e4");
            const auto clock = c.state()["whiteClock"].toString().split(':');
            const int left = clock.value(0).toInt() * 60 + clock.value(1).toInt();
            check(left < 62 && left >= 61 - int(thinking.elapsed() / 1000), "Increment applied after completed move");
            c.move("e7e5");
            c.takeBack();
            check(c.state()["node"].toInt() == 1 && c.state()["clockRunning"].toBool() &&
                      !c.state()["canForward"].toBool(),
                  "Take back removes the last move and keeps the clock running");
            c.stopPlaying();
            check(!c.state()["clockRunning"].toBool(), "Stopping game stops clock");
            // Délai simple, Bronstein, période : trois façons de rendre le temps.
            c.newGame();
            c.startTimedGame(1, 2, 0, true, "delay", 0, 0);
            QTest::qWait(300);
            c.move("e2e4");
            check(c.state()["whiteClock"].toString() == "1:00" &&
                      c.state()["tags"].toMap()["TimeControl"] == "60d2",
                  "A simple delay is not counted against the clock");
            c.stopPlaying();
            c.newGame();
            c.startTimedGame(1, 5, 0, true, "bronstein", 0, 0);
            QTest::qWait(300);
            c.move("e2e4");
            check(c.state()["whiteClock"].toString() == "1:00", "Bronstein gives back only the time used");
            c.stopPlaying();
            c.newGame();
            c.startTimedGame(1, 0, 0, true, "fischer", 1, 1);
            c.move("e2e4");
            check(c.state()["whiteClock"].toString().startsWith("1:5") ||
                      c.state()["whiteClock"].toString() == "2:00",
                  "A new period adds its time after the last move of the previous one");
            check(c.state()["tags"].toMap()["TimeControl"] == "1/60+0:60", "The period is written in the PGN");
            c.stopPlaying();
            c.newGame();
            c.move("e2e4");
            c.move("e7e5");
            c.navigate(1);
            c.move("c7c5");
            {
                const auto tree = c.variationTree();
                const auto nodes = tree["nodes"].toList();
                const auto c5 = std::find_if(nodes.begin(), nodes.end(), [](const QVariant &n) { return n.toMap()["text"].toString().endsWith("c5"); });
                check(nodes.size() == 3 && tree["edges"].toList().size() == 2 && tree["rows"].toInt() == 2 && tree["columns"].toInt() == 3 &&
                          c5 != nodes.end() && c5->toMap()["x"].toInt() == 2 && c5->toMap()["y"].toInt() == 1 && c5->toMap()["current"].toBool() &&
                          c5->toMap()["text"].toString().startsWith("1…"),
                      "The variation tree puts a side line on its own row, under the move it leaves");
            }
            c.newGame();
            c.move("e2e4");
            c.move("e7e5");
            c.playFromHere(true);
            check(c.state()["playing"].toBool() && c.state()["node"].toInt() == 2 &&
                      c.state()["tags"].toMap()["Event"].toString().contains("? – ?"),
                  "A game is resumed against the engine from the position shown");
            c.stopPlaying();
            c.setPreference("reviewAfterGame", false);
            c.newGame();
            c.startLocalGame(5, 0, 0, true);
            for (const char *m : {"f2f3", "e7e5", "g2g4", "d8h4"})
                c.move(m);
            check(!c.state()["playing"].toBool() && !c.reviewState()["running"].toBool(),
                  "Finished game without automatic review when disabled");
            c.setPreference("reviewAfterGame", true);
            // Le nuage de Lichess est désactivé d'office : aucune position ne part sans accord.
            check(!c.preferences()["cloudEval"].toBool() && c.cloudEval().isEmpty(),
                  "Cloud evaluation is off until chosen");
            c.setPreference("cloudEval", true);
            check(c.preferences()["cloudEval"].toBool(), "Cloud evaluation can be enabled");
            c.setPreference("cloudEval", false);
            // Exercise every new dialog including small window layout and keyboard capture.
            for (const auto &name :
                 QStringList{"positionEditor", "reviewDialog", "settingsDialog",
                             "updatesDialog", "compareDialog", "tournamentDialog", "analysisQueueDialog"}) {
                QObject *dialog = window->findChild<QObject *>(name);
                check(dialog, "Feature dialog exists");
                QMetaObject::invokeMethod(dialog, "open");
                QTest::qWait(30);
                QMetaObject::invokeMethod(dialog, "close");
            }
            window->resize(960, 640);
            for (int page = 0; page < 7; ++page) {
                auto *nav = visualItem(window->contentItem(), "sectionNav" + QString::number(page));
                check(nav && nav->mapToScene(QPointF(nav->width(), nav->height())).x() <= window->width(),
                      "Numbered navigation remains visible in a small window");
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                                  nav->mapToScene(QPointF(nav->width() / 2, nav->height() / 2)).toPoint());
                QTest::qWait(20);
                check(window->property("page").toInt() == page, "Navigation opens the requested section");
                if (page == 2) {
                    auto *panel = window->findChild<QQuickItem *>("analysisPanel");
                    check(panel && panel->mapToScene(QPointF(panel->width(), panel->height())).x() <=
                                       window->width(),
                          "Analysis panel fits the smallest supported window");
                    auto *board = window->findChild<QQuickItem *>("chessboard");
                    check(board && board->width() >= 200 &&
                              board->mapToScene(QPointF(board->width(), board->height())).y() <
                                  window->height(),
                          "Board remains usable at minimum window height");
                    auto *actions = window->findChild<QQuickItem *>("positionActions");
                    check(actions && actions->mapToScene(QPointF(actions->width(), actions->height())).y() <=
                                         window->height() - 32,
                          "Position tools fit above the footer");
                }
            }
            const auto savedBackground = c.preferences()["backgroundColor"];
            c.setPreference("lightTheme", true);
            c.setPreference("backgroundColor", "");
            window->setProperty("page", 0);
            QTest::qWait(30);
            check(c.preferences()["accentColor"].toString() == "#1f5fa8", "Light default accent is readable");
            c.setPreference("accentColor", "#315ac4");
            c.setPreference("lightTheme", false);
            check(c.preferences()["accentColor"].toString() == "#315ac4",
                  "User accent survives theme changes");
            c.setPreference("backgroundColor", savedBackground);
            check(warnings.empty(), "New pages and dialogs have no QML warnings");
            c.switchTab(0);
            c.saveGame();
            const auto backupFolder = c.updater()->beforeInstall();
            check(QFileInfo::exists(backupFolder + "/session.json") &&
                      QFileInfo::exists(backupFolder + "/preferences.json"),
                  "Pre-update backup includes session and preferences");
            {
                t64::Database snapshot(backupFolder + "/library.sqlite");
                check(snapshot.stats()["games"] == c.stats()["games"] && snapshot.integrity() == "ok",
                      "Pre-update database backup is coherent and complete");
            }
            c.automaticBackup();
            QElapsedTimer backupTimer;
            backupTimer.start();
            while (!c.preferences()["lastBackup"].toDateTime().isValid() && backupTimer.elapsed() < 5000)
                QTest::qWait(20);
            check(c.preferences()["lastBackup"].toDateTime().isValid(),
                  "Background automatic backup completes");
        }
        {
            Controller c(dir.path() + "/features");
            check(c.tabs().size() >= 3, "All study tabs recovered");
            check(c.state()["node"].toInt() == 2, "Active tab position recovered");
            check(c.preferences()["background"].toString() == "#243257", "Appearance survives restart");
            check(c.state()["arrows"].toList().size() == 2, "PGN arrows survive restart");
        }
        {
            Controller c(dir.path() + "/search");
            QSignalSpy errors(&c, &Controller::message);
            const auto pgn = dir.path() + "/search.pgn";
            QFile fixture(pgn);
            check(fixture.open(QIODevice::WriteOnly), "Open paginated PGN fixture");
            for (int i = 0; i < 405; ++i)
                fixture.write(QString("[Event \"Fixture %1\"]\n[White \"Alice\"]\n[Black \"Rival\"]\n"
                                      "[ECO \"%2\"]\n\n1.e4 %3 *\n\n")
                                  .arg(i)
                                  .arg(i % 2 ? "C00" : "B90")
                                  .arg(i % 2 ? "e6" : "c5")
                                  .toUtf8());
            fixture.close();
            emit c.content()->ready(pgn, {{"id", "local-fixture"}, {"title", "Search base"}});
            auto waitSearch = [&] {
                check(QTest::qWaitFor([&] { return !c.busy() && !c.librarySearching(); }, 5000),
                      "Background search finishes");
            };
            waitSearch();
            check(c.sources().size() == 1 && c.importHistory().size() == 1 &&
                      c.stats()["games"].toInt() == 405,
                  "Downloaded source enters real import pipeline");
            const auto sourceId = c.sources().first().toMap()["id"];
            c.searchLibrary({}, {}, false, false, false, {{"sourceId", sourceId}});
            waitSearch();
            const auto first = c.games();
            check(first.size() == 200 && c.libraryHasNext() && c.libraryPage() == 1,
                  "Library starts with one bounded page");
            c.nextLibraryPage();
            waitSearch();
            const auto second = c.games();
            check(second.size() == 200 && c.libraryHasNext() && c.libraryPage() == 2 &&
                      second.first().toMap()["id"] != first.first().toMap()["id"],
                  "Next cursor page");
            c.nextLibraryPage();
            waitSearch();
            check(c.games().size() == 5 && !c.libraryHasNext() && c.libraryPage() == 3,
                  "Last page has no phantom next page");
            c.previousLibraryPage();
            waitSearch();
            check(c.games() == second, "Previous page restores its exact cursor");
            for (int i = 0; i < 25; ++i)
                c.searchLibrary("missing " + QString::number(i), {}, false, false, false, {});
            c.searchLibrary("Alice", {}, false, false, false,
                            {{"sourceId", sourceId},
                             {"openingName", "sicilienne"},
                             {"player", "Rival"},
                             {"colour", "black"}});
            waitSearch();
            check(c.games().size() == 200 && c.libraryHasNext() && c.libraryPage() == 1,
                  "Only the latest rapid combined search is displayed");
            for (const auto &row : c.games())
                check(row.toMap()["eco"] == "B90", "French opening alias limits ECO family");
            c.nextLibraryPage();
            waitSearch();
            check(c.games().size() == 3 && !c.libraryHasNext(), "Opening filter survives pagination");
            c.searchLibrary("Alice", {}, false, false, false, {});
            c.cancelLibrarySearch();
            QTest::qWait(80);
            check(!c.librarySearching() && c.games().empty() && !c.libraryHasNext(),
                  "Canceled result cannot repopulate the library");
            c.searchLibrary("Fixture 404", {}, false, false, false, {});
            waitSearch();
            check(c.games().size() == 1, "A new search works after cancellation");
            c.searchLibrary({}, {}, false, false, false, {{"ecoFrom", "invalid"}});
            waitSearch();
            // Le texte dépend de la langue depuis qu'il passe par la traduction : on
            // vérifie qu'il dit l'échec, pas qu'il le dit en français.
            check(c.games().empty() && c.librarySearchStatus() == c.uiText("Recherche impossible."),
                  "Worker error clears stale rows and reaches the user");
            c.searchLibrary({}, {}, false, false, false, {{"openingName", "française"}});
            waitSearch();
            check(c.games().size() == 200 && c.games().first().toMap()["eco"] == "C00",
                  "Search recovers after an invalid filter");
            // Une famille se cherche en début de nom, un fragment de variante n'importe
            // où : « Najdorf » n'apparaît qu'au milieu de « Sicilian Defense: Najdorf
            // Variation ». Les deux branches sont éprouvées, car une variable de boucle
            // masquait le drapeau qui les distingue et la seconde ne servait jamais.
            const auto variant = c.openingFilters({{"openingName", "najdorf"}});
            check(variant["openingCodes"].toStringList().contains("B90"),
                  "A variant fragment is found in the middle of an opening name");
            const auto whole = c.openingFilters({{"openingName", "sicilienne"}});
            check(whole["openingCodes"].toStringList().contains("B90") &&
                      !whole["openingCodes"].toStringList().contains("C00"),
                  "A family name matches the start of the name and nothing else");
            check(Controller::lichessStudy("https://lichess.org/study/AbCd1234") ==
                          QStringList{"AbCd1234", ""} &&
                      Controller::lichessStudy(" lichess.org/study/AbCd1234/WxYz5678#12 ") ==
                          QStringList{"AbCd1234", "WxYz5678"} &&
                      Controller::lichessStudy("https://lichess.org/study").isEmpty() &&
                      Controller::lichessStudy("https://lichess.org/AbCd1234").isEmpty() &&
                      Controller::lichessStudy("https://evil.test/lichess.org/study/AbCd1234").isEmpty(),
                  "A Lichess study link names the study and, if present, one chapter");
            check(t64::OnlineGames::studyUrl("AbCd1234", "").toString() ==
                          "https://lichess.org/api/study/"
                          "AbCd1234.pgn?comments=true&variations=true&clocks=false" &&
                      t64::OnlineGames::studyUrl("AbCd1234", "WxYz5678").path() ==
                          "/api/study/AbCd1234/WxYz5678.pgn" &&
                      !t64::OnlineGames::studyUrl("../secret", "").isValid() &&
                      !t64::OnlineGames::studyUrl("AbCd1234", "x").isValid(),
                  "A study is fetched from the PGN export, with comments and variations, and nothing else");
            check(Controller::lichessGameId("https://lichess.org/AbCd1234") == "AbCd1234" &&
                      Controller::lichessGameId(" lichess.org/AbCd1234/black#42 ") == "AbCd1234" &&
                      Controller::lichessGameId("https://lichess.org/AbCd1234wxyz") == "AbCd1234" &&
                      Controller::lichessGameId("https://lichess.org/training").isEmpty() &&
                      Controller::lichessGameId("https://lichess.org/@/someone").isEmpty() &&
                      Controller::lichessGameId("1. e4 e5 https://lichess.org/AbCd1234").isEmpty() &&
                      Controller::lichessGameId("https://evil.test/lichess.org/AbCd1234").isEmpty(),
                  "A pasted Lichess game link is recognised, and nothing else is");
            // Parcourir la liste depuis l'analyse : l'aperçu lit la partie sans la
            // charger, et la navigation la remplace dans l'onglet courant.
            c.searchLibrary("Fixture 404", {}, false, false, false, {});
            waitSearch();
            {
                const auto only = c.games().first().toMap()["id"].toLongLong();
                const auto line = c.gameLine(only);
                check(line.size() > 1 && line.first().toMap()["san"].toString().isEmpty() &&
                          !line.at(1).toMap()["fen"].toString().isEmpty(),
                      "A preview line starts at the initial position and carries each FEN");
                check(c.squaresForFen(line.at(1).toMap()["fen"].toString(),
                                      line.at(1).toMap()["uci"].toString())
                              .size() == 64,
                      "A preview position fills the sixty-four squares");
                check(c.gameLine(-1).isEmpty(), "An unknown game previews as nothing at all");
            }
            c.searchLibrary({}, {}, false, false, false, {});
            waitSearch();
            const int listed = c.games().size();
            check(listed > 2, "The library lists enough games to walk through");
            c.loadGame(c.games().first().toMap()["id"].toLongLong());
            const int tabs = c.tabs().size();
            check(c.state()["gameIndex"].toInt() == 0 && c.state()["gameCount"].toInt() == listed,
                  "Analysis says where the open game sits in the list");
            c.stepGame(1);
            check(c.state()["gameIndex"].toInt() == 1 && c.tabs().size() == tabs,
                  "The next game takes the place of the open one instead of opening a tab");
            c.stepGame(-1);
            check(c.state()["gameIndex"].toInt() == 0, "And the previous one comes back");
            {
                QSignalSpy edge(&c, &Controller::message);
                c.stepGame(-1);
                check(edge.size() == 1 && edge.first().at(1).toBool() && c.state()["gameIndex"].toInt() == 0,
                      "The first game refuses to step back, and says so");
            }
            // Destruction also cancels and joins any outstanding worker.
            c.searchLibrary("Rival", {}, false, false, false, {});
        }
        {
            const auto folder = dir.path() + "/imports";
            QDir().mkpath(folder);
            const auto pgn = folder + "/local.pgn";
            QFile source(pgn);
            check(source.open(QIODevice::WriteOnly), "Create resumable GUI fixture");
            for (int i = 0; i < 15; ++i)
                source.write(QByteArray("[Event \"Resume ") + QByteArray::number(i) + "\"]\n1.e4 e5 *\n");
            source.close();
            auto waitImport = [](Controller &c) {
                QElapsedTimer timeout;
                timeout.start();
                while (c.busy() && timeout.elapsed() < 10000)
                    QTest::qWait(10);
                check(!c.busy(), "Import worker completed");
            };
            qint64 job = 0;
            {
                Controller c(folder);
                c.importResumable(pgn);
                check(c.resumableImport(), "Resumable worker state exposed");
                c.cancelTask();
                waitImport(c);
                job = c.importJobs().first().toMap()["id"].toLongLong();
                check(c.importJobs().first().toMap()["status"] == "paused", "GUI pauses import");
            }
            Controller c(folder);
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            QSignalSpy warnings(&engine, &QQmlEngine::warnings);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            check(!engine.rootObjects().empty(), "Import QML loads");
            auto *dialog = engine.rootObjects().first()->findChild<QObject *>("importsDialog");
            check(dialog && QMetaObject::invokeMethod(dialog, "open"), "Import manager opens");
            c.resumeImport(job);
            waitImport(c);
            QTest::qWait(30);
            check(c.importJobs().first().toMap()["status"] == "completed" &&
                      c.stats()["games"].toInt() == 15 && c.sources().first().toMap()["games"].toInt() == 15,
                  "GUI resumes persistent job and refreshes source/game lists");
            check(c.importProgress()["job"].toLongLong() == job, "Detailed progress belongs to current job");
            check(warnings.empty(), "Import dialog has no QML binding errors");
            c.forgetImport(job);
            check(c.importJobs().empty() && c.stats()["games"].toInt() == 15,
                  "GUI removes checkpoint without deleting games");
        }
        {
            Controller c(dir.path() + "/repertoire-ui");
            auto waitRepertoire = [&] {
                QElapsedTimer timeout;
                timeout.start();
                while ((c.busy() || c.repertoireState()["loading"].toBool()) && timeout.elapsed() < 10000)
                    QTest::qWait(5);
                check(!c.busy() && !c.repertoireState()["loading"].toBool(), "Repertoire workers completed");
            };
            c.move("e2e4");
            c.navigate(0);
            c.move("d2d4");
            c.saveGame();
            c.flip();
            c.createRepertoire("Débuts blancs", true);
            check(c.busy() && c.repertoireTask()["running"].toBool(),
                  "Repertoire creation runs off GUI thread");
            waitRepertoire();
            check(c.repertoires().size() == 1 && c.repertoireState()["positions"].toInt() == 1,
                  "Create named repertoire from study alternatives");
            auto id = c.repertoireState()["id"].toLongLong();
            {
                const int before = c.state()["node"].toInt();
                c.navigate(0);
                c.move("c2c4");
                const auto exit = c.repertoireExit();
                check(exit["name"] == "Débuts blancs" && !exit["inside"].toBool() && exit["mine"].toBool() &&
                          exit["move"].toString().endsWith("c4") && exit["expected"].toStringList().size() == 2,
                      "Leaving the repertoire is noticed, with the moves it expected");
                {
                    // Une adresse distante (dossier réseau du sélecteur) est refusée par un message,
                    // jamais par une exception qui fermerait le logiciel.
                    QSignalSpy refused(&c, &Controller::message);
                    const QString remote = "sftp://serveur/partie.pgn";
                    c.importBook(remote);
                    c.importLabeled(remote, "", true);
                    c.importReferenceFile(remote, "twic");
                    c.configureSync(remote, "phrase de passe", false);
                    check(c.readDiagramImage(remote).isEmpty() && refused.size() == 5 && !c.syzygyStatus(remote).isEmpty(),
                          "A remote address is refused with a message everywhere");
                }
                c.undo(); // la variante d'essai disparaît : la suite du test retrouve sa partie
                c.navigate(before);
            }
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            QSignalSpy warnings(&engine, &QQmlEngine::warnings);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            check(!engine.rootObjects().empty(), "Repertoire QML loads");
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(960, 640);
            auto *dialog = window->findChild<QObject *>("repertoiresDialog");
            check(dialog && QMetaObject::invokeMethod(dialog, "open"), "Repertoire manager opens");
            QTest::qWait(30);
            auto *selector = window->findChild<QQuickItem *>("repertoireSelector");
            check(selector && selector->width() > 100, "Repertoire selector renders at minimum window size");
            check(selector->property("currentText").toString() == "Débuts blancs",
                  "Selected repertoire name remains visible when dialog opens");
            const auto capture = qEnvironmentVariable("T64_REPERTOIRE_SCREENSHOT");
            if (!capture.isEmpty()) {
                const auto grab = window->contentItem()->grabToImage();
                QSignalSpy ready(grab.data(), &QQuickItemGrabResult::ready);
                check(ready.wait(3000), "Repertoire screenshot rendered");
                check(grab->saveToFile(capture), "Repertoire screenshot saved");
            }
            QMetaObject::invokeMethod(dialog, "close");
            // L'état de référence se lit juste avant l'exercice, et non vingt lignes plus
            // haut : la création du répertoire travaille hors du fil graphique, et les
            // interactions qui suivent peuvent déplacer l'étude courante. Capturé trop
            // tôt, il décrivait parfois autre chose que ce que l'exercice allait
            // remplacer, et la vérification échouait au gré du rythme de la machine.
            const auto previous = c.state();
            c.startRepertoireTraining(id);
            check(c.state()["training"].toBool() && c.state()["repertoireTraining"].toLongLong() == id &&
                      c.repertoireState()["moves"].toList().empty(),
                  "Position exercise is active and prepared answers are hidden");
            c.openBackup(dir.path() + "/repertoire-ui/library.sqlite");
            check(c.state()["training"].toBool() && c.repertoireState()["id"].toLongLong() == id,
                  "Changing library is refused during an active repertoire exercise");
            c.undo();
            c.move("a2a3");
            check(c.state()["node"].toInt() == 0, "Wrong repertoire reply and undo cannot advance exercise");
            c.move("d2d4");
            waitRepertoire();
            check(c.state()["trainingComplete"].toBool() && c.repertoireState()["reviews"].toInt() == 1 &&
                      c.repertoireState()["successes"].toInt() == 0,
                  "Alternative answer accepted, earlier failure recorded once");
            c.move("e2e4");
            waitRepertoire();
            check(c.repertoireState()["reviews"].toInt() == 1, "Completed exercise cannot be graded twice");
            c.finishTraining();
            check(c.state()["fen"] == previous["fen"] && c.state()["flipped"] == previous["flipped"] &&
                      c.state()["savedId"] == previous["savedId"],
                  "Leaving repertoire exercise restores study, orientation and saved identity");
            c.startRepertoireTraining(id, true);
            c.revealCard();
            c.move("e2e4");
            waitRepertoire();
            check(c.repertoireState()["successes"].toInt() == 0,
                  "Revealed answers are not counted as recall successes");
            c.startRepertoireTraining(id, true);
            c.move("e2e4");
            waitRepertoire();
            check(c.repertoireState()["reviews"].toInt() == 3 &&
                      c.repertoireState()["successes"].toInt() == 1 &&
                      c.repertoireState()["due"].toInt() == 0,
                  "Successful recall updates schedule independently of legacy cards");
            c.finishTraining();
            const auto output = dir.path() + "/repertoire.pgn";
            c.exportRepertoire(id, output);
            waitRepertoire();
            check(QFileInfo(output).size() > 0, "Repertoire PGN exported from controller");
            c.importRepertoire(id, output);
            waitRepertoire();
            c.navigate(0);
            check(c.repertoireState()["moves"].toList().size() == 2,
                  "Reimport preserves alternative answers");
            c.renameRepertoire(id, "Ouvertures");
            waitRepertoire();
            check(c.repertoireState()["name"] == "Ouvertures", "Repertoire editor updates persisted name");
            {
                // Migrer depuis En Croissant ou Pawn Appétit, c'est reprendre un dossier de
                // PGN répartis en sous-dossiers, pas un fichier à la fois.
                const auto folder = dir.path() + "/etudes";
                check(QDir().mkpath(folder + "/Noirs"), "Create a nested study folder");
                auto write = [&](const QString &path, const QByteArray &pgn) {
                    QFile file(path);
                    check(file.open(QIODevice::WriteOnly) && file.write(pgn) == pgn.size(),
                          "Write study file");
                };
                write(folder + "/Italienne.pgn", "1.e4 e5 2.Nf3 Nc6 3.Bc4 (3.Bb5 a6) Bc5 *\n");
                write(folder + "/Noirs/Caro-Kann.pgn", "1.e4 c6 2.d4 d5 *\n");
                write(folder + "/casse.pgn", "1.e4 coup-invalide *\n");
                // En Croissant écrit aussi des PGN compressés et garde ses bases en .db3 :
                // le premier doit s'ouvrir, le second être ignoré sans faire échouer le tout.
                write(folder + "/notes.txt", "rien a voir\n");
                write(folder + "/bases.db3", "SQLite format 3\0");
                QProcess gzip;
                gzip.setStandardOutputFile(folder + "/Noirs/Francaise.pgn.gz");
                gzip.start("gzip", {"-c"});
                check(gzip.waitForStarted(5000), "gzip is available to build the fixture");
                gzip.write("1.e4 e6 2.d4 d5 *\n");
                gzip.closeWriteChannel();
                check(gzip.waitForFinished(5000) && gzip.exitCode() == 0, "Write a compressed study");
                QList<qint64> established;
                for (const auto &row : c.repertoires())
                    established << row.toMap()["id"].toLongLong();
                c.importRepertoireFolder(QUrl::fromLocalFile(folder).toString());
                waitRepertoire();
                QStringList names;
                for (const auto &row : c.repertoires())
                    names << row.toMap()["name"].toString();
                check(c.repertoires().size() == established.size() + 3,
                      "A folder yields one repertoire per readable PGN, subfolders included");
                check(names.contains("Noirs/Francaise"),
                      "A compressed study is unpacked rather than refused");
                check(names.contains("Italienne"), "A study keeps the name of its file");
                check(names.contains("Noirs/Caro-Kann"), "A study in a subfolder keeps its relative path");
                check(!names.contains("casse"), "An unreadable file is set aside, not created empty");
                // Le scénario continue sur le répertoire d'origine : ce bloc lui rend l'état
                // qu'il a trouvé, sélection comprise.
                for (const auto &row : c.repertoires()) {
                    const auto imported = row.toMap()["id"].toLongLong();
                    if (!established.contains(imported)) {
                        c.deleteRepertoire(imported);
                        waitRepertoire();
                    }
                }
                // Un dossier d'En Croissant ne contient parfois que ses bases .db3 : il
                // faut dire ce qu'il y a, et non « aucun fichier trouvé ».
                const auto bases = dir.path() + "/encroissant";
                check(QDir().mkpath(bases), "Create a folder of foreign databases");
                write(bases + "/parties.db3", "SQLite format 3");
                write(bases + "/index.idx", "x");
                QSignalSpy refused(&c, &Controller::message);
                c.importRepertoireFolder(QUrl::fromLocalFile(bases).toString());
                waitRepertoire();
                check(refused.count() == 1 && refused.first().at(1).toBool() &&
                          refused.first().at(0).toString().contains("db3"),
                      "A folder of foreign databases names them instead of claiming it found nothing");
                c.selectRepertoire(id);
                waitRepertoire();
            }
            c.removeRepertoireMove(id, c.state()["fen"].toString(), "d2d4");
            waitRepertoire();
            check(c.repertoireState()["moves"].toList().size() == 1, "Editor removes chosen continuation");
            c.reloadRepertoires();
            c.cancelRepertoireOverview();
            QTest::qWait(20);
            check(!c.repertoireState()["loading"].toBool() && !c.repertoireState()["gapsLoaded"].toBool() &&
                      !c.repertoireState()["error"].toString().isEmpty(),
                  "Canceled overview cannot claim empty coverage is complete");
            c.reloadRepertoires();
            waitRepertoire();
            const auto bulk = dir.path() + "/bulk-repertoire.pgn";
            {
                QFile file(bulk);
                check(file.open(QIODevice::WriteOnly), "Open bulk repertoire fixture");
                const auto game = QByteArray("[Event \"Bulk\"]\n1.d4 {") + QByteArray(24000, 'x') +
                                  "} d5 2.Nf3 Nf6 3.Ng1 Ng8 4.Nf3 Nf6 5.Ng1 Ng8 *\n";
                for (int i = 0; i < 200; ++i)
                    check(file.write(game) == game.size(), "Write bulk repertoire record");
            }
            int pulses = 0;
            QTimer responsive;
            responsive.setInterval(1);
            QObject::connect(&responsive, &QTimer::timeout, [&] { ++pulses; });
            responsive.start();
            c.importRepertoire(id, bulk);
            QElapsedTimer timeout;
            timeout.start();
            while (c.busy() && c.repertoireTask()["positions"].toLongLong() < 30 && timeout.elapsed() < 10000)
                QTest::qWait(1);
            check(c.busy() && c.repertoireTask()["positions"].toLongLong() >= 30 && pulses > 0,
                  "GUI keeps processing events during repertoire import");
            c.cancelTask();
            waitRepertoire();
            responsive.stop();
            check(c.repertoireTask()["canceled"].toBool() &&
                      c.repertoireState()["moves"].toList().size() == 1 &&
                      c.repertoireState()["reviews"].toInt() == 3,
                  "Canceled active import rolls back moves and preserves reviews");
            QFile savedExport(output);
            check(savedExport.open(QIODevice::ReadOnly), "Read previous repertoire export");
            const auto originalBytes = savedExport.readAll();
            savedExport.close();
            // Cancel before dispatch: a tiny export may commit before the next UI statement.
            const auto cancelExport = QObject::connect(&c, &Controller::repertoireTaskChanged, &c, [&] {
                if (c.repertoireTask()["running"].toBool())
                    c.cancelTask();
            });
            c.exportRepertoire(id, output);
            QObject::disconnect(cancelExport);
            waitRepertoire();
            check(c.repertoireTask()["canceled"].toBool() && savedExport.open(QIODevice::ReadOnly) &&
                      savedExport.readAll() == originalBytes,
                  "Canceled export preserves destination bytes");
            savedExport.close();
            c.exportRepertoire(id, dir.path() + "/repertoire-ui/library.sqlite");
            waitRepertoire();
            check(!c.repertoireTask()["error"].toString().isEmpty() && c.stats()["games"].toInt() == 1,
                  "Export cannot overwrite the live library");
            if (!qEnvironmentVariable("T64_STOCKFISH").isEmpty()) {
                c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
                timeout.restart();
                while (!c.analysisQueue()->state()["ready"].toBool() && timeout.elapsed() < 5000)
                    QTest::qWait(5);
                const auto beforeAnalysis = c.state();
                c.analyseRepertoire(id, 100);
                waitRepertoire();
                timeout.restart();
                while ((c.analysisQueue()->jobs().isEmpty() ||
                        c.analysisQueue()->jobs().first().toMap()["status"] != "completed") &&
                       timeout.elapsed() < 10000)
                    QTest::qWait(10);
                check(c.analysisQueue()->jobs().size() == 1 &&
                          c.analysisQueue()->jobs().first().toMap()["status"] == "completed" &&
                          c.analysisQueue()->jobs().first().toMap()["total"].toInt() == 2,
                      "Real Stockfish completes every position in a repertoire copy");
                check(c.state()["fen"] == beforeAnalysis["fen"] &&
                          c.repertoireState()["reviews"].toInt() == 3,
                      "Repertoire analysis preserves the current study and learning history");
                auto *queueDialog = window->findChild<QObject *>("analysisQueueDialog");
                check(queueDialog && queueDialog->property("visible").toBool(),
                      "Repertoire analysis opens persistent queue");
                QMetaObject::invokeMethod(queueDialog, "close");
            }
            c.deleteRepertoire(id);
            waitRepertoire();
            check(c.repertoires().empty() && c.stats()["games"].toInt() == 1,
                  "Repertoire deletion preserves study");
            check(warnings.empty(), "Repertoire and training UI have no QML errors");
            {
                // Deviner le coup : la partie est rejouée, un essai par coup du camp choisi.
                c.newGame();
                for (const char *uci : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6"})
                    c.move(uci);
                const auto studyFen = c.state()["fen"];
                const auto rowsBefore = c.moveRows();
                c.startGuessing(true);
                check(c.state()["guessing"].toBool() && c.state()["training"].toBool() &&
                          c.state()["node"] == 0 && !c.state()["flipped"].toBool(),
                      "Guessing White's moves starts from the first position, seen from White");
                c.move("e2e4");
                check(c.state()["guessFound"] == 1 && c.state()["guessAsked"] == 1 &&
                          c.state()["fen"].toString().startsWith(
                              "rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR w"),
                      "A move found is counted, and the opponent's reply is played");
                c.move("d2d4");
                check(c.state()["guessFound"] == 1 && c.state()["guessAsked"] == 2 &&
                          c.state()["fen"].toString().startsWith(
                              "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w"),
                      "A wrong guess is counted as missed and the game move is played instead");
                c.revealCard();
                check(c.state()["trainingComplete"].toBool() && c.state()["guessAsked"] == 3 &&
                          c.state()["guessFound"] == 1,
                      "Showing the move counts as a miss; the last move ends the exercise");
                c.finishTraining();
                check(!c.state()["guessing"].toBool() && c.state()["fen"] == studyFen &&
                          c.moveRows() == rowsBefore,
                      "Leaving the exercise restores the study untouched");
                c.startGuessing(false);
                check(c.state()["flipped"].toBool() && c.state()["fen"].toString().startsWith(
                                                           "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b"),
                      "Guessing Black's moves plays White's first move and turns the board");
                c.finishTraining();
            }
            {
                // Répétition espacée : un puzzle manqué revient le lendemain, puis de plus en plus
                // tard après chaque réussite, jusqu'à être acquis.
                t64::Database bank(dir.path() + "/spaced.sqlite");
                t64::Puzzle one;
                one.ref = "s1";
                one.fen = "6k1/r4ppp/8/8/8/8/5PPP/3R2K1 w - - 0 1";
                one.solution = "d1d8";
                one.rating = 1500;
                one.themes = "mateIn1";
                one.source = "lichess";
                auto two = one;
                two.ref = "s2";
                bank.addPuzzles({one, two});
                const auto now = QDateTime::currentDateTimeUtc();
                const auto in = [&](double days) { return now.addSecs(qint64(days * 86400)); };
                const auto id = bank.nextPuzzle(1500)["id"].toLongLong();
                bank.recordPuzzle(id, false, 5, 1490);
                check(bank.duePuzzle({}, {}, in(0.5)).isEmpty() && bank.duePuzzles(in(0.5)) == 0,
                      "A puzzle just missed is not asked again the same day");
                check(bank.duePuzzle({}, {}, in(1.1))["id"] == id &&
                          bank.duePuzzle({}, {}, in(1.1))["review"].toBool() && bank.duePuzzles(in(1.1)) == 1,
                      "It comes back the next day, marked as a review");
                check(bank.duePuzzle("fork", {}, in(1.1)).isEmpty() &&
                          bank.duePuzzle({}, "mine", in(1.1)).isEmpty() &&
                          bank.duePuzzle("mateIn1", "lichess", in(1.1))["id"] == id,
                      "Reviews respect the chosen theme and origin");
                double day = 1.1, wait = 1;
                int rounds = 0;
                for (; rounds < 10; ++rounds) {
                    bank.recordPuzzle(id, true, 5, 1500, in(day));
                    double next = day + .5;
                    while (next < day + 60 && bank.duePuzzles(in(next)) == 0)
                        next += .5;
                    if (next >= day + 60)
                        break;
                    check(next - day > wait, "Each success makes the next review wait longer");
                    wait = next - day;
                    day = next;
                }
                check(rounds >= 2 && rounds <= 5, "A few successes in a row and it is learned");
                bank.recordPuzzle(id, false, 5, 1500, in(day + 1));
                check(bank.duePuzzles(in(day + 1.5)) == 0 && bank.duePuzzle({}, {}, in(day + 3))["id"] == id,
                      "Missing it again brings it back soon");
                const auto other = id == 1 ? 2 : 1;
                bank.recordPuzzle(other, true, 5, 1510);
                check(bank.duePuzzles(in(day + 30)) == 1, "A puzzle solved at the first try is never a review");
            }
            {
                // Deux répertoires qui partagent le début et divergent au deuxième coup blanc.
                t64::Database both(dir.path() + "/compare.sqlite");
                const auto spanish = both.createRepertoire("Espagnole", true,
                                                           t64::parsePgn("1. e4 e5 2. Nf3 Nc6 3. Bb5 *")[0]);
                const auto italian = both.createRepertoire(
                    "Italienne", true, t64::parsePgn("1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 *")[0]);
                const auto compared = both.compareRepertoires(spanish, italian);
                const auto rows = compared["differences"].toList();
                check(compared["shared"] == 5 && compared["onlyFirst"] == 1 && compared["onlySecond"] == 2,
                      "Comparing repertoires counts shared positions and those each has alone");
                check(rows.size() == 1 && rows[0].toMap()["first"] == "Bb5" &&
                          rows[0].toMap()["second"] == "Bc4" &&
                          rows[0].toMap()["fen"].toString().startsWith("r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/"),
                      "The one shared position prepared differently is listed with each side's move");
                bool refused = false;
                try {
                    both.compareRepertoires(spanish, spanish);
                } catch (const std::exception &) {
                    refused = true;
                }
                check(refused, "A repertoire is not compared with itself");
            }
            c.createRepertoire("Ancienne base", true);
            waitRepertoire();
            const auto otherPath = dir.path() + "/other-library.sqlite";
            {
                t64::Database other(otherPath);
                other.createRepertoire("Nouvelle base", false, t64::Game());
            }
            c.reloadRepertoires();
            c.openBackup(otherPath);
            (void)QTest::qWaitFor([&] { return !c.busy(); }, 20000);
            waitRepertoire();
            check(c.repertoires().size() == 1 && c.repertoires().first().toMap()["name"] == "Nouvelle base" &&
                      c.repertoireState()["id"].toLongLong() == 0,
                  "Results and reused repertoire IDs from previous library cannot leak after switching");
        }
        {
            Controller c(dir.path() + "/preparation-ui");
            c.importText("[White \"Alice\"] [Black \"Rival\"] [Date \"2024.01.01\"]\n1.d4 d5 *\n"
                         "[White \"Other\"] [Black \"Someone\"]\n1.e4 e5 *");
            QElapsedTimer timeout;
            timeout.start();
            while (c.busy() && timeout.elapsed() < 10000)
                QTest::qWait(10);
            check(!c.busy(), "Preparation fixture imported");
            QQmlApplicationEngine engine;
            engine.rootContext()->setContextProperty("controller", &c);
            QSignalSpy warnings(&engine, &QQmlEngine::warnings);
            engine.load(QUrl("qrc:/ui/Main.qml"));
            check(!engine.rootObjects().empty(), "Preparation QML loads");
            auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
            window->resize(960, 640);
            auto *dialog = window->findChild<QObject *>("preparationDialog");
            check(dialog && QMetaObject::invokeMethod(dialog, "open"), "Preparation manager opens");
            auto waitPreparation = [&] {
                timeout.restart();
                while (c.preparation()["running"].toBool() && timeout.elapsed() < 10000)
                    QTest::qWait(10);
                check(!c.preparation()["running"].toBool(), "Preparation worker completed");
            };
            c.preparePosition({{"player", "Other"}});
            c.preparePosition({{"player", "Rival"}, {"colour", "black"}, {"fromYear", 2020}});
            waitPreparation();
            auto rows = c.preparation()["rows"].toList();
            if (rows.size() != 1 || rows.first().toMap()["uci"] != "d2d4")
                qWarning() << "Unexpected preparation result:" << c.preparation();
            check(rows.size() == 1 && rows.first().toMap()["uci"] == "d2d4",
                  "Latest preparation filters replace stale request");
            const auto csv = dir.path() + "/preparation.csv";
            c.exportPreparation(csv);
            QFile output(csv);
            check(output.open(QIODevice::ReadOnly) && output.readAll().contains("Rival"),
                  "CSV includes filters for reproducible interpretation");
            c.inspectPlayer("Rival");
            check(c.playerProfile()["repertoire"].toMap().contains("years"),
                  "A player profile carries their regular lines and how they changed");
            const auto pdf = dir.path() + "/rival.pdf";
            c.exportPlayerPdf(pdf);
            QFile dossier(pdf);
            check(dossier.open(QIODevice::ReadOnly) && dossier.read(4) == "%PDF",
                  "The player file is saved as a PDF");
            c.playPreparedMove("d2d4");
            const auto resultingFen = c.state()["fen"];
            c.playPreparedMove("e2e4");
            check(c.state()["node"].toInt() == 1 && c.state()["fen"] == resultingFen,
                  "Stale prepared move cannot alter a different position");
            c.preparePosition({});
            c.cancelPreparation();
            QTest::qWait(30);
            check(c.preparation()["rows"].toList().empty(), "Canceled preparation results remain hidden");
            c.preparePosition({{"minElo", 4000}, {"maxElo", 1000}});
            waitPreparation();
            check(!c.preparation()["error"].toString().isEmpty() && c.preparation()["rows"].toList().empty(),
                  "Preparation errors clear old statistics");
            check(warnings.empty(), "Preparation QML has no runtime errors");
        }
        {
            const auto recovery = dir.path() + "/corrupt";
            QDir().mkpath(recovery);
            QFile bad(recovery + "/session.json");
            check(bad.open(QIODevice::WriteOnly), "Create truncated session fixture");
            bad.write("{\"tabs\":[");
            bad.close();
            { Controller recovered(recovery); }
            auto originals = QDir(recovery).entryList({"session.json.unreadable-*"}, QDir::Files);
            check(originals.size() == 1, "Corrupt session preserved before fresh session is written");
            QFile original(recovery + "/" + originals.first());
            check(original.open(QIODevice::ReadOnly) && original.readAll() == "{\"tabs\":[",
                  "Recovery preserves exact unreadable bytes");
        }
        for (const auto &bytes : QList<QByteArray>{
                 "{}", "{\"tabs\":{}}", "{\"tabs\":[]}", R"({"tabs":[{"pgn":"1.e4 *","path":["d2d4"]}]})",
                 R"({"tabs":[{"pgn":"1.e4 *","path":"invalid"}]})", R"({"tabs":[{"pgn":"1.e4 *"}]})"}) {
            QTemporaryDir recovery;
            QFile session(recovery.path() + "/session.json");
            check(session.open(QIODevice::WriteOnly) && session.write(bytes) == bytes.size(),
                  "Create structurally invalid session fixture");
            session.close();
            { Controller recovered(recovery.path()); }
            const auto originals =
                QDir(recovery.path()).entryList({"session.json.unreadable-*"}, QDir::Files);
            check(originals.size() == 1, "Invalid session structure is preserved before replacement");
            QFile original(recovery.path() + '/' + originals.first());
            check(original.open(QIODevice::ReadOnly) && original.readAll() == bytes,
                  "Invalid session structure keeps its exact original bytes");
        }
        {
            // Ranger la bibliothèque par ouverture lit la table ECO embarquée : si elle
            // devenait illisible, la commande n'étiquetterait plus rien en silence.
            QTemporaryDir shelf;
            Controller ranger(shelf.path());
            QSignalSpy messages(&ranger, &Controller::message);
            QElapsedTimer settle;
            auto idle = [&] {
                settle.restart();
                while ((ranger.busy() || ranger.librarySearching()) && settle.elapsed() < 10000)
                    QTest::qWait(10);
            };
            ranger.importText("[Event \"a\"]\n[ECO \"B90\"]\n\n1.e4 c5 *\n\n"
                              "[Event \"b\"]\n[ECO \"C42\"]\n\n1.e4 e5 2.Nf3 Nf6 *");
            idle();
            messages.clear();
            ranger.groupLibraryByOpening();
            idle();
            check(messages.count() >= 1 && !messages.last().at(1).toBool(),
                  "Ranging the library reports what it did, as news rather than an error");
            QStringList collections;
            for (const auto &row : ranger.games())
                collections << row.toMap()["collection"].toString();
            collections.sort();
            // On vérifie le résultat plutôt que la phrase : celle-ci dépend de la langue.
            check(collections.size() == 2 && !collections[0].isEmpty() && !collections[1].isEmpty() &&
                      collections[0] != collections[1],
                  "Each game lands in the collection of its own opening family");
            check(!collections[0].contains("B90") && !collections[0].contains(QString::fromUtf8("·")),
                  "The collection carries the family name, not the ECO code");
        }
        {
            // Une étude se construit chapitre par chapitre : titres, ordre, retrait, image.
            QTemporaryDir home;
            Controller study(home.path());
            const auto source = study.createStudyCollection("Finales de tours");
            check(source > 0 && study.studyGames(source).size() == 1,
                  "A new study starts with one blank chapter");
            const auto fen = study.addStudyChapter(source, "Lucena", "fen", "1K1k4/1P6/8/8/8/8/r7/2R5 w - - 0 1");
            const auto pgn = study.addStudyChapter(
                source, "", "pgn",
                "[Event \"Philidor\"]\n\n1.e4 *\n\n[Event \"Vancura\"]\n\n1.d4 *\n");
            auto titles = [&] {
                QStringList out;
                for (const auto &row : study.studyGames(source))
                    out << row.toMap()["event"].toString();
                return out;
            };
            check(fen > 0 && pgn > 0 && titles().size() == 4 && titles()[1] == "Lucena" &&
                      titles()[2] == "Philidor" && titles()[3] == "Vancura",
                  "Chapters come in the order they were added, each PGN game a chapter of its own");
            study.renameStudyChapter(fen, "Tours / Lucena");
            check(titles()[1] == "Tours / Lucena", "Renaming a chapter writes its title");
            study.moveStudyChapter(source, fen, 1);
            check(titles()[2] == "Tours / Lucena" && titles()[1] == "Philidor", "A chapter moves down");
            study.moveStudyChapter(source, fen, -2);
            check(titles()[0] == "Tours / Lucena", "And up, to the first place");
            study.moveStudyChapter(source, fen, -1);
            check(titles()[0] == "Tours / Lucena", "Moving past the top changes nothing");
            study.removeStudyChapter(source, pgn);
            check(titles().size() == 3 && !titles().contains("Philidor"), "A chapter leaves the study");
            QImage picture(1200, 800, QImage::Format_RGB32);
            picture.fill(Qt::darkGreen);
            const auto file = home.filePath("cover.png");
            check(picture.save(file), "Write a cover picture");
            const auto key = "c" + QString::number(source);
            study.setStudyImage(key, QUrl::fromLocalFile(file).toString());
            const auto stored = QUrl(study.studyImages().value(key).toString()).toLocalFile();
            const QImage reduced(stored);
            check(!reduced.isNull() && reduced.width() == 640 && reduced.height() <= 640,
                  "The cover is copied and reduced to a thumbnail");
            study.setStudyImage(key, {});
            check(!study.studyImages().contains(key) && !QFileInfo::exists(stored),
                  "Removing the cover deletes its copy");
            study.setStudyImage("../x", QUrl::fromLocalFile(file).toString());
            check(study.studyImages().isEmpty(), "Only a study key may receive a picture");
            // Parcourir l'étude depuis Analyse : les chapitres se suivent dans le même onglet.
            const auto chapters = study.studyGames(source);
            const auto chapterOne = chapters[0].toMap()["id"].toLongLong();
            study.openStudyChapter(source, chapterOne);
            const auto tabsBefore = study.tabs().size();
            check(study.studyNav()["source"].toLongLong() == source &&
                      study.studyNav()["chapters"].toList().size() == 3 && study.studyNav()["index"].toInt() == 0,
                  "An opened chapter knows its study and its place in it");
            study.stepStudyChapter(1);
            check(study.state()["savedId"].toLongLong() == chapters[1].toMap()["id"].toLongLong() &&
                      study.studyNav()["index"].toInt() == 1 && study.tabs().size() == tabsBefore,
                  "The next chapter opens in the same tab");
            study.stepStudyChapter(-5);
            check(study.studyNav()["index"].toInt() == 1, "Stepping past the first chapter changes nothing");
            study.gotoStudyChapter(chapters[2].toMap()["id"].toLongLong());
            check(study.studyNav()["index"].toInt() == 2, "Any chapter is reachable from the list");
            // Un chapitre exporté de Lichess dit de quel côté le regarder.
            const auto black = study.addStudyChapter(source, "Côté noir", "pgn",
                                                     "[Event \"Côté noir\"]\n[Orientation \"black\"]\n\n1.e4 *\n");
            study.gotoStudyChapter(black);
            check(study.state()["flipped"].toBool(), "A chapter oriented for Black opens from Black’s side");
            study.removeStudyChapter(source, black);
            // Ranger une étude dans l'explorateur : le fichier est écrit puis suivi.
            const auto shelf = home.filePath("Études");
            check(QDir().mkpath(shelf + "/Finales"), "Create the explorer folders");
            study.setPreference("studyFolder", QUrl::fromLocalFile(shelf).toString());
            const auto folders = study.studyFolders();
            check(folders.size() == 2 && folders[1].toMap()["path"].toString() == shelf + "/Finales",
                  "The explorer folders are offered, root first");
            const auto placed = study.createStudyCollection("Pions / passés", shelf + "/Finales");
            const auto placedFile = shelf + "/Finales/Pions - passés.pgn";
            check(placed > 0 && QFileInfo::exists(placedFile), "A new study is written into the chosen folder");
            study.addStudyChapter(placed, "Règle du carré", "blank", {});
            QFile written(placedFile);
            check(written.open(QIODevice::ReadOnly) && written.readAll().contains("Règle du carré"),
                  "The study file follows its chapters");
            check(study.placeStudyInFolder(source, shelf).endsWith("/Finales de tours.pgn") &&
                      study.placeStudyInFolder(source, shelf).endsWith("/Finales de tours (2).pgn"),
                  "An existing study is placed without overwriting another file");
            // La leçon : chaque chapitre se devine de son côté, ses commentaires répondent, et
            // les chapitres s'enchaînent dans le même onglet.
            const auto lesson = study.createStudyCollection("Leçon");
            const auto firstChapter = study.studyGames(lesson).first().toMap()["id"].toLongLong();
            study.removeStudyChapter(lesson, firstChapter); // le chapitre vierge n'a rien à deviner
            study.addStudyChapter(lesson, "Un", "pgn",
                                  "[Event \"Un\"]\n\n1.e4 {Le centre.} e5 2.Nf3 {Développe.} *\n");
            study.addStudyChapter(lesson, "Deux", "pgn",
                                  "[Event \"Deux\"]\n[Orientation \"black\"]\n\n1.d4 d5 {Symétrique.} *\n");
            const int tabs = study.tabs().size();
            study.startStudyLesson(lesson);
            auto state = study.state();
            check(state["lessonCount"].toInt() == 2 && state["lessonIndex"].toInt() == 1 && state["guessing"].toBool() &&
                      !study.state()["flipped"].toBool(),
                  "A lesson starts on its first chapter, from White's side");
            study.move("e2e4");
            check(study.state()["comment"].toString().contains("Symétrique") == false,
                  "Only this chapter's comments appear");
            study.move("g1f3");
            state = study.state();
            check(state["trainingComplete"].toBool() && state["lessonFound"].toInt() == 2,
                  "Each move found counts towards the lesson");
            check(state["comment"].toString().contains("Développe"), "The author's comment answers the move");
            study.nextLessonChapter();
            state = study.state();
            check(state["lessonIndex"].toInt() == 2 && state["flipped"].toBool() && state["guessing"].toBool(),
                  "The next chapter follows, from the side its Orientation names");
            check(study.tabs().size() == tabs + 1, "The lesson keeps to a single tab");
            study.move("a7a6");
            state = study.state();
            check(state["trainingComplete"].toBool() && state["lessonAsked"].toInt() == 3 &&
                      state["lessonFound"].toInt() == 2,
                  "A missed move counts as asked, not found");
            study.nextLessonChapter();
            check(study.state()["lessonCount"].toInt() == 0 && !study.state()["training"].toBool(),
                  "After the last chapter the lesson ends");
        }
        {
            // Un fichier PGN d'études n'est pas forcément un répertoire : ses parties
            // doivent rester séparées et parcourables, au lieu d'être fondues dans un
            // seul arbre de positions.
            QTemporaryDir home, files;
            Controller shelf(home.path());
            QElapsedTimer settle;
            auto idle = [&] {
                settle.restart();
                while ((shelf.busy() || shelf.librarySearching()) && settle.elapsed() < 15000)
                    QTest::qWait(10);
            };
            const auto pgn = files.filePath("Mes parties commentées.pgn");
            QFile out(pgn);
            check(out.open(QIODevice::WriteOnly), "Write a PGN of several games");
            out.write(
                "[Event \"Une\"]\n[White \"A\"]\n[Black \"B\"]\n[Result \"1-0\"]\n\n1.e4 e5 1-0\n\n"
                "[Event \"Deux\"]\n[White \"C\"]\n[Black \"D\"]\n[Result \"0-1\"]\n\n1.d4 d5 0-1\n\n"
                "[Event \"Trois\"]\n[White \"E\"]\n[Black \"F\"]\n[Result \"1/2-1/2\"]\n\n1.c4 c5 1/2-1/2\n");
            out.close();
            shelf.importStudyCollection(QUrl::fromLocalFile(pgn).toString());
            idle();
            const auto recueils = shelf.studyCollections();
            check(recueils.size() == 1, "The file becomes one collection, not one per game");
            check(recueils.first().toMap()["title"] == "Mes parties commentées",
                  "The collection is named after the file, without its extension");
            const auto games = shelf.studyGames(recueils.first().toMap()["id"].toLongLong());
            check(games.size() == 3, "Every game of the file stays a game of its own");
            QStringList events;
            for (const auto &row : games)
                events << row.toMap()["event"].toString();
            events.sort();
            check(events == QStringList({"Deux", "Trois", "Une"}),
                  "And each one keeps its own header rather than being merged into a tree");
            // Le recueil est aussi une base de la bibliothèque : recherche et bilan
            // marchent dessus comme sur le reste.
            check(shelf.sources().size() == 1 && shelf.games().size() == 3,
                  "The collection is a library database too, so search and review reach it");
            // Un dossier : un recueil par fichier, importés l'un après l'autre.
            const auto folder = files.filePath("recueils");
            check(QDir().mkpath(folder + "/Tournois"), "Create a folder of collections");
            for (const auto &leaf : {QString("Blitz.pgn"), QString("Tournois/Open.pgn")}) {
                QFile each(folder + "/" + leaf);
                check(each.open(QIODevice::WriteOnly), "Write a collection file");
                each.write("[Event \"x\"]\n[White \"G\"]\n[Black \"H\"]\n\n1.e4 *\n");
            }
            shelf.importStudyFolder(QUrl::fromLocalFile(folder).toString());
            settle.restart();
            while (shelf.studyCollections().size() < 3 && settle.elapsed() < 20000)
                QTest::qWait(20);
            QStringList titles;
            for (const auto &row : shelf.studyCollections())
                titles << row.toMap()["title"].toString();
            titles.sort();
            check(titles == QStringList({"Blitz", "Mes parties commentées", "Open"}),
                  "A folder yields one collection per file, subfolders included");
            // L'explorateur : le dossier du disque tel qu'il est, avec la marque de ce
            // qui est déjà dans la base.
            auto idleShelf = [&] {
                settle.restart();
                while ((shelf.busy() || shelf.librarySearching()) && settle.elapsed() < 20000)
                    QTest::qWait(20);
            };
            idleShelf();
            QFile foreign(folder + "/Archive.cbf");
            check(foreign.open(QIODevice::WriteOnly) && foreign.write("x") == 1, "Write a foreign base");
            foreign.close();
            const auto entries = shelf.studyTree(folder, {});
            check(entries.size() == 3 && entries.first().toMap()["folder"].toBool() &&
                      entries.first().toMap()["name"] == "Tournois",
                  "Folders come before files, as in any explorer");
            QVariantMap blitz, archive;
            for (const auto &row : entries) {
                const auto each = row.toMap();
                if (each["name"] == "Blitz.pgn")
                    blitz = each;
                if (each["name"] == "Archive.cbf")
                    archive = each;
            }
            check(blitz["readable"].toBool() && blitz["sourceId"].toLongLong() > 0 &&
                      blitz["games"].toInt() == 1,
                  "An imported file carries its collection and its game count");
            check(!archive.isEmpty() && !archive["readable"].toBool(),
                  "A foreign base is shown as unreadable rather than hidden");
            {
                QSignalSpy refused(&shelf, &Controller::message);
                check(shelf.openStudyFile(folder + "/Archive.cbf") == 0 && refused.size() == 1 &&
                          refused.first().at(1).toBool(),
                      "Opening a foreign base says what to do instead of failing silently");
            }
            const int before = shelf.studyCollections().size();
            check(shelf.openStudyFile(folder + "/Blitz.pgn") == blitz["sourceId"].toLongLong() &&
                      shelf.studyCollections().size() == before,
                  "Reopening a known file shows its collection instead of reading it twice");
            // Deux fichiers du même nom dans deux dossiers sont deux recueils : leurs
            // parties se versaient dans le même tant que l'identifiant ignorait le dossier.
            check(QDir().mkpath(folder + "/Rapides"), "Create a sibling folder");
            QFile twin(folder + "/Rapides/Blitz.pgn");
            check(twin.open(QIODevice::WriteOnly), "Write a file whose name is already taken");
            twin.write("[Event \"Rapide\"]\n[White \"Ida\"]\n[Black \"Jo\"]\n[Date \"2021.03.04\"]\n"
                       "\n1.d4 Nf6 2.c4 e6 *\n");
            twin.close();
            idleShelf();
            shelf.openStudyFile(folder + "/Rapides/Blitz.pgn");
            settle.restart();
            while (shelf.studyCollections().size() <= before && settle.elapsed() < 20000)
                QTest::qWait(20);
            check(shelf.studyCollections().size() == before + 1,
                  "Two files of the same name in two folders make two collections");
            {
                QSignalSpy refused(&shelf, &Controller::message);
                shelf.createStudyFolder(folder, "../evade");
                shelf.createStudyFolder(folder, "Tournois");
                check(refused.size() == 2 && !QFileInfo::exists(files.path() + "/evade"),
                      "A new folder refuses a path and an existing name");
                shelf.createStudyFolder(folder, "Classiques");
                check(QFileInfo(folder + "/Classiques").isDir(), "And creates the folder asked for");
            }
            // L'arborescence : seuls les dossiers ouverts se déroulent, la recherche
            // descend partout, et chaque ligne dit sa profondeur.
            {
                const auto names = [](const QVariantList &rows) {
                    QStringList list;
                    for (const auto &row : rows)
                        list << QString::number(row.toMap()["depth"].toInt()) + ":" +
                                    row.toMap()["name"].toString();
                    return list;
                };
                const auto closed = names(shelf.studyTree(folder, {}));
                check(closed.contains("0:Tournois") && !closed.contains("1:Open.pgn") &&
                          closed.indexOf("0:Tournois") < closed.indexOf("0:Blitz.pgn"),
                      "A closed folder hides its files, and folders come first");
                const auto opened = names(shelf.studyTree(folder, {folder + "/Tournois"}));
                check(opened.contains("1:Open.pgn"), "An open folder unrolls one level deeper");
                const auto found = names(shelf.studyTree(folder, {}, "open"));
                check(found == QStringList({"0:Tournois", "1:Open.pgn"}),
                      "A search descends everywhere and keeps only what matches, with its folders");
                check(shelf.studyTree(folder, {}, "introuvable").isEmpty(),
                      "A search with no match shows nothing");
                shelf.rememberStudyExpanded({folder + "/Tournois", folder + "/disparu"});
                check(shelf.studyExpanded() == QStringList({folder + "/Tournois"}),
                      "Remembered folders that no longer exist are dropped");
            }
            // Créer, renommer, déplacer, mettre à la corbeille — et le recueil suit son fichier.
            {
                QSignalSpy said(&shelf, &Controller::message);
                const auto made = shelf.createStudyFile(folder + "/Classiques", "Nimzo", {});
                check(made == folder + "/Classiques/Nimzo.pgn" && QFileInfo(made).size() > 40,
                      "A new study file gets its extension and a blank game, not zero bytes");
                check(shelf.createStudyFile(folder + "/Classiques", "Nimzo.pgn", {}).isEmpty() &&
                          shelf.createStudyFile(folder + "/Classiques", "../evade", {}).isEmpty() &&
                          !QFileInfo::exists(folder + "/evade.pgn"),
                      "A taken name and a path are both refused");
                const auto pasted = shelf.createStudyFile(folder + "/Classiques", "Collee",
                                                          "[White \"K\"]\n[Black \"L\"]\n\n1.c4 *");
                QFile check_(pasted);
                check(check_.open(QIODevice::ReadOnly) && check_.readAll().contains("1.c4"),
                      "A pasted PGN becomes the file's content");
                qint64 blitzId = 0;
                for (const auto &row : shelf.studyTree(folder, {}))
                    if (row.toMap()["name"] == "Blitz.pgn")
                        blitzId = row.toMap()["sourceId"].toLongLong();
                const auto renamed = shelf.renameStudyEntry(folder + "/Blitz.pgn", "Parties rapides");
                check(renamed == folder + "/Parties rapides.pgn" && QFileInfo::exists(renamed) && blitzId > 0,
                      "Renaming keeps the extension even when the new name drops it");
                check(shelf.openStudyFile(renamed) == blitzId,
                      "A renamed file still opens its collection instead of being read again");
                const auto moved = shelf.moveStudyEntry(renamed, folder + "/Classiques");
                check(moved == folder + "/Classiques/Parties rapides.pgn" &&
                          shelf.openStudyFile(moved) == blitzId,
                      "A moved file keeps its collection too");
                check(!shelf.renameStudyEntry(folder + "/Classiques", "Anciennes").isEmpty() &&
                          shelf.openStudyFile(folder + "/Anciennes/Parties rapides.pgn") == blitzId,
                      "Renaming a folder carries the collections of the files inside it");
                check(shelf.moveStudyEntry(folder + "/Anciennes", folder + "/Anciennes").isEmpty() &&
                          shelf.moveStudyEntry(folder + "/Tournois", folder + "/Tournois/../Tournois")
                              .isEmpty(),
                      "A folder cannot be moved into itself");
                // La corbeille n'existe pas sur toutes les machines d'essai : on vérifie
                // alors que rien n'est supprimé, ce qui est la promesse.
                const auto doomed = folder + "/Anciennes/Collee.pgn";
                const bool trashed = shelf.trashStudyEntry(doomed);
                check(trashed != QFileInfo::exists(doomed),
                      "A file goes to the trash, or stays exactly where it was");
                check(QDir().rename(folder + "/Anciennes", folder + "/Classiques"), "Put the folder back");
                QFile::remove(folder + "/Classiques/Nimzo.pgn");
                QFile::remove(folder + "/Classiques/Collee.pgn");
                QFile::remove(folder + "/Classiques/Parties rapides.pgn");
            }
            // Une base d'En Croissant posée dans le dossier se lit comme un PGN.
            {
                QFile packed(QString(T64_TEST_DATA) + "/croissant_legacy.db3.qz");
                check(packed.open(QIODevice::ReadOnly), "Open the En Croissant fixture");
                QFile base(folder + "/Classiques/Essai.db3");
                check(base.open(QIODevice::WriteOnly) && base.write(qUncompress(packed.readAll())) > 0,
                      "Write an En Croissant base into the study folder");
                base.close();
                const auto listed = shelf.studyTree(folder + "/Classiques", {});
                check(listed.size() == 1 && listed.first().toMap()["readable"].toBool(),
                      "An En Croissant base is offered as readable");
                idleShelf();
                const int known = shelf.studyCollections().size();
                shelf.openStudyFile(folder + "/Classiques/Essai.db3");
                settle.restart();
                while ((shelf.studyCollections().size() <= known || shelf.busy()) && settle.elapsed() < 60000)
                    QTest::qWait(20);
                idleShelf();
                qint64 imported = 0;
                for (const auto &row : shelf.studyCollections())
                    if (row.toMap()["title"] == "Essai")
                        imported = row.toMap()["games"].toLongLong();
                check(imported == 300, "Its 300 games arrive in a collection of their own");
                check(QDir(home.path()).entryList({"croissant-*.pgn"}).isEmpty(),
                      "The intermediate PGN is removed once read");
                QFile::remove(folder + "/Classiques/Essai.db3");
            }
            // Une base SCID aussi : seul son index est montré, ses deux compagnons non.
            {
                for (const auto *suffix : {".si4", ".sn4", ".sg4"})
                    check(QFile::copy(QString(T64_TEST_DATA) + "/scid/essai" + suffix,
                                      folder + "/Classiques/Scid" + suffix),
                          "Copy the SCID fixture into the study folder");
                const auto listed = shelf.studyTree(folder + "/Classiques", {});
                check(listed.size() == 1 && listed.first().toMap()["name"] == "Scid.si4" &&
                          listed.first().toMap()["readable"].toBool(),
                      "A SCID base is offered once, as readable");
                idleShelf();
                const int known = shelf.studyCollections().size();
                shelf.openStudyFile(folder + "/Classiques/Scid.si4");
                settle.restart();
                while ((shelf.studyCollections().size() <= known || shelf.busy()) && settle.elapsed() < 60000)
                    QTest::qWait(20);
                idleShelf();
                qint64 imported = 0;
                for (const auto &row : shelf.studyCollections())
                    if (row.toMap()["title"] == "Scid")
                        imported = row.toMap()["games"].toLongLong();
                check(imported == 4, "Its 4 games arrive in a collection of their own");
                for (const auto *suffix : {".si4", ".sn4", ".sg4"})
                    QFile::remove(folder + "/Classiques/Scid" + suffix);
            }
            // Une base ChessBase : son .cbh la représente, ses compagnons restent cachés.
            {
                static const char *const parts[] = {".cbh", ".cbg", ".cba", ".cbp", ".cbt", ".cbc", ".cbs"};
                for (const auto *suffix : parts)
                    check(QFile::copy(QString(T64_TEST_DATA) + "/chessbase/essai" + suffix,
                                      folder + "/Classiques/Mega" + suffix),
                          "Copy the ChessBase fixture into the study folder");
                const auto listed = shelf.studyTree(folder + "/Classiques", {});
                check(listed.size() == 1 && listed.first().toMap()["name"] == "Mega.cbh" &&
                          listed.first().toMap()["readable"].toBool(),
                      "A ChessBase base is offered once, as readable");
                idleShelf();
                const int known = shelf.studyCollections().size();
                shelf.openStudyFile(folder + "/Classiques/Mega.cbh");
                settle.restart();
                while ((shelf.studyCollections().size() <= known || shelf.busy()) && settle.elapsed() < 60000)
                    QTest::qWait(20);
                idleShelf();
                qint64 imported = 0;
                for (const auto &row : shelf.studyCollections())
                    if (row.toMap()["title"] == "Mega")
                        imported = row.toMap()["games"].toLongLong();
                check(imported == 8, "Its 8 games arrive in a collection of their own");
                for (const auto *suffix : parts)
                    QFile::remove(folder + "/Classiques/Mega" + suffix);
            }
            check(shelf.studyTree(folder + "/Classiques", {}).isEmpty() &&
                      shelf.studyTree(files.filePath("nowhere"), {}).isEmpty(),
                  "An empty folder reads empty, a missing one reads as nothing at all");
        }
        {
            // Fermer la fenêtre pendant que les tâches de fond tournent : sans attente à
            // la destruction, leur réponse toucherait des membres déjà détruits.
            QTemporaryDir home;
            auto closing = std::make_unique<Controller>(home.path());
            closing->importText("[Event \"x\"]\n\n1.e4 c5 *");
            QElapsedTimer settle;
            settle.restart();
            while (closing->busy() && settle.elapsed() < 10000)
                QTest::qWait(10);
            closing->classifyLibraryOpenings();
            closing->buildOpeningReport();
            closing.reset();
            check(true, "Destroying the window while background tasks run leaves nothing dangling");
        }
        {
            // Comparer un répertoire aux parties du joueur : le profil dit lesquelles
            // sont les siennes, et son nom compte autant que ses comptes en ligne — les
            // parties jouées sur l'échiquier portent celui-là.
            QTemporaryDir home;
            Controller mine(home.path());
            QElapsedTimer settle;
            auto idle = [&] {
                settle.restart();
                while ((mine.busy() || mine.librarySearching()) && settle.elapsed() < 10000)
                    QTest::qWait(10);
            };
            check(mine.repertoireGap(1, 0)["reason"] == "noProfile",
                  "Without a profile the comparison says what is missing, not an error");
            mine.addProfile("Simzy");
            mine.importText("[Event \"x\"]\n[White \"Simzy\"]\n[Black \"Y\"]\n[Result \"1-0\"]\n\n"
                            "1.e4 e5 2.Nf3 Nc6 3.Bc4 Bc5 1-0");
            idle();
            mine.navigate(0);
            for (const auto &uci : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5"})
                mine.move(uci);
            mine.createRepertoire("Espagnole", true);
            // La création d'un répertoire a sa propre tâche de fond.
            settle.restart();
            while (mine.repertoires().isEmpty() && settle.elapsed() < 15000)
                QTest::qWait(20);
            const auto repertoires = mine.repertoires();
            check(!repertoires.isEmpty(), "The repertoire is created from the open study");
            const auto gap = mine.repertoireGap(repertoires.first().toMap()["id"].toLongLong(), 0);
            check(gap["ready"].toBool(), "A profile with no online account still names the player");
            check(gap["left"].toLongLong() == 1 && gap["rows"].toList().size() == 1,
                  "The game that left the preparation is found through the profile name alone");
            check(gap["rows"].toList().first().toMap()["played"] == "Bc4",
                  "And the move actually played is the one reported");
        }
        {
            // Classer les ouvertures : sans cela, `eco` ne valait que la balise PGN, et un
            // PGN sans balise — le cas courant — restait invisible à la recherche par
            // ouverture. Le classement doit suivre l'import sans qu'on le demande.
            QTemporaryDir home;
            Controller shelf(home.path());
            QElapsedTimer settle;
            auto idle = [&] {
                settle.restart();
                while ((shelf.busy() || shelf.librarySearching()) && settle.elapsed() < 10000)
                    QTest::qWait(10);
            };
            shelf.importText("[Event \"sans balise\"]\n\n1.e4 c5 2.Nf3 d6 *");
            idle();
            // Le classement tourne en arrière-plan : mesuré à deux secondes sur cent mille
            // parties, il figeait la fenêtre après chaque import quand il était sur son fil.
            settle.restart();
            while (shelf.games().size() == 1 && shelf.games().first().toMap()["eco"].toString().isEmpty() &&
                   settle.elapsed() < 10000)
                QTest::qWait(20);
            auto ecoOf = [&](const QString &event) {
                for (const auto &row : shelf.games())
                    if (row.toMap()["event"] == event)
                        return row.toMap()["eco"].toString();
                return QString();
            };
            check(ecoOf("sans balise").startsWith("B"),
                  "A game imported without an ECO tag is classified from its moves");
            // Le dossier de la position se construit en arrière-plan : l'interface ne doit
            // pas se figer sur une bibliothèque où des milliers de parties y sont passées.
            shelf.navigate(0);
            shelf.move("e2e4");
            shelf.buildOpeningReport();
            check(shelf.openingReport()["running"].toBool(),
                  "The dossier announces itself as running rather than freezing the window");
            settle.restart();
            while (shelf.openingReport()["running"].toBool() && settle.elapsed() < 10000)
                QTest::qWait(10);
            const auto dossier = shelf.openingReport();
            check(dossier["total"].toLongLong() == 1 && dossier["moves"].toList().size() == 1,
                  "The dossier counts the games that reached the position");
            check(dossier["moves"].toList()[0].toMap()["san"] == "c5",
                  "The move played from the position is the one reported");
            shelf.buildOpeningReport();
            check(!shelf.openingReport()["running"].toBool() &&
                      shelf.openingReport()["total"] == dossier["total"] &&
                      shelf.openingReport()["moves"] == dossier["moves"],
                  "Asking again for a dossier already computed answers at once, with the same figures");
            check(dossier["name"].toString().contains("B"),
                  "The dossier names the opening of the position it describes");
            // Et la commande explicite doit rattraper ce qui est déjà en base.
            QSignalSpy said(&shelf, &Controller::message);
            QElapsedTimer hand;
            hand.start();
            shelf.classifyLibraryOpenings();
            // Mesuré à deux secondes sur cent mille parties : l'appel doit rendre la main
            // tout de suite, sans quoi la fenêtre se fige le temps du classement.
            check(hand.elapsed() < 200, "Classifying hands control back at once rather than blocking");
            settle.restart();
            while (said.isEmpty() && settle.elapsed() < 10000)
                QTest::qWait(20);
            check(said.count() == 1 && !said.first().at(1).toBool(),
                  "Classifying again says what it did, as news rather than an error");
        }
        {
            // Plusieurs jeux de pièces côte à côte : avant, chaque import remplaçait le
            // précédent et le joueur ne pouvait pas revenir en arrière.
            QTemporaryDir home;
            Controller dresser(home.path());
            auto writeSet = [](const QString &folder) {
                QDir().mkpath(folder);
                for (QChar side : QString("wb"))
                    for (QChar kind : QString("KQRBNP")) {
                        QFile svg(folder + "/" + side + kind + ".svg");
                        if (!svg.open(QIODevice::WriteOnly))
                            return false;
                        svg.write("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"45\" height=\"45\">"
                                  "<rect width=\"45\" height=\"45\" fill=\"#808080\"/></svg>");
                    }
                return true;
            };
            QTemporaryDir sources;
            check(writeSet(sources.filePath("Alpha")) && writeSet(sources.filePath("Merida")),
                  "Write two piece sets to import");
            dresser.importPieceSet(QUrl::fromLocalFile(sources.filePath("Alpha")).toString());
            dresser.importPieceSet(QUrl::fromLocalFile(sources.filePath("Merida")).toString());
            auto sets = [&] { return dresser.preferences()["customPieceSets"].toList(); };
            check(sets().size() == 2 && sets()[0].toMap()["name"] == "Alpha" &&
                      sets()[1].toMap()["name"] == "Merida",
                  "Both sets are kept, named after the folder they came from");
            check(dresser.preferences()["pieceStyle"] == "custom" &&
                      dresser.preferences()["customPiecePath"] == sets()[1].toMap()["path"],
                  "The last import is the one in use");
            dresser.useCustomPieceSet(0);
            check(dresser.preferences()["customPiecePath"] == sets()[0].toMap()["path"],
                  "Switching back to the first set is one call");
            const auto dropped = sets()[0].toMap()["path"].toString();
            dresser.removeCustomPieceSet(0);
            check(sets().size() == 1 && !QFileInfo::exists(dropped),
                  "Removing a set drops it from the list and deletes its copy");
            check(dresser.preferences()["customPiecePath"] == sets()[0].toMap()["path"],
                  "Removing the set in use falls back to one that still exists");
            dresser.removeCustomPieceSet(0);
            check(sets().isEmpty() && dresser.preferences()["pieceStyle"] == "cburnett",
                  "With no custom set left, the board goes back to a bundled one");
            // Le dossier doit contenir les douze pièces : un dossier incomplet ne doit
            // pas laisser un jeu à moitié installé derrière lui.
            QSignalSpy refused(&dresser, &Controller::message);
            QDir().mkpath(sources.filePath("Vide"));
            dresser.importPieceSet(QUrl::fromLocalFile(sources.filePath("Vide")).toString());
            check(refused.count() == 1 && refused.first().at(1).toBool() && sets().isEmpty(),
                  "An incomplete folder is refused and installs nothing");
        }
        {
            // Reprise de l'ancien réglage : un seul chemin était retenu avant que
            // plusieurs jeux soient possibles.
            QTemporaryDir home;
            {
                QSettings settings;
                settings.setValue("customPiecePath", home.filePath("pieces/ancien"));
                settings.setValue("customPieceSets", QVariantList());
            }
            Controller inherited(home.path());
            const auto adopted = inherited.preferences()["customPieceSets"].toList();
            check(adopted.size() == 1 && adopted[0].toMap()["path"] == home.filePath("pieces/ancien"),
                  "A set installed before the list existed joins it at startup");
            QSettings().remove("customPiecePath");
            QSettings().remove("customPieceSets");
        }
        std::cout << checks << " desktop interaction checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "headless.h"
#include "portable.h"
#include "extension_worker.h"
#include "startup.h"
#include "install.h"
#include "local_network.h"
#ifdef Q_OS_ANDROID
#include <sys/system_properties.h>
#endif
#include <QSGRendererInterface>
#include <QScopeGuard>
#include <functional>
#ifdef __GLIBC__
#include <malloc.h>
#endif
#include <QDebug>
#include <QDir>
#include <QMouseEvent>
#include <QFile>
#include <QElapsedTimer>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QFileOpenEvent>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <memory>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>

// Une erreur imprévue pendant un clic, un minuteur ou une réponse réseau : sans ce filet,
// elle remonterait jusqu'à main et fermerait la fenêtre.
class Application : public QGuiApplication {
  public:
    using QGuiApplication::QGuiApplication;
    std::function<void(const QString &)> report;
    std::function<void(const QString &)> opened;
    bool notify(QObject *receiver, QEvent *event) override {
        try {
            if (event->type() == QEvent::FileOpen && opened) {
                const auto *asked = static_cast<QFileOpenEvent *>(event);
                opened(asked->file().isEmpty() ? asked->url().toString() : asked->file());
                return true;
            }
            return QGuiApplication::notify(receiver, event);
        } catch (const std::exception &e) {
            const auto text = QString::fromUtf8(e.what());
            qCritical().noquote() << "Trait64, erreur imprévue :" << text;
            if (report)
                report(text);
        }
        return false;
    }
};

// Ouvre le logiciel et rend son code de sortie ; lève une erreur si la bibliothèque ne s'ouvre pas.
// Là où le bureau n'offre pas de fenêtre « Ouvrir » à Qt, Qt dessine la sienne ; s'il lui manque
// un module, il tombe au lieu de le dire. Le paquet doit donc l'apporter : on l'ouvre pour voir.
static bool opensFiles([[maybe_unused]] QQmlEngine &engine) {
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    for (const char *kind : {"FileDialog", "FolderDialog"}) {
        QQmlComponent component(&engine);
        component.setData(QString("import QtQuick.Dialogs\n%1 { options: %1.DontUseNativeDialog }").arg(kind).toUtf8(), {});
        const std::unique_ptr<QObject> dialog(component.create());
        if (!dialog) {
            qCritical() << component.errorString();
            return false;
        }
        QMetaObject::invokeMethod(dialog.get(), "open");
        QMetaObject::invokeMethod(dialog.get(), "close");
    }
#endif
    return true;
}
static int openTrait64(Application &app, const QString &data, bool smoke, const QElapsedTimer &launch,
                       t64::Startup *startup) {
    Controller controller(data);
    app.report = [&controller](const QString &text) { emit controller.message(controller.uiText(text), true); };
    const auto silence = qScopeGuard([&app] { app.report = nullptr, app.opened = nullptr; });
    t64::LocalOnlyNetworkFactory localOnly; // doit survivre au moteur
    QQmlApplicationEngine engine;
    engine.setNetworkAccessManagerFactory(&localOnly);
    t64::BookReader::attach(&engine, *controller.reader());
    engine.rootContext()->setContextProperty("controller", &controller);
    bool qmlWarnings = false;
    QObject::connect(&engine, &QQmlEngine::warnings, &app,
                     [&](const QList<QQmlError> &) { qmlWarnings = true; });
#ifdef Q_OS_ANDROID
    const bool mobile = true;
#else
    // L'interface téléphone s'essaie aussi sur l'ordinateur.
    const bool mobile = qEnvironmentVariableIntValue("T64_MOBILE") == 1;
#endif
    engine.load(QUrl(mobile ? "qrc:/ui/MobileMain.qml" : "qrc:/ui/Main.qml"));
    if (engine.rootObjects().isEmpty()) {
        if (!startup)
            return 3;
        throw std::runtime_error("Il manque des fichiers d’affichage : réinstallez Trait64.");
    }
    if (startup) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        // Sans pilote graphique utilisable, Qt arrêterait le programme net. On le relance sans
        // lui, et le réglage reste.
        QObject::connect(window, &QQuickWindow::sceneGraphError, &app, [&app](auto, const QString &why) {
            qCritical().noquote() << "Trait64, carte graphique :" << why;
            QSettings settings;
            if (settings.value("softwareRendering").toBool())
                return app.exit(4);
            settings.setValue("softwareRendering", true);
            settings.sync();
            QProcess::startDetached(qEnvironmentVariable("APPIMAGE", QCoreApplication::applicationFilePath()),
                                    {"--wait-for-unlock"});
            app.quit();
        });
        startup->onShow([window, &controller](const QString &target) {
            window->show();
            window->raise();
            window->requestActivate();
            controller.openTarget(target);
        });
        // macOS remet les liens et les fichiers par un évènement, les autres en argument.
        app.opened = [&controller](const QString &target) { controller.openTarget(target); };
        QTimer::singleShot(0, &controller, [&controller] {
            controller.openTarget(Controller::targetOf(QCoreApplication::arguments()));
        });
        QTimer::singleShot(8000, &controller, [startup] { startup->settled(); });
        if (startup->crashes() > 0)
            emit controller.message(QCoreApplication::translate(
                "Trait64", "Le lancement précédent s’est arrêté tout seul : affichage de secours, sans la carte "
                           "graphique. Le détail est dans journal-precedent.txt, dossier des données."), true);
        controller.startBackgroundServices();
    }
    // L'essai de l'APK sur un appareil simulé : une petite base du catalogue, de bout en bout.
    // Android n'accepte d'arguments qu'en débogage : l'essai se demande par une propriété système.
    bool checkDownload = app.arguments().contains("--check-download");
#ifdef Q_OS_ANDROID
    char property[PROP_VALUE_MAX] = {};
    checkDownload = __system_property_get("debug.trait64.essai", property) > 0;
#endif
    if (checkDownload) {
        auto *content = controller.content();
        QObject::connect(content, &t64::Content::ready, &app,
                         [] { qInfo("essai du téléchargement : réussi"); });
        QObject::connect(content, &t64::Content::changed, &app, [content, was = false]() mutable {
            if (was && !content->busy())
                qInfo("essai du téléchargement : %s", qPrintable(content->status()));
            was = content->busy();
        });
        QTimer::singleShot(2000, &app, [content] { content->install("pgnmentor-steinitz"); });
    }
    // Mesure : le temps jusqu'à la première image affichée, puis on quitte.
    if (app.arguments().contains("--startup-timing")) {
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        qInfo("chargement QML : %lld ms", launch.elapsed());
        QObject::connect(window, &QQuickWindow::frameSwapped, &app, [&] {
            qInfo("première image : %lld ms", launch.elapsed());
            app.quit();
        }, Qt::SingleShotConnection);
    }
    if (smoke) {
        QString error;
        if (!controller.smokeTest(&error)) {
            qCritical() << error;
            return 4;
        }
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const QString screenshot = qEnvironmentVariable("T64_SCREENSHOT");
        if (!screenshot.isEmpty() && qEnvironmentVariableIsSet("T64_SCREENSHOT_WIDTH"))
            window->resize(qEnvironmentVariableIntValue("T64_SCREENSHOT_WIDTH"),
                           qEnvironmentVariableIntValue("T64_SCREENSHOT_HEIGHT"));
        // Traverse every page so that QML delegates and lazy models are exercised.
        // Les instants suivent le nombre de pages : figés, l'ajout d'une page faisait
        // tomber le dernier pas de la traversée après le choix de la page à capturer,
        // qui se retrouvait écrasé.
        // Pour les captures de la documentation : des coups joués, la langue choisie et,
        // si demandé, le moteur lancé (le temps de la capture s'allonge d'autant).
        const bool analyse = qEnvironmentVariableIntValue("T64_SCREENSHOT_ANALYSE") > 0;
        // Des coups UCI séparés par des espaces, joués dans une nouvelle étude.
        if (const auto moves = qEnvironmentVariable("T64_SCREENSHOT_MOVES"); !moves.isEmpty()) {
            controller.newGame();
            for (const auto &uci : moves.split(' ', Qt::SkipEmptyParts))
                controller.move(uci);
        }
        // Une partie de la bibliothèque, ouverte au demi-coup voulu : « 1234:30 ».
        if (const auto game = qEnvironmentVariable("T64_SCREENSHOT_GAME").split(':'); game.size() == 2) {
            controller.loadGame(game[0].toLongLong());
            for (int i = 0; i < game[1].toInt(); ++i)
                controller.step(1);
        }
        if (const auto name = qEnvironmentVariable("T64_SCREENSHOT_PROFILE"); !name.isEmpty()) {
            controller.addProfile(name);
            controller.removeProfile(0); // celui de l'essai de démarrage
        }
        if (const auto player = qEnvironmentVariable("T64_SCREENSHOT_PLAYER"); !player.isEmpty())
            controller.inspectPlayer(player);
        if (analyse)
            QTimer::singleShot(100, &app, [&controller] { controller.toggleAnalysis(); });
        // Une base PGN importée avant la capture, pour montrer une bibliothèque remplie.
        const bool importing = qEnvironmentVariableIsSet("T64_SCREENSHOT_IMPORT");
        if (importing)
            controller.importFile(
                QUrl::fromLocalFile(qEnvironmentVariable("T64_SCREENSHOT_IMPORT")).toString());
        if (const auto language = qEnvironmentVariable("T64_SCREENSHOT_LANGUAGE"); !language.isEmpty())
            controller.setPreference("language", language);
        // Le thème est posé dès le départ : changé juste avant la capture, il lançait les
        // fondus de couleur des boutons, que l'écran virtuel ne fait pas avancer, et les
        // boutons restaient de la couleur de l'ancien thème sur l'image.
        // Sans fondus non plus : un dialogue ouvert juste avant la capture lançait les siens,
        // que l'écran virtuel ne fait pas avancer non plus.
        if (!screenshot.isEmpty())
            controller.setPreference("reduceMotion", true);
        if (const auto theme = qEnvironmentVariable("T64_SCREENSHOT_THEME");
            theme == "light" || theme == "dark")
            controller.setPreference("lightTheme", theme == "light");
        if (const auto style = qEnvironmentVariable("T64_SCREENSHOT_STYLE"); !style.isEmpty())
            controller.setPreference("interfaceStyle", style);
        constexpr int pages = 10, step = 170;
        const int sweep = 150 + pages * step + (analyse ? 6000 : 0) + (importing ? 8000 : 0);
        for (int i = 0; i < pages; ++i)
            QTimer::singleShot(150 + i * step, &app, [window, i] { window->setProperty("page", i); });
        QTimer::singleShot(sweep, &app, [window] {
            const int page = qEnvironmentVariableIsSet("T64_SCREENSHOT_PAGE")
                                 ? qEnvironmentVariableIntValue("T64_SCREENSHOT_PAGE")
                                 : 2;
            window->setProperty("page", qBound(0, page, pages - 1));
            // Un nom finissant par « Menu » ouvre ce menu et surligne sa première
            // entrée : l'état survolé ne se voyait sur aucune capture, et c'est
            // justement là que le fond du menu peignait le texte en noir sur noir.
            const auto preview = qEnvironmentVariable("T64_PREVIEW");
            const bool menu = preview.endsWith("Menu");
            // Les fenêtres secondaires naissent à leur première ouverture : on les crée
            // toutes pour trouver celle qu'il faut montrer.
            if (!preview.isEmpty())
                window->setProperty("preloadDialogs", true);
            if (!preview.isEmpty())
                if (auto *opened = window->findChild<QObject *>(menu ? preview : preview + "Dialog")) {
                    QMetaObject::invokeMethod(opened, "open");
                    if (qEnvironmentVariableIsSet("T64_PREVIEW_TAB"))
                        opened->setProperty("tab", qEnvironmentVariableIntValue("T64_PREVIEW_TAB"));
                    if (menu)
                        opened->setProperty("currentIndex", 0);
                }
            // Une disposition des panneaux, en JSON comme dans les préférences.
            if (const auto dock = qEnvironmentVariable("T64_SCREENSHOT_DOCK"); !dock.isEmpty()) {
                QVariant layout;
                QMetaObject::invokeMethod(window, "parseDock", Q_RETURN_ARG(QVariant, layout), Q_ARG(QVariant, dock));
                window->setProperty("dockLayout", layout);
            }
            // Le pointeur de l'écran virtuel attend en haut à gauche, sur un bouton dont l'infobulle
            // se retrouvait sur chaque image.
            const QPointF corner(window->width() - 1, window->height() - 1);
            QMouseEvent away(QEvent::MouseMove, corner, corner, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
            QCoreApplication::sendEvent(window, &away);
            // Un panneau de l'analyse : « human », « graph »…
            if (const auto panel = qEnvironmentVariable("T64_SCREENSHOT_PANEL"); !panel.isEmpty())
                QMetaObject::invokeMethod(window, "showPanel", Q_ARG(QVariant, panel));
            // Un onglet ou un bouton de la page, par son nom.
            if (auto *button = window->findChild<QObject *>(qEnvironmentVariable("T64_SCREENSHOT_CLICK", "-"))) {
                button->setProperty("checked", true);
                QMetaObject::invokeMethod(button, "clicked");
            }
        });
        // Le temps qu’une lecture de la bibliothèque finisse, si la page en lance une.
        QTimer::singleShot(sweep + 500 + qEnvironmentVariableIntValue("T64_SCREENSHOT_WAIT"), &app, [&, window, screenshot] {
            if (screenshot.isEmpty()) {
                if (!opensFiles(engine)) {
                    app.exit(7);
                    return;
                }
                qInfo() << "Desktop smoke test completed";
                app.exit(qmlWarnings ? 5 : 0);
                return;
            }
            auto capture = window->contentItem()->grabToImage();
            if (!capture) {
                qCritical() << "Unable to capture window";
                app.exit(6);
                return;
            }
            QObject::connect(capture.data(), &QQuickItemGrabResult::ready, &app,
                             [&, capture, screenshot] {
                                 const bool saved = capture->saveToFile(screenshot);
                                 qInfo() << "Desktop capture saved:" << saved;
                                 app.exit(qmlWarnings ? 5 : saved ? 0 : 6);
                             });
        });
    }
    const int code = app.exec();
    if (startup) {
        engine.rootObjects().first()->setProperty("visible", false);
        startup->settled();
        t64::limitShutdown(5000);
    }
    return code;
}

// Les commandes sans fenêtre : ni écran, ni pilote graphique, ni verrou de fenêtre.
static int headless(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("Trait64");
    QCoreApplication::setOrganizationName("Trait64");
    QCoreApplication::setApplicationVersion(T64_VERSION);
    QString data = t64::portableData();
    if (data.isEmpty())
        data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    else
        t64::usePortableData(data);
    QDir().mkpath(data);
    return t64::runHeadless(app.arguments(), data);
}

int main(int argc, char *argv[]) {
    if (t64::isExtensionWorker(argc, argv))
        return t64::extensionWorker(argc, argv);
    QElapsedTimer launch;
    launch.start();
#ifdef __GLIBC__
    // Chaque fil garde sinon pour lui la mémoire de ses calculs : après quelques filtres sur les
    // statistiques, le double de ce qui sert.
    mallopt(M_ARENA_MAX, 2);
#endif
    argc = Controller::trustedArguments(argc, argv);
    if (argc > 1 && t64::isHeadless({QString(), QString::fromLocal8Bit(argv[1])}))
        return headless(argc, argv);
    Application app(argc, argv);
    QCoreApplication::setApplicationName("Trait64");
    QCoreApplication::setOrganizationName("Trait64");
    QCoreApplication::setApplicationVersion(T64_VERSION);
    if (t64::installOver(app.arguments()))
        return 0;
    // Les deux sessions de bureau nomment l'icône autrement : Wayland ne la trouve que
    // par le nom du fichier .desktop et ignore setWindowIcon, X11 fait l'inverse. Sans
    // ces deux lignes, la fenêtre porte l'icône générique quoi qu'on installe. Flatpak et
    // Snap renomment ce fichier : le nom suit le leur.
    QGuiApplication::setDesktopFileName(qEnvironmentVariableIsSet("FLATPAK_ID") ? qEnvironmentVariable("FLATPAK_ID")
                                        : qEnvironmentVariableIsSet("SNAP")     ? QStringLiteral("trait64_trait64")
                                                                                : QStringLiteral("trait64"));
    // Bâtie depuis des PNG, non depuis le SVG : charger une icône vectorielle réclame le
    // greffon d'icônes de Qt, absent des dépendances sous Debian 12 — l'icône serait
    // alors silencieusement vide, sans rien pour le signaler.
    QIcon logo;
    for (int side : {16, 24, 32, 48, 64, 128, 256})
        logo.addFile(QString(":/assets/app/trait64-%1.png").arg(side), QSize(side, side));
    QGuiApplication::setWindowIcon(logo);
    t64::usePlainLabels();
    // IBM Plex Sans, livrée avec le programme (licence OFL) : une police de travail, nette
    // aux petites tailles des listes et de la notation, et la même sur chaque système au
    // lieu de la police par défaut de chacun.
    for (const char *weight : {"Regular", "Medium", "SemiBold", "Bold"})
        QFontDatabase::addApplicationFont(QString(":/assets/fonts/IBMPlexSans-%1.ttf").arg(weight));
    // OpenDyslexic (OFL), au choix dans l'apparence : ses lettres alourdies par le bas se
    // confondent moins.
    for (const char *weight : {"Regular", "Bold"})
        QFontDatabase::addApplicationFont(QString(":/assets/fonts/OpenDyslexic-%1.otf").arg(weight));
    // Les symboles d'annotation rares (⩲ ⩱ ⟳ ⨀…) manquent à la plupart des polices : un
    // extrait de Noto Sans Math (OFL) les fournit, en secours de chaque famille.
    QFontDatabase::addApplicationFont(":/assets/fonts/NotoSansMath-Symbols.ttf");
    for (const auto &family : QFontDatabase::families())
        if (family != "Noto Sans Math")
            QFont::insertSubstitution(family, "Noto Sans Math");
    const bool smoke = app.arguments().contains("--smoke-test");
    QTemporaryDir temporary;
    if (smoke) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temporary.path());
    }
    // Sur une clé USB, tout reste à côté du programme.
    const QString portable = smoke ? QString() : t64::portableData();
    if (!portable.isEmpty())
        t64::usePortableData(portable);
    QString data = portable.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : portable;
    // Les captures de la documentation peuvent reprendre une bibliothèque déjà remplie.
    if (smoke)
        data = qEnvironmentVariable("T64_SCREENSHOT_DATA", temporary.path());
    QDir().mkpath(data);
#ifdef Q_OS_ANDROID
    // Android n'a pas de dossier temporaire commun : SQLite y trie les gros imports.
    qputenv("SQLITE_TMPDIR", QFile::encodeName(QStandardPaths::writableLocation(QStandardPaths::CacheLocation)));
#endif
    if (smoke) {
        try {
            return openTrait64(app, data, true, launch, nullptr);
        } catch (const std::exception &e) {
            qCritical() << "Trait64:" << e.what();
            return 1;
        }
    }
    t64::Startup startup(data);
    while (!startup.acquire(app.arguments().contains("--wait-for-unlock"), Controller::targetOf(app.arguments()))) {
        if (startup.kind() != "running")
            return 0; // la fenêtre déjà ouverte vient de passer devant
        if (!startup.explain({}))
            return 2;
    }
#ifdef Q_OS_WIN
    // Le .zip n'a pas d'installeur : les liens trait64:// s'inscrivent au premier lancement, et
    // suivent le programme s'il change de dossier. Une clé USB ne laisse rien sur la machine.
    if (t64::portableData().isEmpty()) {
        QSettings link("HKEY_CURRENT_USER\\Software\\Classes\\trait64", QSettings::NativeFormat);
        const auto open = '"' + QDir::toNativeSeparators(QCoreApplication::applicationFilePath()) + "\" \"%1\"";
        if (link.value("shell/open/command/Default").toString() != open) {
            link.setValue("Default", "URL:Trait64");
            link.setValue("URL Protocol", "");
            link.setValue("shell/open/command/Default", open);
        }
    }
#endif
    // Un pilote graphique défaillant fait tomber le programme avant la première image : on
    // dessine alors sans lui, et pour de bon si cela se répète.
    QSettings settings;
    if (startup.crashes() > 1)
        settings.setValue("softwareRendering", true);
    if (startup.crashes() > 0 || settings.value("softwareRendering").toBool())
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    for (;;) {
        try {
            return openTrait64(app, data, false, launch, &startup);
        } catch (const std::exception &e) {
            if (!startup.explain(QString::fromUtf8(e.what())))
                return 1;
        }
    }
}

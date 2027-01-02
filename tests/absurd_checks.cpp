// SPDX-License-Identifier: AGPL-3.0-or-later
// Tout ce que l'interface peut appeler, appelé avec n'importe quoi : textes vides ou sans
// queue ni tête, rangs négatifs, nombres énormes. Rien ne doit tomber, laisser fuir une
// exception (QML ne les rattrape pas : le programme se fermerait) ni figer la fenêtre.
#include "controller.h"
#include <QDesktopServices>
#include <QElapsedTimer>
#include <QMetaMethod>
#include <QNetworkProxy>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickWindow>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTest>
#include <array>
#include <iostream>

void check(bool ok, const char *message);

namespace {
class Deaf : public QObject { // les liens et dossiers que l'on demanderait au bureau d'ouvrir
    Q_OBJECT
  public slots:
    void ignore(const QUrl &) {}
};

QVariant absurd(const QMetaType &type, int round) {
    static const QStringList texts{"", "zzz", "-1", "../../etc/passwd", "8/8/8/8/8/8/8/8 w - - 0 1", "1. e4 (1. d4",
                                   "e2e4", "<b>&amp;%1 %2", QString(5000, QChar(0x265E)), "file:///nulle/part.pgn"};
    static const QList<qint64> numbers{0, -1, 1, 999999, INT_MAX, INT_MIN};
    switch (type.id()) {
    case QMetaType::QString: return texts[round % texts.size()];
    case QMetaType::Int: return int(numbers[round % numbers.size()]);
    case QMetaType::LongLong: return numbers[round % numbers.size()];
    case QMetaType::Double: return QList<double>{0, -1, 1e300, qQNaN()}[round % 4];
    case QMetaType::Bool: return round % 2 == 0;
    case QMetaType::QStringList: return round % 2 ? QStringList{"", "zzz"} : QStringList();
    case QMetaType::QVariantList: return round % 2 ? QVariantList{-1, "zzz", QVariantMap()} : QVariantList();
    case QMetaType::QVariantMap: return round % 2 ? QVariantMap{{"id", -1}, {"name", "zzz"}, {"fen", "zzz"}, {"white", 3}} : QVariantMap();
    default: return {};
    }
}
// Rien ne sort de la machine, ni du dossier de l'essai.
class Alone {
  public:
    explicit Alone(const QString &folder) {
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::HttpProxy, "127.0.0.1", 1));
        for (const char *scheme : schemes)
            QDesktopServices::setUrlHandler(scheme, &deaf_, "ignore");
        QDir().mkpath(folder + "/ici");
        QDir::setCurrent(folder + "/ici"); // ce qu'un nom de fichier absurde ferait écrire
    }
    ~Alone() {
        for (const char *scheme : schemes)
            QDesktopServices::unsetUrlHandler(scheme);
    }

  private:
    static constexpr std::array schemes{"http", "https", "file", "mailto"};
    Deaf deaf_;
};
QStringList complaints; // ce que l'interface reproche à ses propres fichiers
int gestures = 0;       // le geste en cours, pour situer le premier reproche
} // namespace

// Des clics, des glissés et des touches au hasard, sur toutes les pages de la vraie fenêtre.
// La graine est affichée : la même refait exactement le même parcours.
int randomClicks(const QString &folder) {
    const Alone alone(folder);
    const auto asked = qEnvironmentVariableIntValue("T64_SEED"), seconds = qEnvironmentVariableIntValue("T64_SECONDS");
    const quint32 seed = asked > 0 ? quint32(asked) : 64;
    QRandomGenerator chance(seed);
    Controller c(folder + "/hasard");
    c.loadExamples();
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("controller", &c);
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &text) {
        static const QRegularExpression wrong("TypeError|ReferenceError|Binding loop|Unable to assign|is not a function");
        if (!text.contains(wrong))
            return;
        if (complaints.isEmpty())
            std::cerr << "  premier reproche au geste " << gestures << " : " << text.toStdString() << std::endl;
        complaints << text;
    });
    const bool phone = QCoreApplication::arguments().contains("--phone");
    engine.load(QUrl(phone ? "qrc:/ui/MobileMain.qml" : "qrc:/ui/Main.qml"));
    check(!engine.rootObjects().isEmpty(), "The window opens");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    window->resize(phone ? QSize(390, 844) : QSize(1280, 800));
    const bool talk = qEnvironmentVariableIsSet("T64_ABSURD");
    static const QList<int> keys{Qt::Key_Escape, Qt::Key_Return, Qt::Key_Tab, Qt::Key_Left, Qt::Key_Right, Qt::Key_Up,
                                 Qt::Key_Down, Qt::Key_Space, Qt::Key_Delete, Qt::Key_A, Qt::Key_E, Qt::Key_4, Qt::Key_Z,
                                 Qt::Key_F, Qt::Key_N, Qt::Key_PageDown, Qt::Key_Home, Qt::Key_End, Qt::Key_F1};
    // La langue change sur chaque page, puis la fenêtre de taille : une liste refaite à ce
    // moment laissait à la mise en page un élément détruit.
    for (int page = 0; page < (phone ? 5 : 10); ++page) {
        window->setProperty("page", page);
        QTest::qWait(40);
        for (const char *language : {"de", "fr"}) {
            c.setPreference("language", language);
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            window->resize(window->size() + QSize(page % 2 ? 60 : -60, 0));
            QTest::qWait(40);
        }
    }
    QElapsedTimer clock;
    clock.start();
    gestures = 0;
    qint64 longest = 0;
    while (clock.elapsed() < (seconds > 0 ? seconds : 20) * 1000) {
        const QPoint at(chance.bounded(window->width()), chance.bounded(window->height()));
        const int what = chance.bounded(100);
        if (talk)
            std::cerr << gestures << ' ' << what << ' ' << at.x() << ',' << at.y() << std::endl;
        QElapsedTimer gesture;
        gesture.start();
        if (what < 3)
            window->setProperty("page", chance.bounded(phone ? 5 : 10));
        else if (what < 65)
            QTest::mouseClick(window, Qt::LeftButton, {}, at);
        else if (what < 70)
            QTest::mouseClick(window, Qt::RightButton, {}, at);
        else if (what < 74)
            QTest::mouseDClick(window, Qt::LeftButton, {}, at);
        else if (what < 80) {
            QTest::mousePress(window, Qt::LeftButton, {}, at);
            QTest::mouseMove(window, QPoint(chance.bounded(window->width()), chance.bounded(window->height())));
            QTest::mouseRelease(window, Qt::LeftButton, {}, QPoint(chance.bounded(window->width()), chance.bounded(window->height())));
        } else if (what < 90)
            QTest::keyClick(window, Qt::Key(keys[chance.bounded(int(keys.size()))]));
        else if (what < 94) // Ctrl+Q ferme le programme, les autres sont bienvenus
            QTest::keyClick(window, Qt::Key(keys[chance.bounded(int(keys.size()))]), Qt::ControlModifier);
        else
            QTest::keyClick(window, Qt::Key_Escape); // sans quoi l'on resterait dans la première fenêtre ouverte
        QCoreApplication::processEvents();
        longest = std::max(longest, gesture.elapsed());
        if (talk && gesture.elapsed() > 300)
            std::cerr << "  lent : " << gesture.elapsed() << " ms" << std::endl;
        ++gestures;
        if (!window->isVisible())
            window->show();
    }
    qInstallMessageHandler(nullptr);
    complaints.removeDuplicates();
    for (const auto &each : complaints)
        std::cerr << "  " << each.toStdString() << '\n';
    std::cout << gestures << " gestes, graine " << seed << ", le plus long " << longest << " ms\n";
    check(complaints.isEmpty(), "Random clicks never make the interface complain");
    return 0;
}

int absurdChecks(const QString &folder) {
    const Alone alone(folder);
    Controller c(folder + "/absurde");
    c.setPreference("enginePath", QString());
    c.newGame();
    for (const char *move : {"e2e4", "e7e5", "g1f3", "b8c6"})
        c.move(move);
    c.saveGame();
    const bool talk = qEnvironmentVariableIsSet("T64_ABSURD");
    const QByteArray only = qgetenv("T64_ABSURD_ONLY");
    // Le contrôleur, puis les outils qu'il prête à l'interface.
    QList<QObject *> targets{&c};
    for (const char *name : {"content", "lichessPlay", "reader", "comparison", "tournament", "analysisQueue", "simul"})
        targets << c.property(name).value<QObject *>();
    check(!targets.contains(nullptr), "Every tool of the interface is reachable");
    int called = 0;
    QStringList leaks, slow;
    const auto call = [&](QObject *target, int at, int round) {
        const auto method = target->metaObject()->method(at);
        if (method.methodType() != QMetaMethod::Method || (!only.isEmpty() && method.name() != only))
            return;
        std::vector<QVariant> values;
        for (int i = 0; i < method.parameterCount(); ++i) {
            const auto type = method.parameterMetaType(i);
            values.push_back(absurd(type, round + i));
            if (!values.back().isValid() && type.id() != QMetaType::QVariant)
                return; // un type que l'interface ne sait pas fabriquer
        }
        QVariant back;
        void *arguments[12] = {};
        if (method.returnMetaType().isValid() && method.returnMetaType().id() != QMetaType::Void) {
            back = QVariant(method.returnMetaType());
            arguments[0] = back.data();
        }
        for (int i = 0; i < method.parameterCount(); ++i)
            arguments[i + 1] = method.parameterMetaType(i).id() == QMetaType::QVariant
                                   ? static_cast<void *>(&values[size_t(i)])
                                   : values[size_t(i)].data();
        if (talk)
            std::cerr << round << ' ' << method.methodSignature().constData() << std::endl;
        QElapsedTimer clock;
        clock.start();
        try {
            QMetaObject::metacall(target, QMetaObject::InvokeMetaMethod, at, arguments);
        } catch (const std::exception &e) {
            leaks << method.name() + " : " + e.what();
        }
        if (clock.elapsed() > 1500)
            slow << QString("%1 : %2 ms").arg(QString::fromLatin1(method.name())).arg(clock.elapsed());
        ++called;
        QCoreApplication::processEvents();
    };
    for (int round = 0; round < 10; ++round)
        for (auto *target : targets)
            for (int at = target->metaObject()->methodOffset(); at < target->metaObject()->methodCount(); ++at)
                call(target, at, round);
    leaks.removeDuplicates();
    for (const auto &each : leaks + slow)
        std::cerr << "  " << each.toStdString() << '\n';
    check(called > 4000, "Everything the interface can call was called");
    check(leaks.isEmpty(), "No call lets an exception escape to QML");
    check(slow.isEmpty(), "No call freezes the window");
    c.cancelTask();
    check(QTest::qWaitFor([&] { return !c.busy(); }, 20000), "Whatever was started can be interrupted");
    c.stopPlaying();
    for (int tab = 15; tab > 0; --tab) // seize études au plus : on fait de la place
        c.closeTab(tab);
    c.newGame();
    c.move("d2d4");
    check(c.state()["node"].toInt() == 1, "The program still plays after all of it");
    std::cout << called << " appels absurdes\n";
    return 0;
}

#include "absurd_checks.moc"

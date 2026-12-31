// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
// `desktop_tests --showcase <folder>`: README screenshots from a realistic session
// (a commented game, several library games, the engine running when T64_STOCKFISH is set).
// T64_LANG picks the language; T64_FRAMES, a folder, records the README animation there instead,
// from the library T64_LIBRARY and its game T64_GAME when they are given.

int showcaseProbe(const QString &directory, const QString &output) {
    QSettings().setValue("language", qEnvironmentVariable("T64_LANG", "fr"));
    QSettings().setValue("lightTheme", true);
    if (const auto library = qEnvironmentVariable("T64_LIBRARY"); !library.isEmpty()) {
        QDir().mkpath(directory + "/showcase");
        QFile::copy(library, directory + "/showcase/library.sqlite");
    }
    Controller c(directory + "/showcase");
    if (!qEnvironmentVariable("T64_STOCKFISH").isEmpty()) {
        c.setPreference("enginePath", qEnvironmentVariable("T64_STOCKFISH"));
        c.setPreference("multiPV", 3);
    }
    c.importText(
        "[Event \"Open de Lyon\"]\n[Date \"2025.07.14\"]\n[White \"Moreau, Lucas\"]\n[Black \"Lefèvre, Camille\"]\n"
        "[WhiteElo \"2417\"]\n[BlackElo \"2384\"]\n[Result \"1-0\"]\n[ECO \"B90\"]\n\n"
        "1. e4 c5 2. Nf3 d6 3. d4 cxd4 4. Nxd4 Nf6 5. Nc3 a6 6. Be3 e5 (6... e6 7. f3 b5 8. Qd2 Nbd7 9. g4) 7. Nb3 Be6 "
        "8. f3 {Le plan f3, Dd2 et grand roque : les Blancs visent g4-g5 sur l'aile roi.} Be7 9. Qd2 O-O 10. O-O-O Nbd7 "
        "11. g4 b5 12. g5 Nh5 13. Nd5! Bxd5 14. exd5 f5?! 15. gxf6 Bxf6 16. Bh3 b4? 17. Kb1 a5?? 1-0\n\n"
        "[Event \"Championnat régional\"]\n[White \"Durand, Inès\"]\n[Black \"Petit, Hugo\"]\n[WhiteElo \"2290\"]\n"
        "[BlackElo \"2311\"]\n[Result \"1/2-1/2\"]\n[Date \"2025.05.02\"]\n\n1. e4 c5 2. Nf3 d6 3. d4 cxd4 4. Nxd4 Nf6 5. Nc3 a6 "
        "6. Be3 e5 7. Nb3 Be6 8. Be2 Be7 9. O-O O-O 1/2-1/2\n\n"
        "[Event \"Ligue nationale\"]\n[White \"Garnier, Paul\"]\n[Black \"Roux, Emma\"]\n[WhiteElo \"2455\"]\n"
        "[BlackElo \"2402\"]\n[Result \"0-1\"]\n[Date \"2024.11.23\"]\n\n1. e4 c5 2. Nf3 d6 3. d4 cxd4 4. Nxd4 Nf6 5. Nc3 a6 "
        "6. Be3 e5 7. Nb3 Be6 8. f3 h5 9. Qd2 Nbd7 0-1\n\n"
        "[Event \"Open international\"]\n[White \"Blanc, Arthur\"]\n[Black \"Chevalier, Zoé\"]\n[WhiteElo \"2330\"]\n"
        "[BlackElo \"2356\"]\n[Result \"1/2-1/2\"]\n[Date \"2024.04.19\"]\n\n1. d4 d5 2. c4 e6 3. Nc3 Nf6 4. Bg5 Be7 1/2-1/2");
    QElapsedTimer wait;
    wait.start();
    while ((c.busy() || c.librarySearching()) && wait.elapsed() < 15000) QTest::qWait(20);
    qint64 id = 0;
    for (const auto &value : c.games())
        if (value.toMap()["white"] == "Moreau, Lucas") id = value.toMap()["id"].toLongLong();
    check(id > 0, "Showcase game imported");
    c.loadGame(id);
    // 7... Be6: main-line node 14.
    for (int ply = 0; ply < 14; ++ply) c.step(1);
    const int node = c.state()["node"].toInt();
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("controller", &c);
    t64::BookReader::attach(&engine, *c.reader());
    engine.load(QUrl("qrc:/ui/Main.qml"));
    check(!engine.rootObjects().isEmpty(), "Showcase QML loads");
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    window->resize(1440, 900);
    // T64_WEIGHT : combien d'éléments chaque partie de la fenêtre a bâtis dès l'ouverture.
    if (qEnvironmentVariableIsSet("T64_WEIGHT")) {
        const std::function<int(const QQuickItem *)> items = [&](const QQuickItem *from) {
            int total = 1;
            for (const auto *child : from->childItems())
                total += items(child);
            return total;
        };
        const std::function<void(const QQuickItem *, int)> tell = [&](const QQuickItem *from, int depth) {
            for (const auto *child : from->childItems())
                if (const int n = items(child); n > 60 && depth < 14) {
                    std::cout << std::string(size_t(depth), ' ') << n << ' ' << child->metaObject()->className() << ' '
                              << child->objectName().toStdString() << '\n';
                    tell(child, depth + 1);
                }
        };
        std::cout << window->findChildren<QObject *>().size() << " objets\n";
        tell(window->contentItem(), 0);
        return 0;
    }
    auto grab = [&](const QString &name) {
        QTest::qWait(300);
        auto image = window->contentItem()->grabToImage();
        QSignalSpy ready(image.data(), &QQuickItemGrabResult::ready);
        check(ready.wait(5000) && image->saveToFile(output + "/" + name + ".png"), "Showcase screenshot saved");
    };
    if (const auto frames = qEnvironmentVariable("T64_FRAMES"); !frames.isEmpty()) {
        // Une tournée d'une quinzaine de secondes : la bibliothèque, une partie que le moteur
        // suit coup après coup, puis l'arbre d'ouvertures. Dix images par seconde.
        int shot = 0;
        const auto film = [&](int count) {
            for (int i = 0; i < count; ++i) {
                // Loin du bouton du coin, dont l'infobulle restait sur toute l'animation.
                const QPointF corner(window->width() - 1, window->height() - 1);
                QMouseEvent away(QEvent::MouseMove, corner, corner, Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(window, &away);
                QTest::qWait(60);
                window->grabWindow().save(QString("%1/%2.png").arg(frames).arg(++shot, 4, 10, QChar('0')));
            }
        };
        const auto wanted = qEnvironmentVariableIntValue("T64_GAME");
        c.loadGame(wanted ? wanted : id);
        const int moves = wanted ? 24 : 14;
        window->resize(1280, 800);
        window->setProperty("page", 1);
        QTest::qWait(800);
        film(22);
        window->setProperty("page", 2);
        c.navigate(0);
        if (!qEnvironmentVariable("T64_STOCKFISH").isEmpty())
            c.toggleAnalysis();
        QTest::qWait(1500);
        for (int ply = 0; ply < moves; ++ply) {
            c.step(1);
            film(wanted ? 4 : 6);
        }
        film(18);
        if (c.state()["analysis"].toBool())
            c.toggleAnalysis();
        window->setProperty("page", 3);
        QTest::qWait(800);
        film(24);
        std::cout << shot << " frames written\n";
        return 0;
    }
    // T64_PAGES : chaque page de la fenêtre, dans l'ordre des onglets, pour les relire d'un œil.
    if (qEnvironmentVariableIsSet("T64_PAGES")) {
        if (const auto player = qEnvironmentVariable("T64_PLAYER"); !player.isEmpty())
            c.inspectPlayer(player);
        for (int page = 0; page < 10; ++page) {
            window->setProperty("page", page);
            QTest::qWait(1200);
            grab(QString("page%1").arg(page));
            QAccessible::setActive(true);
            for (const auto &control : silentControls(window))
                qInfo("muet : page %d, %s", page, qPrintable(control));
            QAccessible::setActive(false);
        }
        for (const auto *shelf : {"Grandes bases", "reference", "syzygy"}) {
            window->setProperty("page", 0);
            QMetaObject::invokeMethod(window->findChild<QObject *>("basesPage"), "download", Q_ARG(QVariant, QString(shelf)));
            QTest::qWait(400);
            grab(QString("download-%1").arg(QString(shelf).section(' ', 0, 0)));
        }
        // Le guide : ses sections, puis une question.
        window->setProperty("preloadDialogs", true);
        QTest::qWait(500);
        if (auto *guide = window->findChild<QObject *>("guideDialog")) {
            for (const auto &[name, section] : {std::pair("guide", 1), std::pair("guide-faq", 3)}) {
                QMetaObject::invokeMethod(guide, "openAt", Q_ARG(QVariant, section));
                QTest::qWait(400);
                window->grabWindow().save(output + "/" + name + ".png");
            }
            window->findChild<QObject *>("guideSearch")->setProperty("text", "mon ordinateur est lent");
            QTest::qWait(500);
            window->grabWindow().save(output + "/guide-recherche.png");
            QMetaObject::invokeMethod(guide, "close");
        }
        // T64_BOOK : un livre ouvert depuis les études, à côté de la partie.
        if (const QFileInfo book(qEnvironmentVariable("T64_BOOK")); book.isFile()) {
            c.setPreference("bookFolder", book.absolutePath());
            window->setProperty("page", 8);
            window->findChild<QQuickItem *>("studiesTabBooks")->setProperty("checked", true);
            QTest::qWait(600);
            grab("books");
            c.newGame();
            c.move("e2e4");
            QMetaObject::invokeMethod(window, "showReader", Q_ARG(QVariant, book.filePath()));
            QTest::qWait(1500);
            c.reader()->press(0, .37, .16);
            QTest::qWait(1000);
            grab("book-and-study");
        }
        return 0;
    }
    window->setProperty("page", 1);
    grab("library");
    window->setProperty("page", 2);
    c.navigate(node);
    if (!qEnvironmentVariable("T64_STOCKFISH").isEmpty()) {
        c.toggleAnalysis();
        QTest::qWait(4000);
    }
    grab("analysis");
    if (c.state()["analysis"].toBool()) c.toggleAnalysis();
    // Le bilan, s'il y a un moteur : une analyse courte suffit pour les cartes de précision.
    if (!qEnvironmentVariable("T64_STOCKFISH").isEmpty()) {
        c.analyseGame(150, false, 12);
        QElapsedTimer review;
        review.start();
        QTest::qWait(200);
        while (c.reviewState()["running"].toBool() && review.elapsed() < 120000) QTest::qWait(100);
        if (auto *dialog = window->findChild<QObject *>("reviewLazy")) QMetaObject::invokeMethod(dialog, "open");
        QTest::qWait(500);
        grab("review");
    }
    std::cout << "Showcase screenshots written to " << output.toStdString() << "\n";
    return 0;
}

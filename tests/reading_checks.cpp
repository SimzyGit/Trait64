// SPDX-License-Identifier: AGPL-3.0-or-later
// Le lecteur de livres : un PDF fabriqué ici, avec un diagramme gris, un autre hachuré, du
// texte et une solution ; les clics doivent retrouver la partie, la position et le trait.
#include "controller.h"
#include "bookfile.h"
#include "scanned.h"
#include "diagram_reader.h"
#include <QJsonDocument>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QPdfWriter>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>
#include <iostream>

extern int checks;
void comfortChecks(Controller &c);
void lessonChecks(Controller &c);
void newWindows(Controller &c);
void check(bool ok, const char *message);

namespace {
bool until(const std::function<bool()> &ready, int ms = 15000) { return QTest::qWaitFor(ready, ms); }

void drawBoard(QPainter &painter, const QString &placement, const QRectF &box, bool hatched) {
    const double cell = box.width() / 8;
    int row = 0, column = 0;
    painter.fillRect(box, Qt::white);
    painter.setPen(QPen(Qt::black, 1));
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (int i = 0; i < 64; ++i) {
        const QRectF square(box.x() + (i % 8) * cell, box.y() + (i / 8) * cell, cell, cell);
        if ((i % 8 + i / 8) % 2 == 0)
            continue;
        if (!hatched)
            painter.fillRect(square, QColor(170, 170, 170));
        else
            for (double k = 0; k < 2 * cell; k += cell / 9) {
                const double a = std::max(0., k - cell), b = std::min(k, cell);
                painter.drawLine(QPointF(square.x() + a, square.y() + k - a), QPointF(square.x() + b, square.y() + k - b));
            }
    }
    for (const QChar c : placement) {
        if (c == '/') {
            ++row, column = 0;
            continue;
        }
        if (c.isDigit()) {
            column += c.digitValue();
            continue;
        }
        QImageReader reader(QStringLiteral(":/assets/pieces/merida/%1%2.svg").arg(c.isUpper() ? "w" : "b", c.toUpper()));
        reader.setScaledSize({120, 120});
        painter.drawImage(QRectF(box.x() + column * cell, box.y() + row * cell, cell, cell), reader.read());
        ++column;
    }
    painter.drawRect(box);
}
constexpr auto kMiddle = "r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N2N2/PP2BPPP/R1BQ1RK1";
constexpr auto kMate = "6k1/5ppp/8/8/8/8/5PPP/3R2K1";

// Les unités du dessin sont des points : la page A4 en compte 595 sur 842.
void writeBook(const QString &path) {
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(0, 0, 0, 0));
    writer.setResolution(72);
    writer.setTitle("Le petit manuel");
    QPainter painter(&writer);
    painter.setFont(QFont("DejaVu Sans", 11));
    painter.drawText(60, 80, "Chapitre 1. L'espagnole : 1.e4 e5 2.Cf3 Cc6 3.Fb5 a6 4.Fa4");
    painter.drawText(60, 100, "Les Noirs jouent 4...Cf6 5.0-0 Fe7, le tour fermé.");
    drawBoard(painter, kMiddle, {60, 140, 200, 200}, false);
    drawBoard(painter, kMate, {330, 140, 200, 200}, true);
    painter.drawText(330, 370, "34.Td8# et les Blancs gagnent.");
    painter.drawText(60, 370, "Les Noirs jouent.");
    writer.newPage();
    painter.drawText(60, 80, "Deuxième page : la suite est 6.Te1 b5 7.Fb3 d6.");
}

// Le même livre passé au scanner : des images, sans une lettre de texte.
void scannedBook(Controller &c, const QString &folder) {
#ifndef T64_HAVE_PDF
    return;
#endif
    const auto path = folder + "/scan.pdf";
    {
        QPdfWriter writer(path);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setResolution(150);
        QImage sheet(writer.width(), writer.height(), QImage::Format_Grayscale8);
        sheet.fill(Qt::white);
        QPainter ink(&sheet);
        QFont font("DejaVu Serif");
        font.setPixelSize(30);
        ink.setFont(font);
        ink.drawText(60, 200, "The Ruy Lopez begins with 1.e4 e5 2.Nf3 Nc6 3.Bb5 a6");
        ink.drawText(60, 250, "4.Ba4 Nf6 5.O-O Be7 and White has a small plus.");
        ink.end();
        QPainter(&writer).drawImage(0, 0, sheet);
    }
    auto &reader = *c.reader();
    c.readBook(path);
    check(until([&] { return reader.book()["title"] == "scan"; }), "The scanned book opens");
    QSignalSpy errors(&reader, &t64::BookReader::message), moves(&reader, &t64::BookReader::moveFound);
    const auto sweep = [&] {
        // La place exacte d'un mot dépend de la police : on passe le doigt sur la seconde ligne.
        for (double x = .06; x < .3 && moves.isEmpty() && errors.isEmpty(); x += .02) {
            reader.press(0, x, 242. / 1754 + .012);
            check(until([&] { return !reader.busy(); }), "The click ends");
        }
    };
    qputenv("T64_TESSERACT", "/absent");
    sweep();
    check(errors.size() == 1 && moves.isEmpty(), "Without Tesseract, the reader says what to install");
    qunsetenv("T64_TESSERACT");
    errors.clear();
    if (t64::tesseractPath().isEmpty()) {
        std::cout << "Tesseract absent : lecture des scans non essayée\n";
    } else {
        sweep();
        check(!moves.isEmpty() && moves[0][0].value<t64::PrintedMove>().node >= 7, "A move of a scanned page is played");
    }
    reader.close();
    reader.forget(path);
}

void reading(Controller &c, const QString &folder) {
#ifndef T64_HAVE_PDF
    std::cout << "Qt PDF absent : lecture des PDF non essayée\n";
    return;
#endif
    const auto path = folder + "/manuel.pdf";
    writeBook(path);
    auto &reader = *c.reader();
    c.readBook(path);
    check(until([&] { return !reader.book().isEmpty(); }), "The PDF opens");
    check(reader.book()["pages"].toInt() == 2 && reader.book()["pdf"].toBool() && reader.ratio(0) > 1.4 && reader.ratio(0) < 1.43,
          "With its pages and their shape");
    QSignalSpy errors(&reader, &t64::BookReader::message), marks(&reader, &t64::BookReader::marked);
    const auto press = [&](int page, double x, double y) {
        reader.press(page, x / 595, y / 842);
        check(until([&] { return !reader.busy(); }), "The click ends");
        QCoreApplication::processEvents();
    };
    const auto fen = [&] { return c.state()["fen"].toString(); };
    c.move("e2e4"); // une étude commencée avant d'ouvrir le livre
    // Où tombe un mot, dans la police du système d'essai ? Mesuré comme il a été écrit.
    QFont font("DejaVu Sans");
    font.setPixelSize(11);
    const auto over = [&](const char *line, const char *word) {
        const QString text = QString::fromUtf8(line), wanted = QString::fromUtf8(word);
        const QFontMetricsF metrics(font);
        return 60 + metrics.horizontalAdvance(text.left(text.indexOf(wanted))) + metrics.horizontalAdvance(wanted) / 2;
    };
    press(0, over("Chapitre 1. L'espagnole : 1.e4 e5 2.Cf3 Cc6 3.Fb5 a6 4.Fa4", "3.Fb5"), 76);
    check(fen().startsWith("r1bqkbnr/pppp1ppp/2n5/1B2p3/4P3/5N2/PPPP1PPP/RNBQK2R b"), "A clicked move shows its position");
    check(marks.size() == 1, "And is framed on the page");
    const int tabs = c.state()["tabs"].toList().size();
    press(1, over("Deuxième page : la suite est 6.Te1 b5 7.Fb3 d6.", "7.Fb3"), 76);
    check(fen().startsWith("r1bqk2r/2ppbppp/p1n2n2/1p2p3/4P3/1B3N2/PPPP1PPP/RNBQR1K1 b"), "The game goes on over the page");
    check(c.state()["tabs"].toList().size() == tabs, "The moves of a book share one tab");
    // Ces coups rejoignent l'étude ouverte avant le livre, à la position atteinte.
    check(c.state()["keepable"].toBool(), "The moves of the book may join the study");
    const auto reached = fen();
    c.keepPrinted();
    check(fen() == reached && !c.state()["keepable"].toBool(), "They join the study, on the same position");
    press(0, over("Chapitre 1. L'espagnole : 1.e4 e5 2.Cf3 Cc6 3.Fb5 a6 4.Fa4", "3.Fb5"), 76);
    check(c.state()["keepable"].toBool(), "The next ones too");
    marks.clear();
    QElapsedTimer clock;
    clock.start();
    press(0, 160, 240);
    check(fen().startsWith(QString(kMiddle) + " b"), "A grey diagram is read, with the side to move told by the caption");
    press(0, 430, 200);
    check(fen() == QString(kMate) + " w - - 0 34", "A hatched one too, with the number of its solution");
    std::cout << "two diagrams: " << clock.elapsed() << " ms\n";
    c.solvePrinted();
    check(c.state()["training"].toBool(), "The diagram becomes an exercise");
    c.move("d1d8");
    check(until([&] { return fen().startsWith("3R2k1/"); }), "Its solution is accepted");
    c.finishTraining();
    press(0, 300, 700);
    check(errors.isEmpty(), "A click in the blank does nothing");
    QSignalSpy searched(&reader, &t64::BookReader::searched);
    reader.search("tour FERMÉ");
    check(until([&] { return searched.size() == 1; }) && searched[0][0].toList().size() == 1 &&
              searched[0][0].toList()[0].toMap()["page"].toInt() == 0,
          "Words are found");
    reader.remember(1);
    reader.close();
    check(reader.book().isEmpty() && reader.recent().size() == 1, "The closed book stays in the list");
    c.readBook(path);
    check(until([&] { return !reader.book().isEmpty(); }) && reader.book()["page"].toInt() == 1, "And opens where it was left");
    // Un fichier abîmé ou absent le dit, sans fermer le livre ouvert.
    QFile broken(folder + "/abime.pdf");
    check(broken.open(QIODevice::WriteOnly) && broken.write("%PDF-1.7\nrien") > 0, "A broken file is written");
    broken.close();
    {
        // L'étagère : l'arbre du dossier, la page des livres commencés, la recherche.
        QDir(folder).mkpath("Rangement/Finales");
        QFile::copy(path, folder + "/Rangement/Finales/Etudes de tours.pdf");
        const auto closed = c.bookTree(folder, {}, {});
        const auto found = c.bookTree(folder, {}, "tours");
        const auto opened = std::ranges::any_of(closed, [](const QVariant &r) { return r.toMap()["pages"].toInt() > 0; });
        check(opened && std::ranges::none_of(closed, [](const QVariant &r) { return r.toMap()["depth"].toInt() > 0; }),
              "The shelf shows the folder and where each book was left");
        check(found.size() == 3 && found.last().toMap()["name"] == "Etudes de tours.pdf", "Searching digs into every folder");
        const auto renamed = c.renameStudyEntry(folder + "/Rangement/Finales/Etudes de tours.pdf", "Tours");
        check(renamed.endsWith("/Tours.pdf"), "Renaming a book keeps its extension");
        QDir(folder + "/Rangement").removeRecursively();
    }
    c.readBook(broken.fileName());
    check(until([&] { return errors.size() == 1; }) && !reader.book().isEmpty(), "A broken PDF is refused");
    c.readBook(folder + "/absent.pdf");
    check(until([&] { return errors.size() == 2; }), "So is a missing one");
}
// Annoter : le texte choisi, les gestes, ce qui reste au livre une fois rouvert ou renommé.
void annotating(Controller &c, const QString &folder) {
#ifndef T64_HAVE_PDF
    return;
#endif
    const auto path = folder + "/manuel.pdf";
    auto &reader = *c.reader();
    reader.close();
    c.readBook(path);
    check(until([&] { return !reader.book().isEmpty(); }), "The book opens again");
    QFile original(path);
    check(original.open(QIODevice::ReadOnly), "The book is read");
    const auto before = original.readAll();
    original.close();
    const auto chosen = reader.selectText(0, 62. / 595, 76. / 842, 300. / 595, 76. / 842);
    check(chosen["text"].toString().startsWith("Chapitre 1. L'espagnole") && chosen["boxes"].toList().size() == 1,
          "Dragging over a line chooses its text");
    check(reader.selectText(0, .1, .9, .5, .95).isEmpty() && reader.selectText(7, 0, 0, 1, 1).isEmpty(), "There is none in a margin");
    const int mark = reader.annotate(0, {{"kind", "highlight"}, {"color", "#7ed68a"}, {"boxes", chosen["boxes"]}, {"quote", chosen["text"]}});
    const int pen = reader.annotate(1, {{"kind", "pen"}, {"points", QVariantList{.1, .1, .2, .2, .3, .1}}});
    const int note = reader.annotate(0, {{"kind", "note"}, {"boxes", QVariantList{QVariant(QVariantList{.5, .5, .01, .01})}}});
    check(mark && pen && note && reader.annotations().size() == 3 && reader.annotationsOn(0).size() == 2, "Three annotations are kept");
    check(!reader.annotate(0, {{"kind", "pen"}, {"points", QVariantList{.1}}}) && !reader.annotate(0, {{"kind", "tampon"}}) &&
              !reader.annotate(99, {{"kind", "pen"}, {"points", QVariantList{.1, .1, .2, .2}}}),
          "Nonsense is refused");
    reader.writeAnnotation(note, "À revoir <b>avant</b> le tournoi");
    reader.eraseAnnotation(pen);
    check(reader.annotationsOn(1).isEmpty(), "The eraser removes one");
    reader.undoAnnotation();
    check(reader.annotationsOn(1).size() == 1, "And undo brings it back");
    const auto target = folder + "/annote.pdf";
    QSignalSpy said(&reader, &t64::BookReader::message);
    reader.exportAnnotated(path);
    check(said.size() == 1 && said[0][1].toBool(), "The book itself is never overwritten");
    reader.exportAnnotated(target);
    check(until([&] { return said.size() == 2; }) && !said[1][1].toBool() && QFileInfo(target).size() > 5000, "The annotated pages are exported");
    reader.close();
    check(reader.annotations().isEmpty(), "A closed book shows nothing");
    const auto moved = folder + "/manuel renommé.pdf";
    QFile::copy(path, moved);
    c.readBook(moved);
    check(until([&] { return !reader.book().isEmpty(); }) && reader.annotations().size() == 3 &&
              reader.annotationsOn(0)[1].toMap()["text"].toString().contains("<b>avant</b>"),
          "The same book under another name keeps its annotations");
    check(original.open(QIODevice::ReadOnly) && original.readAll() == before, "The file of the book is untouched");
    c.readBook(target);
    check(until([&] { return reader.path() == target; }) && reader.book()["pages"].toInt() == 3, "Two pages, then the notes");
    reader.close();
    reader.forget(moved);
    reader.forget(target);
    QFile::remove(moved);

    // La conversion : le livre devient une étude, sans son numéro de page ni son titre courant.
    const auto manual = folder + "/partie longue.dat"; // sans son extension
    {
        QPdfWriter writer(manual);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setResolution(72);
        QPainter painter(&writer);
        painter.setFont(QFont("DejaVu Sans", 11));
        const char *pages[] = {"1 e4 e5 2 Nf3 Nc6 3 Bb5 a6 4", "Ba4 Nf6 5 O-O Be7 6 Re1 b5", "7 Bb3 d6 and White is better."};
        for (int i = 0; i < 3; ++i) {
            if (i)
                writer.newPage();
            painter.drawText(60, 40, "The Spanish Torture");
            painter.drawText(60, 80, pages[i]);
            painter.drawText(290, 800, QString::number(i + 11));
        }
    }
    const auto games = t64::gamesFromBook(t64::readBookFile(manual), "Livre");
    check(games.size() == 1 && games[0].mainline().size() == 15, "A line of moves runs over the page breaks");
    check(std::ranges::none_of(games[0].nodes, [](const auto &n) { return n.comment.find("Torture") != std::string::npos; }),
          "Running titles and page numbers stay out of the comments");
    const auto count = c.studyCollections().size();
    c.importBook(manual);
    check(until([&] { return c.studyCollections().size() == count + 1; }), "The book becomes a study");
    until([&] { return !c.busy(); });
}
void texts(Controller &c, const QString &folder) {
    QFile file(folder + "/notes.txt");
    check(file.open(QIODevice::WriteOnly) && file.write("Chapitre 1\n\n1.d4 d5 2.c4 e6 <b>gras</b>\n\nChapitre 2\n\n1.e4 c5") > 0, "A text is written");
    file.close();
    auto &reader = *c.reader();
    c.readBook(file.fileName());
    check(until([&] { return reader.book()["title"] == "notes"; }) && reader.book()["pages"].toInt() == 2 &&
              reader.html(0).contains("&lt;b&gt;"),
          "A text book has one page per chapter, its signs left as they are");
    const QString text = "Chapitre 1 1.d4 d5 2.c4 e6";
    reader.pressText(text, int(text.indexOf("c4")));
    check(until([&] { return c.state()["fen"].toString().startsWith("rnbqkbnr/ppp1pppp/8/3p4/2PP4/8/PP2PPPP/RNBQKBNR b"); }),
          "Its moves are clickable");
    QSignalSpy errors(&reader, &t64::BookReader::message);
    reader.pressImage("file:///etc/passwd", "");
    reader.pressText(text, 4000);
    check(!reader.busy() && errors.isEmpty(), "Nothing outside the book is read");
}
// Une capture d'écran : un échiquier parmi des fenêtres, cliqué puis encadré.
void capture(Controller &c) {
    QImage screen(1600, 900, QImage::Format_RGB32);
    screen.fill(QColor(40, 44, 52));
    {
        QPainter painter(&screen);
        painter.fillRect(80, 60, 700, 780, Qt::white);
        painter.drawText(120, 100, "Une page quelconque, avec du texte");
        drawBoard(painter, kMiddle, {900, 150, 480, 480}, false);
    }
    QSignalSpy read(&c, &Controller::screenRead);
    c.readCapture(.5, .5);
    check(read.isEmpty(), "Without a capture there is nothing to read");
    c.reader()->holdScreen(screen);
    const auto answer = [&](double x, double y, double w = 0, double h = 0) {
        read.clear();
        c.readCapture(x, y, w, h);
        return until([&] { return read.size() == 1; }) ? read[0][0].toString() : QString("?");
    };
    check(answer(1100. / 1600, 400. / 900).startsWith(kMiddle), "A click on a board reads it");
    check(answer(880. / 1600, 130. / 900, 520. / 1600, 520. / 900).startsWith(kMiddle), "So does a frame around it");
    check(answer(300. / 1600, 500. / 900).isEmpty(), "A click elsewhere finds nothing");
    c.dropCapture();
    check(c.reader()->heldScreen().isNull(), "The capture is forgotten");
}
void window(Controller &c, const QString &folder) {
    QQmlApplicationEngine engine;
    t64::BookReader::attach(&engine, *c.reader());
    engine.rootContext()->setContextProperty("controller", &c);
    QStringList warnings;
    QObject::connect(&engine, &QQmlEngine::warnings, [&](const QList<QQmlError> &list) {
        for (const auto &w : list)
            warnings << w.toString();
    });
    engine.load(QUrl("qrc:/ui/Main.qml"));
    check(!engine.rootObjects().isEmpty(), "The window opens");
    auto *root = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    root->resize(1500, 900);
    QMetaObject::invokeMethod(root, "showReader", Q_ARG(QVariant, QVariant(folder + "/manuel.pdf")));
    QTest::qWait(1500);
    if (const auto shot = qEnvironmentVariable("T64_SHOT"); !shot.isEmpty())
        root->grabWindow().save(shot);
    const std::function<QQuickItem *(QQuickItem *, const QString &)> item = [&](QQuickItem *from, const QString &name) -> QQuickItem * {
        if (from->objectName() == name)
            return from;
        for (auto *child : from->childItems())
            if (auto *found = item(child, name))
                return found;
        return nullptr;
    };
    auto *sheets = item(root->contentItem(), "readerSheets");
#ifdef T64_HAVE_PDF
    check(sheets && sheets->property("count").toInt() == 2 && sheets->isVisible(), "The pages are shown beside the board");
#endif
    // Le même livre, seul dans la page Études : le sélecteur, le panneau, une position en vignette.
    root->setProperty("page", 8);
    QTest::qWait(400);
    auto *tab = item(root->contentItem(), "studiesTabBooks");
    check(tab, "The studies have their books");
    QMetaObject::invokeMethod(tab, "clicked");
    QMetaObject::invokeMethod(tab, "toggle");
    QTest::qWait(900);
    auto *alone = item(root->contentItem(), "studyReader");
    check(alone && alone->isVisible(), "The reader opens in the page");
    alone->setProperty("tool", "highlight");
    if (const auto shot = qEnvironmentVariable("T64_SHOT"); !shot.isEmpty()) {
        QTest::qWait(500);
        root->grabWindow().save(shot + "-seul.png");
    }
#ifdef T64_HAVE_PDF
    const auto drag = [&](double x0, double y0, double x1, double y1) {
        auto *pages = item(alone, "readerSheets");
        const auto at = [&](double x, double y) {
            return pages->mapToScene(QPointF(x * pages->width(), y * pages->width() * c.reader()->ratio(0))).toPoint();
        };
        QTest::mousePress(root, Qt::LeftButton, {}, at(x0, y0));
        for (int i = 1; i <= 6; ++i)
            QTest::mouseMove(root, at(x0 + (x1 - x0) * i / 6, y0 + (y1 - y0) * i / 6), 15);
        QTest::mouseRelease(root, Qt::LeftButton, {}, at(x1, y1));
        QTest::qWait(60);
    };
    QMetaObject::invokeMethod(alone, "show", Q_ARG(QVariant, 0)); // le livre s'est rouvert où on l'avait laissé
    QTest::qWait(300);
    const auto had = c.reader()->annotationsOn(0).size();
    drag(62. / 595, 76. / 842, 300. / 595, 76. / 842);
    check(c.reader()->annotationsOn(0).size() == had + 1 && c.reader()->annotationsOn(0).last().toMap()["quote"].toString().startsWith("Chapitre"),
          "The highlighter marks the text under the mouse");
    alone->setProperty("tool", "pen");
    drag(.2, .5, .5, .45);
    check(c.reader()->annotationsOn(0).last().toMap()["kind"] == "pen", "The pen draws");
    alone->setProperty("tool", "erase");
    drag(.225, .4958, .226, .4957); // entre deux sommets du trait
    check(c.reader()->annotationsOn(0).size() == had + 1, "The eraser takes it away");
    alone->setProperty("tool", "");
    drag(62. / 595, 96. / 842, 260. / 595, 96. / 842);
    check(!alone->property("selection").isNull(), "Without a tool, dragging chooses text");
    if (const auto shot = qEnvironmentVariable("T64_SHOT"); !shot.isEmpty())
        root->grabWindow().save(shot + "-choix.png");
#endif
    c.readBook(folder + "/notes.txt");
    QTest::qWait(600);
    c.reader()->close();
    QTest::qWait(200);
    for (const auto &w : warnings)
        std::cerr << w.toStdString() << '\n';
    check(warnings.isEmpty(), "Without a warning");
}
} // namespace

int readingChecks(const QString &folder) {
    Controller c(folder + "/lecture");
    reading(c, folder);
    annotating(c, folder);
    scannedBook(c, folder);
    texts(c, folder);
    capture(c);
    window(c, folder);
    comfortChecks(c);
    lessonChecks(c);
    newWindows(c);
    std::cout << checks << " reading checks passed\n";
    return 0;
}

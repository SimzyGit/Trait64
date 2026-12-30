// SPDX-License-Identifier: AGPL-3.0-or-later
// Le lecteur de livres : un PDF fabriqué ici, avec un diagramme gris, un autre hachuré, du
// texte et une solution ; les clics doivent retrouver la partie, la position et le trait.
#include "controller.h"
#include "scanned.h"
#include "diagram_reader.h"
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

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "scanned.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <algorithm>
#include <stdexcept>

namespace t64 {
namespace {
bool file(QChar c) { return c >= 'a' && c <= 'h'; }
QChar rank(QChar c) {
    switch (c.unicode()) {
    case 'l': case 'I': case '|': case 'i': case ']': case '!': return '1';
    case 'Z': case 'z': return '2';
    case 'A': return '4';
    case 'S': case 's': case '$': return '5';
    case 'G': return '6';
    case '?': case 'T': return '7';
    case 'B': return '8';
    default: return c >= '1' && c <= '8' ? c : QChar();
    }
}
} // namespace

QString cleanScannedWord(QString word) {
    // Le numéro, collé ou non à son coup : « l.e4 », « I0.Nf3 ».
    if (const int dot = int(word.indexOf('.')); dot > 0 && dot <= 3) {
        bool number = true;
        QString digits;
        for (int i = 0; i < dot && number; ++i) {
            const auto c = word[i];
            const QChar digit = c.isDigit() ? c : c == 'l' || c == 'I' || c == '|' || c == 'i' ? QChar('1') : c == 'O' || c == 'o' ? QChar('0') : QChar();
            number = !digit.isNull();
            digits += digit;
        }
        if (number) {
            int end = dot;
            while (end < word.size() && word[end] == '.')
                ++end;
            const auto rest = word.mid(end);
            return digits + word.mid(dot, end - dot) + (rest.isEmpty() ? rest : cleanScannedWord(rest));
        }
    }
    // Le corps d'un coup, ses annotations mises à part.
    int end = int(word.size());
    while (end > 0 && QStringLiteral("+#!?,;:.)]").contains(word[end - 1]) && !(end >= 2 && end <= 5 && file(word[end - 2])))
        --end;
    if (end < 2 || end > 6 || !file(word[end - 2]))
        return word;
    const auto row = rank(word[end - 1]);
    const auto head = word.left(end - 2);
    const bool shaped = head.isEmpty() || head.size() == 1 || head.contains('x') || (head.size() <= 3 && !head[0].isLower());
    // « es », « ai », « bi » sont des mots : une lettre ne devient un chiffre que derrière une
    // pièce ou une prise.
    if (row.isNull() || !shaped || (row != word[end - 1] && (head.isEmpty() || head[0].isLower())))
        return word;
    word[end - 1] = row;
    // Une figurine lue comme un chiffre : un signe à elle, que l'échiquier apprendra.
    if (!head.isEmpty() && head[0].isDigit())
        word[0] = QChar(0x2460 + head[0].digitValue());
    return word;
}

ScannedPage pageFromTsv(const QString &tsv, QSize size) {
    ScannedPage page;
    QString line;
    for (const auto &row : QStringView(tsv).split('\n')) {
        const auto cells = row.split('\t');
        if (cells.size() < 12 || cells[0] != u"5" || cells[10].toDouble() < 0)
            continue;
        const auto word = cleanScannedWord(cells[11].trimmed().toString());
        if (word.isEmpty())
            continue;
        // Bloc, paragraphe et ligne : un changement de paragraphe laisse une ligne vide.
        const auto paragraph = cells[2].toString() + '/' + cells[3].toString(), here = paragraph + '/' + cells[4].toString();
        if (!line.isEmpty())
            page.text += here == line ? QStringLiteral(" ") : line.startsWith(paragraph + '/') ? QStringLiteral("\n") : QStringLiteral("\n\n");
        line = here;
        page.words.push_back({int(page.text.size()), int(word.size()),
                              QRectF(cells[6].toDouble() / size.width(), cells[7].toDouble() / size.height(),
                                     cells[8].toDouble() / size.width(), cells[9].toDouble() / size.height())});
        page.text += word;
    }
    return page;
}

int ScannedPage::characterAt(QPointF at) const {
    const ScannedWord *best = nullptr;
    double nearest = 1e9;
    for (const auto &word : words)
        if (word.box.adjusted(-.006, -.004, .006, .004).contains(at))
            if (const auto away = std::abs(word.box.center().x() - at.x()) + std::abs(word.box.center().y() - at.y()); away < nearest)
                nearest = away, best = &word;
    if (!best)
        return -1;
    // Dans « 12.Nf3 », le doigt vise le numéro ou le coup : la proportion tranche.
    const auto share = std::clamp((at.x() - best->box.left()) / std::max(1e-6, best->box.width()), 0., .999);
    return best->start + int(share * best->length);
}
int ScannedPage::characterBelow(const QRectF &box) const {
    const ScannedWord *best = nullptr;
    for (const auto &word : words)
        if (word.box.top() >= box.bottom() - .004 && word.box.right() > box.left() && word.box.left() < box.right() &&
            (!best || word.box.top() < best->box.top() - .004))
            best = &word;
    return best ? best->start : -1;
}
QRectF ScannedPage::boundsOf(int start, int length) const {
    QRectF all;
    for (const auto &word : words)
        if (word.start < start + length && start < word.start + word.length)
            all = all.united(word.box);
    return all;
}

QString tesseractPath() {
    if (const auto forced = qEnvironmentVariable("T64_TESSERACT"); !forced.isNull())
        return QFileInfo(forced).isExecutable() ? forced : QString();
#ifdef Q_OS_ANDROID
    // Livré avec l'application, parmi ses bibliothèques, comme Stockfish.
    const QFileInfo bundled(QCoreApplication::applicationDirPath() + "/libtesseract.so");
    return bundled.isExecutable() ? bundled.filePath() : QString();
#else
    if (const auto found = QStandardPaths::findExecutable("tesseract"); !found.isEmpty())
        return found;
    // L'installateur Windows ne touche pas au PATH ; une application macOS n'hérite pas du sien.
    return QStandardPaths::findExecutable("tesseract", {qEnvironmentVariable("ProgramFiles") + "/Tesseract-OCR",
                                                        qEnvironmentVariable("LOCALAPPDATA") + "/Programs/Tesseract-OCR",
                                                        "/opt/homebrew/bin", "/usr/local/bin"});
#endif
}

#ifdef Q_OS_ANDROID
// Tesseract ne sait pas lire dans l'APK : ses deux langues en sortent une fois.
static QString dictionaries() {
    static const QString folder = [] {
        const auto path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/tessdata";
        QDir().mkpath(path);
        for (const auto *name : {"/eng.traineddata", "/fra.traineddata"}) {
            const auto packed = QString("assets:/tessdata") + name;
            if (QFileInfo(path + name).size() == QFileInfo(packed).size())
                continue;
            QFile::remove(path + name);
            QFile::copy(packed, path + name);
            QFile::setPermissions(path + name, QFile::ReadOwner | QFile::WriteOwner);
        }
        return path;
    }();
    return folder;
}
#endif

ScannedPage readScannedPage(const QImage &page) {
    const auto program = tesseractPath();
    if (program.isEmpty())
        throw std::runtime_error("Tesseract n’est pas installé.");
    const auto run = [&program](const QStringList &arguments, const QByteArray &input) {
        QProcess process;
        auto environment = QProcessEnvironment::systemEnvironment();
        // Deux pages se lisent côte à côte : chacune se contente d'un fil.
        environment.insert("OMP_THREAD_LIMIT", "1");
#ifdef Q_OS_ANDROID
        environment.insert("TESSDATA_PREFIX", dictionaries());
#endif
        process.setProcessEnvironment(environment);
        process.start(program, arguments);
        if (!process.waitForStarted(5000))
            throw std::runtime_error("Tesseract ne démarre pas.");
        process.write(input);
        process.closeWriteChannel();
        if (!process.waitForFinished(60000)) {
            process.kill();
            process.waitForFinished(2000);
            throw std::runtime_error("La lecture de cette page a pris trop de temps.");
        }
        if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
            throw std::runtime_error("Tesseract n’a pas pu lire cette page.");
        return QString::fromUtf8(process.readAllStandardOutput());
    };
    static const QString languages = [&run] {
        QStringList kept;
        const auto have = run({"--list-langs"}, {}).split('\n');
        // Trois langues au plus : chacune ralentit la lecture d'autant.
        for (const auto *each : {"eng", "fra", "deu", "spa", "ita", "por", "nld", "rus"})
            if (kept.size() < 3 && std::ranges::any_of(have, [each](const QString &h) { return h.trimmed() == each; }))
                kept << each;
        return kept.join('+');
    }();
    // Du BMP : rien à comprimer, et la version pour téléphone ne lit que lui.
    QByteArray image;
    QBuffer buffer(&image);
    buffer.open(QIODevice::WriteOnly);
    page.convertToFormat(QImage::Format_Grayscale8).save(&buffer, "BMP");
    QStringList arguments{"stdin", "stdout", "--dpi", "300"};
    if (!languages.isEmpty())
        arguments << "-l" << languages;
    return pageFromTsv(run(arguments << "-c" << "tessedit_create_tsv=1", image), page.size());
}
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "bookfile.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QXmlStreamReader>
#include <archive.h>
#include <archive_entry.h>
#include <functional>
#include <memory>
#include <stdexcept>
#include <utility>
#ifdef T64_HAVE_PDF
#include <QPdfDocument>
#include <QPdfSelection>
#endif

namespace t64 {
namespace {
void require(bool ok, const QString &error) {
    if (!ok)
        throw std::runtime_error(error.toStdString());
}

// Toutes les entrées d'une archive ZIP, en mémoire : un EPUB pèse quelques mégaoctets.
QHash<QString, QByteArray> zipEntries(const QString &path, bool images = false) {
    return zipFiles(path, [images](const QString &name) {
        static const QRegularExpression text(R"((html|\.htm|\.xml|\.opf)$)", QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression picture(R"(\.(png|jpe?g|gif|svg|webp|bmp)$)", QRegularExpression::CaseInsensitiveOption);
        return text.match(name).hasMatch() || (images && picture.match(name).hasMatch());
    });
}

// Le sommaire d'un EPUB : container.xml désigne le fichier OPF, dont la « spine » donne
// l'ordre de lecture des pages.
QStringList spineOf(const QHash<QString, QByteArray> &entries, QString &opfDir) {
    QString opfPath;
    QXmlStreamReader container(entries.value("META-INF/container.xml"));
    while (!container.atEnd() && opfPath.isEmpty())
        if (container.readNext() == QXmlStreamReader::StartElement && container.name() == QLatin1String("rootfile"))
            opfPath = container.attributes().value("full-path").toString();
    require(!opfPath.isEmpty() && entries.contains(opfPath), "Sommaire EPUB introuvable.");
    opfDir = opfPath.contains('/') ? opfPath.left(opfPath.lastIndexOf('/') + 1) : QString();
    QHash<QString, QString> manifest;
    QStringList order;
    QXmlStreamReader opf(entries.value(opfPath));
    while (!opf.atEnd()) {
        if (opf.readNext() != QXmlStreamReader::StartElement)
            continue;
        const auto attributes = opf.attributes();
        if (opf.name() == QLatin1String("item"))
            manifest.insert(attributes.value("id").toString(), attributes.value("href").toString());
        else if (opf.name() == QLatin1String("itemref"))
            order << attributes.value("idref").toString();
    }
    QStringList pages;
    for (const auto &id : order)
        if (const auto href = manifest.value(id); !href.isEmpty())
            pages << QDir::cleanPath(opfDir + QUrl::fromPercentEncoding(href.section('#', 0, 0).toUtf8()));
    return pages;
}
// Le texte d'un PDF, une page par saut de page ; un livre scanné, sans couche de texte, ne
// donne rien et on le dit.
QString pdfText(const QString &path) {
    QString text;
#ifdef T64_HAVE_PDF
    QPdfDocument document;
    const auto error = document.load(path);
    require(error != QPdfDocument::Error::IncorrectPassword, "Ce PDF est protégé par un mot de passe.");
    require(error == QPdfDocument::Error::None, "Ce PDF est endommagé ou n’est pas pris en charge.");
    for (int page = 0; page < document.pageCount(); ++page)
        text += document.getAllText(page).text().remove(QChar(0x2)).remove(QChar(0xFFFE)) + '\f';
#else
    const auto tool = QStandardPaths::findExecutable("pdftotext");
    require(!tool.isEmpty(), "Pour lire un PDF, installez Poppler (paquet poppler-utils), qui fournit "
                             "pdftotext ; sinon, enregistrez le livre en texte.");
    QProcess process;
    process.start(tool, {"-enc", "UTF-8", path, "-"});
    require(process.waitForFinished(120000) && process.exitCode() == 0, "Poppler n’a pas pu lire ce PDF.");
    text = QString::fromUtf8(process.readAllStandardOutput());
#endif
    require(!text.trimmed().isEmpty(), "Ce PDF ne contient pas de texte (livre scanné ?).");
    return text;
}

// Une page d'EPUB pour le texte enrichi de Qt : son corps, sans script ni mise en forme
// étrangère au thème, et ses images rapportées à leur fichier.
QString displayable(QString html, const std::function<QString(const QString &)> &imageFor) {
    using Option = QRegularExpression;
    constexpr auto loose = Option::CaseInsensitiveOption | Option::DotMatchesEverythingOption;
    static const QRegularExpression head(R"(^.*?<body[^>]*>|</body>.*$|<(script|style|head)\b.*?</\1>|<!--.*?-->|</?svg[^>]*>)", loose);
    static const QRegularExpression dressed(R"(\s(style|class|bgcolor|color|background|face|id)\s*=\s*("[^"]*"|'[^']*'))", loose);
    static const QRegularExpression link(R"(</?a\b[^>]*>)", loose);
    static const QRegularExpression image(R"(<(?:img|image)\b[^>]*?(?:src|href)\s*=\s*["']([^"']+)["'][^>]*>)", loose);
    html.remove(head).remove(dressed).remove(link);
    QString out;
    qsizetype at = 0;
    for (auto found = image.globalMatch(html); found.hasNext();) {
        const auto one = found.next();
        out += QStringView(html).mid(at, one.capturedStart() - at);
        out += imageFor(QUrl::fromPercentEncoding(one.captured(1).toUtf8()));
        at = one.capturedEnd();
    }
    return out += QStringView(html).mid(at);
}
} // namespace

BookSection sectionFromHtml(const QByteArray &html) {
    // Un XHTML d'EPUB est du XML bien formé ; une page HTML ordinaire ne l'est pas
    // toujours : à la première erreur, on retombe sur un nettoyage par expressions.
    static const QStringList blocks{"p", "div", "li", "tr", "br", "h1", "h2", "h3", "h4", "h5", "h6",
                                    "blockquote", "section", "table", "pre"};
    QString text, title, heading;
    bool inTitle = false, inHeading = false, inSkipped = false;
    static const QRegularExpression headingTag("^h[1-3]$");
    QXmlStreamReader xml(html);
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        const auto name = xml.name().toString().toLower();
        if (token == QXmlStreamReader::StartElement) {
            if (name == "title")
                inTitle = true;
            else if (name == "script" || name == "style")
                inSkipped = true;
            else if (headingTag.match(name).hasMatch() && heading.isEmpty())
                inHeading = true;
            if (blocks.contains(name))
                text += "\n\n";
        } else if (token == QXmlStreamReader::EndElement) {
            if (name == "title")
                inTitle = false;
            else if (name == "script" || name == "style")
                inSkipped = false;
            else if (headingTag.match(name).hasMatch())
                inHeading = false;
            if (blocks.contains(name))
                text += "\n\n";
        } else if (token == QXmlStreamReader::Characters && !inSkipped) {
            const auto chunk = xml.text().toString();
            if (inTitle)
                title += chunk;
            else {
                if (inHeading)
                    heading += chunk;
                text += chunk;
            }
        }
    }
    if (xml.hasError() && xml.error() != QXmlStreamReader::PrematureEndOfDocumentError) {
        auto raw = QString::fromUtf8(html);
        static const QRegularExpression blockTag(R"(<\s*/?\s*(p|div|li|tr|br|h[1-6]|blockquote)\b[^>]*>)",
                                                 QRegularExpression::CaseInsensitiveOption);
        static const QRegularExpression anyTag("<[^>]*>");
        raw.replace(blockTag, "\n\n");
        raw.remove(anyTag);
        text = raw;
    }
    // Espaces et retours à la ligne d'un même bloc réduits, paragraphes gardés.
    QStringList paragraphs;
    for (const auto &part : text.split("\n\n"))
        if (const auto simple = part.simplified(); !simple.isEmpty())
            paragraphs << simple;
    const auto name = heading.simplified().isEmpty() ? title.simplified() : heading.simplified();
    return {name.toStdString(), paragraphs.join("\n\n").toStdString()};
}

std::vector<BookSection> sectionsFromPlainText(const QString &text, const QString &fallbackTitle) {
    static const QRegularExpression chapter(
        R"(^\s*(chapitre|chapter|cap[ií]tulo|kapitel|partie|part|lesson|leçon)\s+[\w\dIVXLC]+.*$)",
        QRegularExpression::CaseInsensitiveOption);
    std::vector<BookSection> sections{{fallbackTitle.toStdString(), {}}};
    QString current;
    auto close = [&] {
        sections.back().text = current.toStdString();
        current.clear();
    };
    // Une ligne vide ou un saut de page sépare les paragraphes, comme dans pdftotext.
    for (const auto &rawLine : QString(text).replace('\f', "\n\n").split('\n')) {
        const auto line = rawLine.trimmed();
        if (line.size() <= 80 && chapter.match(line).hasMatch()) {
            close();
            sections.push_back({line.toStdString(), {}});
            continue;
        }
        current += line.isEmpty() ? QStringLiteral("\n\n") : line + ' ';
    }
    close();
    return sections;
}

std::vector<BookSection> readBookFile(const QString &path) {
    const QFileInfo info(path);
    require(info.isFile(), "Livre introuvable.");
    const auto suffix = info.suffix().toLower();
    const auto title = info.completeBaseName();
    if (suffix == "epub") {
        const auto entries = zipEntries(path);
        QString opfDir;
        std::vector<BookSection> sections;
        for (const auto &page : spineOf(entries, opfDir)) {
            auto section = sectionFromHtml(entries.value(page));
            if (section.title.empty())
                section.title = QFileInfo(page).completeBaseName().toStdString();
            sections.push_back(std::move(section));
        }
        require(!sections.empty(), "Ce livre EPUB ne contient aucune page lisible.");
        return sections;
    }
    if (suffix == "html" || suffix == "htm" || suffix == "xhtml") {
        QFile file(path);
        require(file.size() <= 64LL * 1024 * 1024 && file.open(QIODevice::ReadOnly), "Page illisible.");
        auto section = sectionFromHtml(file.readAll());
        if (section.title.empty())
            section.title = title.toStdString();
        return {section};
    }
    if (suffix == "pdf")
        return sectionsFromPlainText(pdfText(path), title);
    QFile file(path);
    require(file.size() <= 64LL * 1024 * 1024 && file.open(QIODevice::ReadOnly), "Livre illisible.");
    return sectionsFromPlainText(QString::fromUtf8(file.readAll()), title);
}

std::vector<QString> bookPages(const QString &path, const QString &folder) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "Livre introuvable ou illisible.");
    require(file.size() <= 512LL * 1024 * 1024, "Livre trop volumineux.");
    const auto magic = file.peek(5);
    std::vector<QString> pages;
    if (magic.startsWith("PK")) {
        file.close();
        const auto entries = zipEntries(path, true);
        QString opfDir;
        QHash<QString, QString> placed;
        for (const auto &name : spineOf(entries, opfDir)) {
            const auto dir = name.contains('/') ? name.left(name.lastIndexOf('/') + 1) : QString();
            auto html = displayable(QString::fromUtf8(entries.value(name)), [&](const QString &source) -> QString {
                const auto entry = QDir::cleanPath(dir + source);
                auto &target = placed[entry];
                if (target.isEmpty()) {
                    const auto bytes = entries.value(entry);
                    // Le nom du fichier est le nôtre : celui de l'archive ne sort pas du dossier.
                    const auto written = folder + '/' + QString::number(placed.size()) + '.' + QFileInfo(entry).suffix().toLower();
                    QFile out(written);
                    if (bytes.isEmpty() || !out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size())
                        return {};
                    target = written;
                }
                const auto url = QUrl::fromLocalFile(target).toString(QUrl::FullyEncoded);
                return QStringLiteral("<a href=\"%1\"><img src=\"%1\"></a>").arg(url);
            });
            static const QRegularExpression tags("<(?!img)[^>]*>");
            if (!QString(html).remove(tags).trimmed().isEmpty())
                pages.push_back(std::move(html));
        }
        return pages;
    }
    if (magic.startsWith("%PDF")) {
        for (const auto &page : pdfText(path).split('\f'))
            if (!page.trimmed().isEmpty())
                pages.push_back("<p>" + page.toHtmlEscaped().replace("\n\n", "</p><p>") + "</p>");
        return pages;
    }
    const auto text = QString::fromUtf8(file.readAll());
    static const QRegularExpression markup("<(html|body|p|div|!doctype)\\b", QRegularExpression::CaseInsensitiveOption);
    if (text.left(4000).contains(markup))
        return {displayable(text, [](const QString &) { return QString(); })};
    // Un livre en texte : une page par chapitre, coupée quand il est très long.
    for (const auto &section : sectionsFromPlainText(text, QFileInfo(path).completeBaseName())) {
        if (QString::fromStdString(section.text).trimmed().isEmpty())
            continue;
        QString page = section.title.empty() ? QString() : "<h2>" + QString::fromStdString(section.title).toHtmlEscaped() + "</h2>";
        for (const auto &paragraph : QString::fromStdString(section.text).split("\n\n", Qt::SkipEmptyParts)) {
            page += "<p>" + paragraph.toHtmlEscaped() + "</p>";
            if (page.size() > 60000)
                pages.push_back(std::exchange(page, {}));
        }
        if (!page.isEmpty())
            pages.push_back(page);
    }
    return pages;
}
QHash<QString, QByteArray> zipFiles(const QString &path, const std::function<bool(const QString &)> &wanted) {
    std::unique_ptr<struct archive, decltype(&archive_read_free)> reader(archive_read_new(), &archive_read_free);
    require(reader != nullptr, "Lecture d’archive indisponible.");
    archive_read_support_format_zip(reader.get());
    require(archive_read_open_filename(reader.get(), QFile::encodeName(path).constData(), 1 << 16) == ARCHIVE_OK,
            "Archive illisible.");
    QHash<QString, QByteArray> entries;
    qint64 total = 0;
    struct archive_entry *item = nullptr;
    while (archive_read_next_header(reader.get(), &item) == ARCHIVE_OK) {
        const auto name = QString::fromUtf8(archive_entry_pathname(item));
        if (archive_entry_filetype(item) != AE_IFREG || !wanted(name)) {
            archive_read_data_skip(reader.get());
            continue;
        }
        QByteArray bytes;
        char buffer[65536];
        la_ssize_t read = 0;
        while ((read = archive_read_data(reader.get(), buffer, sizeof(buffer))) > 0) {
            bytes.append(buffer, read);
            total += read;
            require(total <= 256LL * 1024 * 1024, "Archive trop volumineuse.");
        }
        require(read == 0, "Archive endommagée.");
        entries.insert(name, bytes);
    }
    return entries;
}
} // namespace t64

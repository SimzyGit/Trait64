// SPDX-License-Identifier: AGPL-3.0-or-later
#include "print.h"
#include "require.h"
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextDocument>

void t64::printPdf(const QString &path, const QString &title, const PrintStyle &style, const std::function<void(QPdfWriter &)> &draw) {
    QSaveFile file(path);
    file.setDirectWriteFallback(path.startsWith("content:")); // Android : pas de fichier voisin temporaire
    require(file.open(QIODevice::WriteOnly), file.errorString());
    {
        QPdfWriter writer(&file);
        writer.setResolution(96);
        writer.setPageSize(QPageSize(style.size));
        writer.setPageOrientation(style.orientation);
        writer.setTitle(title);
        draw(writer);
    }
    require(file.commit(), file.errorString());
}

void t64::printHtml(const QString &path, const QString &title, const QString &html, const PrintStyle &style) {
    printPdf(path, title, style, [&](QPdfWriter &writer) {
        QTextDocument document;
        document.setDefaultFont(style.font);
        document.setHtml(html);
        document.setPageSize(writer.pageLayout().paintRectPixels(writer.resolution()).size());
        document.print(&writer);
    });
}

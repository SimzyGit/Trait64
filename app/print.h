// SPDX-License-Identifier: AGPL-3.0-or-later
// L'écriture d'un PDF : un fichier qui n'apparaît qu'une fois complet, au même format partout.
#pragma once
#include <QFont>
#include <QPageLayout>
#include <QPageSize>
#include <QString>
#include <functional>
class QPdfWriter;

namespace t64 {
struct PrintStyle {
    QPageSize::PageSizeId size = QPageSize::A4;
    QPageLayout::Orientation orientation = QPageLayout::Portrait;
    QFont font{"DejaVu Sans", 10};
};
// `path` a déjà passé validateOutputPath ; lève une erreur lisible si l'écriture échoue.
void printPdf(const QString &path, const QString &title, const PrintStyle &style, const std::function<void(QPdfWriter &)> &draw);
void printHtml(const QString &path, const QString &title, const QString &html, const PrintStyle &style = {});
} // namespace t64

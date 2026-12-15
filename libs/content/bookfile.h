// SPDX-License-Identifier: AGPL-3.0-or-later
// Le texte d'un livre d'échecs, découpé en chapitres, depuis le fichier qu'on possède :
// EPUB (chaque page du sommaire devient un chapitre), HTML, texte brut, ou PDF par
// l'outil pdftotext de Poppler quand il est installé. La conversion en parties est
// celle de t64::gamesFromBook.
#pragma once
#include "book.h"
#include <QString>
#include <vector>

namespace t64 {
// Lève une exception avec un message lisible quand le fichier ne se lit pas.
std::vector<BookSection> readBookFile(const QString &path);
// Texte brut (TXT ou sortie de pdftotext) : un chapitre commence à une ligne qui dit
// « Chapitre », « Chapter », « Capítulo » ou « Partie » suivi d'un numéro ou d'un titre.
std::vector<BookSection> sectionsFromPlainText(const QString &text, const QString &fallbackTitle);
// Une page HTML ou XHTML en texte : blocs séparés par une ligne vide, titre lu dans le
// premier h1-h3, sinon dans <title>.
BookSection sectionFromHtml(const QByteArray &html);
} // namespace t64

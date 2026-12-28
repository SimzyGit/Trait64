// SPDX-License-Identifier: AGPL-3.0-or-later
// Le texte d'un livre d'échecs, découpé en chapitres, depuis le fichier qu'on possède :
// EPUB (chaque page du sommaire devient un chapitre), HTML, texte brut, ou PDF, lu par Qt
// PDF ou à défaut par l'outil pdftotext de Poppler. La conversion en parties est
// celle de t64::gamesFromBook.
#pragma once
#include "book.h"
#include <QHash>
#include <QString>
#include <functional>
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
// Les pages d'un livre à lire à l'écran, en texte enrichi : un chapitre d'EPUB par page, ses
// images posées dans `folder`, chacune sous un lien vers son fichier. Un PDF y passe par
// pdftotext, faute du module Qt PDF.
std::vector<QString> bookPages(const QString &path, const QString &folder);
// Les fichiers d'une archive ZIP dont le nom convient à `wanted`, 256 Mo au plus.
QHash<QString, QByteArray> zipFiles(const QString &path, const std::function<bool(const QString &)> &wanted);
} // namespace t64

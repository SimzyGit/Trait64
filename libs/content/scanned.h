// SPDX-License-Identifier: AGPL-3.0-or-later
// Le texte d'une page scannée, lu par Tesseract quand il est installé : Trait64 ne le livre
// pas, il l'appelle. Chaque mot garde sa place sur la page, pour qu'un clic le retrouve.
#pragma once
#include <QImage>
#include <QRectF>
#include <QString>
#include <vector>

namespace t64 {
struct ScannedWord {
    int start = 0, length = 0; // dans `text`
    QRectF box;                // en fractions de la page
};
struct ScannedPage {
    QString text;
    std::vector<ScannedWord> words;
    // Le caractère au milieu du mot sous ce point, à une marge près ; -1 dans le blanc.
    int characterAt(QPointF at) const;
    int characterBelow(const QRectF &box) const;
    QRectF boundsOf(int start, int length) const;
};
// Le programme, ou vide s'il n'est pas installé. T64_TESSERACT l'impose.
QString tesseractPath();
// Lève si Tesseract échoue ou dépasse une minute.
ScannedPage readScannedPage(const QImage &page);
// La sortie TSV de Tesseract, et les confusions courantes d'un coup imprimé redressées :
// « l.e4 », « Nf3 » lu « 2f3 » dans une police de figurines, « gS » pour « g5 ».
ScannedPage pageFromTsv(const QString &tsv, QSize size);
QString cleanScannedWord(QString word);
} // namespace t64

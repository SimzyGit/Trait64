// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QImage>
#include <QRect>
#include <QString>

namespace t64 {
// Lit un diagramme dans une image : capture d'écran d'un site, diagramme imprimé ou
// numérisé, recadré sur l'échiquier ou au milieu d'une capture d'écran entière. Rend une FEN, Blancs au
// trait, ou une chaîne vide en disant pourquoi dans *why. Une photo prise de biais ou une
// feuille de notation manuscrite ne se lisent pas ainsi.
QString readDiagram(const QImage &image, QString *why = nullptr);
// Le diagramme qui contient ce point d'une page, parmi du texte et d'autres diagrammes ; *box
// reçoit son cadre.
QString readDiagramAt(const QImage &page, QPoint at, QRect *box = nullptr);
} // namespace t64

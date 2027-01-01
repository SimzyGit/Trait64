// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QString>
namespace t64 {
// Un diagramme en tableau HTML, pour les documents imprimés ; `cell` : côté d'une case.
QString diagramHtml(const QString &fen, int cell = 24);
} // namespace t64

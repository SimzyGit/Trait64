// SPDX-License-Identifier: AGPL-3.0-or-later
// Trait64 dans un terminal ou une tâche planifiée : importer, exporter et analyser sans fenêtre.
#pragma once
#include <QStringList>

namespace t64 {
// Vrai si le premier argument est une de ces commandes.
bool isHeadless(const QStringList &arguments);
// `data` : le dossier des données. Rend le code de sortie, 0 quand tout s'est bien passé.
int runHeadless(const QStringList &arguments, const QString &data);
} // namespace t64

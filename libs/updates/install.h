// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QString>
#include <QStringList>
namespace t64 {
// Pose les fichiers de `fresh` dans `folder`, un par un, et range ceux qu'ils remplacent
// dans `folder`/.previous. Le reste du dossier — les données d'une copie portable, par
// exemple — n'est pas touché. Au premier échec tout est remis en place, puis on lève.
// `patience` : temps laissé à l'ancien programme pour lâcher ses fichiers, en ms.
void swapFiles(const QString &fresh, const QString &folder, int patience = 0);
// Le script qui remplace une application macOS par celle d'une image disque :
// « sh -c script sh image.dmg /Applications/trait64.app ».
QString macInstallScript();
// Windows : lancé depuis la version fraîchement extraite avec « --install-over dossier ».
// Rend faux si ces arguments ne demandent rien ; sinon remplace et relance le programme.
bool installOver(const QStringList &arguments);
} // namespace t64

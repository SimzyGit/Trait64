// SPDX-License-Identifier: AGPL-3.0-or-later
// Trait64 sur une clé USB : quand un dossier « Trait64-donnees » se trouve à côté du
// programme, tout s'y range — bases, réglages, moteurs — et rien ne reste sur l'ordinateur.
#pragma once
#include <QString>

namespace t64 {
// Le programme tel qu'il se copie : l'AppImage, le paquet .app, ou le dossier de Windows.
// Vide quand il est installé par le système et ne se déplace pas.
QString movableProgram();
QString portableData(); // le dossier de données à côté du programme, vide s'il n'y en a pas
// À appeler avant de lire le moindre réglage. Les chemins gardés dans les réglages suivent la
// clé si elle change de lettre ou de point de montage.
void usePortableData(const QString &folder);
// Écrit dans `config` les réglages de cette installation, sans aucun jeton ni mot de passe.
void copySettings(const QString &config, const QString &oldData, const QString &newData);
} // namespace t64

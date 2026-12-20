// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QString>

namespace t64 {
// Une mise à jour n'est proposée que signée par la clé de publication de Trait64. La CI
// signe, pour chaque paquet, « Trait64 update / étiquette / nom / empreinte SHA-256 » ;
// l'empreinte vérifiée ensuite sur le fichier téléchargé, c'est le fichier même qui est
// authentifié. Un compte GitHub compromis ne suffit donc plus à pousser une fausse version.
QByteArray updateSignedMessage(const QString &tag, const QString &name, const QString &sha256);
bool verifyUpdateSignature(const QString &tag, const QString &name, const QString &sha256,
                           const QByteArray &signature);
// La clé publique en vigueur (32 octets) ; les tests seuls la remplacent.
QByteArray updatePublicKey();
void setUpdatePublicKey(const QByteArray &key);
} // namespace t64

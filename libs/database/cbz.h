// SPDX-License-Identifier: AGPL-3.0-or-later
// Les archives .cbz de ChessBase : une archive .cbv chiffrée par un mot de passe (DES, bloc
// par bloc). L'algorithme est celui qu'a publié uncbv (Antoni Boucher, GPL-3.0-or-later) ; le
// code est écrit pour Trait64. Il n'y a rien à contourner : sans le mot de passe, rien ne s'ouvre.
#pragma once
#include <QString>
#include <atomic>
#include <memory>

namespace t64::chessbase {
// Un bloc de huit octets, chiffré ou déchiffré par une clé de huit octets.
quint64 desBlock(quint64 block, quint64 key, bool decrypt);
quint64 archiveKey(const QByteArray &password);
// Écrit l'archive déchiffrée dans `output`. Lève une exception si le mot de passe est faux.
void decryptArchive(const QString &path, const QString &password, const QString &output,
                    const std::shared_ptr<std::atomic_bool> &canceled = {});
} // namespace t64::chessbase

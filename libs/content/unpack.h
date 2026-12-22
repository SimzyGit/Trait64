// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QString>
#include <atomic>
#include <memory>

namespace t64 {
// Rend le contenu d'un fichier, déplié s'il est compressé (gzip, zstd, bzip2, xz). Le
// format se reconnaît aux premiers octets et non à l'extension : un « .pgn » qui est en
// réalité un gzip s'ouvre alors, et un « .pgn.gz » qui ne l'est pas aussi. `limit` borne
// la taille rendue — la taille dépliée n'étant pas annoncée, on s'arrête dès le
// dépassement plutôt que de laisser quelques kilo-octets remplir la mémoire.
QByteArray unpackIfCompressed(const QString &path, qint64 limit);
// Le premier fichier .pgn d'une archive zip, écrit dans `target` ; rend un message
// d'erreur, vide si tout s'est bien passé.
QString extractPgnFromZip(const QString &zip, const QString &target);
// Un PGN compressé seul (« .pgn.zst », « .pgn.gz », « .pgn.bz2 », « .pgn.xz »).
bool isCompressedPgn(const QString &path);
// Tous les PGN d'une archive (zip, 7z, tar compressé) ou d'un PGN compressé, mis bout à bout
// dans `target`.
QString extractPgnFromArchive(const QString &archive, const QString &target,
                              const std::shared_ptr<std::atomic_bool> &cancel = {});
// Tout le contenu d'un zip dans le dossier `target`, sans son dossier de tête (« vosk-model-
// small-fr-0.22/graph/… » devient « graph/… »). Fichiers ordinaires seulement, aucun chemin
// qui remonte, `limit` octets au plus. Rend un message d'erreur, vide si tout va bien.
QString extractZipFolder(const QString &zip, const QString &target, qint64 limit);
} // namespace t64

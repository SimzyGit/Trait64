// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que les deux formats de ChessBase partagent : les fichiers projetés en mémoire, les
// textes, les annotations relues en PGN et la recherche d'un coup légal.
#pragma once
#include "chessbase.h"
#include "game.h"
#include <QFile>
#include <string>
#include <vector>

namespace t64::chessbase::detail {
using Bytes = const unsigned char *;

// Un fichier projeté en mémoire : le .cbg de la Mega Database pèse plusieurs gigaoctets.
struct Mapped {
    QFile file;
    Bytes data = nullptr;
    qint64 size = 0;
    explicit Mapped(const QString &path);
    // `bytes` octets à partir de `offset`, ou rien s'ils sortent du fichier.
    Bytes at(qint64 offset, qint64 bytes) const {
        return offset >= 0 && bytes >= 0 && offset <= size - bytes ? data + offset : nullptr;
    }
};

// Un fichier de la base, en minuscules ou en majuscules.
QString sibling(const QString &stem, const QString &suffix);
// De l'UTF-8 quand il en est, sinon la page de code Windows 1252 ; arrêt au premier zéro.
QString text(Bytes at, qsizetype bytes);
// Le coup cherché parmi les coups légaux : départ et arrivée en cases de chess.hpp,
// pièce de promotion, ou roque (1 : petit, -1 : grand).
chess::Move legal(const chess::Board &board, int from, int to, chess::PieceType promotion, int castle);
std::string dateText(unsigned packed);
// Le résultat d'une fiche, codé de même dans les deux formats.
const char *resultText(unsigned code);

// Ce que les annotations ajoutent à un coup, rassemblé avant d'être écrit dans l'ordre de
// ChessBase : cases, flèches, puis les textes.
struct Notes {
    std::string squares, arrows, texts, before;
    std::vector<int> nags;
    // Les types d'annotation communs aux deux formats, une fois leur contenu isolé.
    void addText(QString written, bool beforeMove);
    void addSymbols(Bytes data, qsizetype length);
    void addSquares(Bytes data, qsizetype length);
    void addArrows(Bytes data, qsizetype length);
};
// Les annotations posées sur la partie : `notes[0]` pour la partie entière, puis une par
// coup dans l'ordre où ils ont été lus.
void applyNotes(Game &game, const std::vector<int> &played, const std::vector<Notes> &notes);

// Le format 2CBH de ChessBase 18 (.2cbh, .2cbg, .2cba, .2lid).
QString modernIndex(const QString &path);
bool isModern(const QString &path);
int modernRecords(const QString &path);
Outcome exportModern(const QString &path, QIODevice &out, const std::function<void(int, int)> &progress,
                     const std::shared_ptr<std::atomic_bool> &canceled);

// Les archives .cbv : la base qu'elles contiennent, décompressée dans `folder`.
bool isArchive(const QString &path);
int archiveRecords(const QString &path);
// Le chemin de l'index extrait (.cbh ou .2cbh).
QString extractArchive(const QString &path, const QString &folder);
} // namespace t64::chessbase::detail

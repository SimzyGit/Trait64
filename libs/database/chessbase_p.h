// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que les deux formats de ChessBase partagent : les fichiers projetés en mémoire, les
// textes, les annotations relues en PGN et la recherche d'un coup légal.
#pragma once
#include "chessbase.h"
#include "game.h"
#include <QFile>
#include <algorithm>
#include <array>
#include <stdexcept>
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

// Chaque octet de coup passe par la table de son mode d'encodage. Le mode 0, le plus
// courant, retire le nombre de coups lus avant la table, les autres après.
inline constexpr std::array<unsigned char, 256> mode0{
    162, 149, 67,  245, 193, 61,  74,  108, 83,  131, 204, 124, 255, 174, 104, 173, 209, 146, 139, 141,
    53,  129, 94,  116, 38,  142, 171, 202, 253, 154, 243, 160, 165, 21,  252, 177, 30,  237, 48,  234,
    34,  235, 167, 205, 78,  111, 46,  36,  50,  148, 65,  140, 110, 88,  130, 80,  187, 2,   138, 216,
    250, 96,  222, 82,  186, 70,  172, 41,  157, 215, 223, 8,   33,  1,   102, 163, 241, 25,  39,  181,
    145, 213, 66,  14,  180, 76,  217, 24,  95,  188, 37,  166, 150, 4,   86,  106, 170, 51,  28,  43,
    115, 240, 221, 164, 55,  211, 197, 16,  191, 90,  35,  52,  117, 91,  184, 85,  210, 107, 9,   58,
    87,  18,  179, 119, 72,  133, 155, 15,  158, 199, 200, 161, 127, 122, 192, 189, 49,  109, 246, 62,
    195, 17,  113, 206, 125, 218, 168, 84,  144, 151, 31,  68,  64,  22,  201, 227, 44,  203, 132, 236,
    159, 63,  92,  230, 118, 11,  60,  32,  183, 54,  0,   220, 231, 249, 79,  247, 175, 6,   7,   224,
    26,  10,  169, 75,  12,  214, 99,  135, 137, 29,  19,  27,  228, 112, 5,   71,  103, 123, 47,  238,
    226, 232, 152, 13,  239, 207, 196, 244, 251, 176, 23,  153, 100, 242, 212, 42,  3,   77,  120, 198,
    254, 101, 134, 136, 121, 69,  59,  229, 73,  143, 45,  185, 190, 98,  147, 20,  233, 208, 56,  156,
    178, 194, 89,  93,  182, 114, 81,  248, 40,  126, 97,  57,  225, 219, 105, 128};

// Les cases de ChessBase se comptent colonne par colonne (a1 = 0, a2 = 1, b1 = 8) ; celles
// de chess.hpp rangée par rangée. L'une est la transposée de l'autre.
constexpr int transpose(int square) {
    return (square % 8) * 8 + square / 8;
}

// Les listes de pièces de ChessBase, par camp : dames, tours, fous et cavaliers dans
// l'ordre où on les rencontre colonne par colonne, une pièce prise faisant remonter les
// suivantes ; les pions ont chacun leur numéro fixe, qui reste vide une fois pris.
struct Lists {
    std::array<std::array<std::vector<int>, 4>, 2> kinds;
    std::array<std::array<int, 8>, 2> pawns{};
    static int kindOf(chess::PieceType type) {
        if (type == chess::PieceType::QUEEN)
            return 0;
        if (type == chess::PieceType::ROOK)
            return 1;
        if (type == chess::PieceType::BISHOP)
            return 2;
        if (type == chess::PieceType::KNIGHT)
            return 3;
        return -1;
    }
    explicit Lists(const chess::Board &board) {
        for (auto &side : pawns)
            side.fill(-1);
        std::array<int, 2> pawnCount{};
        for (int cb = 0; cb < 64; ++cb) {
            const auto piece = board.at(chess::Square(transpose(cb)));
            if (piece == chess::Piece::NONE)
                continue;
            const int side = piece.color() == chess::Color::WHITE ? 0 : 1;
            if (piece.type() == chess::PieceType::PAWN) {
                if (pawnCount[side] == 8)
                    throw std::runtime_error("Plus de huit pions.");
                pawns[side][pawnCount[side]++] = cb;
            } else if (const int kind = kindOf(piece.type()); kind >= 0) {
                kinds[side][kind].push_back(cb);
            }
        }
    }
    // Met les listes à jour pour un coup, avant qu'il soit joué sur `board`.
    void follow(const chess::Board &board, const chess::Move &move) {
        const int side = board.sideToMove() == chess::Color::WHITE ? 0 : 1, other = 1 - side;
        const int from = transpose(move.from().index()), to = transpose(move.to().index());
        if (move.typeOf() == chess::Move::CASTLING) {
            // chess.hpp note le roque du roi vers sa tour : la tour finit en f ou en d.
            auto &rooks = kinds[side][1];
            const auto rook = std::find(rooks.begin(), rooks.end(), to);
            if (rook != rooks.end())
                *rook = (to > from ? 5 : 3) * 8 + to % 8;
            return;
        }
        int taken = to;
        if (move.typeOf() == chess::Move::ENPASSANT)
            taken = to / 8 * 8 + from % 8;
        const auto victim = board.at(chess::Square(transpose(taken)));
        if (victim != chess::Piece::NONE) {
            if (const int kind = kindOf(victim.type()); kind >= 0) {
                auto &list = kinds[other][kind];
                list.erase(std::remove(list.begin(), list.end(), taken), list.end());
            } else {
                std::replace(pawns[other].begin(), pawns[other].end(), taken, -1);
            }
        }
        const auto mover = board.at(move.from()).type();
        if (mover == chess::PieceType::PAWN) {
            auto slot = std::find(pawns[side].begin(), pawns[side].end(), from);
            if (slot == pawns[side].end())
                throw std::runtime_error("Pion introuvable.");
            if (move.typeOf() == chess::Move::PROMOTION) {
                *slot = -1;
                kinds[side][kindOf(move.promotionType())].push_back(to);
            } else {
                *slot = to;
            }
        } else if (const int kind = kindOf(mover); kind >= 0) {
            std::replace(kinds[side][kind].begin(), kinds[side][kind].end(), from, to);
        }
    }
};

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

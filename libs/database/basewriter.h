// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "game.h"
#include <QString>
#include <memory>
#include <stdexcept>

namespace t64 {
// Une partie que le format choisi ne sait pas dire (Chess960, partie démesurée) : elle est
// passée et comptée, les autres s'écrivent quand même.
struct Unwritable : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// Une base d'un autre logiciel, écrite partie par partie. Rien n'apparaît sur le disque
// avant finish() : une interruption ne laisse pas de base à moitié faite.
class BaseWriter {
  public:
    virtual ~BaseWriter() = default;
    virtual void add(const Game &game) = 0;
    virtual void finish() = 0;
    int written() const { return written_; }

    // SCID (.si4) ou ChessBase (.cbh) d'après l'extension ; rien pour une autre. Une base
    // qui existe déjà n'est jamais remplacée : ses fichiers voisins resteraient faux.
    static std::unique_ptr<BaseWriter> create(const QString &path);

  protected:
    int written_ = 0;
};
std::unique_ptr<BaseWriter> scidWriter(const QString &stem);
std::unique_ptr<BaseWriter> chessBaseWriter(const QString &stem);
} // namespace t64

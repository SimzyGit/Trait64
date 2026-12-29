// SPDX-License-Identifier: AGPL-3.0-or-later
// Les livres d'ouvertures d'Arena (.abk) et de Shredder (.bkt), en lecture.
#pragma once
#include "polyglot.h"

namespace t64 {
// Arena range un arbre de coups, sans les positions : il est parcouru une fois à
// l'ouverture, et chaque position rencontrée est notée avec ses coups. Une même position
// atteinte par deux chemins réunit ainsi ce que chacun en dit.
class ArenaBook {
  public:
    bool open(const std::filesystem::path &path);
    bool isOpen() const { return !entries_.empty(); }
    std::vector<BookMove> moves(const chess::Board &board) const;

  private:
    struct Entry {
        std::uint64_t key;
        std::uint16_t move;
        std::uint32_t weight;
    };
    std::vector<Entry> entries_; // trié par position
};

// Shredder range les positions dans une table de hachage : 256 seaux de 32 places, et des
// seaux de débordement à leur suite.
class ShredderBook {
  public:
    bool open(const std::filesystem::path &path);
    bool isOpen() const { return size_ > 0; }
    std::vector<BookMove> moves(const chess::Board &board) const;
    // Les deux mots qui désignent une position.
    static std::pair<std::uint32_t, std::uint32_t> key(const chess::Board &board);

  private:
    mutable std::ifstream file_;
    std::uint64_t size_ = 0;
};
} // namespace t64

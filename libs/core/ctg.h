// SPDX-License-Identifier: AGPL-3.0-or-later
// Les livres d'ouvertures de ChessBase et de Fritz : le .ctg et ses voisins .cto et .ctb.
// D'après la spécification publiée en 2007 (domaine public) et les tables de coups relevées
// par Stephan Vermeire, telles qu'on les trouve dans Daydreamer et ChessX (GPL-2.0-or-later).
#pragma once
#include "treebooks.h"
#include <array>
#include <filesystem>
#include <variant>

namespace t64 {
// Une position telle que le livre la range : vue du camp au trait, une à six bits par case.
std::vector<std::uint8_t> ctgSignature(const chess::Board &board);
std::uint32_t ctgHash(const std::vector<std::uint8_t> &signature);

class CtgBook {
  public:
    // Le .cto et le .ctb doivent être à côté.
    bool open(const std::filesystem::path &path);
    bool isOpen() const { return high_ > 0; }
    // Les coups du livre, le plus joué d'abord. Un coup marqué « ? » ou à ne pas jouer garde
    // sa place mais un poids nul : le moteur ne le choisira pas.
    std::vector<BookMove> moves(const chess::Board &board) const;

  private:
    struct Entry {
        std::vector<std::array<std::uint8_t, 2>> moves; // coup, annotation
        std::uint32_t games = 0;
        std::uint8_t recommendation = 0;
    };
    bool find(const chess::Board &board, Entry &entry) const;
    mutable std::ifstream pages_, index_;
    std::uint32_t low_ = 0, high_ = 0;
};

// Le livre choisi dans les réglages, quel que soit son format.
class OpeningBook {
  public:
    bool open(const std::filesystem::path &path) {
        auto suffix = path.extension().string();
        for (char &c : suffix)
            c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
        if (suffix == ".ctg")
            book_.emplace<CtgBook>();
        else if (suffix == ".abk")
            book_.emplace<ArenaBook>();
        else if (suffix == ".bkt")
            book_.emplace<ShredderBook>();
        else
            book_.emplace<PolyglotBook>();
        return std::visit([&](auto &book) { return book.open(path); }, book_);
    }
    bool isOpen() const {
        return std::visit([](const auto &book) { return book.isOpen(); }, book_);
    }
    std::vector<BookMove> moves(const chess::Board &board) const {
        return std::visit([&](const auto &book) { return book.moves(board); }, book_);
    }

  private:
    std::variant<PolyglotBook, CtgBook, ArenaBook, ShredderBook> book_;
};
} // namespace t64

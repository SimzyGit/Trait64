// SPDX-License-Identifier: AGPL-3.0-or-later
// Le Chess Query Language (CQL 6, de Costeff et Gutman) : décrire une position ou une suite
// de positions, et la retrouver dans toute une bibliothèque, variantes comprises.
//
//   Ra7 Kg8 mate                     une tour en a7, le roi en g8, et mat
//   [Qq] d4                          une dame de l'un ou l'autre camp ; une pièce en d4
//   P & passedpawns                  un pion blanc passé
//   #[RBN] == 1  power A > power a   compter les pièces, comparer le matériel
//   N attacks [qr]                   les cavaliers blancs qui attaquent une dame ou une tour
//   flipcolor { Ph7 Kg8 }            la même chose, couleurs renversées
//   move from K to g1                le coup qui suit ; « move previous … » pour le dernier
//   line --> check+ --> mate         des échecs à la suite, puis le mat
//   piece x in N find x & [e4,e5]    le même cavalier, plus tard, en e4 ou e5
//
// Pièces : K Q R B N P (Blancs), k q r b n p (Noirs), A et a (toute pièce d'un camp), _ (case
// vide), [..] pour un choix. Cases : e4, a-h7, [a-d1-4], [e4,d5]. La liste des mots compris est
// dans docs/CQL.md ; les autres sont refusés par leur nom, jamais ignorés en silence.
#pragma once
#include "game.h"
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace t64::cql {
struct Filter;
// Une partie relue par une requête : ses échiquiers, dressés à la demande et gardés.
class Reader {
  public:
    explicit Reader(const Game &game);
    explicit Reader(const chess::Board &board); // une position seule
    const Game &game() const { return *game_; }
    const chess::Board &board(int node) const;
    long budget = 3'000'000; // évaluations de « line » et « find » accordées à la partie

  private:
    std::optional<Game> own_;
    const Game *game_;
    mutable std::vector<std::optional<chess::Board>> boards_;
};
class Query {
  public:
    // Lance std::invalid_argument avec un message en français si le texte n'est pas compris.
    explicit Query(std::string_view text);
    ~Query();
    Query(Query &&) noexcept;
    bool matches(const Reader &reader, int node) const;
    bool matches(const chess::Board &board) const;
    // Vrai si l'une des positions de la partie, variantes comprises, répond à la requête.
    bool matches(const Game &game) const;

  private:
    std::unique_ptr<Filter> root_;
    size_t variables_ = 0;
    std::vector<size_t> persistent_; // celles qui passent d'une position à la suivante
};
} // namespace t64::cql

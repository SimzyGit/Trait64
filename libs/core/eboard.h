// SPDX-License-Identifier: AGPL-3.0-or-later
// Les échiquiers électroniques : ce qu'ils disent, octet par octet, et ce qu'on leur répond.
// Aucun accès au port ici : tout se vérifie sans échiquier. D'après les protocoles publics de
// DGT (dgtchess, GPL-3.0), de Chessnut (joojoooo) et du ChessLink de Millennium (Dave Woodfield).
#pragma once
#include "chess.hpp"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace t64 {
enum class BoardKind { Dgt, Chessnut, Millennium };

class ElectronicBoardProtocol {
  public:
    explicit ElectronicBoardProtocol(BoardKind kind) : kind_(kind) {}
    std::string hello() const; // à envoyer dès la connexion
    // Avale ce qui arrive, dans n'importe quel découpage. Vrai si le placement a changé.
    bool feed(std::string_view bytes);
    // Les 64 cases de a8 à h1, « . » pour une case vide ; vide tant que rien n'est arrivé.
    const std::string &placement() const { return placement_; }
    // Allume des cases (numérotées de a8 à h1) ; une liste vide éteint tout. Vide : pas de diodes.
    std::string lights(const std::vector<int> &squares) const;

  private:
    BoardKind kind_;
    std::string buffer_, placement_;
};

// Le placement d'une position, dans le même ordre ; `turned` : plateau tenu à l'envers.
std::string placementOf(const chess::Board &board, bool turned = false);
// Le coup légal qui mène au placement vu sur le plateau.
std::optional<chess::Move> moveTo(const chess::Board &board, const std::string &placement, bool turned = false);
} // namespace t64

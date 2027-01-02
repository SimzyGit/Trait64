// SPDX-License-Identifier: AGPL-3.0-or-later
// Les règles des variantes jouées contre Fairy-Stockfish : Crazyhouse (les pièces
// prises reviennent en parachutage), Roi de la colline (gagner en menant son roi au
// centre), Trois échecs (trois échecs donnés gagnent), Atomique (une prise fait sauter tout
// ce qui l'entoure, sauf les pions), Qui perd gagne (prendre est obligatoire, le roi est une
// pièce comme une autre), Horde (trente-six pions contre une armée) et Course des rois. Le plateau est un simple tableau de 64 cases :
// assez rapide pour jouer, et indépendant de la bibliothèque des échecs classiques.
#pragma once
#include <array>
#include <string>
#include <vector>

namespace t64::variant {

enum class Kind { Crazyhouse, KingOfTheHill, ThreeCheck, Atomic, Antichess, Horde, RacingKings };
inline constexpr Kind allKinds[]{Kind::Crazyhouse, Kind::KingOfTheHill, Kind::ThreeCheck, Kind::Atomic, Kind::Antichess, Kind::Horde, Kind::RacingKings};

// Le nom UCI de Fairy-Stockfish (« crazyhouse », « 3check », « antichess »…).
std::string uciName(Kind kind);
bool fromName(const std::string &name, Kind &kind);

struct Move {
    int from = -1, to = -1; // from = -1 : parachutage
    char promotion = 0;     // 'q', 'r', 'b', 'n' ; 'k' à Qui perd gagne
    char drop = 0;          // 'P', 'N', 'B', 'R', 'Q' (sans couleur)
    std::string uci() const;
    bool operator==(const Move &) const = default;
};

struct Position {
    std::array<char, 64> board{}; // lettres FEN, 0 pour une case vide ; a1 = 0
    std::array<bool, 64> promoted{};
    bool whiteToMove = true;
    int castling = 0; // 1 K, 2 Q, 4 k, 8 q
    int enPassant = -1;
    int halfmove = 0, fullmove = 1;
    std::array<int, 10> pocket{}; // Crazyhouse : P N B R Q blancs, puis noirs
    std::array<int, 2> checksLeft{3, 3}; // Trois échecs : échecs encore à donner, Blancs puis Noirs
};

Position startPosition(Kind kind);
Position parseFen(Kind kind, const std::string &fen); // lève std::invalid_argument
std::string toFen(Kind kind, const Position &position);
// La position sans les compteurs : deux positions égales ici sont une répétition.
std::string repetitionKey(Kind kind, const Position &position);

std::vector<Move> legalMoves(Kind kind, const Position &position);
Position play(Kind kind, const Position &position, const Move &move);
bool parseUci(Kind kind, const Position &position, const std::string &uci, Move &move);
bool inCheck(Kind kind, const Position &position);
// Notation algébrique : « Cxf7+ », « N@e5 » pour un parachutage (lettres anglaises).
std::string san(Kind kind, const Position &position, const Move &move);

struct Outcome {
    bool over = false;
    int winner = 0; // 1 Blancs, -1 Noirs, 0 nulle
    std::string reason; // « mat », « pat », « colline », « trois échecs », « explosion », « plus de pièces »,
                        // « horde prise », « arrivée », « 50 coups »
};
Outcome outcome(Kind kind, const Position &position);

unsigned long long perft(Kind kind, const Position &position, int depth);
} // namespace t64::variant

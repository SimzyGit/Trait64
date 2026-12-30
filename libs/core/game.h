// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "chess.hpp"
#include <functional>
#include <istream>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace t64 {
struct Node {
    int parent = -1;
    std::string uci, san, fen, comment;
    std::vector<int> children, nags;
    // Polyglot-compatible Zobrist key of `fen` (castling, side to move, and en passant only
    // when a capture is possible), computed with the board that produced the FEN.
    std::uint64_t hash = 0;
};
struct Game {
    bool chess960 = false;
    std::map<std::string, std::string> tags;
    std::vector<Node> nodes;
    explicit Game(const std::string &fen = std::string(chess::constants::STARTPOS), bool variant960 = false);
    chess::Board boardAt(int node) const;
    int play(int parent, const std::string &uci);
    int playSan(int parent, const std::string &san);
    std::string pgn() const;
    std::vector<int> mainline() const;
    // Échiquier d'un nœud, lu depuis sa FEN. Le dernier lu est gardé : jouer un coup le
    // demande deux fois de suite, et relire la FEN à chaque fois coûtait plus cher que
    // tout le reste de la lecture d'un PGN.
    const chess::Board &boardOf(int node) const;
    void promote(int node);
    void removeVariation(int node);
    void merge(const Game &other);
    // Greffe l'autre partie sur le nœud `at`, qui montre sa position de départ. Rend, pour
    // chacun de ses nœuds, le numéro qu'il porte ici.
    std::vector<int> graft(const Game &other, int at);

  private:
    // `san` déjà écrit par l'appelant, sinon calculé ici.
    // `withoutCheck` : la notation donnée attend encore son « + » ou son « # ».
    int add(int parent, chess::Move move, std::string san = {}, bool withoutCheck = false);
    mutable int cachedNode_ = -1;
    mutable std::string cachedFen_;
    mutable std::optional<chess::Board> cachedBoard_;
};
chess::Board checkedBoard(const std::string &fen, bool chess960 = false);
// Keep every generated position within the same serializable limits as imported FENs.
void checkBoardCounters(const chess::Board &board);
// Resolve forced endings before draws that a player may claim.
std::pair<chess::GameResultReason, chess::GameResult> gameResult(const chess::Board &board);
std::string chess960Fen(int number);
// Plusieurs parties en une seule, comme le « Fusionner » de ChessBase : la première
// donne la ligne principale, chaque autre y entre jusqu'à ce qu'elle s'en écarte, puis
// devient une variante, annotée de ses joueurs et de son année. Les parties qui ne
// partent pas de la même position que la première sont laissées de côté (*skipped).
Game mergeGames(const std::vector<Game> &games, int *skipped = nullptr);
std::vector<Game> parseEpd(const std::string &text);
std::string exportEpd(const Game &game, int node = 0);
void readPgn(std::istream &input, const std::function<void(Game &&)> &consume);
// Offsets count bytes from the stream's initial position, before the next record.
// Callbacks may throw to stop; no subsequent record is consumed in that case.
void readPgnRecords(std::istream &input, const std::function<void(Game &&, uint64_t)> &consume,
                    const std::function<void(uint64_t)> &progress = {});
// Raw framing is sequential; parsed results are delivered in file order on the caller's thread.
void scanPgnRecords(std::istream &input, const std::function<void(std::string &&, uint64_t)> &consume,
                    const std::function<void(uint64_t)> &progress = {});
void readPgnParallel(std::istream &input, int workers, const std::function<void(Game &&, uint64_t)> &consume,
                     const std::function<void(uint64_t)> &progress = {});
std::vector<Game> parsePgn(const std::string &pgn, size_t maxGames = 10000,
                           const std::function<void()> &checkpoint = {});
std::string positionKey(const std::string &fen);
// Zobrist key of a FEN (four or six fields; Shredder castling letters select Chess960).
std::uint64_t positionHash(const std::string &fen);
// Key of the pawn structure alone (both colours), for "same pawn structure" searches.
std::uint64_t pawnKey(const std::string &fen);
uint64_t perft(chess::Board &board, int depth);
// Une partie suivie en direct reçoit ses nouveaux coups : ceux de `fresh` au-delà de la
// ligne principale de `game`, commentaires ([%clk]) compris. Rend le dernier nœud de la
// ligne principale, ou -1 si les deux lignes divergent (on ne touche alors à rien).
// `added` dit si quelque chose a été ajouté.
int extendMainline(Game &game, const Game &fresh, bool &added);
} // namespace t64

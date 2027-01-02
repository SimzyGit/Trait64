// SPDX-License-Identifier: AGPL-3.0-or-later
#include "drills.h"
#include <random>
#include "accuracy.h"
#include "composition.h"
#include "anki.h"
#include "findings.h"
#include "book.h"
#include "cql.h"
#include "explanation.h"
#include "game.h"
#include "hardware.h"
#include "html_export.h"
#include "training.h"
#include "ctg.h"
#include "league.h"
#include "video.h"
#include "eboard.h"
#include "pairing.h"
#include "formations.h"
#include "rating.h"
#include "scoresheet.h"
#include "qr.h"
#include "structure.h"
#include "styles.h"
#include "tactics.h"
#include "variant.h"
#include "style.h"
#include "terrains.h"
#include "themes.h"
#include "voice.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <set>
#include <sstream>
#include <stdexcept>
#include <thread>
int checks = 0;
void check(bool ok, const char *message) {
    ++checks;
    if (!ok)
        throw std::runtime_error(message);
}
template <class F> void rejects(F f) {
    bool failed = false;
    try {
        f();
    } catch (const std::exception &) {
        failed = true;
    }
    check(failed, "Invalid input accepted");
}
#include "tactics_cases.h"
int main() {
    {
        // Les terrains : la Française d'échange avec roques opposés, puis une finale de tours.
        const auto has = [](const std::vector<t64::TerrainSpan> &spans, int terrain, int side) {
            return std::ranges::any_of(spans, [&](const auto &s) { return s.terrain == terrain && s.side == side; });
        };
        const auto spans = t64::gameTerrains(
            t64::parsePgn("[Result \"*\"]\n\n1.e4 e6 2.d4 d5 3.exd5 exd5 4.Nf3 Nf6 5.Bd3 Bd6 6.O-O Bg4 7.h3 Bh5 8.Re1+ Kf8 "
                          "9.Nbd2 Nbd7 10.c3 c6 11.Nf1 g6 12.Ng3 Kg7 13.Nxh5+ gxh5 14.Bg5 Re8 15.Rxe8 Qxe8 16.Qd2 Qe6 "
                          "17.Re1 Qg4 18.Re2 Kh8 19.Qe1 Rg8 20.Kh1 h6 21.Bh4 Qg7 *\n").front());
        check(has(spans, int(t64::Formation::ExchangeFrench), 2), "The exchange French belongs to both sides");
        check(has(spans, t64::KingInCentre, 1) && !has(spans, t64::OppositeCastling, 2), "Black never castled");
        check(has(spans, t64::BishopPairSide, 0) && has(spans, t64::DoubledPawnsSide, 1),
              "Bishop pair for White, doubled pawns for Black");
        t64::Game ending("4k2r/pp3ppp/8/8/8/8/PP3PPP/R3K3 w - - 0 1");
        int at = 0;
        for (const char *uci : {"a1b1", "h8g8", "b1a1", "g8h8", "a1b1", "h8g8", "b1a1", "g8h8", "a1b1", "h8g8", "b1a1", "g8h8", "a1b1", "h8g8",
                                "b1a1", "g8h8", "a1b1", "h8g8", "b1a1", "g8h8"})
            at = ending.play(at, uci);
        check(has(t64::gameTerrains(ending), t64::RookEnding, 2) && !has(t64::gameTerrains(ending), t64::PawnEnding, 2),
              "A rook ending is one");
        check(t64::terrainKey(t64::QueenEnding) == "queenEnding" && t64::terrainKey(0) == "isolani" &&
                  t64::terrainKey(t64::terrainCount).empty(),
              "Each terrain has its key");
    }
    {
        // Style : ce qu'on compte dans une partie, pour chaque couleur.
        const auto game = t64::parsePgn("[Result \"1-0\"]\n\n1.e4 e5 2.Qh5 Nc6 3.Bc4 Nf6 4.Qxf7# 1-0\n").front();
        t64::StyleCounts white, black;
        white.add(game, true);
        black.add(game, false);
        check(white.games == 1 && white.moves == 4 && white.checks == 1 && white.captures == 1 && white.wins == 1 &&
                  white.decisive == 1 && black.moves == 3 && black.checks == 0 && black.wins == 0 &&
                  white.pawnPushes == 0 && white.endgames == 0 && white.perMove(white.checks) == 25,
              "Style counts checks, captures and results for each side");
    }
    {
        // Variantes : nombres de positions vérifiés avec Fairy-Stockfish.
        namespace v = t64::variant;
        check(v::perft(v::Kind::Crazyhouse, v::startPosition(v::Kind::Crazyhouse), 4) == 197281 &&
                  v::perft(v::Kind::KingOfTheHill, v::startPosition(v::Kind::KingOfTheHill), 4) == 197281 &&
                  v::perft(v::Kind::ThreeCheck, v::startPosition(v::Kind::ThreeCheck), 4) == 197281 &&
                  v::perft(v::Kind::Atomic, v::startPosition(v::Kind::Atomic), 4) == 197326,
              "Variant perft from the start position");
        const auto zh = v::parseFen(v::Kind::Crazyhouse,
                                    "r1bqk2r/pppp1ppp/2n2n2/2b1p3/2B1P3/2N2N2/PPPP1PPP/R1BQK2R[Pp] w KQkq - 0 5");
        const auto atomic =
            v::parseFen(v::Kind::Atomic, "rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 2");
        check(v::perft(v::Kind::Crazyhouse, zh, 3) == 185250 && v::perft(v::Kind::Atomic, atomic, 3) == 27247,
              "Variant perft with drops and explosions");
        check(v::perft(v::Kind::Antichess, v::startPosition(v::Kind::Antichess), 4) == 153299 &&
                  v::perft(v::Kind::Horde, v::startPosition(v::Kind::Horde), 4) == 23310 &&
                  v::perft(v::Kind::RacingKings, v::startPosition(v::Kind::RacingKings), 4) == 296242,
              "Variant perft where capturing is an order, where White has no king, and where kings race");
        {
            // Le roi blanc arrive : les Noirs égalent s'ils le peuvent, sinon la partie est finie.
            const auto level = v::parseFen(v::Kind::RacingKings, "7K/k7/8/8/8/8/8/8 b - - 0 20"), lost = v::parseFen(v::Kind::RacingKings, "7K/8/k7/8/8/8/8/8 b - - 0 20");
            check(!v::outcome(v::Kind::RacingKings, level).over && v::outcome(v::Kind::RacingKings, lost).winner == 1 &&
                      v::outcome(v::Kind::RacingKings, v::play(v::Kind::RacingKings, level, {48, 56})).reason == "arrivée",
                  "The race gives Black one last move");
            const auto swept = v::parseFen(v::Kind::Horde, "4k3/8/8/8/8/8/8/8 w - - 0 40"), gone = v::parseFen(v::Kind::Antichess, "8/8/8/8/8/8/8/4k3 w - - 0 40");
            check(v::outcome(v::Kind::Horde, swept).winner == -1 && v::outcome(v::Kind::Antichess, gone).winner == 1, "An empty camp loses the horde and wins at antichess");
        }
        // Une position reçue où le roi se laisse prendre : la réserve n'écrit pas hors de sa place.
        const auto open = v::parseFen(v::Kind::Crazyhouse, "4k3/8/8/8/8/8/8/4RK2[] w - - 0 7");
        const auto taken = v::play(v::Kind::Crazyhouse, open, {4, 60});
        check(taken.pocket == open.pocket && taken.fullmove == open.fullmove, "A captured king never lands in the pocket");
    }
    {
        // Tournoi de club : toutes-rondes, suisse et classement.
        const auto meetings = [](const std::vector<t64::Round> &rounds, int n) {
            std::vector<int> met(size_t(n * n), 0), byes(size_t(n), 0), whites(size_t(n), 0);
            for (const auto &round : rounds)
                for (const auto &p : round) {
                    if (p.black < 0) {
                        ++byes[size_t(p.white)];
                        continue;
                    }
                    ++met[size_t(p.white * n + p.black)], ++met[size_t(p.black * n + p.white)];
                    ++whites[size_t(p.white)];
                }
            return std::make_tuple(met, byes, whites);
        };
        {
            const auto rr = t64::roundRobin(6);
            const auto [met, byes, whites] = meetings(rr, 6);
            bool once = rr.size() == 5;
            for (int a = 0; a < 6; ++a)
                for (int b = 0; b < 6; ++b)
                    once = once && met[size_t(a * 6 + b)] == (a == b ? 0 : 1);
            check(once && std::all_of(whites.begin(), whites.end(), [](int w) { return w >= 2 && w <= 3; }),
                  "A round robin meets everyone once with balanced colours");
            const auto odd = t64::roundRobin(5);
            const auto [met5, byes5, whites5] = meetings(odd, 5);
            check(odd.size() == 5 && std::all_of(byes5.begin(), byes5.end(), [](int b) { return b == 1; }),
                  "An odd round robin gives each player one bye");
        }
        {
            std::vector<t64::Entrant> players;
            for (int i = 0; i < 9; ++i)
                players.push_back({"P" + std::to_string(i), 2000 - 50 * i});
            std::vector<t64::Round> played;
            for (int r = 0; r < 5; ++r) {
                auto round = t64::swissRound(players, played);
                for (auto &p : round)
                    if (p.black >= 0) // le mieux classé gagne
                        p.result = players[size_t(p.white)].rating > players[size_t(p.black)].rating ? 1 : 0;
                played.push_back(round);
            }
            const auto first = played.front();
            check(first.size() == 5 && first.back().black == -1 && first.back().white == 8 &&
                      ((first[0].white == 0 && first[0].black == 4) || (first[0].white == 4 && first[0].black == 0)),
                  "The first Swiss round folds the field: top half against bottom half, bye to the last");
            const auto [met, byes, whites] = meetings(played, 9);
            check(std::none_of(met.begin(), met.end(), [](int m) { return m > 1; }) &&
                      std::none_of(byes.begin(), byes.end(), [](int b) { return b > 1; }),
                  "A Swiss never repeats a pairing nor a bye");
            {
                // Absences demandées, forfaits, élimination directe, Elo du club.
                auto round = t64::swissRound(players, {}, {1}, {2, 3});
                check(round.size() == 4 && round.back().white == 1 && round.back().black == -1 && round.back().result == .5 &&
                          std::none_of(round.begin(), round.end(), [](const t64::Pairing &p) { return p.white == 2 || p.black == 2 || p.white == 3 || p.black == 3; }),
                      "Away players are left out, a requested bye is half a point");
                for (auto &p : round)
                    if (p.black >= 0)
                        p.result = 1, p.forfeit = true;
                const auto table = t64::standings(players, {round});
                check(table.front().score == 1 && table.front().games == 0 && table.front().performance == 0, "A forfeit gives the point, not a performance");
                std::vector<t64::Round> bracket;
                for (int r = 0; r < 4; ++r) {
                    auto next = t64::knockoutRound(players, bracket);
                    for (auto &p : next)
                        if (p.black >= 0)
                            p.result = p.white < p.black;
                    bracket.push_back(next);
                }
                const auto last = bracket.back();
                check(bracket[0].size() == 8 && std::count_if(bracket[0].begin(), bracket[0].end(), [](const t64::Pairing &p) { return p.black < 0; }) == 7 &&
                          bracket[1].size() == 4 && last.size() == 1 && std::min(last[0].white, last[0].black) == 0 && std::max(last[0].white, last[0].black) == 1 &&
                          t64::knockoutRound(players, bracket).empty(),
                      "A knockout keeps its two best seeds for the final, then stops");
                const auto ladder = t64::clubLadder({{players, played}, {{{"p0", 0}, {"Nouveau", 0}}, {{{1, 0, 1}}}}});
                check(ladder.front().name == "P0" && ladder.front().games == int(5) + 1 && ladder.front().change < 0 && ladder.front().events == 2 && ladder.size() == 10,
                      "The club ladder follows members from one event to the next");
            }
            const auto table = t64::standings(players, played);
            check(table.front().player == 0 && table.front().score == 5 && table.front().rank == 1 &&
                      table.front().buchholz > table[1].buchholz - 100 && table.back().rank <= 9,
                  "The standings put the winner first with tie-breaks");
        }
    }
    {
        // Voix : la phrase lue pour un coup, et le coup que désigne une phrase entendue.
        check(t64::spokenMove("Nxf3+", "fr") == "Cavalier prend f3, échec", "A capture with check is read in French");
        check(t64::spokenMove("O-O-O#", "en") == "Castles queenside, checkmate", "Long castling with mate is read in English");
        check(t64::spokenMove("exd8=Q", "fr") == "E prend d8 promotion dame", "A capturing promotion is read");
        check(t64::spokenMove("Nxf3+", "pl") == "Skoczek bije f3, szach", "A capture is read in Polish");
        check(t64::spokenMove("Rae1", "de") == "Turm a e1", "A disambiguated move keeps its file");
        const chess::Board start;
        check(t64::moveFromSpeech(start, "e4", "fr") == "e2e4", "A bare square means a pawn");
        check(t64::moveFromSpeech(start, "cavalier effe trois", "fr") == "g1f3", "Spoken words make a square");
        check(t64::moveFromSpeech(start, "knight c three", "en") == "b1c3", "English works too");
        check(t64::moveFromSpeech(start, "cavalier d2", "fr").empty(), "An ambiguous or illegal phrase gives nothing");
        const chess::Board italian("r1bqk1nr/pppp1ppp/2n5/2b1p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4");
        check(t64::moveFromSpeech(italian, "petit roque", "fr") == "e1g1", "Short castling is understood");
        check(t64::moveFromSpeech(italian, "castle", "en") == "e1g1", "A lone castle word is enough when only one is legal");
        check(t64::moveFromSpeech(italian, "fou prend f7", "fr") == "c4f7", "A capture is understood");
        const chess::Board knights("4k3/8/8/8/8/8/8/1N2KN2 w - - 0 1");
        check(t64::moveFromSpeech(knights, "cavalier d2", "fr").empty() &&
                  t64::moveFromSpeech(knights, "cavalier b d2", "fr") == "b1d2",
              "A spoken file picks one of two knights");
        const chess::Board promote("8/4P3/8/8/8/8/k7/4K3 w - - 0 1");
        check(t64::moveFromSpeech(promote, "e8", "fr") == "e7e8q" &&
                  t64::moveFromSpeech(promote, "e8 cavalier", "fr") == "e7e8n",
              "Promotion defaults to a queen unless another piece is named");
        check(t64::speechGrammar("fr").find("\"cavalier\"") != std::string::npos, "The grammar lists chess words");
    }
    {
        // Une feuille de partie recopiée : notation française ou anglaise, numéros collés
        // ou non, roques au zéro ; le premier coup refusé est nommé avec son numéro.
        std::string error;
        auto game = t64::gameFromMoves("1.e4 c5 2.Cf3 d6 3.d4 cxd4 4.Cxd4 Cf6 5.Cc3 a6 6.Fe2 e5 7.Cb3 Fe7 8.0-0 0-0 1-0", error);
        check(error.empty() && game.mainline().size() == 17, "A French scoresheet is read move by move");
        game = t64::gameFromMoves("1. e4 e5 2. Nf3 Nc6 3. Bb5 a6", error);
        check(error.empty() && game.mainline().size() == 7, "An English scoresheet is read too");
        game = t64::gameFromMoves("1.e4 e5 2.Rf1", error);
        check(error == "2. Rf1", "An illegal move is named with its number");
        game = t64::gameFromMoves("1.e4 e5 2.Ce2 Cc6 3.g3 Fc5 4.Fg2 d6 5.0-0 Fg4 6.Rh1", error);
        check(error.empty() && game.mainline().size() == 12, "In French, R is the king");
        t64::gameFromMoves("1-0", error);
        check(error == "-", "A sheet without moves is refused");
    }
    {
        // Mats forcés : la tour mate en un, le roi et la tour en deux de deux façons ; un
        // budget trop court ne conclut rien.
        const auto mates = [](const char *fen, int moves, long budget = 400000) {
            std::vector<std::string> found;
            const auto list = t64::forcedMates(chess::Board(fen), moves, budget);
            if (!list)
                return std::vector<std::string>{"?"};
            for (const auto &move : *list)
                found.push_back(chess::uci::moveToUci(move));
            std::sort(found.begin(), found.end());
            return found;
        };
        check(mates("k7/8/1K6/8/8/8/8/6R1 w - - 0 1", 1) == std::vector<std::string>{"g1g8"},
              "The rook mates in one");
        check(mates("k7/8/2K5/8/8/8/8/7R w - - 0 1", 1).empty() &&
                  mates("k7/8/2K5/8/8/8/8/7R w - - 0 1", 2) == std::vector<std::string>{"c6b6", "c6c7"},
              "King and rook mate in two by either king move, not in one");
        check(mates("k7/8/2K5/8/8/8/8/7R w - - 0 1", 2, 10) == std::vector<std::string>{"?"},
              "A search over its budget concludes nothing");
    }
    {
        // Pièces en prise : après 1.e4 d5, le pion e4 n'est pas défendu ; d5 l'est par la
        // dame, la prise ne gagne rien. Après 1.e4 e5 2.Nf3, le pion e5 tombe.
        const auto hanging = [](const char *fen, chess::Color side) {
            std::vector<std::string> squares;
            for (const auto square : t64::hangingPieces(chess::Board(fen), side))
                squares.push_back(std::string(square));
            return squares;
        };
        const char *scandinavian = "rnbqkbnr/ppp1pppp/8/3p4/4P3/8/PPPP1PPP/RNBQKBNR w KQkq d6 0 2";
        check(hanging(scandinavian, chess::Color::WHITE) == std::vector<std::string>{"e4"} &&
                  hanging(scandinavian, chess::Color::BLACK).empty(),
              "An undefended pawn is en prise, a defended one is not");
        check(hanging("rnbqkbnr/pppp1ppp/8/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R b KQkq - 1 2",
                      chess::Color::BLACK) == std::vector<std::string>{"e5"},
              "A pawn attacked by a knight and undefended is en prise for the side to move too");
        {
            // Ce qu'un coup offre : rien pour 1.e4 ; un cavalier posé sous un pion et sans
            // défense, 3 ; la tour qui prend un cavalier défendu par un pion, 2 (la
            // qualité) ; un échange égal, 0.
            const auto offered = [](const char *fen, const char *uci) {
                const chess::Board board(fen);
                return t64::offeredMaterial(board, chess::uci::uciToMove(board, uci));
            };
            check(offered(std::string(chess::constants::STARTPOS).c_str(), "e2e4") == 0 &&
                      offered("rnbqkbnr/pp1ppppp/8/2p5/8/5N2/PPPPPPPP/RNBQKB1R w KQkq - 0 2", "f3d4") == 3 &&
                      offered("4k3/8/5p2/6n1/8/8/8/4K1R1 w - - 0 1", "g1g5") == 2 &&
                      offered("4k3/8/5p2/6b1/4N3/8/8/4K3 w - - 0 1", "e4g5") == 0,
                  "What a move offers: a piece left en prise, a losing capture, nothing for an even trade");
        }
        {
            // Suivi en direct : les nouveaux coups s'ajoutent au bout, une ligne divergente
            // n'est pas touchée, une variante ajoutée par l'utilisateur reste.
            t64::Game mine, fresh;
            mine.play(mine.play(0, "e2e4"), "e7e5");
            mine.play(1, "c7c5"); // variante à soi
            int n = 0;
            for (const char *uci : {"e2e4", "e7e5", "g1f3", "b8c6"})
                n = fresh.play(n, uci);
            fresh.nodes[n].comment = "[%clk 1:30:00]";
            bool added = false;
            const int end = t64::extendMainline(mine, fresh, added);
            check(added && end > 0 && mine.nodes[end].uci == "b8c6" &&
                      mine.nodes[end].comment == "[%clk 1:30:00]" && mine.nodes[1].children.size() == 2,
                  "A followed game gets its new moves and clocks, the user's variation stays");
            check(t64::extendMainline(mine, fresh, added) == end && !added, "Nothing new, nothing added");
            t64::Game other;
            other.play(0, "d2d4");
            check(t64::extendMainline(mine, other, added) == -1 && !added,
                  "A diverging main line is left alone");
        }
        check(hanging(std::string(chess::constants::STARTPOS).c_str(), chess::Color::WHITE).empty() &&
                  hanging(std::string(chess::constants::STARTPOS).c_str(), chess::Color::BLACK).empty(),
              "Nothing is en prise at the start");
    }
    try {
        check(t64::gameResult(t64::checkedBoard("7k/5K2/6Q1/8/8/8/8/8 b - - 100 1")).first ==
                  chess::GameResultReason::STALEMATE,
              "Stalemate takes precedence over a claimable fifty-move draw");
        check(t64::gameResult(t64::checkedBoard("7k/8/8/8/8/8/8/K7 w - - 100 1")).first ==
                  chess::GameResultReason::INSUFFICIENT_MATERIAL,
              "Insufficient material remains a forced ending after fifty moves");
        check(t64::gameResult(t64::checkedBoard("4k3/8/8/8/8/8/8/R3K3 w - - 100 1")).first ==
                  chess::GameResultReason::FIFTY_MOVE_RULE,
              "A position with legal moves and material only offers a draw claim");
        auto extreme = t64::checkedBoard("4k3/8/8/8/8/8/8/R3K3 w - - 255 1");
        const auto quiet = chess::uci::uciToMove(extreme, "a1a2");
        extreme.makeMove(quiet);
        check(extreme.halfMoveClock() == 256 && extreme.isHalfMoveDraw(),
              "Halfmove counter cannot wrap to zero after a quiet move");
        extreme.unmakeMove(quiet);
        check(extreme.halfMoveClock() == 255, "Undo restores the complete halfmove counter");
        for (const auto &[fen, move] : std::vector<std::pair<std::string, std::string>>{
                 {"4k3/8/8/8/8/8/8/R3K3 w - - 255 1", "a1a2"},
                 {"4k3/8/8/8/8/8/8/R3K3 b - - 0 32000", "e8e7"}}) {
            t64::Game bounded(fen);
            const auto original = bounded.pgn();
            rejects([&] { bounded.play(0, move); });
            check(bounded.pgn() == original && bounded.nodes.size() == 1,
                  "Counter limit rejection cannot append an unreadable position");
            rejects([&] { t64::explainLine(bounded.boardAt(0), {move}); });
        }
        tacticalChecks();
        {
            // Questions d'entraînement au format de ChessBase : énoncé, indices, réponses
            // avec retour et points, erreurs prévues ; « [%tqu 1] » et l'aller-retour.
            const std::string chessbase =
                "Avant [%tqu \"En\",\"Win a piece\",\"Look at f7\",\"\",\"f6h7\",\"Yes!\",6,\"e1e2\",\"No\",0,"
                "\"De\",\"Gewinne\",\"\",\"\",\"f6h7\",\"\",6] après";
            const auto read = t64::trainingQuestion(chessbase, "f6h7");
            check(read && read->text == "Win a piece" && read->hints == std::vector<std::string>{"Look at f7"} &&
                      read->answers.size() == 2 && read->answers[0].points == 6 &&
                      read->answers[1].points == 0 && read->answers[1].feedback == "No",
                  "A ChessBase training question is read, its first language only");
            const auto simple = t64::trainingQuestion("Texte [%tqu 1]", "e2e4");
            check(simple && simple->text.empty() && simple->answers.size() == 1 &&
                      simple->answers[0].uci == "e2e4" && simple->answers[0].points == 3 &&
                      !t64::trainingQuestion("Texte", "e2e4"),
                  "A plain mark asks for the move itself, for three points");
            t64::TrainingQuestion written{"Le \"bon\" coup [vite]", {"Un"}, {{"e2e4", "Oui", 4}, {"d2d4", "", 2}}};
            const auto comment = t64::withTrainingQuestion("Texte [%tqu 1]", written, "e2e4");
            const auto back = t64::trainingQuestion(comment, "e2e4");
            check(comment.starts_with("Texte [%tqu \"fr\"") && comment.find('[', 1) == comment.rfind('[') &&
                      back && back->text == "Le 'bon' coup (vite)" && back->answers.size() == 2 &&
                      back->answers[1].uci == "d2d4" && back->answers[1].points == 2,
                  "A written question replaces the old mark and reads back, quotes and brackets made safe");
            check(t64::withTrainingQuestion(comment, std::nullopt, "e2e4") == "Texte" &&
                      t64::withTrainingQuestion("", t64::TrainingQuestion{{}, {}, {{"e2e4", "", 3}}}, "e2e4") ==
                          "[%tqu 1]",
                  "A question comes off cleanly, and a bare one stays a plain mark");
            const auto quiz = t64::parsePgn("1. e4 {[%tqu \"fr\",\"Ouvrez\",\"\",\"\",\"e2e4\",\"\",3]} e5 *")[0];
            const auto page = t64::studyHtml(quiz);
            check(page.find("q:{t:\"Ouvrez\",h:[],a:[[\"e2e4\",\"\",3]]}") != std::string::npos &&
                      page.find("%tqu") == std::string::npos,
                  "The HTML page carries the question for the student, not its PGN mark");
            // La page part chez des élèves : elle parle leur langue, et une traduction ne
            // peut pas casser une chaîne ni une balise.
            const auto english = t64::studyHtml(
                quiz,
                [](const std::string &text) {
                    return text == "Indice"           ? std::string("Hint")
                           : text == "Bonne réponse." ? std::string("Correct \"<b>\".")
                                                      : text;
                },
                "en");
            check(english.find("<html lang=\"en\">") != std::string::npos &&
                      english.find(">Hint<") != std::string::npos && english.find(">Indice<") == std::string::npos &&
                      english.find("\"Correct \u201d\u2039b\u203a\u201d.\"") != std::string::npos &&
                      english.find("Voir la réponse") != std::string::npos,
                  "The HTML page is translated phrase by phrase, safely, and keeps the rest");
            check(t64::studyHtml(quiz, {}, "fr", [](const std::string &san) { return san == "e5" ? std::string("Pe5") : san; })
                          .find("s:\"Pe5\"") != std::string::npos,
                  "The HTML page shows moves in the chosen notation");
        }
        {
            // Export HTML : une page entière, fermée sur elle-même.
            auto study =
                t64::parsePgn("[Event \"Test <b>\"]\n[White \"A & B\"]\n[Black \"C\"]\n\n"
                              "1. e4 {[%cal Ge2e4] Le centre </script><script>alert(1)} e5 (1... c5 2. Nf3) "
                              "2. Nf3 $1 *")[0];
            const auto page = t64::studyHtml(study);
            check(page.starts_with("<!doctype html>") && page.ends_with("</html>\n") &&
                      page.find("<title>A &amp; B — C</title>") != std::string::npos &&
                      page.find("Test &lt;b&gt;") != std::string::npos,
                  "The HTML study is a whole page, with its title and tags escaped");
            bool every = true;
            for (const auto &node : study.nodes)
                every &= page.find("f:\"" + node.fen + "\"") != std::string::npos;
            check(every && page.find("s:\"c5\"") != std::string::npos,
                  "Every position is in the page, variations included");
            check(page.find("</script><script>alert") == std::string::npos &&
                      page.find("Le centre \\u003c/script\\u003e") != std::string::npos &&
                      page.find("%cal") == std::string::npos,
                  "A comment cannot close the script, and PGN drawing directives are not shown as text");
            // Seul le lien du QR code mène dehors, et rien n'est chargé : ni source, ni import.
            const auto lichess = t64::lichessAnalysisUrl(study.nodes[study.mainline().back()].fen);
            auto stripped = page;
            for (const std::string &known : {lichess, std::string("http://www.w3.org/2000/svg")})
                for (auto at = stripped.find(known); at != std::string::npos; at = stripped.find(known))
                    stripped.erase(at, known.size());
            check(stripped.find("http") == std::string::npos && page.find("src=") == std::string::npos &&
                      page.find("@import") == std::string::npos &&
                      page.find("<figure class=\"qr\"><svg") != std::string::npos,
                  "The page loads nothing from outside; its QR code links the final position on Lichess");
            check(lichess == "https://lichess.org/analysis/standard/rnbqkbnr/pppp1ppp/8/4p3/4P3/5N2/PPPP1PPP/"
                             "RNBQKB1R_b_KQkq_-_1_2" &&
                      t64::qrSvg(std::string(3000, 'x')).empty(),
                  "The Lichess link writes the FEN with underscores; a text too long for a QR code gives "
                  "nothing");
            check(page.find("g:[1]") != std::string::npos, "Annotation symbols travel with their move");
        }
        const chess::Board initial;
        const auto exchange = t64::explainLine(initial, {"e2e4", "d7d5", "e4d5", "d8d5"});
        check(exchange.initialMaterial == 0 && exchange.moves.back().material == 0,
              "Equal pawn exchange is not described as a material gain");
        check(exchange.moves[2].captured == chess::PieceType::PAWN &&
                  exchange.moves[2].captureSquare == "d5" && exchange.moves[2].material == 1 &&
                  exchange.moves[3].material == 0 && initial.getFen() == chess::constants::STARTPOS,
              "Capture facts, both colors and caller board preserved");
        check(exchange.moves[0].captured == chess::PieceType::NONE && !exchange.moves[0].check,
              "Quiet move has no invented capture or check");
        auto enPassant = t64::parsePgn("1.e4 a6 2.e5 d5 *").front();
        const auto epFacts = t64::explainLine(enPassant.boardAt(4), {"e5d6"}).moves.front();
        check(epFacts.enPassant && epFacts.captureSquare == "d5" && epFacts.material == 1,
              "En passant explains the removed pawn's actual square");
        const auto promotionFacts =
            t64::explainLine(t64::checkedBoard("1r5k/P7/8/8/8/8/8/7K w - - 0 1"), {"a7b8q"});
        check(promotionFacts.initialMaterial == -4 && promotionFacts.moves[0].material == 9 &&
                  promotionFacts.moves[0].captured == chess::PieceType::ROOK &&
                  promotionFacts.moves[0].promotion == chess::PieceType::QUEEN &&
                  promotionFacts.moves[0].check,
              "Capture promotion counts the captured rook and replacement of the pawn");
        const auto under = t64::explainLine(t64::checkedBoard("7k/P7/8/8/8/8/8/7K w - - 0 1"), {"a7a8n"});
        check(under.moves[0].promotion == chess::PieceType::KNIGHT && under.moves[0].material == 3,
              "Underpromotion uses the actual piece, not a queen");
        const auto blackPromotion =
            t64::explainLine(t64::checkedBoard("7K/8/8/8/8/8/p7/7k b - - 0 1"), {"a2a1q"});
        check(!blackPromotion.moves[0].white && blackPromotion.moves[0].material == -9,
              "Black promotion keeps White-minus-Black material orientation");
        const auto castleFacts =
            t64::explainLine(t64::checkedBoard("k7/8/8/8/8/8/8/6KR w H - 0 1", true), {"g1h1"});
        check(castleFacts.moves[0].castle && castleFacts.moves[0].captured == chess::PieceType::NONE &&
                  castleFacts.moves[0].material == 5 && castleFacts.moves[0].san == "O-O",
              "Stationary Chess960 king castling is not a rook capture");
        const auto mateFacts = t64::explainLine(initial, {"f2f3", "e7e5", "g2g4", "d8h4"});
        check(mateFacts.moves.back().mate && mateFacts.moves.back().check &&
                  !mateFacts.moves.back().stalemate && mateFacts.moves.back().material == 0,
              "Checkmate is a board fact, independent from material balance");
        const auto pat = t64::explainLine(t64::checkedBoard("7k/5K2/8/6Q1/8/8/8/8 w - - 0 1"), {"g5g6"});
        check(pat.moves.back().stalemate && !pat.moves.back().check && !pat.moves.back().mate,
              "Stalemate is distinguished from checkmate");
        rejects([&] { t64::explainLine(initial, {"e2e4", "e7e4"}); });
        rejects([&] { t64::explainLine(initial, {"0000"}); });
        rejects([&] { t64::explainLine(initial, {"f2f3", "e7e5", "g2g4", "d8h4", "a2a3"}); });
        rejects([&] { t64::explainLine(initial, std::vector<std::string>(129, "g1f3")); });
        check(t64::explainLine(initial, {}).moves.empty(), "Empty line contains no manufactured explanation");
        chess::Board board;
        check(t64::perft(board, 4) == 197281, "Startpos perft 4");
        board = t64::checkedBoard("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
        check(t64::perft(board, 3) == 97862, "Kiwipete perft 3");
        board = t64::checkedBoard("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1");
        check(t64::perft(board, 4) == 43238, "Endgame perft 4");
        t64::Game g;
        int a = g.play(0, "e2e4");
        int b = g.play(a, "e7e5");
        int c = g.play(a, "c7c5");
        check(g.nodes[a].children.size() == 2, "Variation created");
        check(g.play(a, "c7c5") == c, "Variation deduplicated");
        g.promote(c);
        check(g.mainline().back() == c, "Promote variation");
        g.removeVariation(b);
        check(g.nodes[a].children.size() == 1, "Delete branch");
        rejects([&] { g.play(0, "e2e5"); });
        const std::string text = R"([Event "Test \"quoted\""]
[Result "*"]
{Root comment} 1.e4! {centre} (1.d4 d5 (1...Nf6) 2.c4) e5 2.Nf3 (2.Bc4 $5) Nc6 *

[Event "Second"]
1. d4 d5 1/2-1/2)";
        auto games = t64::parsePgn(text);
        check(games.size() == 2, "Multiple PGN games");
        auto again = t64::parsePgn(games[0].pgn());
        check(again[0].pgn() == games[0].pgn(),
              "PGN round trip including nested branches, comments, NAG, tags");
        check(again[0].nodes[0].comment == "Root comment", "Root comment");
        check(again[0].nodes[1].nags[0] == 1, "Symbol annotation");
        rejects([] { t64::parsePgn("1. e4 (1. d4"); });
        rejects([] { t64::parsePgn("1. e4 {unclosed"); });
        rejects([] { t64::parsePgn("1. e5 *"); });
        // Real CC0 Lichess January 2013 record, https://lichess.org/9opx3qh7.
        auto historical =
            t64::parsePgn("1. d4 e5 2. dxe5 d6 3. exd6 Bxd6 4. Nf3 Nf6 5. Nc3 O-O 6. a3 Nc6 7. e3 a6 "
                          "8. Be2 h6 9. O-O Ne5 10. Bd2 Nxf3+ 11. Bxf3 Be5 12. Rc1 c6 13. Qe2 Qd6 "
                          "14. Rfd1 Bxh2+ 15. Kh1 Be5 16. e4 Bxc3 17. Bxc3 Qe6 18. Rd3 Bd7 19. Rcd1 Rad8 "
                          "20. Bxf6 gxf6 21. Rd6 Qe7 22. Rd1d2 *")
                .at(0);
        check(historical.nodes.back().uci == "d1d2" && historical.nodes.back().san == "R1d2",
              "Historical full-origin SAN is normalized to canonical SAN");
        const auto parent = historical.nodes.back().parent;
        const auto unchanged = historical.pgn();
        for (const auto &bad : {"Rd2", "Rdd2", "Rd3d2", "Rd1xd2", "Rd1-d2", "Rdd1d2"})
            rejects([&] { historical.playSan(parent, bad); });
        check(historical.pgn() == unchanged, "Rejected ambiguous/invalid SAN never changes the study");
        check(t64::parsePgn("1.Ng1f3 d5 2.Nf3g5 *")[0].nodes.back().uci == "f3g5",
              "Redundant origin works for legal non-capturing piece moves");
        auto capture = t64::parsePgn("1.e4 d5 2.exd5 Qd8xd5 *").at(0);
        check(capture.nodes.back().san == "Qxd5", "Redundant capture origin is normalized");
        rejects([] { t64::parsePgn("1.e4 d5 2.exd5 Qd8d5 *"); });
        rejects([] { t64::parsePgn("1.Nb1f3 *"); });
        rejects([] { t64::parsePgn("[Variant \"Atomic\"] 1.e4 *"); });
        rejects([] { t64::checkedBoard("8/8/8/8/8/8/8/8 w - - 0 1"); });
        rejects([] { t64::checkedBoard("8/8/8/8/8/8/4k3/4K3 w - - 0 1"); });
        rejects([] { t64::checkedBoard("4k3/8/8/8/8/8/8/4K3 w K - 0 1"); });
        rejects([] { t64::checkedBoard("4k3/8/8/8/8/8/8/4K3 w - e3 0 1"); });
        t64::Game promo("7k/P7/8/8/8/8/8/7K w - - 0 1");
        auto n = promo.play(0, "a7a8n");
        check(promo.nodes[n].san == "a8=N", "Underpromotion");
        t64::Game castle("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
        n = castle.play(0, "e1g1");
        check(castle.nodes[n].san == "O-O", "Kingside castling UCI");
        n = castle.play(0, "e1c1");
        check(castle.nodes[n].san == "O-O-O", "Queenside castling UCI");
        auto ep = t64::parsePgn("1.e4 a6 2.e5 d5 3.exd6 *");
        auto epBoard = ep[0].boardAt(5);
        check(epBoard.at(chess::Square("d6")) == chess::Piece::WHITEPAWN &&
                  epBoard.at(chess::Square("d5")) == chess::Piece::NONE,
              "En passant");
        t64::Game repeat;
        n = 0;
        for (int i = 0; i < 2; ++i)
            for (const auto &move : {"g1f3", "g8f6", "f3g1", "f6g8"})
                n = repeat.play(n, move);
        check(repeat.boardAt(n).isGameOver().first == chess::GameResultReason::THREEFOLD_REPETITION,
              "Repetition history retained");
        auto mate = t64::parsePgn("1.f3 e5 2.g4 Qh4# 0-1");
        check(mate[0].boardAt(4).isGameOver().first == chess::GameResultReason::CHECKMATE,
              "Checkmate detected");
        std::set<std::string> starts;
        for (int i = 0; i < 960; ++i) {
            const auto fen = t64::chess960Fen(i);
            starts.insert(fen);
            t64::Game frc(fen, true);
            auto b960 = frc.boardAt(0);
            check(t64::perft(b960, 1) >= 18, "Chess960 legal initial moves");
            check(t64::parsePgn(frc.pgn()).at(0).chess960, "Chess960 PGN variant preserved");
        }
        check(starts.size() == 960, "960 distinct starts");
        check(t64::chess960Fen(518).starts_with("rnbqkbnr/"), "Scharnagl 518 is classical");
        t64::Game stationary("k7/8/8/8/8/8/8/6KR w H - 0 1", true);
        int castled = stationary.play(0, "g1h1");
        auto cb = stationary.boardAt(castled);
        check(cb.at(chess::Square("g1")) == chess::Piece::WHITEKING &&
                  cb.at(chess::Square("f1")) == chess::Piece::WHITEROOK,
              "Chess960 stationary king castling");
        check(stationary.nodes[castled].san == "O-O", "960 castle SAN");
        check(t64::parsePgn(stationary.pgn()).at(0).pgn() == stationary.pgn(), "960 castling PGN round trip");
        rejects([] { t64::Game bad("k7/8/8/8/8/8/8/1K4RR w HG - 0 1", true); });
        rejects([] { t64::Game bad("rk6/P2rp2p/pR1Q4/3p4/8/1N1P2R1/pqp2bPP/7K b - - 0 24"); }); // trois échecs à la fois
        check(t64::checkedBoard("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNKBBRQN w KQkq\r\t- 0 1", true).getCastleString() == "FAha",
              "A FEN pasted with a line break keeps its castling rights");
        auto epds = t64::parseEpd("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - id \"Start; "
                                  "position\"; bm e4 d4; hmvc 0; fmvn 1;\n");
        check(epds.size() == 1 && epds[0].tags.at("EPD_id") == "\"Start; position\"", "EPD quoted semicolon");
        check(t64::parseEpd(t64::exportEpd(epds[0]))[0].tags.at("EPD_bm") == "e4 d4",
              "EPD operation round trip");
        rejects([] { t64::parseEpd("8/8/8/8/8/8/8/K6k w - - bm e4;"); });
        rejects([] { t64::parseEpd("8/8/8/8/8/8/8/K6k w - - bad]key 1;"); });
        auto left = t64::parsePgn("1.e4 {center} e5 *").at(0),
             right = t64::parsePgn("1.e4 {idea} c5 (1...e5 2.Nf3) *").at(0);
        left.merge(right);
        auto merged = t64::parsePgn(left.pgn()).at(0);
        check(merged.nodes[1].children.size() == 2 && merged.nodes[1].comment == "center\nidea",
              "Merge combines branches and comments");
        auto once = left.pgn();
        left.merge(right);
        check(left.pgn() == once, "Merge is idempotent");
        rejects([&] { left.merge(stationary); });
        for (const auto &bad :
             std::vector<std::string>{"[", "{", "( 1. e4 )", "1. e4 $999 *", "1. e4 [Bad", "1. e4 )"})
            rejects([&] { t64::parsePgn(bad); });
        {
            // Les rois posés au centre d'un échiquier électronique, après la partie.
            const auto finished = t64::parsePgn("1. e4 {[%clk 1:00]} e5 2. Kd4 {[%clk 0:59]} Ke5 1-0").at(0);
            check(finished.mainline().size() == 3 && finished.tags.at("Result") == "1-0"
                      && finished.nodes[2].comment.empty(),
                  "Kings set in the centre after the game are not moves");
            rejects([] { t64::parsePgn("1. e4 e5 2. Kd4 Nf6 1-0"); });
            rejects([] { t64::parsePgn("1. e4 e5 (1... Kd4) 2. Nf3 1-0"); });
            // Chess960, sous les noms que lui donnent les organisateurs.
            const std::string start = "[FEN \"nnbrkqrb/pppppppp/8/8/8/8/PPPPPPPP/NNBRKQRB w KQkq - 0 1\"]\n\n1. g3 *";
            for (const char *name : {"fischerandom", "Fischer Random", "chess960", "From Position"})
                check(t64::parsePgn("[Variant \"" + std::string(name) + "\"]\n" + start).at(0).chess960,
                      "Chess960 is recognised under every usual name");
            rejects([&] { t64::parsePgn("[Variant \"Crazyhouse\"]\n" + start); });
            check(!t64::parsePgn("1. e4 *").at(0).tags.contains("Variant"), "No variant tag is invented");
        }
        {
            // Exercices de vision : pièces sans défense, en prise, défenseurs, coups d'approche.
            const chess::Board board("4k3/8/2n5/3p4/4P3/8/1B4P1/4K1NR w - - 0 1");
            const auto named = [](std::initializer_list<const char *> names) {
                std::vector<int> squares;
                for (const auto *name : names)
                    squares.push_back(chess::Square(std::string_view(name)).index());
                std::sort(squares.begin(), squares.end());
                return squares;
            };
            check(t64::undefendedPieces(board, chess::Color::WHITE) == named({"b2", "g2", "e4", "h1"}),
                  "Undefended pieces are found, king excluded");
            check(t64::guards(board, chess::Color::WHITE, chess::Square(std::string_view("g1")).index()) == named({"h1"}),
                  "Defenders of a square are found");
            std::mt19937 random(64);
            int built = 0;
            for (const std::string target : {"6k1/5ppp/8/8/8/8/5PPP/R5K1 b - - 0 1", "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4",
                                             "8/8/8/3k4/8/3K4/4P3/8 w - - 0 1"})
                for (const int plies : {2, 4, 6}) {
                    const auto approach = t64::approachTo(target, plies, random);
                    if (approach.moves.empty())
                        continue;
                    t64::Game walk(approach.fen);
                    int at = 0;
                    for (const auto &move : approach.moves)
                        at = walk.play(at, move);
                    const auto end = walk.nodes[size_t(at)].fen;
                    check(int(approach.moves.size()) == plies && end.substr(0, end.find(' ', end.find(' ') + 1)) == target.substr(0, target.find(' ', target.find(' ') + 1)),
                          "The written moves lead to the puzzle");
                    ++built;
                }
            check(built >= 7, "Most positions have an approach");
            {
                // Chaque problème livré tient son énoncé ; les études n'ont pas de nombre de coups.
                std::ifstream problems(T64_SOURCE "/assets/content/compositions.tsv");
                int solved = 0;
                for (std::string row; std::getline(problems, row);) {
                    const auto first = row.find('\t'), second = row.find('\t', first + 1);
                    t64::Stipulation kind;
                    int moves = 0;
                    const auto wanted = row.substr(0, first), position = row.substr(first + 1, second - first - 1);
                    if (!t64::readStipulation(wanted, kind, moves)) {
                        check(wanted == "+" || wanted == "=", ("A stipulation is readable: " + row).c_str());
                        continue;
                    }
                    const chess::Board board(position);
                    if (kind == t64::Stipulation::Help)
                        check(!t64::helpLines(board, moves, 1).empty(), ("A helpmate is solvable: " + row).c_str());
                    else
                        check(t64::keyMoves(board, kind, moves, 2).size() == 1, ("A problem has a single key: " + row).c_str());
                    ++solved;
                }
                check(solved >= 50, "The composition collection is read");
                chess::Board anderson("kbK5/pp6/1P6/8/8/8/R7/8 w - - 0 1");
                const auto waste = chess::uci::uciToMove(anderson, "a2a1");
                anderson.makeMove(waste);
                check(t64::bestDefence(anderson, t64::Stipulation::Direct, 1).refutes, "A wrong first move is refuted");
            }
            const std::vector<t64::NodeScore> scores{{true, 0}, {true, 500}, {true, 100}, {false, 0, -3}, {true, 0}};
            check(t64::worstLosing({{true, 0}, {true, -400}, {true, -200}, {}}, 0).first == 1 && t64::worstLosing({{true, 50}, {}}, 0).first == -1,
                  "The worst lost position, never an unknown one");
            check(t64::lastWinning(scores, 0).first == 1 && t64::lastWinning(scores, 1) == std::pair<int, double>{3, 100} &&
                      t64::lastWinning({{true, 0}}, 0).first == -1,
                  "The last winning position of each side is found");
        }
        std::istringstream stream(text);
        std::vector<t64::Game> streamed;
        t64::readPgn(stream, [&](t64::Game &&game) { streamed.push_back(std::move(game)); });
        check(streamed.size() == 2 && streamed[0].pgn() == games[0].pgn(),
              "Streaming PGN preserves nested variations and headers");
        std::istringstream comments("[Event \"Quoted * name\"]\n{a * comment} 1.e4 (1.d4 {1-0} d5) e5 "
                                    "*\n[Event \"Next\"]\n1.d4 d5 *");
        int count = 0;
        t64::readPgn(comments, [&](t64::Game &&) { ++count; });
        check(count == 2, "PGN stream ignores result tokens inside comments");
        // Every reported byte boundary can be used to seek and parse the exact remainder.
        for (const auto &pgn : {text, std::string("1.e4 *\r\n\r\n[Event \"Été\"]\r\n1.d4 *"),
                                std::string("1.e4\n[Event \"No result\"]\n1.c4 e5 *\n\n")}) {
            std::istringstream input(pgn);
            std::vector<std::string> records;
            std::vector<uint64_t> offsets;
            t64::readPgnRecords(input, [&](t64::Game &&game, uint64_t offset) {
                records.push_back(game.pgn());
                offsets.push_back(offset);
            });
            for (size_t i = 0; i < offsets.size(); ++i) {
                std::istringstream resumed(pgn);
                resumed.seekg(offsets[i]);
                std::vector<std::string> remainder;
                t64::readPgn(resumed, [&](t64::Game &&game) { remainder.push_back(game.pgn()); });
                check(remainder == std::vector<std::string>(records.begin() + i + 1, records.end()),
                      "Record offsets preserve remaining games, UTF-8, CRLF and missing results");
            }
        }
        // Parallel parsing must keep order/offsets and execute consumers on the calling thread.
        const auto caller = std::this_thread::get_id();
        for (int workers : {1, 2, 4, 8}) {
            std::string corpus;
            for (int i = 0; i < 67; ++i)
                corpus += "[Event \"Partie " + std::to_string(i) + "\"]\r\n" + text;
            std::vector<std::pair<std::string, uint64_t>> expected, parallel;
            std::istringstream serial(corpus), input(corpus);
            t64::readPgnRecords(serial,
                                [&](t64::Game &&g, uint64_t n) { expected.emplace_back(g.pgn(), n); });
            t64::readPgnParallel(input, workers, [&](t64::Game &&g, uint64_t n) {
                check(std::this_thread::get_id() == caller, "Consumers run on caller thread");
                parallel.emplace_back(g.pgn(), n);
            });
            check(parallel == expected, "Parallel PGN is byte-boundary and order equivalent");
            int consumed = 0;
            std::istringstream canceled(corpus);
            rejects([&] {
                t64::readPgnParallel(canceled, workers, [&](t64::Game &&, uint64_t) {
                    if (++consumed == 3)
                        throw std::runtime_error("stop");
                });
            });
            check(consumed == 3, "Cancellation never consumes a later parsed record");
            std::istringstream invalid("1.e4 *\n1.e5 *\n1.d4 *");
            rejects([&] { t64::readPgnParallel(invalid, workers, [](t64::Game &&, uint64_t) {}); });
        }
        std::istringstream invalidWorkers("1.e4 *");
        rejects([&] { t64::readPgnParallel(invalidWorkers, 9, [](t64::Game &&, uint64_t) {}); });
        {
            // Reference keys from the Polyglot book format specification.
            const std::pair<const char *, std::uint64_t> keys[] = {
                {"", 0x463b96181691fc9cULL},
                {"e2e4", 0x823c9b50fd114196ULL},
                {"e2e4 d7d5", 0x0756b94461c50fb0ULL},
                {"e2e4 d7d5 e4e5", 0x662fafb965db29d4ULL},
                {"e2e4 d7d5 e4e5 f7f5", 0x22a48b5a8e47ff78ULL},
                {"e2e4 d7d5 e4e5 f7f5 e1e2", 0x652a607ca3f242c1ULL},
                {"e2e4 d7d5 e4e5 f7f5 e1e2 e8f7", 0x00fdd303c946bdd9ULL},
                {"a2a4 b7b5 h2h4 b5b4 c2c4", 0x3c8123ea7b067637ULL},
                {"a2a4 b7b5 h2h4 b5b4 c2c4 b4c3 a1a3", 0x5c3f9b829b279560ULL}};
            for (const auto &[line, key] : keys) {
                chess::Board board;
                std::istringstream moves(line);
                for (std::string uci; moves >> uci;)
                    board.makeMove(chess::uci::uciToMove(board, uci));
                check(board.hash() == key, "Board hash matches the Polyglot reference key");
            }
            auto entry = [](std::ofstream &out, std::uint64_t key, int from, int to, int promotion,
                            int weight) {
                const std::uint64_t move = to | from << 6 | promotion << 12;
                const std::uint64_t parts[] = {key, move << 48 | std::uint64_t(weight) << 32};
                for (auto part : parts)
                    for (int shift = 56; shift >= 0; shift -= 8)
                        out.put(char(part >> shift & 0xff));
            };
            const std::string path = "polyglot-test.bin";
            chess::Board castle("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1"),
                promote("8/P6k/8/8/8/8/8/K7 w - - 0 1");
            const chess::Board start;
            std::vector<std::tuple<std::uint64_t, int, int, int, int>> rows = {
                {start.hash(), 12, 28, 0, 5}, {start.hash(), 11, 27, 0, 9},   {start.hash(), 12, 36, 0, 50},
                {castle.hash(), 4, 7, 0, 1},  {promote.hash(), 48, 56, 4, 3}, {promote.hash(), 48, 56, 1, 2}};
            std::sort(rows.begin(), rows.end(),
                      [](auto &a, auto &b) { return std::get<0>(a) < std::get<0>(b); });
            {
                std::ofstream out(path, std::ios::binary);
                for (auto [key, from, to, promotion, weight] : rows)
                    entry(out, key, from, to, promotion, weight);
            }
            t64::PolyglotBook book;
            check(book.open(path), "Polyglot book opens");
            const auto opening = book.moves(start);
            check(opening.size() == 2 && chess::uci::moveToUci(opening[0].move) == "d2d4" &&
                      opening[0].weight == 9 && chess::uci::moveToUci(opening[1].move) == "e2e4",
                  "Book moves are legal only and sorted by weight");
            const auto castling = book.moves(castle);
            check(castling.size() == 1 && castling[0].move.typeOf() == chess::Move::CASTLING &&
                      chess::uci::moveToUci(castling[0].move) == "e1g1",
                  "Polyglot king-takes-rook becomes castling");
            const auto promotions = book.moves(promote);
            check(promotions.size() == 2 && chess::uci::moveToUci(promotions[0].move) == "a7a8q" &&
                      chess::uci::moveToUci(promotions[1].move) == "a7a8n",
                  "Polyglot promotions keep their piece");
            check(book.moves(chess::Board("8/8/8/8/8/8/8/K6k w - - 0 1")).empty(),
                  "Unknown position has no book move");
            {
                std::ofstream bad("polyglot-bad.bin", std::ios::binary);
                bad << "short";
            }
            check(!book.open("polyglot-bad.bin") && !book.isOpen() && !book.open("missing.bin"),
                  "Invalid book files are rejected");
            std::remove(path.c_str());
            std::remove("polyglot-bad.bin");
            {
                // Un livre Arena : 1.e4 e5 2.Cf3 et 1.Cf3 e5 2.e4, deux chemins vers la même
                // position ; un coup impossible et un lien en boucle ne doivent rien casser.
                const auto word = [](std::string &out, std::uint32_t v) {
                    for (int i = 0; i < 4; ++i)
                        out += char(v >> 8 * i);
                };
                std::string bytes = "\x03" "ABK";
                bytes.resize(900 * 28);
                const auto node = [&](int from, int to, int priority, int games, std::uint32_t child, std::uint32_t next) {
                    bytes += char(from);
                    bytes += char(to);
                    bytes += '\0';
                    bytes += char(priority);
                    word(bytes, std::uint32_t(games));
                    for (int i = 0; i < 3; ++i)
                        word(bytes, 0);
                    word(bytes, child);
                    word(bytes, next);
                };
                node(12, 28, 9, 100, 903, 901);       // 900 : e4
                node(6, 21, 9, 40, 906, 902);         // 901 : Cf3
                node(0, 63, 9, 7, 900, 0xFFFFFFFFu);  // 902 : impossible
                node(52, 36, 9, 60, 904, 0xFFFFFFFFu); // 903 : e4 e5
                node(6, 21, 9, 50, 905, 0xFFFFFFFFu); // 904 : e4 e5 Cf3
                node(57, 42, 9, 30, 900, 0xFFFFFFFFu); // 905 : …Cc6, et retour au début
                node(52, 36, 9, 20, 907, 0xFFFFFFFFu); // 906 : Cf3 e5
                node(12, 28, 9, 10, 908, 0xFFFFFFFFu); // 907 : Cf3 e5 e4
                node(57, 42, 9, 5, 0xFFFFFFFFu, 0xFFFFFFFFu); // 908 : …Cc6 encore
                {
                    std::ofstream(std::string("essai.ABK"), std::ios::binary) << bytes;
                }
                t64::OpeningBook arena;
                check(arena.open("essai.ABK"), "An Arena book opens");
                const auto first = arena.moves(chess::Board());
                check(first.size() == 2 && chess::uci::moveToUci(first[0].move) == "e2e4" && first[0].weight == 100,
                      "Arena moves come sorted, impossible ones dropped");
                chess::Board both;
                for (const char *uci : {"g1f3", "e7e5", "e2e4"})
                    both.makeMove(chess::uci::uciToMove(both, uci));
                const auto merged = arena.moves(both);
                check(merged.size() == 1 && merged[0].weight == 35, "Transpositions add up in an Arena book");
                std::remove("essai.ABK");
                std::ofstream("vide.abk", std::ios::binary) << "rien";
                check(!arena.open("vide.abk") && !arena.isOpen(), "A damaged Arena book is refused");
                std::remove("vide.abk");

                // Un livre Shredder. Les deux mots du départ viennent d'un vrai livre.
                const auto key = t64::ShredderBook::key(chess::Board());
                check(key.first == 0x7623eebcu && key.second == 0x5fd42fdau, "Shredder keys match the format");
                std::string book(257 * 1552, '\0');
                const auto set = [&](std::size_t at, std::uint32_t v) {
                    for (int i = 0; i < 4; ++i)
                        book[at + i] = char(v >> 8 * i);
                };
                const auto put = [&](std::size_t bucket, int slot, int from, int to, std::uint32_t games) {
                    const auto at = bucket * 1552 + slot * 48;
                    set(at, key.first);
                    set(at + 4, key.second);
                    set(at + 8, std::uint32_t(from + 1) | std::uint32_t(to + 1) << 7);
                    set(at + 32, games);
                    set(at + 36, 1);
                };
                const std::size_t bucket = key.first & 127;
                put(bucket, 0, 12, 28, 10);
                put(256, 5, 11, 27, 90); // dans le seau de débordement
                set(bucket * 1552 + 1536 + 8, 256 * 1552);
                {
                    std::ofstream("essai.bkt", std::ios::binary) << book;
                }
                t64::OpeningBook shredder;
                check(shredder.open("essai.bkt"), "A Shredder book opens");
                const auto moves = shredder.moves(chess::Board());
                check(moves.size() == 2 && chess::uci::moveToUci(moves[0].move) == "d2d4" && moves[0].weight == 91 &&
                          moves[1].weight == 11,
                      "Shredder moves follow the overflow buckets");
                std::remove("essai.bkt");
            }
            {
                // La ligue : chacun rencontre chacun une seule fois, et le classement monte
                // d'autant plus que la victoire surprend.
                std::vector<int> met(100);
                for (int round = 0; round < 9; ++round) {
                    std::vector<int> busy(10);
                    for (const auto &[white, black] : t64::leagueRound(10, round)) {
                        ++met[size_t(std::min(white, black) * 10 + std::max(white, black))];
                        ++busy[size_t(white)];
                        ++busy[size_t(black)];
                    }
                    check(std::count(busy.begin(), busy.end(), 1) == 10, "Everyone plays once per league round");
                }
                check(std::count(met.begin(), met.end(), 1) == 45 && std::count(met.begin(), met.end(), 0) == 55,
                      "Every league pair meets exactly once");
                // L'exemple de Glickman : 1500 ± 200 bat un 1400 ± 30.
                const auto after = t64::afterGame({1500, 200}, {1400, 30}, 1);
                check(std::abs(after.value - 1563.6) < 1 && std::abs(after.deviation - 175.2) < 1,
                      "Glicko update matches the published figures");
                double total = 0;
                for (int i = 0; i < 1000; ++i)
                    total += t64::simulatedScore({1600, 50}, {1500, 50}, (i + .5) / 1000);
                check(std::abs(total / 1000 - t64::expectedScore({1600, 50}, {1500, 50})) < .01,
                      "Simulated scores average the expected one");
            }
            {
                // Une vidéo : trois images dont deux identiques, un conteneur bien formé.
                std::vector<std::uint32_t> pixels(64 * 48, 0x336699);
                t64::VideoWriter video(64, 48, 30);
                video.addFrame(pixels.data());
                for (int i = 0; i < 20; ++i)
                    pixels[size_t(i * 64 + i)] = 0xFFFFFF;
                video.addFrame(pixels.data());
                video.hold(1);
                const auto bytes = video.finish();
                check(bytes.substr(4, 8) == "ftypisom" && bytes.find("avc1") != std::string::npos &&
                          bytes.find("moov") < bytes.find("mdat"),
                      "The MP4 file starts with its table of contents");
                // Un fond uni ne coûte presque rien : aucun bloc n'est écrit tel quel après le premier.
                check(bytes.size() < 8000, "Flat and still areas cost next to nothing");
            }
            // Un livre ChessBase d'une seule page. La signature du départ se vérifie à la main
            // sur la spécification : tour, pion, quatre vides, pion et tour adverses, a1 à a8…
            const auto signature = t64::ctgSignature(start);
            check(signature.size() == 22 && signature[0] == (22 | 0x40) && signature[1] == 0xb6 &&
                      signature[2] == 0x0f && signature[3] == 0x79 && signature[4] == 0x60 &&
                      signature[5] == 0xf3 && (signature.back() & 15) == 15,
                  "ChessBase positions are packed as specified");
            check(t64::ctgSignature(chess::Board("8/8/8/8/8/8/8/K6k w - - 0 1")) ==
                      t64::ctgSignature(chess::Board("8/8/8/8/8/8/8/k6K w - - 0 1")),
                  "A king on the queen side is mirrored");
            std::string page(4096, '\0');
            size_t used = 4;
            int positions = 0;
            const auto store = [&](const chess::Board &board, std::vector<std::array<int, 2>> moves, int games,
                                   int advice) {
                std::string bytes;
                for (const auto byte : t64::ctgSignature(board))
                    bytes += char(byte);
                bytes += char(moves.size() * 2 + 1);
                for (const auto &[code, note] : moves) {
                    bytes += char(code);
                    bytes += char(note);
                }
                std::string stats(33, '\0');
                stats[1] = char(games >> 8);
                stats[2] = char(games);
                stats[30] = char(advice);
                bytes += stats;
                page.replace(used, bytes.size(), bytes);
                used += bytes.size();
                ++positions;
            };
            const auto after = [&](const char *uci) {
                auto board = start;
                board.makeMove(chess::uci::uciToMove(board, uci));
                return board;
            };
            store(start, {{0x5f, 0}, {0xe6, 1}, {0xf3, 0}, {0xdb, 2}}, 450, 0);
            store(after("e2e4"), {{0x5f, 0}}, 100, 0);
            store(after("d2d4"), {}, 300, 0x80);
            store(after("g1f3"), {}, 50, 0x40);
            page[1] = char(positions);
            page[2] = char(used >> 8);
            page[3] = char(used);
            {
                std::ofstream("essai.ctg", std::ios::binary) << std::string(4096, '\0') + page;
                std::ofstream("essai.cto", std::ios::binary) << std::string(16 + 3 * 4, '\0');
                std::ofstream("essai.ctb", std::ios::binary) << std::string("\0\0\0\0\0\0\0\1\0\0\0\2", 12);
            }
            t64::OpeningBook chessBase;
            check(chessBase.open("essai.ctg"), "A ChessBase book opens with its two neighbours");
            const auto lines = chessBase.moves(start);
            check(lines.size() == 4 && chess::uci::moveToUci(lines[0].move) == "d2d4" && lines[0].weight == 300 &&
                      chess::uci::moveToUci(lines[1].move) == "e2e4" && lines[2].weight == 0 && lines[3].weight == 0,
                  "Its moves are read with their games; refused moves weigh nothing");
            const auto replies = chessBase.moves(after("e2e4"));
            check(replies.size() == 1 && chess::uci::moveToUci(replies[0].move) == "e7e5",
                  "Black's moves are flipped back");
            check(chessBase.moves(after("a2a3")).empty(), "An unknown position has no move");
            page[4] = char(31);
            chessBase = {};
            {
                std::ofstream("essai.ctg", std::ios::binary) << std::string(4096, '\0') + page.substr(0, 4000);
            }
            check(chessBase.open("essai.ctg") && chessBase.moves(start).empty(), "A truncated book is harmless");
            chessBase = {}; // Windows garde un fichier ouvert
            std::remove("essai.cto");
            check(!chessBase.open("essai.ctg"), "A book without its index is refused");
            std::remove("essai.ctg");
            std::remove("essai.ctb");
        }
        {
            // Les échiquiers électroniques. Chessnut : la position de départ de sa documentation.
            const chess::Board start, open("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1");
            const auto bytes = [](std::initializer_list<int> values) {
                std::string out;
                for (const int value : values)
                    out += char(value);
                return out;
            };
            t64::ElectronicBoardProtocol nut(t64::BoardKind::Chessnut);
            const auto packet = bytes({1, 0x24, 0x58, 0x23, 0x31, 0x85, 0x44, 0x44, 0x44, 0x44}) + std::string(16, '\0') +
                                bytes({0x77, 0x77, 0x77, 0x77, 0xa6, 0xc9, 0x9b, 0x6a, 0, 0, 0, 0});
            check(packet.size() == 38 && !nut.feed(packet.substr(0, 20)) && nut.feed(packet.substr(20)) &&
                      nut.placement() == t64::placementOf(start),
                  "Chessnut's documented starting position is read, in two pieces");
            check(!nut.feed(packet), "The same position is not news");
            check(nut.lights({36}) == bytes({10, 8, 0, 0, 0, 0, 8, 0, 0, 0}), "Its light on e4 is the documented one");
            t64::ElectronicBoardProtocol link(t64::BoardKind::Millennium);
            const auto text = "s" + t64::placementOf(start);
            unsigned char sum = 0;
            for (const char c : text)
                sum = static_cast<unsigned char>(sum ^ c);
            const std::string digits = "0123456789ABCDEF";
            const auto status = text + digits[sum >> 4] + digits[sum & 15];
            auto damaged = status;
            damaged[9] = 'q';
            check(!link.feed(damaged) && link.feed("bruit" + status) && link.placement() == t64::placementOf(start),
                  "ChessLink frames are checked before they are believed");
            const auto lit = link.lights({0});
            check(lit.size() == 1 + 2 + 162 + 2 && (lit[3] & 0x7f) == 'F' && (lit[5] & 0x7f) == 'F' && (lit[7] & 0x7f) == '0' &&
                      (link.lights({})[0] & 0x7f) == 'X',
                  "Its four corner lights surround a square");
            auto played = t64::moveTo(open, t64::placementOf(chess::Board("r3k2r/8/8/8/8/8/8/R4RK1 b kq - 1 1")));
            check(played && played->typeOf() == chess::Move::CASTLING, "Castling is recognised once both pieces have moved");
            check(!t64::moveTo(open, t64::placementOf(open)), "An unchanged board is not a move");
            played = t64::moveTo(start, t64::placementOf(chess::Board("rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1"), true), true);
            check(played && chess::uci::moveToUci(*played) == "e2e4", "A turned board gives the same moves");
        }
        {
            const std::string a = "r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq - 2 3";
            const std::string sameP = "rnbqkb1r/pppp1ppp/5n2/4p3/4P3/2N5/PPPP1PPP/R1BQKBNR w KQkq - 2 3";
            const std::string otherP = "rnbqkbnr/pppp1ppp/8/4p3/3PP3/8/PPP2PPP/RNBQKBNR b KQkq d3 0 2";
            const std::string swapped = "rnbqkbnr/pppp1ppp/8/4P3/4p3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 1";
            check(t64::pawnKey(a) == t64::pawnKey(sameP) && t64::pawnKey(a) != t64::pawnKey(otherP) &&
                      t64::pawnKey(a) != t64::pawnKey(swapped) &&
                      t64::positionHash(a) != t64::positionHash(sameP),
                  "Pawn key ignores pieces but not pawn squares or colours");
            check(t64::positionHash(a) == chess::Board(a).hash() &&
                      t64::positionHash("r1bqkbnr/pppp1ppp/2n5/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R w KQkq -") ==
                          chess::Board(a).hash(),
                  "Position hash accepts four- or six-field FEN");
        }
        {
            // Le caractère de l'adversaire départage des coups voisins.
            const auto bonus = [](const char *fen, const char *uci, t64::PlayStyle style) {
                const chess::Board board(fen);
                return t64::styleBonus(board, chess::uci::uciToMove(board, uci), style);
            };
            using t64::PlayStyle;
            const auto open = "r1bq1rk1/ppp2ppp/2np1n2/2b1p3/2B1P3/2NP1N2/PPP2PPP/R1BQ1RK1 w - - 0 7";
            check(bonus(open, "c4f7", PlayStyle::Attacker) > bonus(open, "c4b3", PlayStyle::Attacker) + 4,
                  "The attacker likes a sacrifice near the king");
            const auto trade = "3qk3/ppp2ppp/8/8/8/8/PPP2PPP/3QK3 w - - 0 1";
            check(bonus(trade, "d1d8", PlayStyle::Defender) > bonus(trade, "d1g4", PlayStyle::Defender) &&
                      bonus(trade, "d1d8", PlayStyle::Attacker) < bonus(trade, "d1d8", PlayStyle::Defender),
                  "The defender trades queens, the attacker keeps them");
            // Prendre le cavalier e5 perd la dame : le mat de Legal est un appât.
            const auto legal = "rn1qkbnr/ppp2p1p/3p2p1/4p3/2B1P1b1/2N2N2/PPPP1PPP/R1BQK2R w KQkq - 0 5";
            check(bonus(legal, "f3e5", PlayStyle::Trapper) >= 4 && bonus(legal, "h2h3", PlayStyle::Trapper) < 4,
                  "The trapper sees the bait of Legal's mate");
            check(bonus(open, "c4f7", PlayStyle::None) == 0, "Without a style nothing changes");
        }
        {
            // Précision : une position nulle vaut la moitié des chances de gain, et
            // l'avantage les fait croître sans jamais atteindre les bornes.
            check(std::abs(t64::winPercent(0) - 50) < 1e-9, "An equal position is half the winning chances");
            check(t64::winPercent(300) > 75 && t64::winPercent(300) < 100 &&
                      std::abs(t64::winPercent(-300) + t64::winPercent(300) - 100) < 1e-9,
                  "Winning chances grow with the advantage and stay symmetric");
            check(t64::moveAccuracy(50, 50) == 100 && t64::moveAccuracy(40, 60) == 100,
                  "Keeping or improving the position is not punished");
            check(t64::moveAccuracy(50, 20) < 40 && t64::moveAccuracy(50, 47) > 85 &&
                      t64::moveAccuracy(50, 20) < t64::moveAccuracy(50, 40),
                  "The mark falls as the lost chances grow");
            // Même perte en centipions, deux situations : elle compte dans une position
            // égale, presque pas quand la partie est déjà gagnée. C'est tout l'intérêt
            // de passer par les chances de gain plutôt que par les centipions.
            const double tight = t64::moveAccuracy(t64::winPercent(0), t64::winPercent(-100));
            const double won = t64::moveAccuracy(t64::winPercent(900), t64::winPercent(800));
            check(tight < won - 20, "The same centipawn loss costs more in a close position");
            check(t64::aggregateAccuracy({}) < 0, "An unmeasurable set is not a zero");
            check(std::abs(t64::aggregateAccuracy({100, 100, 100}) - 100) < 1e-9,
                  "A flawless set is a hundred");
            // La moyenne harmonique fait peser la gaffe : la note reste sous la moyenne
            // arithmétique, qui vaudrait 92,5 ici.
            const double blundered = t64::aggregateAccuracy({100, 100, 100, 70});
            check(blundered < 92 && blundered > 60, "One blunder weighs on an otherwise clean set");
            // Les clés stratégiques, constatées sur des positions types.
            {
                const auto themes = [](const char *fen) { return t64::positionThemes(chess::Board(fen)); };
                // Pion isolé en d4, contre une structure noire e6 sans pion d.
                check(themes("r1bq1rk1/pp2bppp/2n1pn2/8/3P4/2NB1N2/PP3PPP/R1BQ1RK1 w - - 0 10") &
                          t64::IsolatedQueenPawn,
                      "An isolated d4 pawn is an isolated queen's pawn");
                // Pions pendants c5-d5 chez les Noirs.
                check(themes("r2q1rk1/p3bppp/2n2n2/2pp4/8/1P2PN2/PB2BPPP/R2Q1RK1 w - - 0 12") &
                          t64::HangingPawns,
                      "Side-by-side c and d pawns without b or e pawns are hanging pawns");
                // Carlsbad : d4 sans c pour les Blancs, c6-d5 sans e pour les Noirs.
                check(themes("r1bq1rk1/pp2bppp/2pn1n2/3p4/3P4/2NBPN2/PP3PPP/R2Q1RK1 w - - 0 10") &
                          t64::Carlsbad,
                      "The exchange Queen's Gambit structure is Carlsbad");
                // Fous de couleurs opposées, et un pion passé noir en a3 (sixième rangée pour lui).
                const auto ending = themes("8/5k2/3b4/8/8/p7/5PK1/5B2 w - - 0 50");
                check((ending & t64::OppositeBishops) && (ending & t64::AdvancedPassedPawn) &&
                          !(ending & t64::BishopPair),
                      "Opposite bishops and an advanced passed pawn are seen from either side");
                check(themes("r1b1k2r/pp1n1ppp/2p1pn2/8/2BP4/2N2N2/PP3PPP/R1B2RK1 w kq - 0 10") &
                          t64::QueenlessMiddlegame,
                      "Queens off with the pieces still on is a queenless middlegame");
                check(themes(chess::constants::STARTPOS) == 0, "The starting position has no strategic key");
            }
            // CQL : un sous-ensemble lu, le reste refusé avec un message.
            {
                const auto cql = [](const char *query, const char *fen) {
                    return t64::cql::Query(query).matches(chess::Board(fen));
                };
                const char *backRank = "R5k1/5ppp/8/8/8/8/8/6K1 b - - 1 1"; // Ra8 mat
                check(cql("Ra8 kg8 mate", backRank) && cql("cql() Ra-h8 btm check", backRank) &&
                          !cql("stalemate", backRank) && !cql("wtm", backRank),
                      "CQL designators and facts describe a back-rank mate");
                check(cql("xray (R r k)", "4k3/8/4r3/8/8/8/8/4R1K1 b - - 0 1") && !cql("xray (R r k)", "4k3/4p3/4r3/8/8/8/8/4R1K1 b - - 0 1") &&
                          cql("tot=0 while (tot < 5) { tot += 1 } tot == 5", backRank) && cql("tot=0 loop { tot < 7 tot += 2 } tot == 8", backRank),
                      "CQL aligns pieces and loops");
                check(cql("function Hits(x y) { x attacks y } Hits(R k)", backRank) && !cql("function Hits(x y) { x attacks y } Hits(k R)", backRank) &&
                          cql("sidetomove == \"black\"", backRank) && !cql("while (true) { true } false", backRank),
                      "CQL functions are expanded, an endless loop stops");
                {
                    const auto walk = t64::parsePgn("1. e4 e5 2. Qh5 Nc6 3. Qxf7+ Kxf7 4. Bc4+ d5 5. Bxd5+ *").front();
                    const auto found = [&](const char *query) { return t64::cql::Query(query).matches(walk); };
                    check(found("persistent seen = 0 { if check then { seen += 1 } } seen == 3") && !found("persistent seen = 0 { if check then { seen += 1 } } seen == 4"),
                          "A persistent variable counts through the game");
                    check(found("check here=currentposition parent:{ wtm Q } parent < here") && found("echo (x y) { y:check x:initial }") && !found("initial parent:check"),
                          "CQL asks about other positions");
                }
                check(cql("not Q not q", backRank) && cql("[Qq] or R", backRank) &&
                          !cql("{ Q or q } R", backRank),
                      "CQL groups, alternatives and negation combine");
                check(cql("R attacks k", backRank) && !cql("k attacks R", backRank) &&
                          cql("_e4 [e-h1-2]", backRank) && !cql("[a-d1-4]", backRank),
                      "CQL attacks, empty squares and square ranges");
                check(cql("move legal from P to e4", chess::constants::STARTPOS) &&
                          !cql("move legal to e5", chess::constants::STARTPOS) && !cql("move to e4", chess::constants::STARTPOS),
                      "CQL looks at the moves a position allows");
                check(cql("bb5", "rnbqk1nr/pppp1ppp/8/1b2p3/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 3") &&
                          cql("b5", "rnbqk1nr/pppp1ppp/8/1b2p3/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 3") &&
                          !cql("b5", chess::constants::STARTPOS),
                      "A file letter before a rank is a square, before a square a black piece");
                // Une partie entière : le mat du berger, coup après coup.
                const auto scholar = t64::parsePgn("[White \"Anand\"]\n[Black \"B\"]\n[Result \"1-0\"]\n[WhiteElo "
                                                   "\"2700\"]\n\n1.e4 e5 2.Bc4 Nc6 3.Qh5 Nf6 4.Qxf7# 1-0\n")
                                         .front();
                const auto game = [&](const char *query) { return t64::cql::Query(query).matches(scholar); };
                check(game("#a == 15") && !game("#a < 15"), "CQL counts the pieces of a set");
                check(game("move from Q to f7 capture p") && !game("move from Q to f7 capture n"),
                      "CQL describes the next move and what it takes");
                check(game("move previous from Q to f7 mate") && !game("move previous from K"), "CQL reads the move just played");
                check(game("line --> Bc4 --> . --> Qh5") && !game("line --> Qh5 --> Qh5 --> Qh5"), "CQL follows a line of positions");
                check(game("path B--c4 n-- Q--h5 . -- Q[x]f7(mate)") && !game("path B--c4 Q--h5"),
                      "CQL follows a path of moves");
                check(game("path --* Q[x]f7 mate") && game("initial path --{7} mate") && !game("initial path --{6} mate") &&
                          game("path (P-- p--) (--c4)") && !game("path ([x])+ --"),
                      "CQL repeats the steps of a path");
                check(game("path e2--e4 e7--e5 {#a == 16}") && !game("path e2--e4 e7--e5 {#a == 15}"),
                      "CQL checks a position along a path");
                const auto echo = t64::parsePgn("1.Nf3 (1.Nc3 d5 2.d4 Nf6 3.Bf4) 1...d5 2.d4 Nf6 3.Bf4 e6 *").front();
                check(t64::cql::Query("echo (x y) in all {consecutivemoves (x y) == 4}").matches(echo) &&
                          !t64::cql::Query("echo (x y) in all consecutivemoves 5 100 (x y)").matches(echo),
                      "CQL finds the moves two lines share");
                check(game("initial path --* == 7") && game("path lastposition Q--h5 --:move from Q to f7"),
                      "CQL counts the moves of a path");
                check(game("Q[x]p(mate)") && game("B--") && !game("b--") && !game("P--=Q") && !game("N[x]"),
                      "CQL writes a move the way players do");
                check(game("find mate") && game("player \"Anand\" elo > 2600 mate") && !game("result \"0-1\""),
                      "CQL reads the headers and looks ahead");
                check(game("flipcolor {q attacks K}") && !game("power A > 60"), "CQL turns the board round and weighs pieces");
                // Le nom des mats, un exemple de chacun.
                using Mate = t64::MatePattern;
                const std::pair<const char *, Mate> mates[]{
                    {"6rk/5Npp/8/8/8/8/8/6K1", Mate::Smothered},     {"R5k1/5ppp/8/8/8/8/8/6K1", Mate::BackRank},
                    {"7k/7R/5N2/8/8/8/8/6K1", Mate::Arabian},        {"8/4N1pk/8/7R/8/8/8/6K1", Mate::Anastasia},
                    {"5R2/4pk2/4N1p1/5P2/8/8/8/6K1", Mate::Hook},    {"3Rk3/5p2/8/6B1/8/8/8/6K1", Mate::Opera},
                    {"4k3/4R3/3PN3/8/8/8/8/6K1", Mate::Vukovic},     {"5rk1/6RR/8/8/8/8/8/6K1", Mate::BlindSwine},
                    {"R5k1/1R6/8/8/8/8/8/6K1", Mate::Ladder},        {"2kr4/3p4/B7/8/5B2/8/8/6K1", Mate::Boden},
                    {"7k/7p/8/8/8/1BB5/8/6K1", Mate::DoubleBishop},  {"7k/6p1/8/7Q/2B5/8/8/6K1", Mate::Greco},
                    {"3rkr2/8/4Q3/8/8/8/8/6K1", Mate::Epaulette},    {"8/4p3/3pk3/5Q2/6P1/8/8/6K1", Mate::Dovetail},
                    {"3r1r2/4k3/4Q3/3P4/8/8/8/6K1", Mate::SwallowTail}, {"6k1/6Q1/5P2/8/8/8/8/6K1", Mate::Lolli},
                    {"5rk1/7Q/6P1/8/8/8/8/6K1", Mate::Damiano},      {"7k/5N1p/8/8/8/8/8/K5R1", Mate::Corner},
                    {"r2q1bnr/ppp1kBp1/2np3p/3NN3/4P3/8/PPPP1PPP/R1BbK2R", Mate::Legal},
                    {"7k/6Q1/6K1/8/8/8/8/8", Mate::None}};
                for (const auto &[placement, wanted] : mates) {
                    const chess::Board board(std::string(placement) + " b - - 0 1");
                    chess::Movelist replies;
                    chess::movegen::legalmoves(replies, board);
                    check(board.inCheck() && replies.empty(), "A named mate is a mate");
                    check(t64::matePattern(board) == wanted, placement);
                }
                // Les motifs relevés après un coup.
                const auto after = [](const char *fen, const char *uci, t64::TacticalKind kind) {
                    const auto facts = t64::explainLine(t64::checkedBoard(fen, false), {uci}).moves.front().tactics;
                    return std::ranges::any_of(facts, [&](const auto &fact) { return fact.kind == kind; });
                };
                using Kind = t64::TacticalKind;
                check(after("3qk3/8/5n2/8/8/8/8/2B1K3 w - - 0 1", "c1g5", Kind::RelativePin), "A knight pinned to its queen");
                check(!after("6k1/r7/8/8/3q4/8/8/2K3B1 w - - 0 1", "c1b1", Kind::Skewer),
                      "An alignment already there is not a new skewer");
                check(after("6k1/r7/8/2q5/8/8/8/4B2K w - - 0 1", "e1f2", Kind::Skewer),
                      "A queen skewered in front of a loose rook");
                check(!after("4k3/2P5/8/8/8/8/8/4K3 w - - 0 1", "e1e2", Kind::PromotionThreat) &&
                          after("6k1/8/2P5/8/8/8/8/4K3 w - - 0 1", "c6c7", Kind::PromotionThreat),
                      "A pawn reaching the seventh threatens to queen");
                check(after("6k1/8/2n5/4b3/8/8/8/1K2R2B w - - 0 1", "h1c6", Kind::RemovedDefender),
                      "Taking the defender leaves the other piece loose");
                check(after("6k1/8/8/8/8/1P6/b1P5/2K5 w - - 0 1", "c1b2", Kind::TrappedPiece) &&
                          !after("6k1/8/8/8/8/8/b7/2K5 w - - 0 1", "c1b2", Kind::TrappedPiece),
                      "A bishop with no square left is trapped");
                bool refused = false;
                try {
                    t64::cql::Query("sequence {Ra8} {mate}");
                } catch (const std::invalid_argument &) {
                    refused = true;
                }
                check(refused, "What Trait64 does not read is refused, not ignored");
                refused = false;
                try {
                    t64::cql::Query(std::string(100, '{'));
                } catch (const std::invalid_argument &) {
                    refused = true;
                }
                check(refused, "A runaway CQL query is refused before it can overflow the stack");
            }
            // L'« Elo des gaffes » : une droite tirée de la bibliothèque, et le silence tant
            // qu'elle ne prouve rien.
            {
                std::vector<std::pair<double, double>> samples;
                for (int i = 0; i < 40; ++i) // Elo = 20 × précision − 200, à ±50 près
                    samples.emplace_back(60 + i % 30, 20 * (60 + i % 30) - 200 + (i % 2 ? 50 : -50));
                const auto fit = t64::fitStrength(samples);
                check(fit.ok && std::abs(fit.slope - 20) < 1 && fit.spread > 40 && fit.spread < 60,
                      "The calibration line follows the library and reports its margin");
                check(t64::estimateElo(fit, 80) == 1400, "An estimate reads off the line, to the ten");
                check(t64::estimateElo(fit, 300) == 3200, "An estimate stays within the scale");
                samples.resize(29);
                check(!t64::fitStrength(samples).ok, "Too few games say nothing");
                std::vector<std::pair<double, double>> flat;
                for (int i = 0; i < 40; ++i)
                    flat.emplace_back(60 + i, 1500 + i % 3);
                check(!t64::fitStrength(flat).ok, "Ratings too close together say nothing about the slope");
            }
            // Le point coloré de l'analyse : six catégories, et « bon » qui se mérite.
            check(std::string(t64::moveQuality(0, false, false)) == "mate",
                  "A mate in the count is its own category, not a centipawn loss");
            check(std::string(t64::moveQuality(400, true, false)) == "blunder" &&
                      std::string(t64::moveQuality(250, true, false)) == "blunder",
                  "Two hundred and fifty centipawns lost is a blunder");
            check(std::string(t64::moveQuality(249, true, false)) == "mistake" &&
                      std::string(t64::moveQuality(100, true, false)) == "mistake",
                  "A hundred lost is a mistake, up to the blunder threshold");
            check(std::string(t64::moveQuality(99, true, false)) == "inaccuracy" &&
                      std::string(t64::moveQuality(50, true, false)) == "inaccuracy",
                  "Fifty lost is an inaccuracy");
            check(std::string(t64::moveQuality(30, true, false)) == "ok",
                  "A small loss on a move the engine would not play is merely sound");
            check(std::string(t64::moveQuality(30, true, true)) == "good",
                  "The engine's own move stays good even at a small loss");
            check(std::string(t64::moveQuality(9, true, false)) == "good",
                  "A loss too small to decide anything is good");
            // Une gaffe reste une gaffe même si le moteur la jouait : la couleur dit ce
            // que le coup coûte, pas s'il était attendu.
            check(std::string(t64::moveQuality(400, true, true)) == "blunder",
                  "Being the engine's move does not excuse a blunder");
            // Phases : position de départ, milieu de jeu après échanges, finale réduite.
            check(t64::phaseOf(chess::Board(std::string(chess::constants::STARTPOS)), 0) ==
                      t64::Phase::Opening,
                  "The initial position is the opening");
            check(t64::phaseOf(chess::Board(std::string(chess::constants::STARTPOS)), 20) ==
                      t64::Phase::Middlegame,
                  "A quiet opening still ends after ten moves each");
            check(t64::phaseOf(chess::Board("4k3/pp3ppp/8/8/8/8/PP3PPP/4K3 w - - 0 30"), 60) ==
                      t64::Phase::Endgame,
                  "Kings and pawns alone are an endgame");
            check(t64::phaseOf(chess::Board("r3k2r/pp3ppp/8/8/8/8/PP3PPP/R3K2R w - - 0 20"), 40) ==
                      t64::Phase::Endgame,
                  "Four rooks and pawns are an endgame");
            check(t64::phaseOf(chess::Board("r1bqkb1r/pppppppp/2n2n2/8/8/2N2N2/PPPPPPPP/R1BQKB1R w - - 0 5"),
                               8) == t64::Phase::Opening,
                  "A full board early on is still the opening");

            // Bilan d'une partie entière. Les Blancs gardent l'équilibre, les Noirs
            // lâchent prise à leur troisième coup : les notes doivent les séparer
            // nettement. Les évaluations sont comptées du point de vue des Blancs, donc
            // une faute des Noirs fait monter le chiffre, pas descendre.
            auto reviewed = t64::parsePgn("1. e4 e5 2. Nf3 Nc6 3. Bb5 Nd4 4. Nxd4 exd4 *");
            const auto &played = reviewed.front();
            const auto line = played.mainline();
            std::vector<t64::NodeScore> scores(line.size());
            // Indice i : position après le i-ième demi-coup. La chute entre 25 et 600
            // tombe sur 3...Nd4, un coup des Noirs.
            const double evaluations[] = {20, 15, 25, 20, 30, 25, 600, 590, 610};
            for (size_t i = 0; i < line.size() && i < std::size(evaluations); ++i)
                scores[i] = {true, evaluations[i]};
            const auto summary = t64::summarize(played, line, scores);
            check(summary.all[0] > 90 && summary.all[1] < summary.all[0],
                  "The side that holds the balance scores above the side that loses it");
            check(summary.moves[0][3] > 0 && summary.moves[1][3] > 0, "Both sides have measured moves");
            check(summary.phase[0][int(t64::Phase::Opening)] > 0 &&
                      summary.phase[0][int(t64::Phase::Endgame)] < 0,
                  "A short game scores its opening and leaves the endgame unmeasurable");
            check(summary.blunders[1] >= 1, "A move that hands over the game counts as a blunder");
            check(summary.blunders[0] == 0 && summary.mistakes[0] == 0,
                  "The accurate side collects no blunder or mistake");
            // Domaines de jeu : la faute des Noirs est une occasion pour les Blancs, punie
            // par 4.Nxd4 (dix centipions cédés à peine) ; les Noirs, eux, sont perdus.
            check(summary.skills[0].chances == 1 && summary.skills[0].punished == 1,
                  "Taking the opponent's blunder counts as a punished tactic");
            check(summary.skills[0].winning && !summary.skills[0].losing && summary.skills[1].losing,
                  "Winning and lost positions are flagged for each side");
            check(summary.skills[0].quietMoves > 0 && summary.skills[1].chances == 0,
                  "Balanced moves without a gift count as quiet play");
            check(summary.skills[0].clockedMoves == 0, "No clock comment, no time measurement");
            {
                const auto moments = t64::keyMoments(played, line, scores);
                check(moments.size() == 1 && moments[0].index == 6 && moments[0].side == 1 &&
                          moments[0].before > 40 && moments[0].after < 15,
                      "The game story finds the one move that turned the game");
                check(t64::keyMoments(played, line, scores, 15, 0).empty(), "A zero limit tells no story");
            }
            {
                // Ce qui décide une défaite : un mat permis, une dame laissée en prise, un mat
                // manqué, un abandon prématuré.
                auto findings = [](const char *pgn, std::vector<t64::NodeScore> scores) {
                    const auto game = t64::parsePgn(pgn)[0];
                    return t64::gameFindings(game, game.mainline(), scores);
                };
                const t64::NodeScore even{true, 20}, mateNow{false, 0, 1};
                const auto mated = findings("[Result \"1-0\"]\n\n1.e4 e5 2.Bc4 Nc6 3.Qh5 Nf6 4.Qxf7# 1-0",
                                            {even, even, even, even, even, even, mateNow, mateNow});
                check(mated[1].decisive == 6 && mated[1].cause == t64::MistakeCause::Mate && mated[0].decisive < 0 &&
                          mated[0].missedMates == 0 && !mated[1].resignedEarly,
                      "A move that allows mate decides the game, and its cause is the mate");
                const t64::NodeScore lost{true, 900};
                const auto hung = findings("[Result \"1-0\"]\n\n1.d4 e5 2.dxe5 Qg5 3.Bxg5 1-0",
                                           {even, even, even, even, lost, lost});
                check(hung[1].decisive == 4 && hung[1].cause == t64::MistakeCause::Undefended,
                      "A queen left where nothing defends it is an undefended piece");
                const auto missed = findings("[Result \"0-1\"]\n\n1.e4 e5 2.Bc4 Nc6 3.Qh5 Nf6 4.Qf3 Nd4 0-1",
                                             {even, even, even, even, even, even, mateNow, even, even});
                check(missed[0].missedMates == 1 && missed[0].resignedEarly && missed[0].decisive < 0,
                      "A forced mate let slip is counted, and resigning at equality is early");
                // Les cartes de chaleur : la case du coup fautif, la pièce prise aussitôt,
                // le roi maté.
                auto squares = [](const char *pgn, std::vector<t64::NodeScore> scores) {
                    const auto game = t64::parsePgn(pgn)[0];
                    return t64::gameSquares(game, game.mainline(), scores);
                };
                const auto scholar = squares("[Result \"1-0\"]\n\n1.e4 e5 2.Bc4 Nc6 3.Qh5 Nf6 4.Qxf7# 1-0",
                                             {even, even, even, even, even, even, mateNow, mateNow});
                check(scholar.errors[1] == std::vector<int>{45} && scholar.losses[1] == std::vector<int>{53} &&
                          scholar.errors[0].empty() && scholar.mated == 60 && scholar.matedSide == 1,
                      "Heatmaps mark the faulty move on f6, the pawn lost on f7 and the king mated on e8");
                const auto queen = squares("[Result \"1-0\"]\n\n1.d4 e5 2.dxe5 Qg5 3.Bxg5 1-0",
                                           {even, even, even, even, lost, lost});
                check(queen.errors[1] == std::vector<int>{38} && queen.losses[1] == std::vector<int>{38} &&
                          queen.mated < 0,
                      "A queen dropped on g5 is both the fault and the piece lost there");
                // La pendule : temps par coup avec l'incrément, zeitnot, perte au temps.
                const auto clocks = t64::clockUse(t64::parsePgn("[TimeControl \"180+2\"]\n[Termination \"Time forfeit\"]\n[Result \"1-0\"]\n\n1. e4 {[%clk 0:03:00]} e5 {[%clk 0:03:00]} 2. Nf3 {[%clk 0:02:50]} Nc6 {[%clk 0:02:20]} 3. Bb5 {[%clk 0:02:45]} a6 {[%clk 0:00:05]} 1-0")[0]);
                check(clocks[0].start == 180 && clocks[0].spent[0] == 19 && clocks[0].moves[0] == 2 &&
                          clocks[0].longThinks == 0 && !clocks[0].zeitnot && !clocks[0].flagged,
                      "White's clock: 12 then 7 seconds, increment counted, no time trouble");
                check(clocks[1].spent[0] == 179 && clocks[1].longThinks == 2 && clocks[1].longest == 137 &&
                          clocks[1].zeitnot && clocks[1].flagged,
                      "Black thinks long twice, falls into time trouble and loses on time");
                check(t64::clockUse(t64::parsePgn("1.e4 e5 *")[0])[0].start < 0, "No clock, no measurement");
                const auto spent = t64::moveTimes(t64::parsePgn("[TimeControl \"180+2\"]\n\n1. e4 {[%clk 0:03:00]} e5 2. Nf3 {[%clk 0:02:50]} Nc6 {[%clk 0:02:20]} 3. Bb5 {[%clk 0:02:55]} a6 {[%clk 0:02:12]} *")[0]);
                check(spent == std::vector<double>{-1, -1, -1, 12, -1, 0, 10}, "The time of a move counts the increment, and is unknown without a clock");
            }
            {
                // Adversaire « humain » : sur mille tirages, le maître joue presque toujours le
                // meilleur coup, le débutant laisse souvent passer une perte de 20 %.
                const std::vector<double> losses{0, 3, 20, 60};
                auto count = [&](int elo, int index) {
                    int n = 0;
                    for (int i = 0; i < 1000; ++i)
                        n += t64::humanChoice(losses, elo, (i + .5) / 1000) == index;
                    return n;
                };
                check(count(2700, 0) > 700 && count(2700, 2) == 0, "A master plays the best move or a near equal one");
                check(count(800, 2) > 150 && count(800, 0) < 500, "A beginner often misses a 20 % loss");
                check(count(1400, 3) < count(1400, 2), "A bigger loss is always less likely");
                check(t64::weightedChoice({1, 0, 3}, .2) == 0 && t64::weightedChoice({1, 0, 3}, .3) == 2 &&
                          t64::weightedChoice({}, .5) == 0 && t64::weightedChoice({0, 0}, .9) == 0,
                      "Weighted choice follows the weights");
            }
            {
                // Un livre : texte, coups numérotés, variante entre parenthèses, suite reprise
                // dans un autre paragraphe, notation française et figurines.
                const std::vector<t64::BookSection> sections{
                    {"Chapitre 1 : l'Espagnole",
                     "The Ruy Lopez begins 1.e4 e5 2.Nf3 Nc6 3.Bb5 with pressure on e5.\n\n"
                     "Black often plays 3...a6 (3...Nf6 4.O-O is the Berlin) 4.Ba4 Nf6 and the game goes on.\n\n"
                     "Ici 4...b5!? 5.♗b3 est aussi jouable."},
                    {"Chapitre 2", "Une partie française : 1.e4 e6 2.d4 d5 3.Cc3 3...Fb4."},
                    {"Préface", "Ce livre ne contient aucun coup, en 1998 comme en 2024."}};
                const auto games = t64::gamesFromBook(sections, "Mon livre");
                check(games.size() == 2, "Each chapter with moves becomes one game, prose-only ones none");
                const auto &ruy = games.front();
                const auto main = ruy.mainline();
                check(main.size() == 9 && ruy.nodes[size_t(main.back())].san == "Nf6",
                      "The main line follows the numbered moves across paragraphs");
                check(ruy.tags.at("Event") == "Chapitre 1 : l'Espagnole" && ruy.tags.at("Site") == "Mon livre",
                      "The chapter title and the book name become the game headers");
                const int afterBb5 = main[5];
                check(ruy.nodes[size_t(afterBb5)].children.size() == 2 &&
                          ruy.nodes[size_t(ruy.nodes[size_t(afterBb5)].children[1])].san == "Nf6",
                      "A move in parentheses becomes a variation, and the line resumes after it");
                check(ruy.nodes[size_t(main[5])].comment.find("pressure on e5") != std::string::npos,
                      "The prose after a move becomes its comment");
                bool figurine = false;
                for (const auto &node : ruy.nodes)
                    figurine = figurine || (node.san == "Bb3" && ruy.nodes[size_t(node.parent)].san == "b5" &&
                                            !ruy.nodes[size_t(node.parent)].nags.empty());
                check(figurine, "Figurines are read, and an annotation mark becomes a NAG");
                const auto french = games.back().mainline();
                check(french.size() == 7 && games.back().nodes[size_t(french.back())].san == "Bb4",
                      "French piece letters are read when English ones do not fit");
            }
            {
                // Un recueil : chaque partie jusqu'à son résultat, ses joueurs ; les numéros sans point.
                const auto games = t64::gamesFromBook(
                    {{"Parties", "12. Garry Kasparov – Anatoly Karpov, Moscou 1985 1 e4 c5 2 Nf3 e6 3 d4 cxd4 4 Nxd4 Nc6 0-1 "
                                 "13. Tal - Smyslov, 1959 1 e4 c6 2 d3 d5 3 Nd2 (3 Nf3 is safer) 3 ... e5 4 Ngf3 Nd7 1-0"},
                     {"Théorie", "1.e4 e5 2.Nf3 Nc6 Tal won 1-0 here. 3.Bb5 a6"}},
                    "Recueil");
                check(games.size() == 3 && games[0].mainline().size() == 9 && games[1].mainline().size() == 9,
                      "Each game of a collection stands alone, its moves numbered without dots");
                check(games[0].tags.at("White") == "Garry Kasparov" && games[0].tags.at("Black") == "Anatoly Karpov" &&
                          games[0].tags.at("Result") == "0-1" && games[1].tags.at("White") == "Tal",
                      "With its players and result");
                check(games[1].nodes.size() == 10 && games[2].mainline().size() == 7, "A result quoted in the prose cuts nothing");
                const std::string old = "The game went 1 e4 e5 2 Nf3 Nc6 in 12 minutes.";
                const auto knight = t64::moveInBook(old, old.find("Nf3"));
                check(knight.node > 0 && knight.game.nodes[size_t(knight.node)].san == "Nf3", "Such moves are clickable");
            }
            {
                // Un coup cliqué dans un livre retrouve sa partie.
                const std::string page = "Une ancienne partie. 1.e4 e5 2.Cf3 Cc6 3.Fb5 a6 4.Fa4 est connu.\n\n"
                                         "Plus tard : 1.d4 d5 2.c4 e6 3.Cc3 Cf6 (3...c5 4.cxd5) 4.Fg5 Fe7.";
                const auto clicked = [&](const char *word, size_t shift = 0) {
                    return t64::moveInBook(page, page.find(word) + shift);
                };
                const auto bishop = clicked("4.Fa4", 2), side = clicked("4.cxd5"), last = clicked("Fe7");
                check(bishop.node > 0 && bishop.game.nodes[size_t(bishop.node)].san == "Ba4" &&
                          bishop.game.mainline().size() == 8,
                      "A clicked move brings its own game, not the next one");
                check(side.node > 0 && side.game.nodes[size_t(side.node)].san == "cxd5" && last.node > 0 &&
                          last.game.mainline().back() == last.node,
                      "Variations and later moves are found too");
                check(clicked("ancienne").node < 0 && t64::moveInBook(page, page.size()).node < 0, "A word is not a move");
                const auto german = t64::gamesFromBook({{"", "1.e4 e5 2.Sf3 Sc6 3.Lb5 a6 4.Lxc6 dxc6 5.0-0 Dd6"}}, "Buch");
                const auto russian = t64::gamesFromBook({{"", "1.e4 e5 2.Кf3 Кc6 3.Сb5 a6 4.Сa4 Кf6 5.O-O Сe7 6.Лe1 Крf8"}}, "");
                const auto font = t64::gamesFromBook({{"", "1.e4 e5 2.¤f3 ¤c6 3.¥b5 a6 4.¥a4 ¤f6 5.0-0 ¥e7 6.¦e1 d6 7.c3 0-0 8.¥c2 ¤d7"}}, "");
                check(german.size() == 1 && german[0].mainline().size() == 11 && russian.size() == 1 &&
                          russian[0].mainline().size() == 13,
                      "German and Russian letters are recognised");
                check(font.size() == 1 && font[0].mainline().size() == 17, "An unknown figurine font is learnt from the legal moves");
                const auto longform = t64::gamesFromBook({{"", "1.e2-e4 e7-e5 2.Ng1-f3 Nb8-c6 3.d2-d4 ed4"}}, "");
                check(longform.size() == 1 && longform[0].mainline().size() == 7, "Long notation and short captures are read");
                const std::string mate = "6k1/5ppp/8/8/8/8/5PPP/3R2K1";
                const auto solution = t64::solutionOf(mate, "Diagramme 12. En 1998, les Blancs gagnent : 34.Rd8#");
                check(solution.node > 0 && solution.game.nodes[size_t(solution.node)].san == "Rd8#" &&
                          solution.game.nodes[0].fen.ends_with(" w - - 0 34"),
                      "The text after a diagram says who moves and the solution");
                const std::string after = "Les Blancs jouent 34.Td8# et gagnent.";
                const auto inside = t64::moveInBook(after, after.find("Td8"), mate);
                check(inside.node > 0 && inside.game.nodes[size_t(inside.node)].san == "Rd8#", "A move is played from the diagram");
                check(t64::solutionOf("8/8", "1.e4").node < 0 && t64::solutionOf(mate, "").node < 0 && t64::solutionOf(mate, "7.").node < 0,
                      "A bad diagram gives nothing");
            }
            check(t64::clockSeconds("[%clk 0:03:12.4]") > 192.39 && t64::clockSeconds("[%clk 0:03:12.4]") < 192.41 &&
                      t64::clockSeconds("pensé [%clk 1:00:00] longtemps") == 3600 &&
                      t64::clockSeconds("[%eval 0.3]") < 0 && t64::clockSeconds("[%clk x]") < 0,
                  "Clock comments are read in hours, minutes and seconds");
            {
                const auto board = t64::checkedBoard("r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R b KQkq - 3 3");
                check(t64::routeTo(board, true, "Nc3") == "b1c3" && t64::routeTo(board, true, "O-O") == "e1g1" && t64::routeTo(board, true, "d4") == "d2d4" &&
                          t64::routeTo(board, false, "Nf6") == "g8f6" && t64::routeTo(board, false, "cxd4").empty() && t64::routeTo(board, true, "Zz9").empty(),
                      "A plan starts from the piece that gets there first");
            }
            {
                // Pendule : 3 minutes au départ, les Blancs tombent sous 18 s et y gaffent.
                auto timed = t64::parsePgn("1. e4 {[%clk 0:03:00]} e5 {[%clk 0:03:00]} 2. Nf3 {[%clk 0:00:15]} "
                                           "Nc6 {[%clk 0:02:50]} 3. Bb5 {[%clk 0:00:09]} *");
                const auto &g = timed.front();
                const auto l = g.mainline();
                std::vector<t64::NodeScore> sc(l.size());
                const double ev[] = {20, 20, 20, 20, 20, -300};
                for (size_t i = 0; i < l.size(); ++i)
                    sc[i] = {true, ev[i]};
                const auto t = t64::summarize(g, l, sc).skills[0];
                check(t.clockedMoves == 3 && t.pressureMoves == 2 && t.pressureErrors == 1 && t.calmErrors == 0,
                      "Moves under a tenth of the starting time count as time trouble");
            }
            // Sans évaluation, rien n'est mesurable : aucune note inventée.
            const auto blind = t64::summarize(played, line, std::vector<t64::NodeScore>(line.size()));
            check(blind.all[0] < 0 && blind.all[1] < 0 && blind.moves[0][3] == 0,
                  "Without evaluations nothing is measured and no mark is invented");
        }
        {
            // Les valeurs dépendent de la machine : on vérifie ce qui doit tenir partout,
            // y compris là où le système ne révèle ni ses cœurs ni sa mémoire.
            using t64::EngineShare;
            const int threads = t64::recommendedThreads(EngineShare::Full), hash = t64::recommendedHashMb(EngineShare::Full);
            const unsigned cores = std::thread::hardware_concurrency();
            check(threads >= 1 && threads <= 32, "The advised thread count stays within the accepted range");
            check(cores == 0 || threads <= int(cores), "The engine never claims more cores than exist");
            check(cores < 2 || threads == std::min(int(cores) - 1, 32),
                  "One core is left free on a machine that has more than one");
            check(hash >= 64 && hash <= 4096, "The advised hash stays within the accepted range");
            const int half = t64::recommendedThreads(), light = t64::recommendedThreads(EngineShare::Light);
            check(light >= 1 && light <= half && half <= threads && t64::recommendedHashMb(EngineShare::Light) == 64 &&
                      t64::recommendedHashMb() <= std::min(512, std::max(64, hash)),
                  "By default the engine takes half the cores and a modest table");
            check((hash & (hash - 1)) == 0, "The advised hash is a power of two");
            check(t64::installedMemoryMb() >= 0, "Installed memory is never negative");
        }
        {
            // La fusion de parties (ChessBase) : un tronc commun, puis une variante par
            // partie qui s'en écarte, annotée de ses joueurs ; une autre position de départ
            // est laissée de côté.
            const auto games =
                t64::parsePgn("[White \"A\"]\n[Black \"B\"]\n[Date \"2024.01.01\"]\n[Result \"1-0\"]\n1.e4 "
                              "e5 2.Nf3 Nc6 1-0\n\n"
                              "[White \"C\"]\n[Black \"D\"]\n[Date \"2023.05.02\"]\n[Result \"0-1\"]\n1.e4 "
                              "e5 2.Nf3 Nf6 0-1\n\n"
                              "[White \"E\"]\n[Black \"F\"]\n[Result \"*\"]\n1.d4 d5 *\n\n"
                              "[FEN \"4k3/8/8/8/8/8/8/4K3 w - - 0 1\"]\n[SetUp \"1\"]\n1.Kd2 *\n");
            int skipped = -1;
            const auto merged = t64::mergeGames(games, &skipped);
            const auto main = merged.mainline();
            const auto &afterNf3 = merged.nodes[main[3]];
            check(skipped == 1 && main.size() == 5 && merged.nodes[main[4]].san == "Nc6" &&
                      afterNf3.children.size() == 2 && merged.nodes[0].children.size() == 2,
                  "Merged games share their common trunk and branch where they differ");
            const auto &branch = merged.nodes[afterNf3.children[1]];
            check(branch.san == "Nf6" && branch.comment == "C – D, 2023 (0-1)" &&
                      merged.nodes[merged.nodes[0].children[1]].comment == "E – F (*)" &&
                      merged.tags.at("Event") == "Fusion de 3 parties",
                  "Each branch names the game it comes from");
        }
        {
            // Les explications de structure : colonnes ouvertes, cases faibles, îlots et
            // pions arriérés, constatés en comparant les positions d'avant et d'après.
            const auto changes = [](const char *fen, const char *uci) {
                const auto before = t64::checkedBoard(fen);
                auto after = before;
                after.makeMove(chess::uci::uciToMove(before, uci));
                return t64::structureChanges(before, after);
            };
            const auto has = [](const auto &list, t64::StructureKind kind, const std::string &where) {
                return std::find(list.begin(), list.end(), t64::StructureChange{kind, where}) != list.end();
            };
            check(has(changes("4k3/8/8/3p4/4P3/8/8/4K3 w - - 0 1", "e4d5"), t64::StructureKind::OpenedFile,
                      "e"),
                  "Taking away the last pawn of a file opens it");
            check(has(changes("4k3/8/8/8/8/8/2P1P3/4K3 w - - 0 1", "e2e4"), t64::StructureKind::WeakSquare,
                      "f3"),
                  "A pawn that leaves for good leaves a square no pawn can defend");
            check(!has(changes("4k3/8/8/8/8/8/2P1P3/4K3 w - - 0 1", "e2e4"), t64::StructureKind::WeakSquare,
                       "d3"),
                  "A square another pawn still covers is not weak");
            check(has(changes("4k3/8/8/8/8/2p5/PPP5/4K3 w - - 0 1", "b2c3"),
                      t64::StructureKind::MorePawnIslands, "2"),
                  "A capture that splits the pawns counts the islands");
            check(has(changes("4k3/8/8/8/4P3/2PP4/8/4K3 w - - 0 1", "c3c4"), t64::StructureKind::BackwardPawn,
                      "d3"),
                  "A pawn left behind both its neighbours is backward");
            // La surcharge : la dame d2 est seule à défendre deux cavaliers attaqués.
            const auto before = t64::checkedBoard("4kb2/8/8/8/6n1/2N1N3/3Q4/6K1 b - - 0 1");
            auto after = before;
            after.makeMove(chess::uci::uciToMove(before, "f8b4"));
            bool overloaded = false;
            for (const auto &fact : t64::explainTactics(before, after))
                overloaded |= fact.kind == t64::TacticalKind::Overloaded && fact.attackers.size() == 1 &&
                              fact.attackers[0].square == "d2" && fact.targets.size() == 2;
            check(overloaded, "A lone defender of two attacked pieces is overloaded");
            // La réfutation immédiate d'un coup faux : un mat d'abord, sinon la meilleure prise.
            int gain = -1;
            bool mate = false;
            check(t64::immediateRefutation(t64::checkedBoard("4k3/8/4p3/3Q4/8/8/8/4K3 b - - 0 1"), &gain,
                                           &mate) == "e6d5" &&
                      gain == 9 && !mate,
                  "A hanging queen is refuted by taking it");
            check(t64::immediateRefutation(t64::checkedBoard("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1"), &gain,
                                           &mate) == "a1a8" &&
                      mate,
                  "A back-rank mate is the refutation before any capture");
            check(
                t64::immediateRefutation(t64::checkedBoard(std::string(chess::constants::STARTPOS))).empty(),
                "A quiet position has no immediate refutation");
        }
        {
            // Le classement FIDE : les tables 8.1, le plafond de 400 points, K et les normes.
            check(t64::ratingDifference(3, 4) == 193 && t64::ratingDifference(1, 3) == -125 &&
                      t64::ratingDifference(5, 5) == 800 && t64::ratingDifference(0, 5) == -800,
                  "A score reads as a rating difference in the FIDE table");
            const auto near = [](double a, double b) { return std::abs(a - b) < 1e-9; };
            check(near(t64::expectedScore(1800, 1800), .5) && near(t64::expectedScore(1800, 1900), .36) &&
                      near(t64::expectedScore(2000, 1200), .92) && near(t64::expectedScore(2800, 2000), 1),
                  "The expected score follows the FIDE table and its 400 points rule");
            // Cinq nulles contre 1600, et deux fictives contre 1800 : la moyenne, 1657.
            check(t64::initialRating(std::vector<t64::RatedGame>(5, {1600, .5, {}, {}})) == 1657 &&
                      t64::initialRating(std::vector<t64::RatedGame>(4, {1600, .5, {}, {}})) == 0 &&
                      t64::initialRating(std::vector<t64::RatedGame>(9, {2500, 1, {}, {}})) == 2200 &&
                      t64::initialRating(std::vector<t64::RatedGame>(9, {1450, 0, {}, {}})) == 0,
                  "A first rating counts two draws against 1800 and stops at 2200");
            check(t64::developmentCoefficient(1500, true, false, false, 9) == 40 &&
                      t64::developmentCoefficient(2350, false, true, false, 9) == 20 &&
                      t64::developmentCoefficient(2380, false, false, true, 9) == 10 &&
                      t64::developmentCoefficient(1500, false, true, false, 20) == 35,
                  "The K factor follows age, experience, rating and activity");
            const auto range = t64::performance({{2000, 1, {}, {}}, {1900, .5, {}, {}}, {2100, 0, {}, {}}, {0, 1, {}, {}}});
            check(range.games == 3 && range.average == 2000 && range.rating == 2000 && range.low < 1900 &&
                      range.high > 2100,
                  "A performance leaves unrated opponents out and gives its range");
            check(t64::performance({{2000, 1, {}, {}}}).high == 0, "A perfect score has no upper bound");
            std::vector<t64::RatedGame> field;
            for (int i = 0; i < 9; ++i)
                field.push_back({2400, i < 7 ? (i < 5 ? 1.0 : 0.5) : -1.0, i < 4 ? "IM" : "FM", i % 3 ? "ITA" : "GER"});
            const auto norms = t64::normChecks(field, "FRA");
            check(norms.size() == 4 && norms[1].title == "IM" && !norms[1].achieved && near(norms[1].needed, 0) &&
                      norms[1].enoughMasters && norms[1].enoughCountries && !norms[0].enoughMasters,
                  "Norm checks tell what is met and what is left to score");
            for (auto &game : field)
                game.score = std::max(game.score, 0.0);
            check(t64::normChecks(field, "FRA")[1].achieved && !t64::normChecks(field, "GER")[1].enoughCountries,
                  "A norm needs its performance and two foreign federations");
        }
        {
            const auto scan = t64::radiography(chess::Board("r5k1/5ppp/8/3p4/8/8/5PPP/3R2K1 w - - 0 1"));
            check(scan.openFiles == std::vector<std::string>{"a", "b", "c", "e"} && scan.white.halfOpen == std::vector<std::string>{"d"} &&
                      scan.black.halfOpen.empty() && scan.white.shield == 3 && scan.centre[2].name == "d5" && scan.centre[2].white == 1,
                  "The X-ray of a position lists files, centre and king shelter");
            using t64::Effort;
            check(t64::searchEffort(20, 25, -180) == Effort::Critical && t64::searchEffort(20, 22, 18) == Effort::Quiet &&
                      t64::searchEffort(900, 1100, 950) == Effort::Quiet && t64::searchEffort({}, {}, 10) == Effort::Normal,
                  "The review insists where the evaluation moves");
        }
        {
            // Une feuille mal écrite : langues mêlées, signes illisibles, un coup manquant.
            const auto cells = t64::sheetCells("1. e4 e5 2. Cf3 ?c6 3.Fb5 a6 4. Fa4 Nf6 5. ?? Le7 6. Te1 1/2-1/2");
            const auto sheet = t64::decodeScoresheet(cells);
            check(cells.size() == 11 && sheet.unread == 0 && sheet.moves.size() == 11, "Every cell of the sheet becomes a move");
            check(sheet.moves[3].san == "Nc6" && sheet.moves[4].san == "Bb5" && sheet.moves[8].san == "O-O" &&
                      sheet.moves[9].san == "Be7" && sheet.moves[10].san == "Re1",
                  "The blank move is found from what follows: only castling lets the rook reach e1");
            const auto wrong = t64::decodeScoresheet(t64::sheetCells("e4 e5 Cf3 Cc6 Fb5 a6 Txh8"));
            check(wrong.moves.size() + wrong.unread == 7, "An impossible cell is reported, never invented silently");
        }
        {
            // Les structures de pions : le camp qui les porte, dans les deux sens.
            using t64::Formation;
            const auto sides = [](const char *pawns, Formation formation) {
                return t64::formationSides(chess::Board(std::string(pawns) + " w - - 0 1"), formation);
            };
            check(sides("4k3/pp3ppp/4p3/8/3P4/8/PP3PPP/4K3", Formation::Isolani) == 1 &&
                      sides("4k3/pp3ppp/8/3p4/8/4P3/PP3PPP/4K3", Formation::Isolani) == 2,
                  "An isolated queen pawn belongs to its side");
            check(sides("4k3/pp3ppp/2p5/3p4/3P4/4P3/PP3PPP/4K3", Formation::Carlsbad) == 1 &&
                      sides("4k3/5ppp/pp1pp3/8/2P1P3/8/PP3PPP/4K3", Formation::Hedgehog) == 2 &&
                      sides("4k3/1p3ppp/p2p4/4p3/4P3/8/PPP2PPP/4K3", Formation::Najdorf) == 2 &&
                      sides("4k3/pp2pp1p/3p2p1/8/4P3/8/PPP2PPP/4K3", Formation::Dragon) == 2 &&
                      sides("4k3/ppp2ppp/3p4/3Pp3/2P1P3/8/PP3PPP/4K3", Formation::KingsIndian) == 1 &&
                      sides("4k3/pp3ppp/4p3/2ppP3/3P4/8/PPP2PPP/4K3", Formation::FrenchChain) == 1 &&
                      sides("4k3/pp3ppp/2p1p3/8/3P4/8/PPP2PPP/4K3", Formation::CaroSlav) == 2 &&
                      sides("4k3/ppp2ppp/8/8/8/8/PPP2PPP/4K3", Formation::OpenCentre) == 3 &&
                      sides("4k3/pppppppp/8/8/8/8/PPPPPPPP/4K3", Formation::Benoni) == 0,
                  "The textbook pawn structures are recognised");
        }
        {
            // Cartes Anki : une par position où le camp préparé est au trait, sans doublon de transposition.
            t64::Game book;
            const int e4 = book.play(0, "e2e4");
            book.play(book.play(e4, "c7c5"), "g1f3");
            book.play(book.play(e4, "e7e5"), "g1f3");
            book.nodes.back().comment = "l'idée\tprincipale\n<b>";
            const auto count = [](const std::string &text) { return std::count(text.begin(), text.end(), '\n') - 5; };
            const auto white = t64::ankiCards(book, true, "Trait64::Essai"), black = t64::ankiCards(book, false, "x");
            check(count(white) == 3 && count(black) == 1, "One Anki card per prepared position");
            check(white.find("idée principale &lt;b&gt;") != std::string::npos, "Notes cannot break an Anki card");
            std::istringstream lines(white);
            for (std::string line; std::getline(lines, line);)
                check(line[0] == '#' || std::count(line.begin(), line.end(), '\t') == 2, "Every Anki card has its three fields");
        }
        std::cout << checks << " core checks passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}

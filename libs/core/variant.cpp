// SPDX-License-Identifier: AGPL-3.0-or-later
#include "variant.h"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace t64::variant {
namespace {
constexpr const char *startFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR";
constexpr int knightJumps[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
constexpr int kingSteps[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
constexpr int diagonals[4][2] = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
constexpr int lines[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
const std::string pocketOrder = "PNBRQ";

bool white(char piece) {
    return piece >= 'A' && piece <= 'Z';
}
char kind(char piece) {
    return char(std::toupper(static_cast<unsigned char>(piece)));
}
char colored(char type, bool isWhite) {
    return isWhite ? type : char(std::tolower(static_cast<unsigned char>(type)));
}
int at(int file, int rank) {
    return file >= 0 && file < 8 && rank >= 0 && rank < 8 ? rank * 8 + file : -1;
}
std::string squareName(int sq) {
    return {char('a' + sq % 8), char('1' + sq / 8)};
}
int kingSquare(const Position &p, bool isWhite) {
    const char king = isWhite ? 'K' : 'k';
    for (int sq = 0; sq < 64; ++sq)
        if (p.board[sq] == king)
            return sq;
    return -1;
}
bool adjacent(int a, int b) {
    return a >= 0 && b >= 0 && std::abs(a % 8 - b % 8) <= 1 && std::abs(a / 8 - b / 8) <= 1 && a != b;
}

// La case est-elle attaquée par le camp `byWhite` ? (attaque au sens classique)
bool attacked(const Position &p, int sq, bool byWhite) {
    const int f = sq % 8, r = sq / 8;
    const int pawnRank = r + (byWhite ? -1 : 1);
    for (const int df : {-1, 1}) {
        const int from = at(f + df, pawnRank);
        if (from >= 0 && p.board[from] == colored('P', byWhite))
            return true;
    }
    for (const auto &j : knightJumps) {
        const int from = at(f + j[0], r + j[1]);
        if (from >= 0 && p.board[from] == colored('N', byWhite))
            return true;
    }
    for (const auto &s : kingSteps) {
        const int from = at(f + s[0], r + s[1]);
        if (from >= 0 && p.board[from] == colored('K', byWhite))
            return true;
    }
    auto slide = [&](const int (&dirs)[4][2], char a, char b) {
        for (const auto &d : dirs)
            for (int k = 1;; ++k) {
                const int from = at(f + d[0] * k, r + d[1] * k);
                if (from < 0)
                    break;
                const char piece = p.board[from];
                if (!piece)
                    continue;
                if (white(piece) == byWhite && (kind(piece) == a || kind(piece) == b))
                    return true;
                break;
            }
        return false;
    };
    return slide(diagonals, 'B', 'Q') || slide(lines, 'R', 'Q');
}

// L'échec au sens de la variante : en Atomique, deux rois qui se touchent ne sont jamais
// en échec (prendre le roi adverse ferait sauter le sien).
bool kingInCheck(Kind k, const Position &p, bool isWhite) {
    if (k == Kind::Antichess)
        return false; // le roi se prend comme le reste
    const int own = kingSquare(p, isWhite);
    if (own < 0)
        return false;
    if (k == Kind::Atomic && adjacent(own, kingSquare(p, !isWhite)))
        return false;
    return attacked(p, own, !isWhite);
}

// Une case de passage du roi au roque : en Atomique, l'attaque ne compte pas quand le roi
// adverse touche la case.
bool transitAttacked(Kind k, const Position &p, int sq, bool isWhite) {
    if (k == Kind::Atomic && adjacent(sq, kingSquare(p, !isWhite)))
        return false;
    return attacked(p, sq, !isWhite);
}

void pseudoMoves(Kind k, const Position &p, std::vector<Move> &out) {
    const bool us = p.whiteToMove;
    auto enemy = [&](int sq) { return p.board[sq] && white(p.board[sq]) != us; };
    for (int from = 0; from < 64; ++from) {
        const char piece = p.board[from];
        if (!piece || white(piece) != us)
            continue;
        const int f = from % 8, r = from / 8;
        switch (kind(piece)) {
        case 'P': {
            const int dir = us ? 1 : -1, last = us ? 7 : 0;
            auto add = [&](int to) {
                if (to / 8 == last)
                    for (const char promo : {'q', 'r', 'b', 'n', 'k'}) {
                        if (promo != 'k' || k == Kind::Antichess)
                            out.push_back({from, to, promo, 0});
                    }
                else
                    out.push_back({from, to, 0, 0});
            };
            const int one = at(f, r + dir);
            if (one >= 0 && !p.board[one]) {
                add(one);
                const int two = at(f, r + 2 * dir);
                // La horde part aussi de la première rangée, d'où un pion avance de deux cases.
                if ((r == (us ? 1 : 6) || (k == Kind::Horde && us && r == 0)) && two >= 0 && !p.board[two])
                    out.push_back({from, two, 0, 0});
            }
            for (const int df : {-1, 1}) {
                const int to = at(f + df, r + dir);
                if (to >= 0 && (enemy(to) || to == p.enPassant))
                    add(to);
            }
            break;
        }
        case 'N':
        case 'K': {
            const auto &steps = kind(piece) == 'N' ? knightJumps : kingSteps;
            for (const auto &s : steps) {
                const int to = at(f + s[0], r + s[1]);
                // En Atomique, le roi ne prend jamais : il sauterait avec sa prise.
                if (to >= 0 && (!p.board[to] || (enemy(to) && !(k == Kind::Atomic && kind(piece) == 'K'))))
                    out.push_back({from, to, 0, 0});
            }
            break;
        }
        default: {
            const char type = kind(piece);
            auto slide = [&](const int (&dirs)[4][2]) {
                for (const auto &d : dirs)
                    for (int s = 1;; ++s) {
                        const int to = at(f + d[0] * s, r + d[1] * s);
                        if (to < 0 || (p.board[to] && !enemy(to)))
                            break;
                        out.push_back({from, to, 0, 0});
                        if (p.board[to])
                            break;
                    }
            };
            if (type == 'B' || type == 'Q')
                slide(diagonals);
            if (type == 'R' || type == 'Q')
                slide(lines);
        }
        }
    }
    // Le roque, aux cases classiques ; jamais en échec ni à travers une case attaquée.
    const int home = us ? 4 : 60;
    if (p.board[home] == colored('K', us) && !kingInCheck(k, p, us)) {
        const int kingSide = us ? 1 : 4, queenSide = us ? 2 : 8;
        if ((p.castling & kingSide) && p.board[home + 3] == colored('R', us) && !p.board[home + 1] &&
            !p.board[home + 2] && !transitAttacked(k, p, home + 1, us) && !transitAttacked(k, p, home + 2, us))
            out.push_back({home, home + 2, 0, 0});
        if ((p.castling & queenSide) && p.board[home - 4] == colored('R', us) && !p.board[home - 1] &&
            !p.board[home - 2] && !p.board[home - 3] && !transitAttacked(k, p, home - 1, us) &&
            !transitAttacked(k, p, home - 2, us))
            out.push_back({home, home - 2, 0, 0});
    }
    if (k == Kind::Crazyhouse)
        for (int i = 0; i < 5; ++i) {
            if (!p.pocket[(us ? 0 : 5) + i])
                continue;
            const char type = pocketOrder[i];
            for (int to = 0; to < 64; ++to)
                if (!p.board[to] && !(type == 'P' && (to / 8 == 0 || to / 8 == 7)))
                    out.push_back({-1, to, 0, type});
        }
}

Position apply(Kind k, const Position &p, const Move &m) {
    Position n = p;
    const bool us = p.whiteToMove;
    bool resetClock = false;
    if (m.from < 0) {
        n.board[m.to] = colored(m.drop, us);
        n.promoted[m.to] = false;
        --n.pocket[(us ? 0 : 5) + int(pocketOrder.find(m.drop))];
        resetClock = m.drop == 'P';
    } else {
        const char piece = p.board[m.from];
        int captured = p.board[m.to] ? m.to : -1;
        if (kind(piece) == 'P' && m.to == p.enPassant && !p.board[m.to])
            captured = m.to + (us ? -8 : 8);
        if (captured >= 0) {
            // Un roi « pris » vient d'une position reçue déjà illégale : il n'a pas de place en réserve.
            if (const char type = p.promoted[captured] ? 'P' : kind(p.board[captured]); k == Kind::Crazyhouse && type != 'K') {
                ++n.pocket[(us ? 0 : 5) + int(pocketOrder.find(type))];
            }
            n.board[captured] = 0;
            n.promoted[captured] = false;
        }
        n.board[m.to] = m.promotion ? colored(char(std::toupper(m.promotion)), us) : piece;
        n.promoted[m.to] = m.promotion ? true : p.promoted[m.from];
        n.board[m.from] = 0;
        n.promoted[m.from] = false;
        if (kind(piece) == 'K' && std::abs(m.to - m.from) == 2) {
            const int rookFrom = m.to > m.from ? m.from + 3 : m.from - 4;
            const int rookTo = m.to > m.from ? m.from + 1 : m.from - 1;
            n.board[rookTo] = n.board[rookFrom];
            n.board[rookFrom] = 0;
        }
        if (k == Kind::Atomic && captured >= 0) {
            // L'explosion : la pièce qui prend, et toutes les pièces voisines sauf les pions.
            n.board[m.to] = 0;
            for (const auto &s : kingSteps) {
                const int sq = at(m.to % 8 + s[0], m.to / 8 + s[1]);
                if (sq >= 0 && n.board[sq] && kind(n.board[sq]) != 'P')
                    n.board[sq] = 0;
            }
        }
        resetClock = kind(piece) == 'P' || captured >= 0;
        n.enPassant = kind(piece) == 'P' && std::abs(m.to - m.from) == 16 && m.from / 8 == (us ? 1 : 6) ? (m.to + m.from) / 2 : -1;
    }
    if (m.from < 0)
        n.enPassant = -1;
    // Un droit de roque ne survit que si le roi et sa tour sont encore chez eux.
    if (n.board[4] != 'K')
        n.castling &= ~3;
    if (n.board[7] != 'R')
        n.castling &= ~1;
    if (n.board[0] != 'R')
        n.castling &= ~2;
    if (n.board[60] != 'k')
        n.castling &= ~12;
    if (n.board[63] != 'r')
        n.castling &= ~4;
    if (n.board[56] != 'r')
        n.castling &= ~8;
    n.halfmove = resetClock ? 0 : p.halfmove + 1;
    if (!us)
        ++n.fullmove;
    n.whiteToMove = !us;
    if (k == Kind::ThreeCheck && kingInCheck(k, n, n.whiteToMove))
        n.checksLeft[us ? 0 : 1] = std::max(0, n.checksLeft[us ? 0 : 1] - 1);
    return n;
}

// La fin propre à la variante, avant même de chercher les coups.
Outcome variantEnd(Kind k, const Position &p) {
    switch (k) {
    case Kind::Atomic:
        for (const bool side : {true, false})
            if (kingSquare(p, side) < 0)
                return {true, side ? -1 : 1, "explosion"};
        break;
    case Kind::KingOfTheHill:
        for (const bool side : {true, false}) {
            const int sq = kingSquare(p, side);
            if (sq == 27 || sq == 28 || sq == 35 || sq == 36)
                return {true, side ? 1 : -1, "colline"};
        }
        break;
    case Kind::ThreeCheck:
        for (int side = 0; side < 2; ++side)
            if (p.checksLeft[side] <= 0)
                return {true, side == 0 ? 1 : -1, "trois échecs"};
        break;
    case Kind::Antichess:
    case Kind::Horde:
        for (const bool side : {true, false})
            if (std::ranges::none_of(p.board, [side](char c) { return c && white(c) == side; }))
                return k == Kind::Antichess ? Outcome{true, side ? 1 : -1, "plus de pièces"} : Outcome{true, side ? -1 : 1, "horde prise"};
        break;
    case Kind::RacingKings: {
        const bool first = kingSquare(p, true) / 8 == 7, second = kingSquare(p, false) / 8 == 7;
        if (first && second)
            return {true, 0, "arrivée"};
        if (second)
            return {true, -1, "arrivée"};
        if (first && p.whiteToMove) // les Noirs ont eu leur dernier coup
            return {true, 1, "arrivée"};
        break;
    }
    case Kind::Crazyhouse:
        break;
    }
    return {};
}
// Le roi blanc est arrivé et les Noirs, au trait, ne peuvent plus l'égaler.
bool raceLost(Kind k, const Position &p, const std::vector<Move> &moves) {
    return k == Kind::RacingKings && !p.whiteToMove && kingSquare(p, true) / 8 == 7 &&
           std::ranges::none_of(moves, [&p](const Move &m) { return p.board[m.from] == 'k' && m.to / 8 == 7; });
}
} // namespace

std::string uciName(Kind kind) {
    switch (kind) {
    case Kind::Crazyhouse:
        return "crazyhouse";
    case Kind::KingOfTheHill:
        return "kingofthehill";
    case Kind::ThreeCheck:
        return "3check";
    case Kind::Atomic:
        return "atomic";
    case Kind::Antichess:
        return "antichess";
    case Kind::Horde:
        return "horde";
    case Kind::RacingKings:
        return "racingkings";
    }
    return "chess";
}

bool fromName(const std::string &name, Kind &kind) {
    for (const auto k : allKinds)
        if (uciName(k) == name) {
            kind = k;
            return true;
        }
    return false;
}

std::string Move::uci() const {
    if (from < 0)
        return std::string(1, drop) + "@" + squareName(to);
    auto text = squareName(from) + squareName(to);
    if (promotion)
        text += promotion;
    return text;
}

Position startPosition(Kind kind) {
    if (kind == Kind::Antichess)
        return parseFen(kind, std::string(startFen) + " w - - 0 1");
    if (kind == Kind::Horde)
        return parseFen(kind, "rnbqkbnr/pppppppp/8/1PP2PP1/PPPPPPPP/PPPPPPPP/PPPPPPPP/PPPPPPPP w kq - 0 1");
    if (kind == Kind::RacingKings)
        return parseFen(kind, "8/8/8/8/8/8/krbnNBRK/qrbnNBRQ w - - 0 1");
    return parseFen(kind, std::string(startFen) + (kind == Kind::Crazyhouse ? "[]" : "") + " w KQkq - " +
                              (kind == Kind::ThreeCheck ? "3+3 " : "") + "0 1");
}

Position parseFen(Kind kind, const std::string &fen) {
    std::istringstream in(fen);
    std::string placement, side, castling = "-", ep = "-";
    if (!(in >> placement >> side))
        throw std::invalid_argument("FEN incomplète");
    in >> castling >> ep;
    Position p;
    // La réserve du Crazyhouse : « …/RNBQKBNR[Pn] » ou une neuvième rangée « …/RNBQKBNR/Pn ».
    std::string pocket;
    if (const auto open = placement.find('['); open != std::string::npos) {
        pocket = placement.substr(open + 1, placement.find(']', open) - open - 1);
        placement.resize(open);
    } else if (std::count(placement.begin(), placement.end(), '/') == 8) {
        pocket = placement.substr(placement.rfind('/') + 1);
        placement.resize(placement.rfind('/'));
    }
    int rank = 7, file = 0, last = -1;
    for (const char c : placement) {
        if (c == '/') {
            if (file != 8)
                throw std::invalid_argument("rangée incomplète");
            --rank;
            file = 0;
        } else if (c == '~') {
            if (last < 0)
                throw std::invalid_argument("« ~ » sans pièce");
            p.promoted[last] = true;
        } else if (std::isdigit(static_cast<unsigned char>(c))) {
            file += c - '0';
        } else if (std::string("PNBRQKpnbrqk").find(c) != std::string::npos && rank >= 0 && file < 8) {
            last = rank * 8 + file++;
            p.board[last] = c;
        } else {
            throw std::invalid_argument("pièce inconnue");
        }
        if (file > 8)
            throw std::invalid_argument("rangée trop longue");
    }
    if (rank != 0 || file != 8)
        throw std::invalid_argument("échiquier incomplet");
    for (const char c : pocket) {
        const auto i = pocketOrder.find(kind == Kind::Crazyhouse ? char(std::toupper(c)) : 'X');
        if (i == std::string::npos)
            throw std::invalid_argument("réserve invalide");
        ++p.pocket[(white(c) ? 0 : 5) + int(i)];
    }
    if (side != "w" && side != "b")
        throw std::invalid_argument("trait invalide");
    p.whiteToMove = side == "w";
    for (const char c : castling)
        p.castling |= c == 'K' ? 1 : c == 'Q' ? 2 : c == 'k' ? 4 : c == 'q' ? 8 : 0;
    if (ep.size() == 2 && ep[0] >= 'a' && ep[0] <= 'h' && (ep[1] == '3' || ep[1] == '6'))
        p.enPassant = (ep[1] - '1') * 8 + (ep[0] - 'a');
    std::string field;
    std::vector<std::string> rest;
    while (in >> field)
        rest.push_back(field);
    // Trois échecs : « 3+3 » (échecs restant à donner) avant les compteurs, ou « +1+0 »
    // (échecs déjà donnés, à la Lichess) après eux.
    for (auto it = rest.begin(); it != rest.end();)
        if (const auto plus = it->find('+'); plus != std::string::npos) {
            if (plus == 0) {
                const auto second = it->find('+', 1);
                p.checksLeft = {3 - std::stoi(it->substr(1, second - 1)), 3 - std::stoi(it->substr(second + 1))};
            } else {
                p.checksLeft = {std::stoi(it->substr(0, plus)), std::stoi(it->substr(plus + 1))};
            }
            it = rest.erase(it);
        } else {
            ++it;
        }
    if (!rest.empty())
        p.halfmove = std::stoi(rest[0]);
    if (rest.size() > 1)
        p.fullmove = std::max(1, std::stoi(rest[1]));
    if (kind != Kind::Antichess && ((kind != Kind::Horde && kingSquare(p, true) < 0) || kingSquare(p, false) < 0))
        throw std::invalid_argument("roi manquant");
    return p;
}

std::string toFen(Kind kind, const Position &p) {
    std::string out;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const char c = p.board[rank * 8 + file];
            if (!c) {
                ++empty;
                continue;
            }
            if (empty)
                out += char('0' + empty);
            empty = 0;
            out += c;
            if (kind == Kind::Crazyhouse && p.promoted[rank * 8 + file])
                out += '~';
        }
        if (empty)
            out += char('0' + empty);
        if (rank)
            out += '/';
    }
    if (kind == Kind::Crazyhouse) {
        out += '[';
        for (int side = 0; side < 2; ++side)
            for (int i = 4; i >= 0; --i)
                out += std::string(p.pocket[side * 5 + i], colored(pocketOrder[i], side == 0));
        out += ']';
    }
    out += p.whiteToMove ? " w " : " b ";
    std::string rights;
    if (p.castling & 1)
        rights += 'K';
    if (p.castling & 2)
        rights += 'Q';
    if (p.castling & 4)
        rights += 'k';
    if (p.castling & 8)
        rights += 'q';
    out += (rights.empty() ? "-" : rights) + " " + (p.enPassant >= 0 ? squareName(p.enPassant) : "-") + " ";
    if (kind == Kind::ThreeCheck)
        out += std::to_string(p.checksLeft[0]) + "+" + std::to_string(p.checksLeft[1]) + " ";
    return out + std::to_string(p.halfmove) + " " + std::to_string(p.fullmove);
}

std::string repetitionKey(Kind kind, const Position &position) {
    auto copy = position;
    copy.halfmove = 0;
    copy.fullmove = 1;
    return toFen(kind, copy);
}

std::vector<Move> legalMoves(Kind k, const Position &p) {
    if (variantEnd(k, p).over)
        return {};
    std::vector<Move> pseudo, legal;
    pseudoMoves(k, p, pseudo);
    const bool us = p.whiteToMove;
    if (k == Kind::Antichess) {
        const auto takes = [&p](const Move &m) { return p.board[m.to] || (m.to == p.enPassant && kind(p.board[m.from]) == 'P'); };
        if (std::ranges::any_of(pseudo, takes))
            std::erase_if(pseudo, [&](const Move &m) { return !takes(m); });
        return pseudo;
    }
    for (const auto &m : pseudo) {
        const auto next = apply(k, p, m);
        if (k == Kind::Atomic) {
            if (kingSquare(next, us) < 0)
                continue; // son propre roi a sauté
            if (kingSquare(next, !us) < 0) {
                legal.push_back(m); // le roi adverse a sauté : coup gagnant
                continue;
            }
        }
        if (!kingInCheck(k, next, us) && !(k == Kind::RacingKings && kingInCheck(k, next, !us)))
            legal.push_back(m);
    }
    return legal;
}

Position play(Kind kind, const Position &position, const Move &move) {
    return apply(kind, position, move);
}

bool parseUci(Kind kind, const Position &position, const std::string &uci, Move &move) {
    for (const auto &m : legalMoves(kind, position))
        if (m.uci() == uci) {
            move = m;
            return true;
        }
    return false;
}

bool inCheck(Kind kind, const Position &position) {
    return kingInCheck(kind, position, position.whiteToMove);
}

std::string san(Kind k, const Position &p, const Move &m) {
    std::string out;
    if (m.from < 0) {
        out = std::string(1, m.drop) + "@" + squareName(m.to);
    } else {
        const char piece = kind(p.board[m.from]);
        const bool capture = p.board[m.to] || (piece == 'P' && m.to == p.enPassant);
        if (piece == 'K' && std::abs(m.to - m.from) == 2) {
            out = m.to > m.from ? "O-O" : "O-O-O";
        } else if (piece == 'P') {
            if (capture)
                out = std::string(1, char('a' + m.from % 8)) + "x";
            out += squareName(m.to);
            if (m.promotion)
                out += std::string("=") + char(std::toupper(m.promotion));
        } else {
            out = std::string(1, piece);
            bool sameFile = false, sameRank = false, ambiguous = false;
            for (const auto &other : legalMoves(k, p))
                if (other.from >= 0 && other.from != m.from && other.to == m.to &&
                    kind(p.board[other.from]) == piece) {
                    ambiguous = true;
                    sameFile |= other.from % 8 == m.from % 8;
                    sameRank |= other.from / 8 == m.from / 8;
                }
            if (ambiguous) {
                if (!sameFile)
                    out += char('a' + m.from % 8);
                else if (!sameRank)
                    out += char('1' + m.from / 8);
                else
                    out += squareName(m.from);
            }
            if (capture)
                out += 'x';
            out += squareName(m.to);
        }
    }
    const auto next = apply(k, p, m);
    const auto end = outcome(k, next);
    if (end.over && end.winner != 0)
        out += '#';
    else if (inCheck(k, next))
        out += '+';
    return out;
}

Outcome outcome(Kind kind, const Position &position) {
    if (auto end = variantEnd(kind, position); end.over)
        return end;
    const auto moves = legalMoves(kind, position);
    if (raceLost(kind, position, moves))
        return {true, 1, "arrivée"};
    if (moves.empty() && kind == Kind::Antichess)
        return {true, position.whiteToMove ? 1 : -1, "pat"}; // qui ne peut plus jouer gagne
    if (moves.empty())
        return inCheck(kind, position) ? Outcome{true, position.whiteToMove ? -1 : 1, "mat"}
                                       : Outcome{true, 0, "pat"};
    if (position.halfmove >= 100)
        return {true, 0, "50 coups"};
    return {};
}

unsigned long long perft(Kind kind, const Position &position, int depth) {
    if (depth <= 0)
        return 1;
    const auto moves = legalMoves(kind, position);
    if (depth == 1)
        return moves.size();
    unsigned long long total = 0;
    for (const auto &m : moves)
        total += perft(kind, apply(kind, position, m), depth - 1);
    return total;
}
} // namespace t64::variant

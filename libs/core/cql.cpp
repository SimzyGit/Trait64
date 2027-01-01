// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cql.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>
#include <utility>

namespace t64::cql {
namespace {
using Squares = std::uint64_t; // bit = index chess-library (a1 = 0, h8 = 63)
constexpr Squares everywhere = ~Squares(0);
// Les pièces voulues : un bit par symbole de « KQRBNPkqrbnp_ ».
constexpr std::string_view symbols = "KQRBNPkqrbnp_";
using Pieces = unsigned;
constexpr Pieces whitePieces = 0b111111, blackPieces = whitePieces << 6, emptySquare = 1u << 12;

[[noreturn]] void fail(const std::string &message) {
    throw std::invalid_argument("Requête CQL : " + message);
}
constexpr Squares bit(int square) { return Squares(1) << square; }
int squareOf(std::string_view name) { return (name[1] - '1') * 8 + (name[0] - 'a'); }
int distance(int a, int b) { return std::max(std::abs((a & 7) - (b & 7)), std::abs((a >> 3) - (b >> 3))); }
template <typename Each> void each(Squares squares, Each &&visit) {
    for (; squares; squares &= squares - 1)
        visit(std::countr_zero(squares));
}

chess::PieceType typeAt(int symbol) {
    using chess::PieceType;
    static constexpr std::array<PieceType::underlying, 6> types{PieceType::KING,   PieceType::QUEEN,  PieceType::ROOK,
                                                                PieceType::BISHOP, PieceType::KNIGHT, PieceType::PAWN};
    return types[size_t(symbol % 6)];
}
// Les cases où se trouve l'une des pièces voulues.
Squares occupied(const chess::Board &board, Pieces pieces) {
    Squares out = pieces & emptySquare ? ~board.occ().getBits() : 0;
    for (const auto &[mask, color] : {std::pair{whitePieces, chess::Color(chess::Color::WHITE)},
                                      std::pair{blackPieces, chess::Color(chess::Color::BLACK)}}) {
        if ((pieces & mask) == mask) {
            out |= board.us(color).getBits();
            continue;
        }
        for (int i = mask == whitePieces ? 0 : 6, end = i + 6; i < end; ++i)
            if (pieces >> i & 1)
                out |= board.pieces(typeAt(i), color).getBits();
    }
    return out;
}

// Retourner, décaler, renverser : ce qu'une requête transformée lit à la place de ses cases.
struct Transform {
    std::array<int, 4> turn{1, 0, 0, 1}; // (colonne, rangée) → deux combinaisons
    int dx = 0, dy = 0;
    bool colours = false;
    bool plain() const { return turn == std::array<int, 4>{1, 0, 0, 1} && !dx && !dy && !colours; }
    // Les coordonnées sont prises autour du centre (−7 à 7) pour que les rotations tombent juste.
    Squares squares(Squares from) const {
        Squares out = 0;
        each(from, [&](int square) {
            const int x = 2 * (square & 7) - 7, y = 2 * (square >> 3) - 7;
            const int file = (turn[0] * x + turn[1] * y + 7) / 2 + dx, rank = (turn[2] * x + turn[3] * y + 7) / 2 + dy;
            if (file >= 0 && file < 8 && rank >= 0 && rank < 8)
                out |= bit(rank * 8 + file);
        });
        return out;
    }
    std::pair<int, int> direction(int x, int y) const { return {turn[0] * x + turn[1] * y, turn[2] * x + turn[3] * y}; }
    Pieces pieces(Pieces from) const {
        return colours ? (from & whitePieces) << 6 | (from & blackPieces) >> 6 | (from & emptySquare) : from;
    }
    // « Celle-ci d'abord, puis celle qui l'entoure. »
    Transform inside(const Transform &outer) const {
        Transform out;
        const auto &a = outer.turn;
        out.turn = {a[0] * turn[0] + a[1] * turn[2], a[0] * turn[1] + a[1] * turn[3], a[2] * turn[0] + a[3] * turn[2],
                    a[2] * turn[1] + a[3] * turn[3]};
        out.dx = a[0] * dx + a[1] * dy + outer.dx;
        out.dy = a[2] * dx + a[3] * dy + outer.dy;
        out.colours = colours != outer.colours;
        return out;
    }
};

struct Value {
    enum Kind { Truth, Set, Number, Text, Position } kind = Truth;
    bool ok = false;
    Squares set = 0;
    long number = 0;
    std::string text;
    static Value truth(bool b) { return {Truth, b, 0, 0, {}}; }
    static Value squares(Squares s) { return {Set, s != 0, s, 0, {}}; }
    static Value count(long n) { return {Number, true, 0, n, {}}; }
    static Value place(int node) { return {Position, node >= 0, 0, node, {}}; }
    static Value nothing(Kind kind) { return {kind, false, 0, 0, {}}; }
};

struct Bound {
    Value value;
    int node = -1; // une pièce suivie : la position où elle a été nommée
};
constexpr int unset = -2; // une variable « persistent » qui n'a encore rien reçu
struct Context {
    const Reader &reader;
    int node;
    std::vector<Bound> variables;
    Transform transform{};
    bool lost = false; // un décalage a poussé toute une désignation hors de l'échiquier
    const chess::Board &board() const { return reader.board(node); }
    const Node &here() const { return reader.game().nodes[size_t(node)]; }
};
} // namespace

struct Filter {
    virtual ~Filter() = default;
    virtual Value eval(Context &context) const = 0;
    virtual Value::Kind kind() const { return Value::Truth; }
};

namespace {
using Part = std::unique_ptr<Filter>;

// Chaque partie a son compte d'évaluations : une requête maladroite s'arrête au lieu de tourner.
bool spend(Context &c) { return --const_cast<Reader &>(c.reader).budget >= 0; }
// Vrai si `old` précède `young` dans la même suite de coups.
bool ancestor(const Context &c, long old, long young) {
    const auto &nodes = c.reader.game().nodes;
    for (long at = nodes[size_t(young)].parent; at >= 0; at = nodes[size_t(at)].parent)
        if (at == old)
            return true;
    return false;
}

// Se placer ailleurs dans la partie, le temps d'une question.
struct Visit {
    Context &context;
    int back;
    Visit(Context &c, int node) : context(c), back(c.node) { c.node = node; }
    ~Visit() { context.node = back; }
};

struct Designator final : Filter {
    Pieces pieces;
    Squares squares;
    Designator(Pieces p, Squares s) : pieces(p), squares(s) {}
    Value::Kind kind() const override { return Value::Set; }
    Squares cases(Context &c) const {
        if (squares == everywhere || c.transform.plain())
            return squares;
        const auto moved = c.transform.squares(squares);
        c.lost = c.lost || !moved;
        return moved;
    }
    Value eval(Context &c) const override {
        return Value::squares(occupied(c.board(), c.transform.pieces(pieces)) & cases(c));
    }
};
struct Lambda final : Filter {
    std::function<Value(Context &)> body;
    Value::Kind gives;
    Lambda(Value::Kind k, std::function<Value(Context &)> b) : body(std::move(b)), gives(k) {}
    Value::Kind kind() const override { return gives; }
    Value eval(Context &c) const override { return body(c); }
};
struct All final : Filter {
    std::vector<Part> parts;
    Value::Kind kind() const override { return parts.empty() ? Value::Truth : parts.back()->kind(); }
    Value eval(Context &c) const override {
        Value last = Value::truth(true);
        for (const auto &part : parts)
            if (last = part->eval(c); !last.ok)
                return Value::nothing(kind());
        return last;
    }
};

Squares attackersOf(const chess::Board &board, int square) {
    Squares out = 0;
    for (const auto color : {chess::Color::WHITE, chess::Color::BLACK})
        out |= chess::attacks::attackers(board, color, chess::Square(square)).getBits();
    return out;
}
bool light(int square) { return ((square >> 3) + (square & 7)) % 2 == 1; }

// Où se retrouve, après `move`, la pièce qui était en `square` (-1 : prise). `back` remonte.
int follow(const chess::Board &before, std::string_view move, int square, bool back) {
    if (move.size() < 4)
        return square;
    const int from = squareOf(move.substr(0, 2)), to = squareOf(move.substr(2, 2));
    int king = from, kingTo = to, rook = -1, rookTo = -1;
    const auto piece = before.at(chess::Square(from));
    const bool ontoRook = before.at(chess::Square(to)) != chess::Piece::NONE &&
                          before.at(chess::Square(to)).color() == piece.color();
    if (piece.type() == chess::PieceType::KING && (ontoRook || distance(from, to) > 1)) {
        const bool shortSide = to > from;
        const int row = from & ~7;
        kingTo = row + (shortSide ? 6 : 2);
        rookTo = row + (shortSide ? 5 : 3);
        rook = ontoRook ? to : row + (shortSide ? 7 : 0);
    }
    if (back)
        return square == kingTo ? king : square == rookTo ? rook : square;
    if (square == king)
        return kingTo;
    if (square == rook)
        return rookTo;
    if (square == to && rook < 0)
        return -1;
    // En passant : le pion pris n'est pas sur la case d'arrivée.
    if (piece.type() == chess::PieceType::PAWN && (from & 7) != (to & 7) &&
        before.at(chess::Square(to)) == chess::Piece::NONE && square == (from & ~7) + (to & 7))
        return -1;
    return square;
}
Squares tracked(const Context &c, const Bound &bound) {
    if (bound.node < 0 || bound.node == c.node || !bound.value.set)
        return bound.value.set;
    const auto &nodes = c.reader.game().nodes;
    int square = std::countr_zero(bound.value.set);
    std::vector<int> path;
    for (int at = c.node; at >= 0 && at != bound.node; at = nodes[size_t(at)].parent)
        path.push_back(at);
    if (path.empty() || nodes[size_t(path.back())].parent == bound.node) {
        for (auto it = path.rbegin(); it != path.rend() && square >= 0; ++it)
            square = follow(c.reader.board(nodes[size_t(*it)].parent), nodes[size_t(*it)].uci, square, false);
        return square < 0 ? 0 : bit(square);
    }
    for (int at = bound.node; at >= 0; at = nodes[size_t(at)].parent) { // plus tôt dans la partie
        if (at == c.node)
            return bit(square);
        if (nodes[size_t(at)].parent >= 0)
            square = follow(c.reader.board(nodes[size_t(at)].parent), nodes[size_t(at)].uci, square, true);
    }
    return 0; // une autre variante : la pièce n'y est pas suivie
}

struct Move final : Filter {
    Part from, to, promoted, captured;
    std::shared_ptr<Filter> after; // « Q--h7(mate) » : ce qui doit être vrai une fois le coup joué
    bool written = false, takes = false; // écrit « A--B » ; « B[x]h7 »
    bool previous = false, legal = false, castle = false, shortCastle = false, longCastle = false, enPassant = false,
         counted = false, primary = false, secondary = false;
    Value::Kind kind() const override { return counted ? Value::Number : Value::Set; }
    // `c` est placé sur la position d'où part le coup.
    bool fits(Context &c, std::string_view uci) const {
        if (uci.size() < 4)
            return false;
        const auto &board = c.board();
        const int a = squareOf(uci.substr(0, 2)), b = squareOf(uci.substr(2, 2));
        const auto piece = board.at(chess::Square(a)), target = board.at(chess::Square(b));
        const bool king = piece.type() == chess::PieceType::KING;
        const bool own = target != chess::Piece::NONE && target.color() == piece.color();
        const bool castling = king && (own || distance(a, b) > 1);
        const int landing = castling ? (a & ~7) + (b > a ? 6 : 2) : b;
        const bool passing = piece.type() == chess::PieceType::PAWN && (a & 7) != (b & 7) && target == chess::Piece::NONE;
        if ((castle && !castling) || (shortCastle && !(castling && b > a)) || (longCastle && !(castling && b < a)) ||
            (enPassant && !passing))
            return false;
        if (from && !(from->eval(c).set & bit(a)))
            return false;
        if (to) {
            // « to e4 » nomme la case ; « to n » la pièce prise, ou « _ » une case vide.
            const auto *place = dynamic_cast<const Designator *>(to.get());
            const auto aims = place && place->squares != everywhere ? place->cases(c) : to->eval(c).set;
            if (!(aims & bit(landing)))
                return false;
        }
        if (captured || takes) {
            const int taken = passing ? (a & ~7) + (b & 7) : castling ? -1 : b;
            if (taken < 0 || board.at(chess::Square(taken)) == chess::Piece::NONE ||
                (captured && !(captured->eval(c).set & bit(taken))))
                return false;
        }
        if (promoted) {
            const auto *wanted = dynamic_cast<const Designator *>(promoted.get());
            const auto symbol = uci.size() > 4 ? symbols.find(char(std::toupper(uci[4]))) : std::string_view::npos;
            if (symbol == std::string_view::npos || !wanted || !(wanted->pieces & (0b1000001u << symbol)))
                return false;
        }
        return true;
    }
    // Le coup qui mène d'ici à `child`.
    bool plays(Context &c, int child) const {
        if (!fits(c, c.reader.game().nodes[size_t(child)].uci))
            return false;
        const Visit visit(c, child);
        return !after || after->eval(c).ok;
    }
    Value eval(Context &c) const override {
        const auto &nodes = c.reader.game().nodes;
        long found = 0;
        Squares origins = 0;
        const auto note = [&](std::string_view uci) {
            if (fits(c, uci)) {
                ++found;
                origins |= bit(squareOf(uci));
            }
        };
        if (legal) {
            chess::Movelist moves;
            chess::movegen::legalmoves(moves, c.board());
            for (const auto &move : moves)
                note(chess::uci::moveToUci(move, c.board().chess960()));
        } else if (previous) {
            const int parent = nodes[size_t(c.node)].parent;
            const auto &played = nodes[size_t(c.node)].uci;
            if (parent < 0)
                return counted ? Value::count(0) : Value::nothing(Value::Set);
            const Visit visit(c, parent);
            note(played);
        } else {
            const auto &next = nodes[size_t(c.node)].children;
            for (size_t i = 0; i < next.size(); ++i)
                if (!(primary && i) && !(secondary && !i) && (!after || plays(c, next[i])))
                    note(nodes[size_t(next[i])].uci);
        }
        return counted ? Value::count(found) : Value::squares(origins);
    }
};

// « line » : une expression régulière dont les lettres sont des positions successives.
struct Step {
    Part filter; // nul pour un groupe
    std::vector<Step> group;
    int least = 1, most = 1;
};
struct Line final : Filter {
    std::vector<Step> steps;
    bool backward = false, primary = false, secondary = false, singleColour = false, fromNext = false;
    Value::Kind kind() const override { return Value::Number; }

    using Then = std::function<long(int node, long length)>; // -1 : cette suite ne mène à rien
    long moves(Context &c, int node, long length, int left, const Then &then) const {
        const auto &nodes = c.reader.game().nodes;
        if (left == 0)
            return then(node, length);
        if (backward) {
            const int parent = nodes[size_t(node)].parent;
            return parent < 0 ? then(-1, length) : moves(c, parent, length, left - 1, then);
        }
        const auto &next = nodes[size_t(node)].children;
        long best = next.empty() || (secondary && next.size() < 2) ? then(-1, length) : -1;
        for (size_t i = 0; i < next.size(); ++i)
            if (!(primary && i) && !(secondary && !i))
                best = std::max(best, moves(c, next[i], length, left - 1, then));
        return best;
    }
    long run(Context &c, const std::vector<Step> &list, size_t at, int node, long length, const Then &then) const {
        return at == list.size() ? then(node, length)
                                 : repeat(c, list[at], 0, node, length,
                                          [&, at](int n, long l) { return run(c, list, at + 1, n, l, then); });
    }
    long repeat(Context &c, const Step &step, int done, int node, long length, const Then &then) const {
        if (!spend(c))
            return -1;
        long best = done >= step.least ? then(node, length) : -1;
        if (done >= step.most || node < 0)
            return best;
        if (!step.filter)
            return std::max(best, run(c, step.group, 0, node, length, [&, done, length](int n, long l) {
                                return l == length ? -1 : repeat(c, step, done + 1, n, l, then);
                            }));
        {
            const Visit visit(c, node);
            if (!step.filter->eval(c).ok)
                return best;
        }
        return std::max(best, moves(c, node, length + 1, singleColour ? 2 : 1, [&, done](int n, long l) {
                            return repeat(c, step, done + 1, n, l, then);
                        }));
    }
    Value eval(Context &c) const override {
        const Then end = [](int, long length) { return length; };
        const long length = fromNext ? moves(c, c.node, 0, 1, [&](int n, long l) { return n < 0 ? -1 : run(c, steps, 0, n, l, end); })
                                     : run(c, steps, 0, c.node, 0, end);
        return length < 0 ? Value::nothing(Value::Number) : Value::count(length);
    }
};

// « path » : une suite de coups, et ce qui est vrai entre eux. « B[x]h7 check K[x]h7 N--g5 check ».
struct Leg {
    std::unique_ptr<Move> move;
    Part filter; // l'un, l'autre, ou un groupe
    std::vector<Leg> group;
    int least = 1, most = 1;
};
struct Path final : Filter {
    std::vector<Leg> legs;
    bool primary = false, first = false, last = false;
    Value::Kind kind() const override { return last ? Value::Position : Value::Number; }

    using Then = std::function<bool(int node, long length)>; // vrai : inutile de chercher plus loin
    bool run(Context &c, const std::vector<Leg> &list, size_t at, int node, long length, const Then &then) const {
        return at == list.size() ? then(node, length)
                                 : repeat(c, list[at], 0, node, length,
                                          [&, at](int n, long l) { return run(c, list, at + 1, n, l, then); });
    }
    bool repeat(Context &c, const Leg &leg, int done, int node, long length, const Then &then) const {
        if (!spend(c) || (done >= leg.least && then(node, length)))
            return true;
        if (done >= leg.most)
            return false;
        // Un tour qui ne joue aucun coup se répéterait sans fin.
        const Then again = [&, done, length](int n, long l) {
            return l == length && done >= leg.least ? false : repeat(c, leg, done + 1, n, l, then);
        };
        if (!leg.move && !leg.filter)
            return run(c, leg.group, 0, node, length, again);
        if (leg.filter) {
            {
                const Visit visit(c, node);
                if (!leg.filter->eval(c).ok)
                    return false;
            }
            return again(node, length);
        }
        const auto &next = c.reader.game().nodes[size_t(node)].children;
        for (size_t i = 0; i < next.size() && !(primary && i); ++i) {
            bool played;
            {
                const Visit visit(c, node);
                played = leg.move->plays(c, next[i]);
            }
            if (played && again(next[i], length + 1))
                return true;
        }
        return false;
    }
    Value eval(Context &c) const override {
        long best = -1;
        int end = -1;
        run(c, legs, 0, c.node, 0, [&](int node, long length) {
            if (length > best)
                best = length, end = node;
            return first;
        });
        return best < 0 ? Value::nothing(kind()) : last ? Value::place(end) : Value::count(best);
    }
};

struct Find final : Filter {
    Part inner;
    bool backward = false;
    long least = 1, most = -1;
    bool counted = false;
    Value::Kind kind() const override { return counted ? Value::Number : Value::Truth; }
    Value eval(Context &c) const override {
        const auto &nodes = c.reader.game().nodes;
        long found = 0;
        std::vector<int> open{c.node};
        while (!open.empty() && spend(c)) {
            const int node = open.back();
            open.pop_back();
            {
                const Visit visit(c, node);
                found += inner->eval(c).ok;
            }
            if (found && !counted)
                return Value::truth(true);
            if (!backward)
                open.insert(open.end(), nodes[size_t(node)].children.begin(), nodes[size_t(node)].children.end());
            else if (nodes[size_t(node)].parent >= 0)
                open.push_back(nodes[size_t(node)].parent);
        }
        if (found < least || (most >= 0 && found > most))
            return Value::nothing(kind());
        return counted ? Value::count(found) : Value::truth(true);
    }
};

struct Turned final : Filter {
    std::vector<Transform> variants;
    Part inner;
    Value::Kind kind() const override { return inner->kind(); }
    Value eval(Context &c) const override {
        Value best = Value::nothing(kind());
        const auto outer = c.transform;
        const bool lost = c.lost;
        for (const auto &variant : variants) {
            c.transform = variant.inside(outer);
            c.lost = false;
            const auto value = inner->eval(c);
            if (!value.ok || c.lost)
                continue;
            if (!best.ok)
                best = value;
            best.set |= value.set;
            best.number = std::max(best.number, value.number);
            if (value.kind == Value::Truth)
                break;
        }
        c.transform = outer;
        c.lost = lost;
        return best;
    }
};

using Way = std::pair<int, int>;
constexpr std::array<Way, 8> compass{{{0, 1}, {0, -1}, {-1, 0}, {1, 0}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}}};
const std::map<std::string_view, std::vector<Way>> &directions() {
    static const std::map<std::string_view, std::vector<Way>> all = [] {
        std::map<std::string_view, std::vector<Way>> d{
            {"up", {{0, 1}}},         {"north", {{0, 1}}},      {"down", {{0, -1}}},      {"south", {{0, -1}}},
            {"left", {{-1, 0}}},      {"west", {{-1, 0}}},      {"right", {{1, 0}}},      {"east", {{1, 0}}},
            {"northeast", {{1, 1}}},  {"northwest", {{-1, 1}}}, {"southeast", {{1, -1}}}, {"southwest", {{-1, -1}}}};
        d["vertical"] = {compass[0], compass[1]};
        d["horizontal"] = {compass[2], compass[3]};
        d["orthogonal"] = {compass.begin(), compass.begin() + 4};
        d["diagonal"] = {compass.begin() + 4, compass.end()};
        d["anydirection"] = {compass.begin(), compass.end()};
        return d;
    }();
    return all;
}
// La case à `steps` pas, ou -1 hors de l'échiquier.
int walk(int square, Way way, int steps) {
    const int file = (square & 7) + way.first * steps, rank = (square >> 3) + way.second * steps;
    return file < 0 || file > 7 || rank < 0 || rank > 7 ? -1 : rank * 8 + file;
}

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return text;
}
bool within(const std::string &text, const std::string &wanted) { return lower(text).find(wanted) != std::string::npos; }
std::string tagOf(const Context &c, const std::string &name) {
    const auto &tags = c.reader.game().tags;
    const auto it = tags.find(name);
    return it == tags.end() ? std::string() : it->second;
}
std::optional<long> numberIn(const std::string &text, size_t digits = 9) {
    size_t end = 0;
    while (end < text.size() && end < digits && std::isdigit(static_cast<unsigned char>(text[end])))
        ++end;
    return end ? std::optional<long>(std::stol(text.substr(0, end))) : std::nullopt;
}

class Parser {
  public:
    explicit Parser(std::string_view text) : text_(text) {}
    size_t variables() const { return kinds_.size(); }
    const std::vector<size_t> &persistent() const { return persistent_; }

    Part query() {
        // Une requête tient en quelques lignes ; la borne évite qu'un texte collé par erreur
        // (ou mille « not » imbriqués) ne fasse déborder la pile.
        if (text_.size() > 16384)
            fail("trop longue (16 384 caractères au plus).");
        auto all = std::make_unique<All>();
        skip();
        if (peek("cql") && after(3) == '(')
            header(*all);
        const auto filters = all->parts.size();
        sequence(*all, '\0');
        if (at_ < text_.size())
            fail("« " + std::string(1, text_[at_]) + " » inattendu.");
        if (all->parts.empty() || (all->parts.size() == filters && !filters))
            fail("rien à chercher.");
        return all;
    }

  private:
    std::string_view text_;
    size_t at_ = 0;
    int depth_ = 0;
    std::map<std::string, size_t> names_;
    std::vector<Value::Kind> kinds_;
    std::vector<size_t> persistent_;
    // Une fonction est son texte, relu à chaque appel avec ses arguments sous leurs noms.
    struct Function {
        std::vector<std::string> names;
        std::string_view body;
    };
    std::map<std::string, Function> functions_;
    int calls_ = 0;

    char next(size_t offset = 0) const { return at_ + offset < text_.size() ? text_[at_ + offset] : '\0'; }
    char after(size_t offset) const {
        size_t i = at_ + offset;
        while (i < text_.size() && std::isspace(static_cast<unsigned char>(text_[i])))
            ++i;
        return i < text_.size() ? text_[i] : '\0';
    }
    void skip() {
        while (at_ < text_.size()) {
            if (std::isspace(static_cast<unsigned char>(text_[at_])))
                ++at_;
            else if (text_.substr(at_, 2) == "//") // commentaire jusqu'à la fin de la ligne
                at_ = std::min(text_.size(), text_.find('\n', at_));
            else if (text_.substr(at_, 2) == "/*") {
                const auto end = text_.find("*/", at_ + 2);
                if (end == std::string_view::npos)
                    fail("commentaire non fermé.");
                at_ = end + 2;
            } else
                break;
        }
    }
    static bool letter(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
    static bool digit(char c) { return std::isdigit(static_cast<unsigned char>(c)); }
    std::string word() {
        skip();
        size_t end = at_;
        while (end < text_.size() && (letter(text_[end]) || (end > at_ && digit(text_[end]))))
            ++end;
        return std::string(text_.substr(at_, end - at_));
    }
    bool peek(std::string_view keyword) { return word() == keyword; }
    bool take(std::string_view keyword) {
        if (!peek(keyword))
            return false;
        at_ += keyword.size();
        return true;
    }
    bool sign(std::string_view text) {
        skip();
        if (text_.substr(at_, text.size()) != text)
            return false;
        at_ += text.size();
        return true;
    }
    void expect(char c) {
        if (!sign(std::string_view(&c, 1)))
            fail(std::string("« ") + c + " » attendu.");
    }
    std::optional<long> number() {
        skip();
        const bool minus = next() == '-' && digit(next(1));
        if (!minus && !digit(next()))
            return std::nullopt;
        if (minus)
            ++at_;
        long value = 0;
        while (digit(next())) {
            if (value > 99'999'999)
                fail("nombre trop grand.");
            value = value * 10 + (text_[at_++] - '0');
        }
        return minus ? -value : value;
    }
    // Un texte entre guillemets, ou le mot qui suit.
    std::string text() {
        skip();
        if (next() != '"') {
            size_t end = at_;
            while (end < text_.size() && !std::isspace(static_cast<unsigned char>(text_[end])) && text_[end] != ')' &&
                   text_[end] != '}')
                ++end;
            if (end == at_)
                fail("un texte était attendu.");
            const auto out = std::string(text_.substr(at_, end - at_));
            at_ = end;
            return out;
        }
        const auto end = text_.find('"', at_ + 1);
        if (end == std::string_view::npos)
            fail("guillemets non fermés.");
        const auto out = std::string(text_.substr(at_ + 1, end - at_ - 1));
        at_ = end + 1;
        return out;
    }
    static Part make(Value::Kind kind, std::function<Value(Context &)> body) {
        return std::make_unique<Lambda>(kind, std::move(body));
    }
    static Part truth(std::function<bool(Context &)> body) {
        return make(Value::Truth, [body = std::move(body)](Context &c) { return Value::truth(body(c)); });
    }
    // std::function veut des corps copiables : les morceaux y entrent partagés.
    static std::shared_ptr<Filter> share(Part part) { return std::shared_ptr<Filter>(std::move(part)); }
    static void want(const Part &part, Value::Kind kind, const char *what) {
        if (part->kind() != kind)
            fail(std::string("« ") + what + (kind == Value::Number ? " » attend un nombre." : " » attend des pièces ou des cases."));
    }

    // cql(input parties.pgn player "Tal" year 1957 1962) : ce qui filtre est gardé, ce qui
    // concerne les fichiers ne sert pas ici.
    void header(All &all) {
        at_ += 3;
        expect('(');
        for (skip(); next() != ')'; skip()) {
            if (at_ >= text_.size())
                fail("parenthèse de « cql( » non fermée.");
            const auto name = word();
            if (name == "player" || name == "result" || name == "event" || name == "site" || name == "year" || name == "elo") {
                auto filter = unit();
                if (filter->kind() == Value::Number) {
                    const auto low = number(), high = number();
                    if (!low)
                        fail("« " + name + " » attend un nombre.");
                    filter = truth([value = share(std::move(filter)), low = *low, high = high.value_or(*low + (name == "elo" ? 100000 : 0))](Context &c) {
                        const auto v = value->eval(c);
                        return v.ok && v.number >= low && v.number <= high;
                    });
                }
                all.parts.push_back(std::move(filter));
            } else
                text();
        }
        ++at_;
    }

    void sequence(All &all, char closing) {
        for (skip(); at_ < text_.size() && next() != closing; skip())
            all.parts.push_back(expression());
    }
    Part expression() {
        struct Depth {
            int &depth;
            explicit Depth(int &d) : depth(d) {
                if (++depth > 64)
                    fail("trop d'imbrications.");
            }
            ~Depth() { --depth; }
        } guard(depth_);
        auto left = conjunction();
        while (take("or")) {
            const auto gives = left->kind();
            left = make(gives, [a = share(std::move(left)), b = share(conjunction())](Context &c) {
                auto value = a->eval(c);
                return value.ok ? value : b->eval(c);
            });
        }
        return left;
    }
    Part conjunction() {
        auto left = comparison();
        while (take("and"))
            left = make(Value::Truth, [a = share(std::move(left)), b = share(comparison())](Context &c) {
                return Value::truth(a->eval(c).ok && b->eval(c).ok);
            });
        return left;
    }
    Part comparison() {
        auto left = sum();
        for (const char *op : {"==", "!=", "<>", "<=", ">=", "<", ">"}) {
            skip();
            if (text_.substr(at_, 3) == "<--" || !sign(op))
                continue;
            auto right = sum();
            if (left->kind() != right->kind() || left->kind() == Value::Truth)
                fail(std::string("« ") + op + " » compare deux nombres, deux textes ou deux ensembles de cases.");
            const std::string sign = op;
            if (left->kind() == Value::Position)
                return truth([a = share(std::move(left)), b = share(std::move(right)), sign](Context &c) {
                    const auto x = a->eval(c), y = b->eval(c);
                    if (!x.ok || !y.ok)
                        return false;
                    const bool same = x.number == y.number;
                    if (sign == "==" || sign == "!=" || sign == "<>")
                        return same == (sign == "==");
                    return (same && sign.size() == 2) || (sign[0] == '<' ? ancestor(c, x.number, y.number) : ancestor(c, y.number, x.number));
                });
            return truth([a = share(std::move(left)), b = share(std::move(right)), sign](Context &c) {
                const auto x = a->eval(c), y = b->eval(c);
                if (x.kind != Value::Set && (!x.ok || !y.ok))
                    return false;
                const auto order = x.kind == Value::Number ? x.number <=> y.number
                                   : x.kind == Value::Set  ? (x.set == y.set ? 0 <=> 0 : x.set < y.set ? 0 <=> 1 : 1 <=> 0)
                                                           : x.text.compare(y.text) <=> 0;
                return sign == "==" ? order == 0 : sign == "!=" || sign == "<>" ? order != 0 : sign == "<=" ? order <= 0
                     : sign == ">=" ? order >= 0 : sign == "<" ? order < 0 : order > 0;
            });
        }
        return left;
    }
    Part arithmetic(Part left, char op, Part right) {
        const char name[] = {op, '\0'};
        want(left, Value::Number, name);
        want(right, Value::Number, name);
        return make(Value::Number, [a = share(std::move(left)), b = share(std::move(right)), op](Context &c) {
            const auto x = a->eval(c), y = b->eval(c);
            if (!x.ok || !y.ok || ((op == '/' || op == '%') && !y.number))
                return Value::nothing(Value::Number);
            return Value::count(op == '+'   ? x.number + y.number
                                : op == '-' ? x.number - y.number
                                : op == '*' ? x.number * y.number
                                : op == '/' ? x.number / y.number
                                            : x.number % y.number);
        });
    }
    Part sum() {
        auto left = product();
        while (left->kind() == Value::Number) {
            skip();
            const char op = next();
            if ((op != '+' && op != '-') || (op == '-' && (next(1) == '-' || next(1) == '>')) || (op == '+' && quantified()))
                break;
            ++at_;
            left = arithmetic(std::move(left), op, product());
        }
        return left;
    }
    Part product() {
        auto left = sets();
        while (left->kind() == Value::Number) {
            skip();
            const char op = next();
            if ((op != '*' && op != '/' && op != '%') || (op == '*' && quantified()))
                break;
            ++at_;
            left = arithmetic(std::move(left), op, sets());
        }
        return left;
    }
    // Après « + » ou « * » : la suite d'un « line » (« --> », « ) », fin) et non un nombre.
    bool quantified() const {
        const char then = after(1);
        return then == '\0' || then == '-' || then == '<' || then == ')' || then == '}';
    }
    Part sets() {
        auto left = relation();
        for (;;) {
            skip();
            const char op = next();
            if (op != '&' && op != '|')
                return left->kind() == Value::Set && dashAhead() && glued() ? dash(std::move(left)) : std::move(left);
            ++at_;
            auto right = relation();
            const char name[] = {op, '\0'};
            want(left, Value::Set, name);
            want(right, Value::Set, name);
            left = make(Value::Set, [a = share(std::move(left)), b = share(std::move(right)), op](Context &c) {
                const auto x = a->eval(c).set, y = b->eval(c).set;
                return Value::squares(op == '&' ? x & y : x | y);
            });
        }
    }
    // « P--e4 », « B[x]h7(check) », « P--d8=Q » : un coup écrit comme une notation. Comme dans CQL,
    // ce qui se rapporte au trait le touche : « Bd3 -- » est un fou en d3, puis n'importe quel coup.
    bool dashAhead() const {
        return (text_.substr(at_, 2) == "--" && next(2) != '>') || text_.substr(at_, 3) == "[x]";
    }
    bool glued() const { return at_ > 0 && !std::isspace(static_cast<unsigned char>(text_[at_ - 1])); }
    std::unique_ptr<Move> dash(Part from) {
        auto move = std::make_unique<Move>();
        move->from = std::move(from);
        move->written = true;
        move->takes = next() == '[';
        at_ += move->takes ? 3 : 2;
        if (letter(next()) || next() == '[') {
            const auto known = letter(next()) ? names_.find(word()) : names_.end();
            move->to = known != names_.end() ? variable(known) : designator();
        }
        if (next() == '=' && next(1) != '=') {
            ++at_;
            skip();
            if (next() == '"')
                move->promoted = Parser("[" + text() + "]").designator();
            else
                move->promoted = designator();
        }
        if (glued() && next() == '(')
            move->after = share(group(')'));
        return move;
    }
    Part relation() {
        auto left = unit();
        for (;;) {
            const auto name = word();
            if (name != "attacks" && name != "attackedby" && name != "on" && name != "in")
                return left;
            if (name == "in" && left->kind() != Value::Set)
                return left;
            at_ += name.size();
            auto right = unit();
            want(left, Value::Set, name.c_str());
            want(right, Value::Set, name.c_str());
            left = make(Value::Set, [a = share(std::move(left)), b = share(std::move(right)), name](Context &c) {
                const auto x = a->eval(c).set, y = b->eval(c).set;
                if (name == "on" || name == "in")
                    return Value::squares(x & y);
                Squares out = 0;
                if (name == "attacks") // celles de gauche qui attaquent l'une de celles de droite
                    each(x ? y : 0, [&](int square) { out |= attackersOf(c.board(), square) & x; });
                else
                    each(y ? x : 0, [&](int square) { out |= attackersOf(c.board(), square) & y ? bit(square) : 0; });
                return Value::squares(out);
            });
        }
    }

    Part group(char closing) {
        ++at_;
        auto all = std::make_unique<All>();
        sequence(*all, closing);
        if (next() != closing)
            fail(closing == '}' ? "accolade non fermée." : "parenthèse non fermée.");
        ++at_;
        if (all->parts.empty())
            fail("groupe vide.");
        return all->parts.size() == 1 ? std::move(all->parts.front()) : std::move(all);
    }

    Part unit() {
        struct Depth {
            int &depth;
            explicit Depth(int &d) : depth(d) {
                if (++depth > 64)
                    fail("trop d'imbrications.");
            }
            ~Depth() { --depth; }
        } guard(depth_);
        skip();
        if (next() == '{')
            return group('}');
        if (next() == '(')
            return group(')');
        if (next() == '"')
            return make(Value::Text, [value = text()](Context &) { return Value{Value::Text, true, 0, 0, value}; });
        if (next() == '.') { // toutes les cases
            ++at_;
            return make(Value::Set, [](Context &) { return Value::squares(everywhere); });
        }
        if (digit(next()) || (next() == '-' && digit(next(1))))
            return make(Value::Number, [n = *number()](Context &) { return Value::count(n); });
        if (next() == '#') {
            ++at_;
            auto set = unit();
            want(set, Value::Set, "#");
            return make(Value::Number, [s = share(std::move(set))](Context &c) { return Value::count(std::popcount(s->eval(c).set)); });
        }
        if (next() == '~') {
            ++at_;
            auto set = unit();
            want(set, Value::Set, "~");
            return make(Value::Set, [s = share(std::move(set))](Context &c) { return Value::squares(~s->eval(c).set); });
        }
        if (dashAhead())
            return dash(nullptr);
        const auto name = word();
        if (const auto called = functions_.find(name); called != functions_.end())
            return call(called->first, called->second);
        if (const auto known = names_.find(name); known != names_.end() && !assigns(name)) {
            if (kinds_[known->second] == Value::Number)
                if (const char op = after(name.size()); op && std::strchr("+-*/%", op) && compound(name))
                    return change(known, op);
            return placed(variable(known));
        }
        if (auto filter = keyword(name))
            return filter;
        if (assigns(name))
            return assignment(name);
        // Les mots de plus d'une lettre qui ne sont pas des désignateurs (« Ra1 » en est un).
        if (name.size() > 1 && !designates(name))
            fail("« " + name + " » n'est pas compris par Trait64.");
        return designator();
    }
    static bool designates(const std::string &name) {
        const auto square = [&](size_t from) {
            const auto rest = name.substr(from);
            return !rest.empty() && rest[0] >= 'a' && rest[0] <= 'h' && (rest.size() == 1 || (rest[1] >= '1' && rest[1] <= '8'));
        };
        return square(0) || (std::strchr("KQRBNPkqrbnpAa_", name[0]) && square(1));
    }
    // « x += 1 » : l'opérateur, tout de suite suivi de son signe égal.
    bool compound(const std::string &name) const {
        size_t i = at_ + name.size();
        while (i < text_.size() && std::isspace(static_cast<unsigned char>(text_[i])))
            ++i;
        return i + 1 < text_.size() && text_[i + 1] == '=' && (i + 2 >= text_.size() || text_[i + 2] != '=');
    }
    Part change(std::map<std::string, size_t>::iterator known, char op) {
        const auto slot = known->second;
        auto before = variable(known);
        skip();
        at_ += 2;
        auto value = arithmetic(std::move(before), op, sum());
        return truth([v = share(std::move(value)), slot](Context &c) {
            const auto now = v->eval(c);
            if (now.ok)
                c.variables[slot] = {now, -1};
            return now.ok;
        });
    }
    // « x:filtre » : la même question, posée à la position x.
    Part placed(Part where) {
        if (where->kind() != Value::Position || after(0) != ':')
            return where;
        skip();
        ++at_;
        auto asked = unitOrRelation();
        const auto gives = asked->kind();
        return make(gives, [w = share(std::move(where)), f = share(std::move(asked)), gives](Context &c) {
            const auto there = w->eval(c);
            if (!there.ok)
                return Value::nothing(gives);
            const Visit visit(c, int(there.number));
            return f->eval(c);
        });
    }
    Part call(const std::string &name, const Function &function) {
        // Une fonction qui s'appelle elle-même n'aurait pas de fin : elle est relue sur place.
        if (++calls_ > 2000)
            fail("« " + name + " » s'appelle elle-même, ou trop de fois.");
        struct Nested {
            int &depth;
            explicit Nested(int &d) : depth(d) {
                if (++depth > 64)
                    fail("trop d'imbrications.");
            }
            ~Nested() { --depth; }
        } nested(depth_);
        at_ += name.size();
        expect('(');
        auto all = std::make_unique<All>();
        std::vector<std::pair<std::string, size_t>> bound;
        for (const auto &formal : function.names) {
            sign(",");
            if (skip(), next() == ')')
                fail("« " + name + " » attend " + std::to_string(function.names.size()) + " argument(s).");
            auto value = sum();
            const auto slot = kinds_.size();
            kinds_.push_back(value->kind());
            bound.emplace_back(formal, slot);
            all->parts.push_back(truth([v = share(std::move(value)), slot](Context &c) {
                c.variables[slot] = {v->eval(c), -1};
                return true;
            }));
        }
        expect(')');
        std::map<std::string, size_t> outer = names_;
        for (const auto &[formal, slot] : bound)
            names_[formal] = slot;
        const auto text = std::exchange(text_, function.body);
        const auto at = std::exchange(at_, 0);
        sequence(*all, '\0');
        text_ = text;
        at_ = at;
        names_ = std::move(outer);
        return all;
    }
    Part define() {
        const auto name = word();
        if (name.size() < 2 || designates(name) || names_.contains(name))
            fail("« function » attend un nom qui n'est pas déjà pris.");
        at_ += name.size();
        expect('(');
        Function function;
        while (skip(), next() != ')') {
            const auto formal = word();
            if (formal.empty() || (formal.size() == 1 && std::strchr("KQRBNPkqrbnpAa_", formal[0])) || (formal.size() == 2 && designates(formal)))
                fail("les arguments de « " + name + " » portent des noms de variables.");
            function.names.push_back(formal);
            at_ += formal.size();
            sign(",");
        }
        ++at_;
        expect('{');
        const auto start = at_;
        for (int open = 1;; ++at_) {
            if (at_ >= text_.size())
                fail("accolade non fermée.");
            if (text_[at_] == '"') {
                if ((at_ = text_.find('"', at_ + 1)) == std::string_view::npos)
                    fail("guillemets non fermés.");
            } else if (text_[at_] == '{')
                ++open;
            else if (text_[at_] == '}' && !--open)
                break;
        }
        function.body = text_.substr(start, at_++ - start);
        functions_[name] = std::move(function);
        return truth([](Context &) { return true; });
    }
    bool assigns(const std::string &name) const {
        return !name.empty() && after(name.size()) == '=' && [&] {
            size_t i = at_ + name.size();
            while (std::isspace(static_cast<unsigned char>(text_[i])))
                ++i;
            return i + 1 >= text_.size() || text_[i + 1] != '=';
        }();
    }
    size_t declare(const std::string &name, Value::Kind kind) {
        if (name.empty() || (name.size() == 1 && std::strchr("KQRBNPkqrbnpAa_", name[0])) || (name.size() == 2 && designates(name)))
            fail("« " + name + " » désigne déjà une pièce ou une case : choisissez un autre nom.");
        if (functions_.contains(name))
            fail("« " + name + " » est déjà une fonction.");
        const auto [it, fresh] = names_.try_emplace(name, kinds_.size());
        if (fresh)
            kinds_.push_back(kind);
        else if (kinds_[it->second] != kind)
            fail("« " + name + " » change de nature.");
        return it->second;
    }
    Part variable(std::map<std::string, size_t>::iterator known) {
        at_ += known->first.size();
        return make(kinds_[known->second], [slot = known->second](Context &c) {
            const auto &bound = c.variables[slot];
            return bound.node < 0 ? bound.value : Value::squares(tracked(c, bound));
        });
    }
    Part assignment(const std::string &name) {
        at_ += name.size();
        expect('=');
        auto value = sum();
        const auto slot = declare(name, value->kind());
        return truth([v = share(std::move(value)), slot](Context &c) {
            c.variables[slot] = {v->eval(c), -1};
            return true;
        });
    }

    Part keyword(const std::string &name) {
        if (name.size() < 2 && name != "o")
            return nullptr;
        const auto read = [&] { at_ += name.size(); };
        if (name == "check")
            return read(), truth([](Context &c) { return c.board().inCheck(); });
        if (name == "mate" || name == "stalemate")
            return read(), truth([mate = name == "mate"](Context &c) {
                       chess::Movelist moves;
                       chess::movegen::legalmoves(moves, c.board());
                       return moves.empty() && c.board().inCheck() == mate;
                   });
        if (name == "wtm" || name == "btm")
            return read(), truth([white = name == "wtm"](Context &c) {
                       return (c.board().sideToMove() == chess::Color::WHITE) == (white != c.transform.colours);
                   });
        if (name == "initial")
            return read(), truth([](Context &c) { return c.here().parent < 0; });
        if (name == "terminal")
            return read(), truth([](Context &c) { return c.here().children.empty(); });
        if (name == "mainline" || name == "variation")
            return read(), truth([main = name == "mainline"](Context &c) { return (branches(c) == 0) == main; });
        if (name == "depth")
            return read(), make(Value::Number, [](Context &c) { return Value::count(branches(c)); });
        if (name == "ply")
            return read(), make(Value::Number, [](Context &c) {
                       long ply = 0;
                       for (int at = c.here().parent; at >= 0; at = c.reader.game().nodes[size_t(at)].parent)
                           ++ply;
                       return Value::count(ply);
                   });
        if (name == "movenumber")
            return read(), make(Value::Number, [](Context &c) { return Value::count(c.board().fullMoveNumber()); });
        if (name == "true" || name == "false")
            return read(), truth([yes = name == "true"](Context &) { return yes; });
        if (name == "year")
            return read(), make(Value::Number, [](Context &c) {
                       const auto year = numberIn(tagOf(c, "Date"), 4);
                       return year ? Value::count(*year) : Value::nothing(Value::Number);
                   });
        if (name == "elo") {
            read();
            const bool white = take("white"), black = !white && take("black");
            return make(Value::Number, [white, black](Context &c) {
                const auto w = numberIn(tagOf(c, "WhiteElo")), b = numberIn(tagOf(c, "BlackElo"));
                const auto elo = white ? w : black ? b : std::max(w, b);
                return elo ? Value::count(*elo) : Value::nothing(Value::Number);
            });
        }
        if (name == "player") {
            read();
            const bool white = take("white"), black = !white && take("black");
            return truth([white, black, who = lower(text())](Context &c) {
                return (!black && within(tagOf(c, "White"), who)) || (!white && within(tagOf(c, "Black"), who));
            });
        }
        if (name == "event" || name == "site" || name == "eco" || name == "date" || name == "result") {
            read();
            auto tag = name == "eco" ? std::string("ECO") : name;
            tag[0] = char(std::toupper(tag[0]));
            const auto wanted = lower(text());
            return truth([tag, wanted](Context &c) {
                return tag == "Result" ? tagOf(c, tag) == wanted : within(tagOf(c, tag), wanted);
            });
        }
        if (name == "tag") {
            read();
            const auto tag = text();
            return make(Value::Text, [tag](Context &c) {
                const auto value = tagOf(c, tag);
                return Value{Value::Text, !value.empty(), 0, 0, value};
            });
        }
        if (name == "originalcomment")
            return read(), truth([wanted = lower(text())](Context &c) { return within(c.here().comment, wanted); });
        // Ce que CQL écrit dans son fichier de sortie : la liste des parties le remplace ici.
        if (name == "comment" || name == "message") {
            read();
            skip();
            if (next() == '(')
                group(')');
            else
                unit();
            return truth([](Context &) { return true; });
        }
        if (name == "sort") {
            read();
            if (!take("min"))
                take("max");
            if (skip(), next() == '"')
                text();
            return expression();
        }
        if (name == "not") {
            read();
            return truth([f = share(comparison())](Context &c) { return !f->eval(c).ok; });
        }
        if (name == "if") {
            read();
            auto test = share(expression());
            if (!take("then"))
                fail("« if » attend « then ».");
            auto yes = share(expression());
            auto no = take("else") ? share(expression()) : nullptr;
            const auto gives = yes->kind();
            return make(gives, [test, yes, no](Context &c) {
                return test->eval(c).ok ? yes->eval(c) : no ? no->eval(c) : Value::truth(true);
            });
        }
        if (name == "piece" || name == "square")
            return read(), loop(name == "piece");
        if (name == "move")
            return read(), move();
        if (name == "line")
            return read(), line();
        if (name == "path")
            return read(), path();
        if (name == "consecutivemoves")
            return read(), shared();
        if (name == "next" || name == "previous") {
            read();
            auto line = std::make_unique<Line>();
            line->fromNext = true;
            line->backward = name == "previous";
            if (skip(), next() == '(') {
                ++at_;
                for (skip(); at_ < text_.size() && next() != ')'; skip())
                    line->steps.push_back(step());
                expect(')');
            } else
                line->steps.push_back(step());
            if (line->steps.empty())
                fail("« " + name + " » attend un filtre.");
            return line;
        }
        if (name == "find") {
            read();
            auto find = std::make_unique<Find>();
            find->backward = sign("<--");
            if (const auto least = number()) {
                find->least = *least;
                find->most = number().value_or(-1);
                find->counted = true;
            } else if (take("all"))
                find->counted = true;
            find->inner = unitOrRelation();
            return find;
        }
        if (name == "function")
            return read(), define();
        if (name == "persistent") {
            read();
            const auto variable = word();
            at_ += variable.size();
            expect('=');
            auto value = sum();
            const auto slot = declare(variable, value->kind());
            persistent_.push_back(slot);
            return truth([v = share(std::move(value)), slot](Context &c) {
                if (c.variables[slot].node == unset)
                    c.variables[slot] = {v->eval(c), -1};
                return true;
            });
        }
        if (name == "while" || name == "loop") {
            read();
            const bool tested = name == "while";
            if (tested && (skip(), next() != '('))
                fail("« while » s'écrit « while (condition) { … } ».");
            auto test = tested ? share(group(')')) : nullptr;
            auto body = share(unitOrRelation());
            return truth([test, body](Context &c) {
                while (spend(c) && (!test || test->eval(c).ok))
                    if (!body->eval(c).ok && !test)
                        break;
                return true;
            });
        }
        if (name == "currentposition" || name == "parent" || name == "initialposition")
            return read(), placed(make(Value::Position, [name](Context &c) {
                       return Value::place(name == "parent" ? c.here().parent : name == "initialposition" ? 0 : c.node);
                   }));
        if (name == "child") {
            read();
            const auto rank = number().value_or(0);
            return placed(make(Value::Position, [rank](Context &c) {
                const auto &children = c.here().children;
                return Value::place(rank >= 0 && rank < long(children.size()) ? children[size_t(rank)] : -1);
            }));
        }
        if (name == "sidetomove")
            return read(), make(Value::Text, [](Context &c) {
                       const bool white = (c.board().sideToMove() == chess::Color::WHITE) != c.transform.colours;
                       return Value{Value::Text, true, 0, 0, white ? "white" : "black"};
                   });
        // « echo (x y) filtre » : x est ici, y parcourt les autres positions de la partie.
        if (name == "echo") {
            read();
            expect('(');
            size_t slots[2];
            for (auto &slot : slots) {
                const auto variable = word();
                at_ += variable.size();
                slot = declare(variable, Value::Position);
                sign(",");
            }
            expect(')');
            const bool everywhere = take("in") && take("all");
            return truth([source = slots[0], target = slots[1], everywhere, f = share(unitOrRelation())](Context &c) {
                const int here = c.node;
                c.variables[source] = {Value::place(here), -1};
                for (int node = everywhere ? 0 : here + 1; node < int(c.reader.game().nodes.size()) && spend(c); ++node) {
                    if (node == here || (!everywhere && !ancestor(c, here, node)))
                        continue;
                    c.variables[target] = {Value::place(node), -1};
                    const Visit visit(c, node);
                    if (f->eval(c).ok)
                        return true;
                }
                return false;
            });
        }
        // « xray (R q k) » : sur une même ligne, dans cet ordre, et rien d'autre entre eux.
        if (name == "xray") {
            read();
            expect('(');
            std::vector<std::shared_ptr<Filter>> chain;
            while (skip(), next() != ')') {
                auto set = sets();
                want(set, Value::Set, "xray");
                chain.push_back(share(std::move(set)));
            }
            ++at_;
            if (chain.size() < 2)
                fail("« xray » attend au moins deux pièces.");
            return make(Value::Set, [chain](Context &c) {
                std::vector<Squares> wanted;
                for (const auto &each : chain)
                    wanted.push_back(each->eval(c).set);
                const auto full = c.board().occ().getBits();
                Squares out = 0;
                each(wanted.front(), [&](int from) {
                    const auto piece = c.board().at(chess::Square(from)).type();
                    for (size_t way = 0; way < compass.size(); ++way) {
                        if ((piece == chess::PieceType::ROOK && way >= 4) || (piece == chess::PieceType::BISHOP && way < 4))
                            continue;
                        size_t met = 1;
                        for (int i = 1, at; met < wanted.size() && (at = walk(from, compass[way], i)) >= 0; ++i)
                            if (wanted[met] & bit(at))
                                ++met;
                            else if (full & bit(at))
                                break;
                        if (met == wanted.size())
                            out |= bit(from);
                    }
                });
                return Value::squares(out);
            });
        }
        if (name == "power" || name == "file" || name == "rank") {
            read();
            auto set = unit();
            want(set, Value::Set, name.c_str());
            return make(Value::Number, [s = share(std::move(set)), name](Context &c) {
                const auto squares = s->eval(c).set;
                if (name != "power")
                    return std::popcount(squares) != 1 ? Value::nothing(Value::Number)
                           : name == "file"            ? Value::count((std::countr_zero(squares) & 7) + 1)
                                                       : Value::count((std::countr_zero(squares) >> 3) + 1);
                long total = 0;
                static constexpr int values[]{1, 3, 3, 5, 9, 0, 0};
                each(squares & c.board().occ().getBits(), [&](int square) { total += values[int(c.board().at(chess::Square(square)).type())]; });
                return Value::count(total);
            });
        }
        if (name == "distance") {
            read();
            auto [a, b] = two(name);
            return make(Value::Number, [a, b](Context &c) {
                const auto x = a->eval(c).set, y = b->eval(c).set;
                return std::popcount(x) == 1 && std::popcount(y) == 1
                           ? Value::count(distance(std::countr_zero(x), std::countr_zero(y)))
                           : Value::nothing(Value::Number);
            });
        }
        if (name == "between") {
            read();
            auto [a, b] = two(name);
            return make(Value::Set, [a, b](Context &c) {
                const auto x = a->eval(c).set, y = b->eval(c).set;
                Squares out = 0;
                each(x, [&](int from) {
                    for (const auto &way : compass) {
                        Squares path = 0;
                        for (int i = 1, at; (at = walk(from, way, i)) >= 0; ++i) {
                            if (y & bit(at))
                                out |= path;
                            path |= bit(at);
                        }
                    }
                });
                return Value::squares(out);
            });
        }
        if (name == "ray")
            return read(), ray();
        if (name == "pin")
            return read(), pin();
        if (name == "light" || name == "dark") {
            read();
            auto set = unit();
            want(set, Value::Set, name.c_str());
            return make(Value::Set, [s = share(std::move(set)), wanted = name == "light"](Context &c) {
                Squares out = 0;
                each(s->eval(c).set, [&](int square) { out |= light(square) == wanted ? bit(square) : 0; });
                return Value::squares(out);
            });
        }
        if (name == "passedpawns" || name == "isolatedpawns" || name == "doubledpawns" || name == "connectedpawns")
            return read(), pawns(name);
        if (const auto way = directions().find(name); way != directions().end()) {
            read();
            const auto low = number();
            const auto high = low ? number() : std::nullopt;
            auto set = unit();
            want(set, Value::Set, name.c_str());
            const int from = int(low.value_or(1)), to = int(high.value_or(low.value_or(7)));
            if (from < 0 || to > 7 || from > to)
                fail("« " + name + " » attend des pas entre 0 et 7.");
            return make(Value::Set, [s = share(std::move(set)), ways = way->second, from, to](Context &c) {
                Squares out = 0;
                each(s->eval(c).set, [&](int square) {
                    for (const auto &w : ways)
                        for (int i = from; i <= to; ++i)
                            if (const int at = walk(square, c.transform.direction(w.first, w.second), i); at >= 0)
                                out |= bit(at);
                });
                return Value::squares(out);
            });
        }
        if (const auto variants = turns(name); !variants.empty()) {
            read();
            auto turned = std::make_unique<Turned>();
            turned->variants = variants;
            turned->inner = unitOrRelation();
            return turned;
        }
        if (name == "gamenumber" || name == "dictionary")
            fail("« " + name + " » suit l'ordre des parties d'un fichier, qu'une bibliothèque n'a pas.");
        for (const char *known : {"position", "rotate45", "sequence"})
            if (name == known)
                fail("« " + name + " » existe dans CQL mais Trait64 ne le lit pas encore.");
        return nullptr;
    }
    Part unitOrRelation() { return sets(); }
    std::pair<std::shared_ptr<Filter>, std::shared_ptr<Filter>> two(const std::string &name) {
        expect('(');
        auto a = sets(), b = sets();
        expect(')');
        want(a, Value::Set, name.c_str());
        want(b, Value::Set, name.c_str());
        return {share(std::move(a)), share(std::move(b))};
    }
    static long branches(const Context &c) {
        const auto &nodes = c.reader.game().nodes;
        long count = 0;
        for (int at = c.node; nodes[size_t(at)].parent >= 0; at = nodes[size_t(at)].parent)
            count += nodes[size_t(nodes[size_t(at)].parent)].children.front() != at;
        return count;
    }

    Part loop(bool piece) {
        const bool all = take("all");
        const auto name = word();
        at_ += name.size();
        const auto slot = declare(name, Value::Set);
        if (!take("in"))
            fail("« piece » et « square » s'écrivent « piece x in A filtre ».");
        auto within = share(sets());
        auto test = share(expression());
        return make(Value::Set, [piece, all, slot, within, test](Context &c) {
            auto squares = within->eval(c).set;
            if (piece)
                squares &= c.board().occ().getBits();
            const auto before = c.variables[slot];
            Squares good = 0;
            each(squares, [&](int square) {
                c.variables[slot] = {Value::squares(bit(square)), piece ? c.node : -1};
                if (test->eval(c).ok)
                    good |= bit(square);
            });
            c.variables[slot] = before;
            // La dernière case trouvée reste nommée : la suite de la requête peut en parler.
            if (good)
                c.variables[slot] = {Value::squares(good & -good), piece ? c.node : -1};
            if (all)
                return good == squares ? Value::squares(squares ? squares : everywhere) : Value::nothing(Value::Set);
            return Value::squares(good);
        });
    }
    Part move() {
        auto move = std::make_unique<Move>();
        for (bool any = false;; any = true) {
            skip();
            if (sign("o-o-o"))
                move->longCastle = true;
            else if (sign("o-o"))
                move->shortCastle = true;
            else if (take("from"))
                move->from = sets();
            else if (take("to"))
                move->to = sets();
            else if (take("capture"))
                move->captured = sets();
            else if (take("promote"))
                move->promoted = designator();
            else if (take("legal"))
                move->legal = true;
            else if (take("previous"))
                move->previous = true;
            else if (take("primary"))
                move->primary = true;
            else if (take("secondary"))
                move->secondary = true;
            else if (take("castle"))
                move->castle = true;
            else if (take("enpassant"))
                move->enPassant = true;
            else if (take("count"))
                move->counted = true;
            else {
                if (!any)
                    fail("« move » attend « from », « to », « capture », « promote », « castle », « legal »…");
                break;
            }
        }
        for (const auto *part : {&move->from, &move->to, &move->captured})
            if (*part)
                want(*part, Value::Set, "move");
        return move;
    }
    Part line() {
        auto line = std::make_unique<Line>();
        for (;;) {
            if (take("primary"))
                line->primary = true;
            else if (take("secondary"))
                line->secondary = true;
            else if (take("singlecolor"))
                line->singleColour = true;
            else if (!take("firstmatch") && !take("lastposition") && !take("nestban") && !take("quiet"))
                break;
        }
        skip();
        line->backward = text_.substr(at_, 3) == "<--";
        const std::string arrow = line->backward ? "<--" : "-->";
        while (sign(arrow))
            line->steps.push_back(step());
        if (line->steps.empty())
            fail("« line » attend « --> » puis un filtre.");
        return line;
    }
    Step step() {
        Step step;
        skip();
        if (next() == '(' && arrowInside()) {
            ++at_;
            do
                step.group.push_back(this->step());
            while (sign("-->") || sign("<--"));
            expect(')');
        } else
            step.filter = expression();
        repeated(step.least, step.most);
        return step;
    }
    // « * », « + », « ? » ou « {2,4} » après un filtre.
    bool repeated(int &least, int &most) {
        skip();
        const auto before = at_;
        if (next() == '*')
            ++at_, least = 0, most = 1 << 20;
        else if (next() == '+')
            ++at_, most = 1 << 20;
        else if (next() == '?')
            ++at_, least = 0;
        else if (next() == '{' && digit(after(1))) {
            const auto start = at_++;
            const auto low = number();
            const bool comma = sign(",");
            const auto high = comma ? number() : low;
            if (sign("}")) {
                least = int(std::min(*low, 100000L));
                most = int(std::min(high.value_or(1 << 20), 1L << 20));
                if (most < least)
                    fail("répétition à l'envers.");
            } else
                at_ = start; // c'était un nouveau filtre, pas une répétition
        }
        return at_ != before;
    }
    Part path() {
        auto path = std::make_unique<Path>();
        for (;;) {
            if (take("primary"))
                path->primary = true;
            else if (take("firstmatch"))
                path->first = true;
            else if (take("lastposition"))
                path->last = true;
            else if (take("title"))
                text();
            else if (!take("verbose") && !take("quiet") && !take("keepallbest") && !take("nestban"))
                break;
        }
        for (const char *known : {"max", "focus", "piecepath"})
            if (peek(known))
                fail("« path " + std::string(known) + " » existe dans CQL mais Trait64 ne le lit pas.");
        path->legs = legs('\0');
        if (path->legs.empty())
            fail("« path » attend un coup, par exemple « path B[x]h7 check ».");
        return placed(std::move(path));
    }
    // Les étapes d'un chemin. Une ligne vide, ou ce qui ferme le groupe autour, l'arrête.
    std::vector<Leg> legs(char closing) {
        std::vector<Leg> all;
        size_t lastMove = 0; // « Q--check+ » répète le coup avec ce qui le suit
        for (skip(); at_ < text_.size() && !std::strchr(")}=<>!&|,:", next()); skip()) {
            if (!closing && !all.empty() && blankLine())
                break;
            Leg leg;
            const bool braced = next() == '{';
            if (next() == '(') {
                ++at_;
                leg.group = legs(')');
                expect(')');
                if (leg.group.empty())
                    fail("groupe vide.");
            } else {
                auto filter = peek("not") ? unit() : unitOrRelation();
                if (auto *move = dynamic_cast<Move *>(filter.get()); move && !braced && move->written) {
                    (void)filter.release();
                    leg.move.reset(move);
                } else
                    leg.filter = std::move(filter);
            }
            if (leg.move || !leg.group.empty())
                lastMove = all.size();
            const bool loose = bool(leg.filter);
            all.push_back(std::move(leg));
            int least = 1, most = 1;
            if (!repeated(least, most))
                continue;
            if (loose && lastMove + 1 < all.size() && all[lastMove].move) {
                Leg whole;
                whole.group.assign(std::make_move_iterator(all.begin() + long(lastMove)), std::make_move_iterator(all.end()));
                all.erase(all.begin() + long(lastMove), all.end());
                all.push_back(std::move(whole));
            } else if (loose)
                fail("dans « path », une répétition porte sur un coup.");
            all.back().least = least;
            all.back().most = most;
            lastMove = all.size(); // ce qui suit ne se répète plus avec lui
        }
        return all;
    }
    bool blankLine() const {
        int lines = 0;
        for (size_t i = at_; i > 0 && std::isspace(static_cast<unsigned char>(text_[i - 1])); --i)
            lines += text_[i - 1] == '\n';
        return lines > 1;
    }

    // consecutivemoves 5 100 (x y) : la plus longue suite de coups commune aux chemins qui mènent
    // à x et à y depuis leur dernière position partagée.
    Part shared() {
        take("quiet");
        const auto low = number(), high = number();
        expect('(');
        auto a = expression(), b = (sign(","), expression());
        expect(')');
        for (const auto *one : {&a, &b})
            if ((*one)->kind() != Value::Position)
                fail("« consecutivemoves » attend deux positions.");
        return make(Value::Number, [a = share(std::move(a)), b = share(std::move(b)), low, high](Context &c) {
            const auto x = a->eval(c), y = b->eval(c);
            if (!x.ok || !y.ok)
                return Value::nothing(Value::Number);
            const auto &nodes = c.reader.game().nodes;
            const auto path = [&](long to) {
                std::vector<int> all;
                for (int at = int(to); at >= 0; at = nodes[size_t(at)].parent)
                    all.push_back(at);
                std::ranges::reverse(all);
                return all;
            };
            auto s = path(x.number), t = path(y.number);
            size_t common = 0;
            while (common < s.size() && common < t.size() && s[common] == t[common])
                ++common;
            long best = 0;
            std::vector<long> row(t.size() + 1, 0);
            for (size_t i = common; i < s.size(); ++i) {
                if ((const_cast<Reader &>(c.reader).budget -= long(t.size() - common)) < 0)
                    break;
                for (size_t j = t.size(); j-- > common;) {
                    row[j + 1] = nodes[size_t(s[i])].uci == nodes[size_t(t[j])].uci ? row[j] + 1 : 0;
                    best = std::max(best, row[j + 1]);
                }
                row[common] = 0;
            }
            return low && (best < *low || best > high.value_or(*low)) ? Value::nothing(Value::Number) : Value::count(best);
        });
    }
    // Vrai si la parenthèse ouverte ici contient une flèche à son premier niveau.
    bool arrowInside() const {
        int level = 0;
        for (size_t i = at_; i < text_.size(); ++i) {
            const char c = text_[i];
            if (c == '(' || c == '{')
                ++level;
            else if (c == ')' || c == '}') {
                if (--level == 0)
                    return false;
            } else if (level == 1 && (text_.substr(i, 3) == "-->" || text_.substr(i, 3) == "<--"))
                return true;
        }
        return false;
    }

    // ray orthogonal (R n k) : ces pièces dans cet ordre sur une même ligne, rien entre elles.
    Part ray() {
        std::vector<Way> ways;
        for (auto it = directions().find(word()); it != directions().end(); it = directions().find(word())) {
            at_ += it->first.size();
            ways.insert(ways.end(), it->second.begin(), it->second.end());
        }
        if (ways.empty())
            ways.assign(compass.begin(), compass.end());
        std::vector<std::shared_ptr<Filter>> pieces;
        expect('(');
        for (skip(); at_ < text_.size() && next() != ')'; skip()) {
            auto set = sets();
            want(set, Value::Set, "ray");
            pieces.push_back(share(std::move(set)));
        }
        expect(')');
        if (pieces.size() < 2)
            fail("« ray » attend au moins deux pièces.");
        return make(Value::Set, [ways, pieces](Context &c) {
            const auto full = c.board().occ().getBits();
            std::vector<Squares> wanted;
            for (const auto &piece : pieces)
                if (wanted.push_back(piece->eval(c).set); !wanted.back())
                    return Value::nothing(Value::Set);
            Squares out = 0;
            each(wanted.front(), [&](int from) {
                for (const auto &way : ways) {
                    size_t found = 1;
                    for (int i = 1, at; found < wanted.size() && (at = walk(from, c.transform.direction(way.first, way.second), i)) >= 0; ++i) {
                        if (wanted[found] & bit(at))
                            ++found;
                        else if (full & bit(at))
                            break;
                    }
                    if (found == wanted.size())
                        out |= bit(from);
                }
            });
            return Value::squares(out);
        });
    }
    // Les pièces clouées ; sans précision, à leur propre roi.
    Part pin() {
        std::shared_ptr<Filter> from, through, to;
        for (;;) {
            auto *slot = take("from") ? &from : take("through") ? &through : take("to") ? &to : nullptr;
            if (!slot)
                break;
            auto set = sets();
            want(set, Value::Set, "pin");
            *slot = share(std::move(set));
        }
        return make(Value::Set, [from, through, to](Context &c) {
            const auto &board = c.board();
            const auto full = board.occ().getBits();
            const auto pinners = from ? from->eval(c).set : full, pinned = through ? through->eval(c).set : full;
            const auto behind = to ? to->eval(c).set : board.pieces(chess::PieceType::KING).getBits();
            Squares out = 0;
            each(pinners & full, [&](int square) {
                const auto piece = board.at(chess::Square(square));
                for (size_t w = 0; w < compass.size(); ++w) {
                    const auto type = piece.type();
                    if (!(type == chess::PieceType::QUEEN || (w < 4 ? type == chess::PieceType::ROOK : type == chess::PieceType::BISHOP)))
                        continue;
                    int front = -1;
                    for (int i = 1, at; (at = walk(square, compass[w], i)) >= 0; ++i) {
                        if (!(full & bit(at)))
                            continue;
                        if (board.at(chess::Square(at)).color() == piece.color())
                            break;
                        if (front < 0)
                            front = at;
                        else {
                            if (pinned & bit(front) && behind & bit(at))
                                out |= bit(front);
                            break;
                        }
                    }
                }
            });
            return Value::squares(out);
        });
    }
    static Part pawns(const std::string &name) {
        return make(Value::Set, [name](Context &c) {
            const std::array<Squares, 2> sides{c.board().pieces(chess::PieceType::PAWN, chess::Color::WHITE).getBits(),
                                               c.board().pieces(chess::PieceType::PAWN, chess::Color::BLACK).getBits()};
            constexpr Squares column = 0x0101010101010101ULL;
            Squares out = 0;
            for (int side = 0; side < 2; ++side)
                each(sides[size_t(side)], [&](int square) {
                    const int file = square & 7, rank = square >> 3;
                    const auto own = sides[size_t(side)] & ~bit(square), other = sides[size_t(1 - side)];
                    const Squares beside = (file ? column << (file - 1) : 0) | (file < 7 ? column << (file + 1) : 0);
                    const Squares ahead = side == 0 ? (rank == 7 ? 0 : everywhere << (8 * (rank + 1)))
                                                    : bit(8 * rank) - 1;
                    const Squares near = Squares(0xFF) << (8 * rank) | (rank ? Squares(0xFF) << (8 * (rank - 1)) : 0) |
                                         (rank < 7 ? Squares(0xFF) << (8 * (rank + 1)) : 0);
                    const bool yes = name == "passedpawns"     ? !(other & ahead & (beside | column << file))
                                     : name == "isolatedpawns" ? !(own & beside)
                                     : name == "doubledpawns"  ? (own & column << file) != 0
                                                               : (own & beside & near) != 0;
                    out |= yes ? bit(square) : 0;
                });
            return Value::squares(out);
        });
    }
    static std::vector<Transform> turns(const std::string &name) {
        constexpr std::array<int, 4> same{1, 0, 0, 1}, mirror{-1, 0, 0, 1}, upside{1, 0, 0, -1};
        if (name == "fliphorizontal")
            return {{}, {mirror}};
        if (name == "flipvertical")
            return {{}, {upside}};
        if (name == "flipcolor")
            return {{}, {upside, 0, 0, true}};
        if (name == "reversecolor")
            return {{upside, 0, 0, true}};
        if (name == "rotate90")
            return {{}, {{0, 1, -1, 0}}, {{-1, 0, 0, -1}}, {{0, -1, 1, 0}}};
        if (name == "flip" || name == "flipdihedral") {
            std::vector<Transform> all;
            for (const int a : {1, -1})
                for (const int b : {1, -1}) {
                    all.push_back({{a, 0, 0, b}});
                    all.push_back({{0, a, b, 0}});
                }
            return all;
        }
        if (name == "shift" || name == "shifthorizontal" || name == "shiftvertical") {
            std::vector<Transform> all{{}};
            for (int x = -7; x <= 7; ++x)
                for (int y = -7; y <= 7; ++y)
                    if ((x || y) && !(name == "shifthorizontal" && y) && !(name == "shiftvertical" && x))
                        all.push_back({same, x, y});
            return all;
        }
        return {};
    }

    std::unique_ptr<Designator> designator() {
        skip();
        Pieces pieces = 0;
        const auto symbol = [&](char c) {
            if (c == 'A')
                pieces |= whitePieces;
            else if (c == 'a')
                pieces |= blackPieces;
            else if (const auto i = symbols.find(c); i != std::string_view::npos)
                pieces |= 1u << i;
            else
                fail("pièce « " + std::string(1, c) + " » inconnue.");
        };
        // « a » et « b » sont aussi des colonnes : suivis d'un chiffre ou d'un tiret, ils
        // commencent une case (« b5 »), sinon ils désignent une pièce (« bb5 », « [Aa] »).
        const auto square = [&](size_t offset) {
            const char c = next(offset), then = next(offset + 1);
            return c && std::strchr("abcdefgh", c) && (digit(then) || (then == '-' && next(offset + 2) >= 'a' && next(offset + 2) <= 'h'));
        };
        const auto pieceSymbol = [&](size_t offset) {
            const char c = next(offset);
            return c && std::strchr("KQRBNPkqrbnpAa_", c) && !square(offset);
        };
        bool hasPieces = false;
        if (next() == '[' && pieceSymbol(1)) {
            ++at_;
            while (next() && next() != ']')
                symbol(text_[at_++]);
            if (next() != ']')
                fail("crochet non fermé.");
            ++at_;
            hasPieces = true;
        } else if (pieceSymbol(0)) {
            symbol(text_[at_++]);
            hasPieces = true;
        }
        Squares squares = everywhere;
        if (next() && !dashAhead() && std::strchr("abcdefgh[", next()))
            squares = squareSet();
        else if (!hasPieces)
            fail(at_ < text_.size() ? "« " + std::string(1, next()) + " » : une pièce ou une case était attendue."
                                    : "une pièce ou une case était attendue.");
        if (!hasPieces) // une case seule : n'importe quelle pièce (« _ » pour le vide)
            pieces = whitePieces | blackPieces;
        return std::make_unique<Designator>(pieces, squares);
    }

    // e4, a-h7, [a-d1-4], [e4,d5,a-h1]
    Squares squareSet() {
        if (next() != '[')
            return squareRange();
        ++at_;
        Squares squares = 0;
        for (;;) {
            squares |= squareRange();
            if (next() == ',') {
                ++at_;
                continue;
            }
            if (next() != ']')
                fail("crochet de cases non fermé.");
            ++at_;
            return squares;
        }
    }
    Squares squareRange() {
        const auto range = [&](char low, char high) {
            const char first = next();
            if (first < low || first > high)
                fail("case attendue (de a1 à h8).");
            ++at_;
            char last = first;
            if (next() == '-' && next(1) != '-') {
                ++at_;
                last = next();
                if (last < first || last > high)
                    fail("intervalle de cases invalide.");
                ++at_;
            }
            return std::pair{first - low, last - low};
        };
        const auto [fileFrom, fileTo] = range('a', 'h');
        const auto [rankFrom, rankTo] = range('1', '8');
        Squares squares = 0;
        for (int file = fileFrom; file <= fileTo; ++file)
            for (int rank = rankFrom; rank <= rankTo; ++rank)
                squares |= bit(rank * 8 + file);
        return squares;
    }
};
} // namespace

Reader::Reader(const Game &game) : game_(&game), boards_(game.nodes.size()) {}
Reader::Reader(const chess::Board &board) : own_(Game(board.getFen(), board.chess960())) {
    game_ = &*own_;
    boards_.resize(1);
    boards_[0] = board;
}
const chess::Board &Reader::board(int node) const {
    auto &board = boards_[size_t(node)];
    if (!board)
        board.emplace(game_->nodes[size_t(node)].fen, game_->chess960);
    return *board;
}

Query::Query(std::string_view text) {
    Parser parser(text);
    root_ = parser.query();
    variables_ = parser.variables();
    persistent_ = parser.persistent();
}
Query::~Query() = default;
Query::Query(Query &&) noexcept = default;

bool Query::matches(const Reader &reader, int node) const {
    Context context{reader, node, std::vector<Bound>(variables_)};
    for (const auto slot : persistent_)
        context.variables[slot].node = unset;
    return root_->eval(context).ok;
}
bool Query::matches(const chess::Board &board) const {
    return matches(Reader(board), 0);
}
bool Query::matches(const Game &game) const {
    const Reader reader(game);
    if (!persistent_.empty()) { // ces variables passent d'une position à la suivante
        std::vector<Bound> kept(variables_);
        for (const auto slot : persistent_)
            kept[slot].node = unset;
        for (int node = 0; node < int(game.nodes.size()); ++node) {
            Context context{reader, node, std::vector<Bound>(variables_)};
            for (const auto slot : persistent_)
                context.variables[slot] = kept[slot];
            if (root_->eval(context).ok)
                return true;
            for (const auto slot : persistent_)
                kept[slot] = context.variables[slot];
        }
        return false;
    }
    for (int node = 0; node < int(game.nodes.size()); ++node)
        if (matches(reader, node))
            return true;
    return false;
}
} // namespace t64::cql

// SPDX-License-Identifier: AGPL-3.0-or-later
// Le format .abk d'après ChessX et jja (GPL) ; le .bkt d'après Brett (Lakis01/Brett, MIT),
// dont viennent les clés de shredderkeys.h. Le code est écrit pour Trait64.
#include "treebooks.h"
#include "shredderkeys.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <tuple>

namespace t64 {
namespace {
std::uint32_t little(const unsigned char *at) {
    return at[0] | at[1] << 8 | at[2] << 16 | std::uint32_t(at[3]) << 24;
}
// Le coup légal qui va de `from` à `to`, un roque se disant par la case où finit le roi.
chess::Move find(const chess::Movelist &legal, int from, int to, chess::PieceType promotion) {
    for (const auto &move : legal) {
        int target = move.to().index();
        if (move.typeOf() == chess::Move::CASTLING && target != to)
            target = (target & ~7) + (move.to() > move.from() ? 6 : 2);
        if (int(move.from().index()) == from && target == to &&
            (move.typeOf() != chess::Move::PROMOTION || move.promotionType() == promotion))
            return move;
    }
    return chess::Move::NO_MOVE;
}
void sortByWeight(std::vector<BookMove> &moves) {
    std::stable_sort(moves.begin(), moves.end(),
                     [](const BookMove &a, const BookMove &b) { return a.weight > b.weight; });
}
} // namespace

bool ArenaBook::open(const std::filesystem::path &path) {
    entries_.clear();
    // Des fiches de 28 octets ; les 900 premières tiennent lieu d'en-tête.
    constexpr std::size_t record = 28, first = 900;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
        return false;
    const auto size = static_cast<std::uint64_t>(file.tellg());
    if (size < (first + 1) * record || size > (1ull << 30))
        return false;
    std::vector<unsigned char> bytes(size);
    file.seekg(0);
    if (!file.read(reinterpret_cast<char *>(bytes.data()), std::streamsize(size)) || bytes[1] != 'A' ||
        bytes[2] != 'B' || bytes[3] != 'K')
        return false;
    const std::size_t count = size / record;
    std::vector<bool> seen(count); // un fichier abîmé pourrait tourner en rond
    struct Level {
        std::size_t at;
        chess::Board board;
        chess::Movelist legal;
    };
    const auto level = [](std::size_t at, const chess::Board &board) {
        Level l{at, board, {}};
        chess::movegen::legalmoves(l.legal, board);
        return l;
    };
    std::vector<Level> stack{level(first, chess::Board())};
    while (!stack.empty()) {
        auto &top = stack.back();
        if (top.at < first || top.at >= count || seen[top.at]) {
            stack.pop_back();
            continue;
        }
        seen[top.at] = true;
        const auto *entry = bytes.data() + top.at * record;
        const std::size_t child = little(entry + 20);
        top.at = little(entry + 24); // le coup suivant ici, démesuré quand il n'y en a plus
        static constexpr chess::PieceType::underlying pieces[] = {
            chess::PieceType::QUEEN, chess::PieceType::ROOK, chess::PieceType::KNIGHT, chess::PieceType::BISHOP,
            chess::PieceType::QUEEN};
        const int promotion = std::abs(static_cast<signed char>(entry[2]));
        const auto move = find(top.legal, entry[0], entry[1], pieces[promotion < 5 ? promotion : 0]);
        if (move == chess::Move::NO_MOVE)
            continue;
        // Priorité 0 : le coup est connu mais Arena ne le joue pas.
        entries_.push_back({top.board.hash(), move.move(), entry[3] ? std::max(1u, little(entry + 4)) : 0});
        if (child >= first && child < count && !seen[child] && stack.size() < 1000) {
            auto next = top.board;
            next.makeMove(move);
            stack.push_back(level(child, next));
        }
    }
    std::sort(entries_.begin(), entries_.end(),
              [](const Entry &a, const Entry &b) { return std::tie(a.key, a.move) < std::tie(b.key, b.move); });
    // La même position par un autre chemin : les parties s'ajoutent.
    std::size_t kept = 0;
    for (const auto &entry : entries_) {
        if (kept && entries_[kept - 1].key == entry.key && entries_[kept - 1].move == entry.move)
            entries_[kept - 1].weight += entry.weight;
        else
            entries_[kept++] = entry;
    }
    entries_.resize(kept);
    entries_.shrink_to_fit();
    return isOpen();
}

std::vector<BookMove> ArenaBook::moves(const chess::Board &board) const {
    std::vector<BookMove> out;
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    for (auto it = std::lower_bound(entries_.begin(), entries_.end(), board.hash(),
                                    [](const Entry &entry, std::uint64_t key) { return entry.key < key; });
         it != entries_.end() && it->key == board.hash(); ++it)
        for (const auto &move : legal)
            if (move.move() == it->move)
                out.push_back({move, it->weight});
    sortByWeight(out);
    return out;
}

namespace {
constexpr std::uint64_t slotSize = 48, slots = 32, bucketSize = slotSize * slots + 16, buckets = 256;
}

bool ShredderBook::open(const std::filesystem::path &path) {
    file_ = std::ifstream(path, std::ios::binary | std::ios::ate);
    size_ = 0;
    if (!file_)
        return false;
    const auto size = static_cast<std::uint64_t>(file_.tellg());
    if (size < buckets * bucketSize || size % bucketSize)
        return false;
    size_ = size;
    return true;
}

std::pair<std::uint32_t, std::uint32_t> ShredderBook::key(const chess::Board &board) {
    std::uint32_t a = 0, b = 0;
    for (int square = 0; square < 64; ++square) {
        const auto piece = board.at(chess::Square(square));
        if (piece == chess::Piece::NONE)
            continue;
        // Roi, dame, tour, fou, cavalier, pion ; les Blancs d'abord.
        const int row = 5 - int(piece.type()) + (piece.color() == chess::Color::BLACK ? 6 : 0);
        a ^= shredderKeys[0][row][square];
        b ^= shredderKeys[1][row][square];
    }
    return {a, b};
}

std::vector<BookMove> ShredderBook::moves(const chess::Board &board) const {
    std::vector<BookMove> out;
    if (!isOpen())
        return out;
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    const auto [a, b] = key(board);
    std::uint64_t offset = ((a & 127) + (board.sideToMove() == chess::Color::BLACK ? 128 : 0)) * bucketSize;
    std::array<unsigned char, bucketSize> bucket;
    for (int hops = 0; hops < 256 && offset + bucketSize <= size_; ++hops) {
        file_.clear();
        file_.seekg(std::streamoff(offset));
        if (!file_.read(reinterpret_cast<char *>(bucket.data()), bucketSize))
            break;
        for (std::uint64_t slot = 0; slot < slots; ++slot) {
            const auto *at = bucket.data() + slot * slotSize;
            if (little(at) != a || little(at + 4) != b)
                continue;
            const auto packed = little(at + 8);
            // La pièce de promotion tient sur quatre bits, son numéro sur les trois du bas.
            static constexpr chess::PieceType::underlying pieces[] = {
                chess::PieceType::NONE, chess::PieceType::NONE,   chess::PieceType::NONE, chess::PieceType::KNIGHT,
                chess::PieceType::NONE, chess::PieceType::BISHOP, chess::PieceType::ROOK, chess::PieceType::QUEEN};
            const auto move = find(legal, int(packed & 127) - 1, int(packed >> 7 & 127) - 1, pieces[packed >> 14 & 7]);
            if (move == chess::Move::NO_MOVE)
                continue;
            std::uint32_t games = 0; // gains, nulles, pertes
            for (const int field : {32, 36, 40})
                games += little(at + field) < (1u << 31) ? little(at + field) : 0;
            const auto known = std::find_if(out.begin(), out.end(), [&](const BookMove &m) { return m.move == move; });
            if (known == out.end())
                out.push_back({move, games});
            else
                known->weight += games;
        }
        const auto *foot = bucket.data() + slots * slotSize;
        const auto next = little(b & little(foot + 4) ? foot + 12 : foot + 8);
        if (next == 0 || next >= (1u << 31))
            break;
        offset = next;
    }
    sortByWeight(out);
    return out;
}
} // namespace t64

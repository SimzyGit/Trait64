// SPDX-License-Identifier: AGPL-3.0-or-later
#include "ctg.h"
#include <algorithm>
#include <filesystem>
#include <optional>

namespace t64 {
namespace {
constexpr int pageSize = 4096;
constexpr std::uint8_t castleShort = 107, castleLong = 246;
// La pièce, son rang parmi ses semblables (a1, a2… h8), et son déplacement modulo 8.
struct Code {
    char piece = 0;
    std::uint8_t nth = 0, forward = 0, right = 0;
};
// clang-format off
constexpr Code codes[256] = {
    {'P', 5, 1, 1}, {'N', 2, 7, 6}, {}, {'Q', 2, 0, 2}, {'P', 2, 1, 0}, {'Q', 1, 1, 0}, {'P', 4, 1, 7}, {},
    {'Q', 2, 0, 4}, {'B', 2, 6, 6}, {'K', 1, 7, 0}, {}, {'P', 1, 1, 7}, {'B', 1, 3, 3}, {'R', 2, 0, 3},
    {'N', 1, 7, 6}, {}, {}, {'B', 1, 7, 7}, {'K', 1, 1, 0}, {'P', 8, 1, 1}, {'B', 1, 5, 5}, {}, {},
    {'P', 7, 1, 0}, {}, {'Q', 2, 6, 0}, {'B', 1, 1, 7}, {}, {'B', 2, 7, 7}, {}, {}, {}, {'R', 2, 0, 7},
    {'B', 2, 2, 6}, {'Q', 2, 6, 6}, {'P', 8, 1, 7}, {}, {'B', 1, 7, 1}, {'P', 3, 1, 7}, {'Q', 1, 5, 5},
    {'Q', 1, 0, 6}, {'N', 2, 6, 1}, {}, {}, {'P', 6, 1, 1}, {'B', 1, 1, 1}, {'Q', 1, 0, 1}, {'N', 2, 6, 7},
    {'Q', 1, 0, 3}, {'B', 2, 5, 5}, {}, {'N', 1, 2, 1}, {}, {'N', 1, 1, 2}, {'Q', 1, 4, 0}, {'Q', 2, 4, 4},
    {'Q', 1, 0, 5}, {'B', 1, 6, 6}, {'Q', 2, 5, 3}, {'B', 1, 5, 3}, {}, {}, {}, {}, {'Q', 2, 5, 5},
    {'Q', 1, 7, 1}, {}, {'K', 1, 7, 1}, {'Q', 1, 3, 3}, {}, {}, {}, {}, {'P', 8, 2, 0}, {'Q', 1, 5, 3},
    {'N', 2, 2, 1}, {'Q', 2, 1, 0}, {}, {}, {'R', 1, 6, 0}, {}, {'R', 1, 0, 6}, {}, {'B', 2, 1, 7},
    {'P', 3, 1, 0}, {}, {}, {}, {}, {}, {}, {'P', 7, 1, 1}, {}, {}, {'P', 5, 2, 0}, {}, {'Q', 1, 6, 6},
    {'P', 2, 2, 0}, {'Q', 2, 7, 1}, {}, {}, {'B', 1, 3, 5}, {'K', 1, 1, 1}, {}, {'R', 2, 7, 0},
    {'B', 1, 4, 4}, {}, {}, {}, {'R', 1, 0, 5}, {'Q', 2, 7, 7}, {}, {}, {'B', 2, 7, 1}, {}, {'Q', 1, 0, 2},
    {}, {}, {}, {}, {'B', 2, 6, 2}, {'R', 1, 3, 0}, {'R', 2, 6, 0}, {'P', 3, 1, 1}, {'R', 2, 1, 0},
    {'Q', 1, 3, 5}, {'R', 1, 0, 1}, {'Q', 1, 6, 2}, {'R', 1, 1, 0}, {'P', 6, 1, 7}, {}, {}, {'N', 1, 2, 7},
    {'R', 1, 0, 7}, {'R', 1, 5, 0}, {}, {}, {'N', 1, 6, 1}, {'P', 1, 1, 1}, {'K', 1, 7, 7}, {},
    {'Q', 2, 2, 6}, {'Q', 1, 0, 7}, {}, {}, {'Q', 2, 1, 1}, {}, {'Q', 1, 3, 0}, {}, {'P', 2, 1, 1},
    {'K', 1, 0, 7}, {'R', 1, 0, 3}, {'R', 1, 4, 0}, {'Q', 1, 6, 0}, {'P', 3, 2, 0}, {}, {'Q', 1, 2, 0}, {},
    {'B', 2, 4, 4}, {'Q', 2, 3, 0}, {}, {'Q', 1, 2, 2}, {'P', 8, 1, 0}, {}, {'R', 2, 5, 0}, {}, {}, {},
    {'R', 2, 0, 2}, {}, {'Q', 2, 6, 2}, {}, {'R', 2, 0, 4}, {'Q', 2, 3, 3}, {}, {'Q', 2, 4, 0},
    {'P', 6, 2, 0}, {'B', 1, 6, 2}, {}, {}, {'R', 2, 0, 5}, {}, {'Q', 1, 5, 0}, {}, {'B', 2, 3, 3}, {},
    {'P', 5, 1, 0}, {'Q', 2, 0, 5}, {'Q', 2, 2, 0}, {'K', 1, 0, 1}, {}, {}, {'B', 1, 2, 2}, {'B', 2, 2, 2},
    {'B', 1, 2, 6}, {'R', 2, 0, 1}, {'R', 2, 4, 0}, {'Q', 2, 5, 0}, {'P', 7, 1, 7}, {'P', 7, 2, 0},
    {'Q', 2, 7, 0}, {'B', 2, 3, 5}, {'P', 6, 1, 0}, {'B', 2, 5, 3}, {'R', 1, 0, 2}, {}, {'P', 4, 1, 0}, {},
    {'P', 2, 1, 7}, {'N', 2, 1, 2}, {'N', 2, 1, 6}, {}, {}, {}, {'Q', 1, 1, 7}, {'R', 2, 0, 6},
    {'Q', 1, 2, 6}, {'N', 1, 6, 7}, {'P', 1, 2, 0}, {}, {}, {'P', 5, 1, 7}, {'K', 1, 1, 7}, {'N', 2, 7, 2},
    {'R', 1, 7, 0}, {}, {'R', 2, 3, 0}, {}, {'Q', 1, 0, 4}, {'P', 4, 2, 0}, {'Q', 1, 4, 4}, {'R', 1, 2, 0},
    {'N', 1, 7, 2}, {}, {'P', 4, 1, 1}, {'P', 1, 1, 0}, {'Q', 1, 7, 7}, {'Q', 2, 1, 7}, {'R', 1, 0, 4},
    {'Q', 2, 0, 7}, {'Q', 1, 1, 1}, {}, {'N', 2, 2, 7}, {'R', 2, 2, 0}, {'B', 2, 1, 1}, {}, {'N', 1, 1, 6},
    {'Q', 2, 0, 1}, {'Q', 2, 6, 0}, {'Q', 2, 0, 3}, {'Q', 2, 2, 2}, {}, {'Q', 1, 7, 0}, {'Q', 2, 3, 5}, {},
};
constexpr std::uint32_t hashBits[64] = {
    0x3100d2bf, 0x3118e3de, 0x34ab1372, 0x2807a847, 0x1633f566, 0x2143b359, 0x26d56488, 0x3b9e6f59,
    0x37755656, 0x3089ca7b, 0x18e92d85, 0x0cd0e9d8, 0x1a9e3b54, 0x3eaa902f, 0x0d9bfaae, 0x2f32b45b,
    0x31ed6102, 0x3d3c8398, 0x146660e3, 0x0f8d4b76, 0x02c77a5f, 0x146c8799, 0x1c47f51f, 0x249f8f36,
    0x24772043, 0x1fbc1e4d, 0x1e86b3fa, 0x37df36a6, 0x16ed30e4, 0x02c3148e, 0x216e5929, 0x0636b34e,
    0x317f9f56, 0x15f09d70, 0x131026fb, 0x38c784b1, 0x29ac3305, 0x2b485dc5, 0x3c049ddc, 0x35a9fbcd,
    0x31d5373b, 0x2b246799, 0x0a2923d3, 0x08a96e9d, 0x30031a9f, 0x08f525b5, 0x33611c06, 0x2409db98,
    0x0ca4feb2, 0x1000b71e, 0x30566e32, 0x39447d31, 0x194e3752, 0x08233a95, 0x0f38fe36, 0x29c7cd57,
    0x0f7b3a39, 0x328e8a16, 0x1e7d1388, 0x0fba78f5, 0x274c7e7c, 0x1e8be65c, 0x2fa0b0bb, 0x1eb6c371,
};
// clang-format on
std::uint32_t bigEndian(const std::uint8_t *at, int bytes) {
    std::uint32_t value = 0;
    for (int i = 0; i < bytes; ++i)
        value = value << 8 | at[i];
    return value;
}
// L'échiquier du livre : le camp au trait joue toujours vers le haut, et son roi, sans aucun
// roque possible, est toujours ramené du côté roi.
struct View {
    const chess::Board &board;
    chess::Color own;
    bool mirror;
    explicit View(const chess::Board &b)
        : board(b), own(b.sideToMove()),
          mirror(b.castlingRights().isEmpty() && b.kingSq(own).file() < chess::File::FILE_E) {}
    chess::Square square(int file, int rank) const {
        return chess::Square(chess::File(mirror ? 7 - file : file),
                             chess::Rank(own == chess::Color::BLACK ? 7 - rank : rank));
    }
    // En majuscule, une pièce du camp au trait ; en minuscule, de l'autre ; 0, une case vide.
    char piece(int file, int rank) const {
        const auto found = board.at(square(file, rank));
        if (found == chess::Piece::NONE)
            return 0;
        const char letter = "PNBRQK"[static_cast<int>(found.type())];
        return found.color() == own ? letter : char(letter + 32);
    }
};
// La colonne de la prise en passant, seulement si elle est vraiment possible.
std::optional<int> enPassantFile(const chess::Board &board) {
    if (board.enpassantSq() == chess::Square::underlying::NO_SQ)
        return {};
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board, chess::PieceGenType::PAWN);
    for (const auto &move : legal)
        if (move.typeOf() == chess::Move::ENPASSANT)
            return static_cast<int>(move.to().file());
    return {};
}
} // namespace

std::vector<std::uint8_t> ctgSignature(const chess::Board &board) {
    const View view(board);
    std::vector<std::uint8_t> out(1);
    int bit = 0; // déjà écrits dans le dernier octet ; 0 : octet plein
    const auto put = [&](unsigned value, int bits) {
        while (bits-- > 0) {
            if (bit == 0)
                out.push_back(0);
            out.back() |= std::uint8_t((value >> bits & 1) << (7 - bit));
            bit = (bit + 1) % 8;
        }
    };
    for (int file = 0; file < 8; ++file)
        for (int rank = 0; rank < 8; ++rank) {
            const char piece = view.piece(file, rank);
            const unsigned enemy = piece >= 'a';
            switch (piece & ~32) {
            case 'P': put(0b110 | enemy, 3); break;
            case 'R': put(0b10110 | enemy, 5); break;
            case 'B': put(0b10100 | enemy, 5); break;
            case 'N': put(0b10010 | enemy, 5); break;
            case 'Q': put(0b100010 | enemy, 6); break;
            case 'K': put(0b100000 | enemy, 6); break;
            default: put(0, 1);
            }
        }
    using Side = chess::Board::CastlingRights::Side;
    const auto rights = board.castlingRights();
    const auto passant = enPassantFile(board);
    unsigned castling = 0;
    for (const auto colour : {~view.own, view.own})
        for (const auto side : {Side::KING_SIDE, Side::QUEEN_SIDE})
            castling = castling << 1 | unsigned(rights.has(colour, side));
    // Ces derniers bits finissent pile sur un octet ; sans eux, un octet nul ferme une
    // position qui s'arrêterait déjà juste.
    const int tail = (passant ? 3 : 0) + (castling ? 4 : 0);
    if (bit == 0 && tail == 0)
        out.push_back(0);
    while ((bit + tail) % 8 != 0)
        put(0, 1);
    if (passant)
        put(unsigned(view.mirror ? 7 - *passant : *passant), 3);
    if (castling)
        put(castling, 4);
    out[0] = std::uint8_t(out.size() | (passant ? 0x20 : 0) | (castling ? 0x40 : 0));
    return out;
}

std::uint32_t ctgHash(const std::vector<std::uint8_t> &signature) {
    std::uint32_t hash = 0, at = 0;
    for (const auto byte : signature) {
        at += ((0x0fu - (byte & 0x0fu)) << 2) + 1;
        hash += hashBits[at & 0x3f];
        at += ((0xf0u - (byte & 0xf0u)) >> 2) + 1;
        hash += hashBits[at & 0x3f];
    }
    return hash;
}

bool CtgBook::open(const std::filesystem::path &path) {
    *this = {};
    // Le voisin peut porter son extension en capitales, sur une clé venue de Windows.
    const auto beside = [&](const char *lower, const char *upper) {
        std::ifstream file(std::filesystem::path(path).replace_extension(lower), std::ios::binary);
        return file ? std::move(file)
                    : std::ifstream(std::filesystem::path(path).replace_extension(upper), std::ios::binary);
    };
    auto bounds = beside(".ctb", ".CTB");
    std::uint8_t head[12]{};
    if (!bounds.read(reinterpret_cast<char *>(head), sizeof head))
        return false;
    pages_ = std::ifstream(path, std::ios::binary);
    index_ = beside(".cto", ".CTO");
    if (!pages_ || !index_)
        return false;
    low_ = bigEndian(head + 4, 4);
    high_ = bigEndian(head + 8, 4);
    if (low_ > high_ || high_ > 1u << 28)
        *this = {};
    return isOpen();
}

bool CtgBook::find(const chess::Board &board, Entry &entry) const {
    const auto wanted = ctgSignature(board);
    const auto hash = ctgHash(wanted);
    std::array<std::uint8_t, pageSize> page;
    // Le hachage grandit d'un bit à la fois : la page est au premier rang permis et occupé.
    // La borne haute arrête la recherche après elle : le rang qui la dépasse se lit encore.
    std::uint32_t slot = 0;
    for (std::uint32_t mask = 1; slot <= high_; mask = mask * 2 + 1) {
        slot = (hash & mask) + mask;
        if (slot < low_)
            continue;
        std::uint8_t number[4];
        index_.clear();
        index_.seekg(std::streamoff(16) + std::streamoff(slot) * 4);
        if (!index_.read(reinterpret_cast<char *>(number), 4))
            return false;
        const auto at = bigEndian(number, 4);
        if (at >> 31)
            continue;
        pages_.clear();
        pages_.seekg((std::streamoff(at) + 1) * pageSize);
        if (!pages_.read(reinterpret_cast<char *>(page.data()), pageSize))
            return false;
        // Des longueurs lues dans le fichier : aucune ne doit faire sortir de la page.
        size_t from = 4;
        for (auto left = bigEndian(page.data(), 2); left > 0; --left) {
            const size_t length = from < pageSize ? page[from] & 31 : 0;
            if (length == 0 || from + length >= pageSize)
                return false;
            const size_t moves = from + length, count = page[moves], stats = moves + count;
            if (count == 0 || stats + 33 > pageSize)
                return false;
            if (length == wanted.size() && std::equal(wanted.begin(), wanted.end(), page.begin() + long(from))) {
                for (size_t i = moves + 1; i + 1 < stats; i += 2)
                    entry.moves.push_back({page[i], page[i + 1]});
                entry.games = bigEndian(page.data() + stats, 3);
                // Trois nombres sur trois octets, un entier inconnu, deux classements.
                entry.recommendation = page[stats + 30];
                return true;
            }
            from = stats + 33;
        }
        return false;
    }
    return false;
}

std::vector<BookMove> CtgBook::moves(const chess::Board &board) const {
    Entry entry;
    if (!isOpen() || board.chess960() || !find(board, entry))
        return {};
    const View view(board);
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    std::vector<BookMove> out;
    for (const auto &[byte, note] : entry.moves) {
        chess::Move played = chess::Move::NO_MOVE;
        if (byte == castleShort || byte == castleLong) {
            for (const auto &move : legal)
                if (move.typeOf() == chess::Move::CASTLING && (move.to() > move.from()) == (byte == castleShort))
                    played = move;
        } else if (const auto &code = codes[byte]; code.piece) {
            int nth = 0;
            for (int i = 0; i < 64 && nth < code.nth; ++i)
                if (view.piece(i / 8, i % 8) == code.piece && ++nth == code.nth) {
                    const auto from = view.square(i / 8, i % 8);
                    const auto to = view.square((i / 8 + code.right) % 8, (i % 8 + code.forward) % 8);
                    for (const auto &move : legal)
                        if (move.from() == from && move.to() == to && move.typeOf() != chess::Move::CASTLING &&
                            (move.typeOf() != chess::Move::PROMOTION ||
                             move.promotionType() == chess::PieceType::QUEEN))
                            played = move;
                }
        }
        if (played == chess::Move::NO_MOVE)
            continue;
        // Le nombre de parties et l'avis de ChessBase appartiennent à la position atteinte.
        auto after = board;
        after.makeMove(played);
        Entry reached;
        const bool known = find(after, reached);
        const bool refused = note == 2 || note == 4 || (reached.recommendation & 0x40);
        out.push_back({played, refused ? 0 : known ? std::max(1u, reached.games) : 1});
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const BookMove &a, const BookMove &b) { return a.weight > b.weight; });
    return out;
}
} // namespace t64

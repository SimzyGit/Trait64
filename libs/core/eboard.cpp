// SPDX-License-Identifier: AGPL-3.0-or-later
#include "eboard.h"
#include <algorithm>
#include <array>
#include <bit>

namespace t64 {
namespace {
constexpr std::string_view dgtPieces = ".PRNBKQprnbkq...", chessnutPieces = ".qkbpnRPrBNQK...";
constexpr std::string_view known = ".PNBRQKpnbrqk";
constexpr char hex[] = "0123456789ABCDEF";

int hexValue(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}
// Millennium : de l'ASCII sur sept bits, une somme XOR en deux chiffres, et la parité impaire
// dans le bit fort, que le Bluetooth ne sait pas ajouter seul.
std::string chessLink(std::string text) {
    unsigned char sum = 0;
    for (const char c : text)
        sum ^= static_cast<unsigned char>(c);
    text += hex[sum >> 4];
    text += hex[sum & 15];
    for (char &c : text)
        if (std::popcount(static_cast<unsigned char>(c)) % 2 == 0)
            c = static_cast<char>(c | 0x80);
    return text;
}
} // namespace

std::string ElectronicBoardProtocol::hello() const {
    switch (kind_) {
    case BoardKind::Dgt: return "\x42\x44"; // tout le plateau, puis chaque case qui change
    case BoardKind::Chessnut: return std::string("\x21\x01\x00", 3);
    case BoardKind::Millennium: return chessLink("S"); // ensuite, il parle de lui-même
    }
    return {};
}

bool ElectronicBoardProtocol::feed(std::string_view bytes) {
    buffer_.append(bytes);
    const auto before = placement_;
    size_t at = 0;
    const auto byte = [&](size_t i) { return static_cast<unsigned char>(buffer_[at + i]); };
    while (at < buffer_.size()) {
        const size_t left = buffer_.size() - at;
        if (kind_ == BoardKind::Dgt) {
            // Un type au bit fort levé, puis la longueur totale sur deux fois sept bits.
            if (byte(0) < 0x80) {
                ++at;
                continue;
            }
            if (left < 3)
                break;
            const size_t length = size_t(byte(1)) << 7 | byte(2);
            if (byte(1) > 0x7f || byte(2) > 0x7f || length < 3 || length > 8192) {
                ++at;
                continue;
            }
            if (left < length)
                break;
            if (byte(0) == 0x86 && length == 67) {
                placement_.assign(64, '.');
                for (size_t i = 0; i < 64; ++i)
                    placement_[i] = dgtPieces[byte(3 + i) & 15];
            } else if (byte(0) == 0x8e && length == 5 && byte(3) < 64 && !placement_.empty())
                placement_[byte(3)] = dgtPieces[byte(4) & 15];
            at += length;
        } else if (kind_ == BoardKind::Chessnut) {
            if (byte(0) != 0x01) {
                ++at;
                continue;
            }
            if (left < 2)
                break;
            const size_t length = size_t(byte(1)) + 2;
            if (length < 34) {
                ++at;
                continue;
            }
            if (left < length)
                break;
            // De h8 à a1, deux cases par octet, la première dans le demi-octet faible.
            placement_.assign(64, '.');
            for (size_t i = 0; i < 64; ++i)
                placement_[i ^ 7] = chessnutPieces[byte(2 + i / 2) >> (i % 2 * 4) & 15];
            at += length;
        } else {
            if ((byte(0) & 0x7f) != 's') {
                ++at;
                continue;
            }
            if (left < 67)
                break;
            unsigned char sum = 0;
            std::string found;
            for (size_t i = 0; i < 65; ++i)
                sum ^= byte(i) & 0x7f, found += char(byte(i) & 0x7f);
            const bool sound = hexValue(char(byte(65) & 0x7f)) == sum >> 4 && hexValue(char(byte(66) & 0x7f)) == (sum & 15);
            if (!sound || found.find_first_not_of(known, 1) != std::string::npos) {
                ++at;
                continue;
            }
            placement_ = found.substr(1);
            at += 67;
        }
    }
    buffer_.erase(0, at);
    return placement_ != before;
}

std::string ElectronicBoardProtocol::lights(const std::vector<int> &squares) const {
    if (kind_ == BoardKind::Dgt)
        return {};
    if (kind_ == BoardKind::Chessnut) {
        std::string out("\x0a\x08\0\0\0\0\0\0\0\0", 10);
        for (const int square : squares)
            out[size_t(2 + square / 8)] = char(out[size_t(2 + square / 8)] | 0x80 >> square % 8);
        return out;
    }
    if (squares.empty())
        return chessLink("X");
    // Une diode à chaque croisement : 81, de haut en bas puis de gauche à droite.
    std::array<bool, 81> on{};
    for (const int square : squares)
        for (const int column : {square % 8, square % 8 + 1})
            for (const int row : {square / 8, square / 8 + 1})
                on[size_t(column * 9 + row)] = true;
    std::string text = "L32";
    for (const bool lit : on)
        text += lit ? "FF" : "00";
    return chessLink(text);
}

std::string placementOf(const chess::Board &board, bool turned) {
    std::string out(64, '.');
    for (int i = 0; i < 64; ++i)
        if (const auto piece = board.at(chess::Square(i ^ 56)); piece != chess::Piece::NONE)
            out[size_t(turned ? 63 - i : i)] = std::string(piece)[0];
    return out;
}

std::optional<chess::Move> moveTo(const chess::Board &board, const std::string &placement, bool turned) {
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    for (const auto &move : legal) {
        auto after = board;
        after.makeMove(move);
        if (placementOf(after, turned) == placement)
            return move;
    }
    return {};
}
} // namespace t64

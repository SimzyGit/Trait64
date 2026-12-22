// SPDX-License-Identifier: AGPL-3.0-or-later
#include "cbz.h"
#include <QByteArray>
#include <QFile>
#include <QSaveFile>
#include <array>
#include <bit>
#include <stdexcept>
#include <vector>

namespace t64::chessbase {
namespace {
// Les tables du DES (FIPS 46-3), positions comptées à partir de 1 depuis le bit fort.
constexpr std::array<unsigned char, 56> firstKey{
    57, 49, 41, 33, 25, 17, 9, 1, 58, 50, 42, 34, 26, 18, 10, 2, 59, 51, 43, 35, 27, 19, 11, 3, 60, 52, 44, 36, 63, 55, 47, 39, 31, 23, 15, 7, 62, 54, 46, 38, 30, 22, 14, 6, 61, 53, 45, 37, 29, 21, 13, 5, 28, 20, 12, 4};
constexpr std::array<unsigned char, 48> roundKey{
    14, 17, 11, 24, 1, 5, 3, 28, 15, 6, 21, 10, 23, 19, 12, 4, 26, 8, 16, 7, 27, 20, 13, 2, 41, 52, 31, 37, 47, 55, 30, 40, 51, 45, 33, 48, 44, 49, 39, 56, 34, 53, 46, 42, 50, 36, 29, 32};
constexpr std::array<unsigned char, 64> initial{
    58, 50, 42, 34, 26, 18, 10, 2, 60, 52, 44, 36, 28, 20, 12, 4, 62, 54, 46, 38, 30, 22, 14, 6, 64, 56, 48, 40, 32, 24, 16, 8, 57, 49, 41, 33, 25, 17, 9, 1, 59, 51, 43, 35, 27, 19, 11, 3, 61, 53, 45, 37, 29, 21, 13, 5, 63, 55, 47, 39, 31, 23, 15, 7};
constexpr std::array<unsigned char, 32> spread{
    16, 7, 20, 21, 29, 12, 28, 17, 1, 15, 23, 26, 5, 18, 31, 10, 2, 8, 24, 14, 32, 27, 3, 9, 19, 13, 30, 6, 22, 11, 4, 25};
constexpr unsigned char boxes[8][64] = {
    {14, 4, 13, 1, 2, 15, 11, 8, 3, 10, 6, 12, 5, 9, 0, 7, 0, 15, 7, 4, 14, 2, 13, 1, 10, 6, 12, 11, 9, 5, 3, 8, 4, 1, 14, 8, 13, 6, 2, 11, 15, 12, 9, 7, 3, 10, 5, 0, 15, 12, 8, 2, 4, 9, 1, 7, 5, 11, 3, 14, 10, 0, 6, 13},
    {15, 1, 8, 14, 6, 11, 3, 4, 9, 7, 2, 13, 12, 0, 5, 10, 3, 13, 4, 7, 15, 2, 8, 14, 12, 0, 1, 10, 6, 9, 11, 5, 0, 14, 7, 11, 10, 4, 13, 1, 5, 8, 12, 6, 9, 3, 2, 15, 13, 8, 10, 1, 3, 15, 4, 2, 11, 6, 7, 12, 0, 5, 14, 9},
    {10, 0, 9, 14, 6, 3, 15, 5, 1, 13, 12, 7, 11, 4, 2, 8, 13, 7, 0, 9, 3, 4, 6, 10, 2, 8, 5, 14, 12, 11, 15, 1, 13, 6, 4, 9, 8, 15, 3, 0, 11, 1, 2, 12, 5, 10, 14, 7, 1, 10, 13, 0, 6, 9, 8, 7, 4, 15, 14, 3, 11, 5, 2, 12},
    {7, 13, 14, 3, 0, 6, 9, 10, 1, 2, 8, 5, 11, 12, 4, 15, 13, 8, 11, 5, 6, 15, 0, 3, 4, 7, 2, 12, 1, 10, 14, 9, 10, 6, 9, 0, 12, 11, 7, 13, 15, 1, 3, 14, 5, 2, 8, 4, 3, 15, 0, 6, 10, 1, 13, 8, 9, 4, 5, 11, 12, 7, 2, 14},
    {2, 12, 4, 1, 7, 10, 11, 6, 8, 5, 3, 15, 13, 0, 14, 9, 14, 11, 2, 12, 4, 7, 13, 1, 5, 0, 15, 10, 3, 9, 8, 6, 4, 2, 1, 11, 10, 13, 7, 8, 15, 9, 12, 5, 6, 3, 0, 14, 11, 8, 12, 7, 1, 14, 2, 13, 6, 15, 0, 9, 10, 4, 5, 3},
    {12, 1, 10, 15, 9, 2, 6, 8, 0, 13, 3, 4, 14, 7, 5, 11, 10, 15, 4, 2, 7, 12, 9, 5, 6, 1, 13, 14, 0, 11, 3, 8, 9, 14, 15, 5, 2, 8, 12, 3, 7, 0, 4, 10, 1, 13, 11, 6, 4, 3, 2, 12, 9, 5, 15, 10, 11, 14, 1, 7, 6, 0, 8, 13},
    {4, 11, 2, 14, 15, 0, 8, 13, 3, 12, 9, 7, 5, 10, 6, 1, 13, 0, 11, 7, 4, 9, 1, 10, 14, 3, 5, 12, 2, 15, 8, 6, 1, 4, 11, 13, 12, 3, 7, 14, 10, 15, 6, 8, 0, 5, 9, 2, 6, 11, 13, 8, 1, 4, 10, 7, 9, 5, 0, 15, 14, 2, 3, 12},
    {13, 2, 8, 4, 6, 15, 11, 1, 10, 9, 3, 14, 5, 0, 12, 7, 1, 15, 13, 8, 10, 3, 7, 4, 12, 5, 6, 11, 0, 14, 9, 2, 7, 11, 4, 1, 9, 12, 14, 2, 0, 6, 10, 13, 15, 3, 5, 8, 2, 1, 14, 7, 4, 10, 8, 13, 15, 12, 9, 0, 3, 5, 6, 11}};

template <size_t N> constexpr quint64 permute(quint64 value, int width, const std::array<unsigned char, N> &table) {
    quint64 out = 0;
    for (const auto position : table)
        out = out << 1 | (value >> (width - position) & 1);
    return out;
}
// Chaque boîte suivie de la permutation P, une fois pour toutes : huit lectures par tour.
constexpr auto combined = [] {
    std::array<std::array<quint32, 64>, 8> out{};
    for (int box = 0; box < 8; ++box)
        for (int in = 0; in < 64; ++in) {
            const int row = (in >> 4 & 2) | (in & 1), column = in >> 1 & 15;
            out[box][in] = quint32(permute(quint64(boxes[box][row * 16 + column]) << (28 - 4 * box), 32, spread));
        }
    return out;
}();
// Les permutations d'entrée et de sortie, octet par octet.
constexpr auto byByte(bool inverse) {
    std::array<unsigned char, 64> table{};
    for (int i = 0; i < 64; ++i)
        if (inverse)
            table[initial[i] - 1] = static_cast<unsigned char>(i + 1);
        else
            table[i] = initial[i];
    std::array<std::array<quint64, 256>, 8> out{};
    for (int byte = 0; byte < 8; ++byte)
        for (int bit = 0; bit < 8; ++bit) {
            const quint64 image = permute(quint64(1) << (8 * (7 - byte) + bit), 64, table);
            for (int value = 0; value < 256; ++value)
                if (value >> bit & 1)
                    out[byte][value] |= image;
        }
    return out;
}
const auto entry = byByte(false), leave = byByte(true);
quint64 through(quint64 block, const std::array<std::array<quint64, 256>, 8> &table) {
    quint64 out = 0;
    for (int byte = 0; byte < 8; ++byte)
        out |= table[byte][block >> (8 * (7 - byte)) & 255];
    return out;
}

// Les seize clés de tour, déjà découpées en huit groupes de six bits.
struct Schedule {
    std::array<std::array<unsigned char, 8>, 16> rounds{};
    Schedule(quint64 key, bool decrypt) {
        const quint64 both = permute(key, 64, firstKey);
        quint32 c = quint32(both >> 28), d = quint32(both & 0xfffffff);
        for (int round = 0; round < 16; ++round) {
            const int shift = round < 2 || round == 8 || round == 15 ? 1 : 2;
            c = (c << shift | c >> (28 - shift)) & 0xfffffff;
            d = (d << shift | d >> (28 - shift)) & 0xfffffff;
            const quint64 sub = permute(quint64(c) << 28 | d, 56, roundKey);
            for (int box = 0; box < 8; ++box)
                rounds[decrypt ? 15 - round : round][box] = sub >> (42 - 6 * box) & 63;
        }
    }
    quint64 apply(quint64 block) const {
        block = through(block, entry);
        quint32 left = quint32(block >> 32), right = quint32(block);
        for (const auto &key : rounds) {
            // L'expansion de 32 à 48 bits : six bits voisins, à cheval sur chaque quartet.
            quint32 mixed = 0;
            for (int box = 0; box < 8; ++box)
                mixed |= combined[box][(std::rotl(right, 4 * box + 5) & 63) ^ key[box]];
            left = std::exchange(right, left ^ mixed);
        }
        return through(quint64(right) << 32 | left, leave);
    }
};
quint64 bigEndian(const unsigned char *at, qsizetype bytes) {
    quint64 value = 0;
    for (int i = 0; i < 8; ++i)
        value = value << 8 | (i < bytes ? at[i] : 0);
    return value;
}
} // namespace

quint64 desBlock(quint64 block, quint64 key, bool decrypt) { return Schedule(key, decrypt).apply(block); }

quint64 archiveKey(const QByteArray &password) {
    if (password.isEmpty())
        throw std::runtime_error("Indiquez le mot de passe de l’archive.");
    // Trop court, le mot de passe est répété ; trop long, ses octets sont repliés sur huit.
    std::array<unsigned char, 8> key{};
    if (password.size() <= 8)
        for (int i = 0; i < 8; ++i)
            key[i] = static_cast<unsigned char>(password[i % password.size()]);
    else
        for (qsizetype i = 0; i < password.size(); ++i)
            key[i % 8] = static_cast<unsigned char>(key[i % 8] * 2 ^ static_cast<unsigned char>(password[i]));
    return bigEndian(key.data(), 8);
}

void decryptArchive(const QString &path, const QString &password, const QString &output,
                    const std::shared_ptr<std::atomic_bool> &canceled) {
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly))
        throw std::runtime_error("Archive illisible : " + in.errorString().toStdString());
    QSaveFile out(output);
    if (!out.open(QIODevice::WriteOnly))
        throw std::runtime_error("Écriture impossible : " + out.errorString().toStdString());
    const Schedule schedule(archiveKey(password.toLatin1()), true);
    bool first = true;
    while (!in.atEnd()) {
        if (canceled && canceled->load())
            throw std::runtime_error("Ouverture de l’archive annulée.");
        auto bytes = in.read(1 << 20);
        if (bytes.isEmpty())
            throw std::runtime_error("Archive illisible : " + in.errorString().toStdString());
        auto *data = reinterpret_cast<unsigned char *>(bytes.data());
        for (qsizetype at = 0; at < bytes.size(); at += 8) {
            const auto left = std::min<qsizetype>(8, bytes.size() - at);
            const quint64 clear = schedule.apply(bigEndian(data + at, left));
            for (qsizetype i = 0; i < left; ++i)
                data[at + i] = static_cast<unsigned char>(clear >> (56 - 8 * i));
        }
        // Une archive .cbv commence toujours ainsi : c'est ce qui dit que le mot de passe est bon.
        if (std::exchange(first, false) && (bytes.size() < 8 || data[0] != 0x08 || data[1] != 0 || data[4] != 173))
            throw std::runtime_error("Mot de passe refusé, ou archive .cbz abîmée.");
        if (out.write(bytes) != bytes.size())
            throw std::runtime_error("Écriture impossible : " + out.errorString().toStdString());
    }
    if (first || !out.commit())
        throw std::runtime_error("Archive .cbz vide ou écriture impossible.");
}
} // namespace t64::chessbase

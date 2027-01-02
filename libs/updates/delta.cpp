// SPDX-License-Identifier: AGPL-3.0-or-later
#include "delta.h"
#include <QCryptographicHash>
#include <QFile>
#include <QtEndian>
#include <algorithm>
#include <unordered_map>

namespace t64 {
namespace {
constexpr int strongBytes = 16;
constexpr quint32 base = 65521; // Adler-32, le même que zlib
const QByteArray magic("T64BLOC1", 8);
} // namespace

BlockList BlockList::parse(const QByteArray &data, qint64 expected) {
    constexpr int head = 20, each = 4 + strongBytes;
    BlockList list;
    if (data.size() < head || !data.startsWith(magic))
        return list;
    const auto size = qFromBigEndian<qint64>(data.constData() + 8);
    const auto block = qFromBigEndian<qint32>(data.constData() + 16);
    if (size != expected || size <= 0 || block < 1024 || block > 1 << 20 || data.size() - head != (size + block - 1) / block * each)
        return list;
    for (qsizetype at = head; at < data.size(); at += each) {
        list.weak.push_back(qFromBigEndian<quint32>(data.constData() + at));
        list.strong.push_back(data.mid(at + 4, strongBytes));
    }
    list.size = size;
    list.block = block;
    return list;
}

std::vector<qint64> knownBlocks(const QString &old, const BlockList &list, const std::function<bool()> &stop) {
    std::vector<qint64> known(list.weak.size(), -1);
    QFile file(old);
    const qint64 block = list.block, size = file.size();
    if (!list.valid() || size < block || !file.open(QIODevice::ReadOnly))
        return known;
    const auto *bytes = file.map(0, size);
    if (!bytes)
        return known;
    // Le dernier bloc, plus court, se télécharge toujours.
    std::unordered_multimap<quint32, size_t> wanted;
    const size_t full = size_t(list.size / block);
    for (size_t i = 0; i < full; ++i)
        wanted.emplace(list.weak[i], i);
    // Un filtre en tête : presque chaque octet se rejette sans toucher à la table.
    std::vector<bool> maybe(1 << 20);
    for (const auto &[weak, index] : wanted)
        maybe[(weak ^ weak >> 12) & 0xFFFFF] = true;
    quint32 a = 1, b = 0;
    const auto restart = [&](qint64 at) {
        a = 1, b = 0;
        for (qint64 i = at; i < at + block; ++i) {
            a = (a + bytes[i]) % base;
            b = (b + a) % base;
        }
    };
    restart(0);
    for (qint64 at = 0; at + block <= size;) {
        if ((at & 0xFFFFF) == 0 && stop && stop())
            break;
        const quint32 weak = b << 16 | a;
        bool matched = false;
        if (maybe[(weak ^ weak >> 12) & 0xFFFFF]) {
            auto [from, to] = wanted.equal_range(weak);
            if (from != to) {
                const auto strong = QCryptographicHash::hash(QByteArrayView(bytes + at, block), QCryptographicHash::Sha256).left(strongBytes);
                while (from != to)
                    if (list.strong[from->second] == strong) {
                        known[from->second] = at;
                        from = wanted.erase(from); // trouvé une fois suffit
                        matched = true;
                    } else {
                        ++from;
                    }
            }
        }
        if (matched) { // la suite a toutes les chances de commencer juste après
            at += block;
            if (at + block <= size)
                restart(at);
            continue;
        }
        if (at + block >= size)
            break;
        const quint32 out = bytes[at], in = bytes[at + block];
        a = (a + base - out + in) % base;
        b = (b + quint64(base - out) * quint64(block) + a + base - 1) % base;
        ++at;
    }
    return known;
}

std::vector<std::pair<qint64, qint64>> missingRanges(const std::vector<qint64> &known, const BlockList &list) {
    constexpr qint64 near = 128 * 1024; // une demande de plus coûte davantage que ces octets
    std::vector<std::pair<qint64, qint64>> ranges;
    for (size_t i = 0; i < known.size(); ++i) {
        if (known[i] >= 0)
            continue;
        const qint64 from = qint64(i) * list.block, to = std::min(list.size, from + list.block);
        if (!ranges.empty() && from - ranges.back().second <= near)
            ranges.back().second = to;
        else
            ranges.emplace_back(from, to);
    }
    return ranges;
}
} // namespace t64

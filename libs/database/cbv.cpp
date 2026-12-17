// SPDX-License-Identifier: AGPL-3.0-or-later
// Les archives .cbv de ChessBase : un en-tête, une table des fichiers, puis chaque fichier
// compressé par blocs. Le format suit la description publiée par cbvault
// (itshak/cbvault, docs/cbv-reference.md, MIT). Le code est écrit pour Trait64.
#include "chessbase_p.h"
#include <QDir>
#include <QFileInfo>
#include <array>
#include <stdexcept>
#include <vector>

namespace t64::chessbase::detail {
namespace {
constexpr qint64 headerSize = 8, recordSize = 173;

quint64 le(Bytes at, int bytes) {
    quint64 value = 0;
    for (int i = bytes - 1; i >= 0; --i)
        value = value << 8 | at[i];
    return value;
}

struct Member {
    QString name;
    qint64 offset = 0, packed = 0, size = 0;
};

// La table des fichiers. Chaque fiche porte deux fois sa position, sa taille compressée
// et sa taille réelle : une fiche dont les deux copies diffèrent est refusée.
std::vector<Member> members(const Mapped &file) {
    const Bytes head = file.at(0, headerSize);
    if (!head || head[0] != 0x08 || head[1] != 0x00 || head[4] != recordSize)
        throw std::runtime_error("Ce n’est pas une archive ChessBase (.cbv).");
    const qint64 count = qint64(le(head + 2, 2));
    const Bytes table = file.at(headerSize, count * recordSize);
    if (!table)
        throw std::runtime_error("Archive ChessBase tronquée.");
    std::vector<Member> out;
    qint64 expected = headerSize + count * recordSize;
    for (qint64 i = 0; i < count; ++i) {
        const Bytes r = table + i * recordSize;
        const auto nul = std::find(r, r + 128, 0);
        Member m{text(r, nul - r), qint64(le(r + 128, 4)), qint64(le(r + 132, 4)), qint64(le(r + 136, 4))};
        if (nul == r + 128 || m.name.isEmpty() || le(r + 149, 4) != quint64(m.offset) || le(r + 153, 4) != 0 ||
            le(r + 157, 8) != quint64(m.packed) || le(r + 165, 8) != quint64(m.size) || m.offset != expected ||
            !file.at(m.offset, m.packed))
            throw std::runtime_error("Archive ChessBase abîmée.");
        expected += m.packed;
        out.push_back(std::move(m));
    }
    return out;
}

// La sortie d'un fichier : les renvois du LZ remontent d'au plus 4 098 octets, on n'en
// garde donc que la fin en mémoire, le reste part sur le disque au fil de l'eau.
struct Sink {
    QFile *file = nullptr;
    std::vector<unsigned char> buffer;
    qint64 produced = 0, limit = 0;
    void need(qint64 bytes) {
        if (bytes > limit - produced)
            throw std::runtime_error("Fichier de l’archive plus long qu’annoncé.");
        produced += bytes;
    }
    void put(unsigned char byte) {
        need(1);
        buffer.push_back(byte);
    }
    void run(qint64 count, unsigned char byte) {
        need(count);
        buffer.insert(buffer.end(), size_t(count), byte);
    }
    void copy(qint64 offset, qint64 count) {
        if (offset > qint64(buffer.size()))
            throw std::runtime_error("Renvoi hors de l’archive.");
        need(count);
        // Un renvoi peut relire ce qu'il vient d'écrire : octet par octet.
        for (size_t from = buffer.size() - size_t(offset); count-- > 0; ++from)
            buffer.push_back(buffer[from]);
    }
    void flush(bool all) {
        constexpr size_t keep = 8192;
        if (!all && buffer.size() < (size_t(1) << 20))
            return;
        const size_t out = all ? buffer.size() : buffer.size() - keep;
        if (file->write(reinterpret_cast<const char *>(buffer.data()), qint64(out)) != qint64(out))
            throw std::runtime_error("Écriture impossible : " + file->errorString().toStdString());
        buffer.erase(buffer.begin(), buffer.begin() + qsizetype(out));
    }
};

// Le LZ : des groupes d'un mot de contrôle et de seize jetons au plus, un par bit en
// commençant par le plus fort ; 0 copie un octet, 1 lit un jeton codé.
void lz(Bytes in, qint64 length, Sink &out) {
    qint64 at = 0;
    const auto has = [&](qint64 bytes) { return length - at >= bytes; };
    while (at < length) {
        if (!has(2)) { // un dernier octet seul
            out.put(in[at++]);
            break;
        }
        const unsigned control = unsigned(le(in + at, 2));
        at += 2;
        for (int bit = 15; bit >= 0 && has(1); --bit) {
            const unsigned char tag = in[at++];
            if (!(control >> bit & 1)) {
                out.put(tag);
                continue;
            }
            const unsigned high = tag >> 4, low = tag & 15;
            const qint64 bytes = high == 1 || high == 2 ? 2 : 1;
            if (!has(bytes))
                break;
            const unsigned char b1 = in[at], b2 = bytes == 2 ? in[at + 1] : 0;
            at += bytes;
            if (high == 0)
                out.run(low + 3, b1);
            else if (high == 1)
                out.run(low + (qint64(b1) << 4) + 0x13, b2);
            else
                out.copy((qint64(b1) << 4) + low + 3, high == 2 ? b2 + 0x10 : high);
        }
        out.flush(false);
    }
}

// Le Huffman : la longueur à produire (16 bits, gros-boutiste), puis pour chacun des 256
// octets la longueur de son code sur 4 bits et le code ; les données suivent, sans
// alignement. Le code doit être complet : c'est ce qui prouve qu'on lit au bon endroit.
void huffman(Bytes in, qint64 length, std::vector<unsigned char> &out) {
    quint64 acc = 0;
    int held = 0;
    qint64 at = 0;
    const auto fill = [&] {
        while (held <= 56) {
            acc |= quint64(at < length ? in[at] : 0) << (56 - held);
            ++at;
            held += 8;
        }
    };
    const auto read = [&](int bits) {
        fill();
        const auto value = unsigned(acc >> (64 - bits));
        acc <<= bits;
        held -= bits;
        return value;
    };
    const unsigned wanted = read(16);
    if (!wanted)
        return;
    std::array<unsigned char, 256> lengths{};
    std::array<unsigned, 256> codes{};
    unsigned kraft = 0;
    for (int symbol = 0; symbol < 256; ++symbol)
        if ((lengths[symbol] = static_cast<unsigned char>(read(4)))) {
            codes[symbol] = read(lengths[symbol]);
            kraft += 1u << (16 - lengths[symbol]);
        }
    if (kraft != 1u << 16)
        throw std::runtime_error("Bloc Huffman illisible.");
    // Une table de 2^15 entrées : la longueur du code et l'octet, pour 15 bits lus d'avance.
    static thread_local std::array<quint16, 1 << 15> table;
    table.fill(0);
    for (int symbol = 0; symbol < 256; ++symbol)
        if (const int n = lengths[symbol]) {
            const unsigned base = codes[symbol] << (15 - n), span = 1u << (15 - n);
            for (unsigned i = 0; i < span; ++i)
                table[base + i] = quint16(n << 8 | symbol);
        }
    out.reserve(out.size() + wanted);
    for (unsigned i = 0; i < wanted; ++i) {
        fill();
        const auto entry = table[acc >> 49];
        if (!entry)
            throw std::runtime_error("Bloc Huffman illisible.");
        out.push_back(static_cast<unsigned char>(entry));
        acc <<= entry >> 8;
        held -= entry >> 8;
    }
}

// Un fichier de l'archive : une suite de blocs [longueur, mot ignoré, mode, données], le
// mode changeant d'un bloc à l'autre.
void extract(const Mapped &archive, const Member &member, QFile &file) {
    Sink sink{&file, {}, 0, member.size};
    std::vector<unsigned char> stage;
    const Bytes stream = archive.at(member.offset, member.packed);
    for (qint64 at = 0; at < member.packed;) {
        if (member.packed - at < 5)
            throw std::runtime_error("Bloc tronqué dans l’archive.");
        const qint64 payload = qint64(le(stream + at, 2));
        if (payload < 1 || payload > member.packed - at - 4)
            throw std::runtime_error("Bloc tronqué dans l’archive.");
        const Bytes body = stream + at + 5;
        const qint64 length = payload - 1;
        switch (stream[at + 4]) {
        case 0:
            sink.need(length);
            sink.buffer.insert(sink.buffer.end(), body, body + length);
            break;
        case 1:
            lz(body, length, sink);
            break;
        case 2:
            stage.clear();
            huffman(body, length, stage);
            sink.need(qint64(stage.size()));
            sink.buffer.insert(sink.buffer.end(), stage.begin(), stage.end());
            break;
        case 3:
            stage.clear();
            huffman(body, length, stage);
            lz(stage.data(), qint64(stage.size()), sink);
            break;
        default:
            throw std::runtime_error("Mode de compression inconnu dans l’archive.");
        }
        sink.flush(false);
        at += 4 + payload;
    }
    sink.flush(true);
    if (sink.produced != member.size)
        throw std::runtime_error("Fichier de l’archive plus court qu’annoncé.");
}

// Les fichiers de la base : à la racine de l'archive, avec une extension de ChessBase.
bool isBaseFile(const QString &name) {
    static const QStringList suffixes{"cbh", "cbg", "cba", "cbp", "cbt", "cbc", "cbs", "cbe", "cbj",
                                      "2cbh", "2cbg", "2cba", "2lid"};
    return !name.contains('\\') && !name.contains('/') && !name.startsWith('.') && !name.contains(':') &&
           suffixes.contains(QFileInfo(name).suffix().toLower());
}
// L'index de la base que l'archive contient : le .cbh, ou le .2cbh de ChessBase 18.
const Member *indexOf(const std::vector<Member> &all) {
    const auto find = [&](const char *suffix) -> const Member * {
        for (const auto &m : all)
            if (isBaseFile(m.name) && QFileInfo(m.name).suffix().compare(suffix, Qt::CaseInsensitive) == 0)
                return &m;
        return nullptr;
    };
    if (const auto *classic = find("cbh"))
        return classic;
    return find("2cbh");
}
} // namespace

bool isArchive(const QString &path) {
    if (QFileInfo(path).suffix().compare("cbv", Qt::CaseInsensitive) != 0)
        return false;
    try {
        const Mapped file(path);
        return indexOf(members(file)) != nullptr;
    } catch (const std::runtime_error &) {
        return false;
    }
}

int archiveRecords(const QString &path) {
    try {
        const Mapped file(path);
        const auto all = members(file);
        const auto *index = indexOf(all);
        if (!index)
            return 0;
        const qint64 size = index->name.endsWith("2cbh", Qt::CaseInsensitive) ? 192 : 46;
        return int(std::clamp<qint64>(index->size / size - 1, 0, 1 << 30));
    } catch (const std::runtime_error &) {
        return 0;
    }
}

QString extractArchive(const QString &path, const QString &folder) {
    const Mapped archive(path);
    const auto all = members(archive);
    const auto *index = indexOf(all);
    if (!index)
        throw std::runtime_error("Cette archive ChessBase ne contient pas de base de parties.");
    const auto stem = QFileInfo(index->name).completeBaseName();
    for (const auto &m : all) {
        if (!isBaseFile(m.name) || QFileInfo(m.name).completeBaseName() != stem)
            continue;
        QFile file(QDir(folder).filePath(m.name));
        if (!file.open(QIODevice::WriteOnly))
            throw std::runtime_error(("Écriture impossible : " + file.fileName()).toStdString());
        extract(archive, m, file);
    }
    return QDir(folder).filePath(index->name);
}
} // namespace t64::chessbase::detail

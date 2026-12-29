// SPDX-License-Identifier: AGPL-3.0-or-later
#include "video.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>

namespace t64 {
namespace {
// Les bits d'une unité H.264, avec les codes d'Exp-Golomb de la norme.
class Bits {
  public:
    explicit Bits(std::uint8_t header) { out_ += char(header); }
    void put(std::uint32_t value, int count) {
        for (int i = count - 1; i >= 0; --i) {
            byte_ = byte_ << 1 | (value >> i & 1);
            if (++used_ == 8) {
                out_ += char(byte_);
                byte_ = 0;
                used_ = 0;
            }
        }
    }
    void unsignedCode(std::uint32_t value) {
        ++value;
        int length = 0;
        while (value >> (length + 1))
            ++length;
        put(0, length);
        put(value, length + 1);
    }
    void signedCode(int value) { unsignedCode(value > 0 ? 2 * value - 1 : -2 * value); }
    void align() {
        while (used_)
            put(0, 1);
    }
    void bytes(const std::uint8_t *from, std::size_t count) { // seulement une fois aligné
        out_.append(reinterpret_cast<const char *>(from), count);
    }
    std::string finish() {
        put(1, 1);
        align();
        // Deux octets nuls suivis d'un petit nombre annonceraient une nouvelle unité : la
        // norme veut un 3 entre les deux.
        std::string safe;
        safe.reserve(out_.size() + 16);
        int zeros = 0;
        for (const char c : out_) {
            const auto value = static_cast<std::uint8_t>(c);
            if (zeros == 2 && value <= 3) {
                safe += '\3';
                zeros = 0;
            }
            safe += c;
            zeros = value ? 0 : zeros + 1;
        }
        return safe;
    }

  private:
    std::string out_;
    std::uint32_t byte_ = 0;
    int used_ = 0;
};

void big(std::string &out, std::uint64_t value, int bytes = 4) {
    for (int shift = 8 * (bytes - 1); shift >= 0; shift -= 8)
        out += char(value >> shift);
}
std::string box(const char *type, const std::string &content) {
    std::string out;
    big(out, content.size() + 8);
    return out + type + content;
}
std::string sequence(int columns, int rows, int right, int bottom) {
    Bits b(0x67);
    b.put(66, 8);   // profil de base
    b.put(0xC0, 8); // compatible avec les profils de base contraint et principal
    b.put(51, 8);   // niveau 5.1 : la première image peut être lourde
    b.unsignedCode(0);
    b.unsignedCode(4); // numéro d'image sur huit bits
    b.unsignedCode(2); // l'ordre d'affichage est celui du fichier
    b.unsignedCode(1); // une image de référence
    b.put(0, 1);
    b.unsignedCode(std::uint32_t(columns - 1));
    b.unsignedCode(std::uint32_t(rows - 1));
    b.put(1, 1);
    b.put(1, 1);
    b.put(right || bottom, 1);
    if (right || bottom) {
        b.unsignedCode(0);
        b.unsignedCode(std::uint32_t(right / 2));
        b.unsignedCode(0);
        b.unsignedCode(std::uint32_t(bottom / 2));
    }
    b.put(1, 1);     // de quoi lire les couleurs : BT.709, plage réduite
    b.put(0, 2);     // ni proportions, ni recadrage d'écran
    b.put(1, 1);
    b.put(5, 3);
    b.put(0, 1);
    b.put(1, 1);
    for (int i = 0; i < 3; ++i)
        b.put(1, 8);
    b.put(0, 6);
    return b.finish();
}
std::string picture() {
    Bits b(0x68);
    b.unsignedCode(0);
    b.unsignedCode(0);
    b.put(0, 2);
    b.unsignedCode(0);
    b.unsignedCode(0);
    b.unsignedCode(0);
    b.put(0, 3);
    b.signedCode(0);
    b.signedCode(0);
    b.signedCode(0);
    b.put(1, 1); // le filtre d'adoucissement se règle, donc s'éteint, image par image
    b.put(0, 2);
    return b.finish();
}
} // namespace

VideoWriter::VideoWriter(int width, int height, int fps)
    : width_(width), height_(height), fps_(fps), columns_((width + 15) / 16), rows_((height + 15) / 16) {
    if (width < 16 || height < 16 || width > 4096 || height > 4096 || width % 2 || height % 2 || fps < 1 || fps > 120)
        throw std::runtime_error("Dimensions de vidéo invalides.");
    blocks_.resize(std::size_t(columns_) * std::size_t(rows_) * 384);
    raw_.resize(std::size_t(columns_) * std::size_t(rows_));
}

bool VideoWriter::changed(const std::uint32_t *pixels, int column, int row) const {
    const int x = column * 16, count = std::min(16, width_ - x);
    for (int y = row * 16, end = std::min(y + 16, height_); y < end; ++y) {
        const auto at = std::size_t(y) * std::size_t(width_) + std::size_t(x);
        if (std::memcmp(pixels + at, previous_.data() + at, std::size_t(count) * 4))
            return true;
    }
    return false;
}

void VideoWriter::convert(const std::uint32_t *pixels, int column, int row, std::uint8_t *out) const {
    // Au-delà du bord, le dernier pixel se répète : cette frange n'est jamais montrée.
    const auto at = [&](int x, int y) {
        return pixels[std::size_t(std::min(row * 16 + y, height_ - 1)) * std::size_t(width_) +
                      std::size_t(std::min(column * 16 + x, width_ - 1))];
    };
    const auto red = [](std::uint32_t p) { return int(p >> 16 & 255); };
    const auto green = [](std::uint32_t p) { return int(p >> 8 & 255); };
    const auto blue = [](std::uint32_t p) { return int(p & 255); };
    for (int y = 0; y < 16; ++y)
        for (int x = 0; x < 16; ++x) {
            const auto p = at(x, y);
            *out++ = std::uint8_t(16 + ((11966 * red(p) + 40254 * green(p) + 4064 * blue(p) + 32768) >> 16));
        }
    for (const bool second : {false, true})
        for (int y = 0; y < 16; y += 2)
            for (int x = 0; x < 16; x += 2) {
                int r = 0, g = 0, b = 0;
                for (const auto p : {at(x, y), at(x + 1, y), at(x, y + 1), at(x + 1, y + 1)}) {
                    r += red(p);
                    g += green(p);
                    b += blue(p);
                }
                const int value = second ? 28784 * r - 26145 * g - 2639 * b : -6596 * r - 22189 * g + 28785 * b;
                *out++ = std::uint8_t(128 + ((value + 131072) >> 18));
            }
}

void VideoWriter::append(const std::string &unit) {
    big(data_, unit.size());
    data_ += unit;
    sizes_.push_back(std::uint32_t(unit.size() + 4));
}

void VideoWriter::encode(const std::uint32_t *pixels) {
    const bool first = sizes_.empty();
    Bits b(first ? 0x65 : 0x41);
    b.unsignedCode(0);
    b.unsignedCode(first ? 7 : 5); // image complète, ou déduite de la précédente
    b.unsignedCode(0);
    b.put(std::uint32_t(sizes_.size()) & 255, 8);
    if (first)
        b.unsignedCode(0);
    else
        b.put(0, 2);
    b.put(0, first ? 2 : 1);
    b.signedCode(0);
    b.unsignedCode(1); // sans adoucissement : ce qui est écrit s'affiche tel quel
    std::uint32_t skipped = 0;
    for (int row = 0; row < rows_; ++row)
        for (int column = 0; column < columns_; ++column) {
            const auto index = std::size_t(row) * std::size_t(columns_) + std::size_t(column);
            if (!first && (!pixels || !changed(pixels, column, row))) {
                raw_[index] = 0;
                ++skipped;
                continue;
            }
            auto *block = blocks_.data() + index * 384;
            convert(pixels, column, row, block);
            if (!first) {
                b.unsignedCode(skipped);
                skipped = 0;
            }
            // Le bloc prolonge-t-il ses voisins, vers le bas ou vers la droite ?
            const auto *above = row ? block - std::size_t(columns_) * 384 : nullptr;
            const auto *left = column ? block - 384 : nullptr;
            const auto extends = [&](int from, int side, bool down) {
                const auto *neighbour = down ? above : left;
                if (!neighbour)
                    return false;
                for (int y = 0; y < side; ++y)
                    for (int x = 0; x < side; ++x)
                        if (block[from + y * side + x] !=
                            neighbour[from + (down ? (side - 1) * side + x : y * side + side - 1)])
                            return false;
                return true;
            };
            const auto direction = [&](int from, int side) {
                return extends(from, side, true) ? 0 : extends(from, side, false) ? 1 : -1;
            };
            const int luma = direction(0, 16);
            const bool down = extends(256, 8, true) && extends(320, 8, true);
            const bool across = !down && extends(256, 8, false) && extends(320, 8, false);
            const std::uint32_t base = first ? 0 : 5;
            if (luma >= 0 && (down || across)) {
                b.unsignedCode(base + 1 + std::uint32_t(luma)); // Intra 16 × 16 sans aucun reste
                b.unsignedCode(down ? 2 : 1);
                b.signedCode(0);
                // « Aucun coefficient » s'écrit selon ce qu'en ont les voisins.
                const int sum = (left ? raw_[index - 1] : 0) + (above ? raw_[index - std::size_t(columns_)] : 0);
                const int near = left && above ? (sum + 1) / 2 : sum;
                if (near >= 8)
                    b.put(3, 6);
                else
                    b.put(1, 1);
                raw_[index] = 0;
            } else {
                b.unsignedCode(base + 25);
                b.align();
                b.bytes(block, 384);
                raw_[index] = 16;
            }
        }
    if (skipped)
        b.unsignedCode(skipped);
    append(b.finish());
}

void VideoWriter::addFrame(const std::uint32_t *pixels) {
    encode(pixels);
    previous_.assign(pixels, pixels + std::size_t(width_) * std::size_t(height_));
}

void VideoWriter::hold(int frames) {
    if (sizes_.empty())
        throw std::runtime_error("Vidéo sans image.");
    for (int i = 0; i < frames; ++i)
        encode(nullptr);
}

std::string VideoWriter::finish() {
    if (sizes_.empty())
        throw std::runtime_error("Vidéo sans image.");
    const auto duration = std::uint32_t(sizes_.size());
    const auto scale = std::uint32_t(fps_);
    const auto words = [](std::initializer_list<std::uint32_t> values) {
        std::string out;
        for (const auto value : values)
            big(out, value);
        return out;
    };
    const std::string matrix = words({0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000});
    const auto sps = sequence(columns_, rows_, columns_ * 16 - width_, rows_ * 16 - height_), pps = picture();
    std::string config{1, sps[1], sps[2], sps[3], char(0xFF), char(0xE1)};
    big(config, sps.size(), 2);
    config += sps + '\1';
    big(config, pps.size(), 2);
    config += pps;
    std::string sample = words({0, 1, 0, 0, 0, 0});
    big(sample, std::uint64_t(width_), 2);
    big(sample, std::uint64_t(height_), 2);
    sample += words({0x480000, 0x480000, 0});
    big(sample, 1, 2);
    sample.append(32, '\0');
    big(sample, 24, 2);
    big(sample, 0xFFFF, 2);
    std::string sizes = words({0, 0, duration});
    for (const auto size : sizes_)
        big(sizes, size);
    const std::string type = box("ftyp", std::string("isom") + words({512}) + "isomiso2avc1mp41");
    // La table des matières passe devant : une vidéo se lit alors dès le début de son envoi.
    const auto contents = [&](std::uint32_t offset) {
        const auto table = box("stbl", box("stsd", words({0, 1}) + box("avc1", sample + box("avcC", config))) +
                                           box("stts", words({0, 1, duration, 1})) + box("stss", words({0, 1, 1})) +
                                           box("stsc", words({0, 1, 1, duration, 1})) + box("stsz", sizes) +
                                           box("stco", words({0, 1, offset})));
        const auto media = box("vmhd", words({1, 0, 0})) + box("dinf", box("dref", words({0, 1}) + box("url ", words({1})))) + table;
        const auto track = box("tkhd", words({3, 0, 0, 1, 0, duration, 0, 0, 0, 0}) + matrix +
                                           words({std::uint32_t(width_) << 16, std::uint32_t(height_) << 16})) +
                           box("mdia", box("mdhd", words({0, 0, 0, scale, duration, 0x55C40000})) +
                                           box("hdlr", words({0, 0}) + "vide" + words({0, 0, 0}) + std::string("Trait64") + '\0') +
                                           box("minf", media));
        return box("moov", box("mvhd", words({0, 0, 0, scale, duration, 0x10000, 0x1000000, 0, 0}) + matrix +
                                           words({0, 0, 0, 0, 0, 0, 2})) + box("trak", track));
    };
    const auto offset = type.size() + contents(0).size() + 8;
    return type + contents(std::uint32_t(offset)) + box("mdat", data_);
}
} // namespace t64

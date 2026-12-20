// SPDX-License-Identifier: AGPL-3.0-or-later
#include "gif.h"
#include <algorithm>
#include <array>
#include <stdexcept>

namespace t64 {
namespace {
void put16(std::string &out, int value) {
    out += char(value & 0xff);
    out += char((value >> 8) & 0xff);
}
// LZW à longueur de code variable, en sous-blocs de 255 octets au plus.
void compress(std::string &out, const std::vector<std::uint8_t> &pixels, int minCode) {
    const int clear = 1 << minCode, end = clear + 1;
    // Le dictionnaire est un arbre : next[code][octet] donne le code prolongé, 0 si absent.
    static thread_local std::vector<std::array<std::uint16_t, 256>> next(4096);
    std::string bytes;
    std::uint32_t buffer = 0;
    int pending = 0, width = minCode + 1, free = end + 1;
    const auto emit = [&](int code) {
        buffer |= std::uint32_t(code) << pending;
        for (pending += width; pending >= 8; pending -= 8, buffer >>= 8)
            bytes += char(buffer & 0xff);
    };
    const auto reset = [&] {
        for (int i = 0; i < clear; ++i)
            next[size_t(i)].fill(0);
        width = minCode + 1;
        free = end + 1;
    };
    reset();
    emit(clear);
    int current = pixels.front();
    for (size_t i = 1; i < pixels.size(); ++i) {
        const int k = pixels[i];
        if (const int known = next[size_t(current)][size_t(k)]) {
            current = known;
            continue;
        }
        emit(current);
        next[size_t(free)].fill(0);
        next[size_t(current)][size_t(k)] = std::uint16_t(free);
        if (free >= (1 << width))
            ++width;
        if (++free == 4096) {
            emit(clear);
            reset();
        }
        current = k;
    }
    emit(current);
    emit(end);
    if (pending > 0)
        bytes += char(buffer & 0xff);
    out += char(minCode);
    for (size_t at = 0; at < bytes.size(); at += 255) {
        const size_t n = std::min<size_t>(255, bytes.size() - at);
        out += char(n);
        out.append(bytes, at, n);
    }
    out += '\0';
}
} // namespace

GifWriter::GifWriter(int width, int height, std::vector<std::uint32_t> palette)
    : width_(width), height_(height), bits_(1) {
    if (width <= 0 || height <= 0 || width > 0xffff || height > 0xffff || palette.empty() || palette.size() > 256)
        throw std::invalid_argument("dimensions ou palette GIF invalides");
    while ((1u << bits_) < palette.size())
        ++bits_;
    palette.resize(size_t(1) << bits_);
    out_ = "GIF89a";
    put16(out_, width);
    put16(out_, height);
    out_ += char(0xf0 | (bits_ - 1));
    out_ += std::string(2, '\0');
    for (const auto c : palette) {
        out_ += char((c >> 16) & 0xff);
        out_ += char((c >> 8) & 0xff);
        out_ += char(c & 0xff);
    }
    out_ += std::string("\x21\xff\x0bNETSCAPE2.0\x03\x01\x00\x00\x00", 19);
}

void GifWriter::addFrame(const std::vector<std::uint8_t> &indices, int delay) {
    if (indices.size() != size_t(width_) * size_t(height_))
        throw std::invalid_argument("image GIF de mauvaise taille");
    delay = std::clamp(delay, 0, 0xffff);
    int left = 0, top = 0, right = width_ - 1, bottom = height_ - 1;
    if (!previous_.empty()) {
        left = width_, top = height_, right = -1, bottom = -1;
        for (int y = 0; y < height_; ++y)
            for (int x = 0; x < width_; ++x)
                if (indices[size_t(y * width_ + x)] != previous_[size_t(y * width_ + x)])
                    left = std::min(left, x), right = std::max(right, x), top = std::min(top, y),
                    bottom = std::max(bottom, y);
        if (right < 0) { // rien n'a changé : la précédente reste affichée plus longtemps
            const int total = std::min(0xffff, (std::uint8_t(out_[lastDelay_]) | std::uint8_t(out_[lastDelay_ + 1]) << 8) + delay);
            out_[lastDelay_] = char(total & 0xff);
            out_[lastDelay_ + 1] = char(total >> 8);
            return;
        }
    }
    out_ += std::string("\x21\xf9\x04\x04", 4); // l'image précédente reste en place
    lastDelay_ = out_.size();
    put16(out_, delay);
    out_ += std::string(2, '\0');
    out_ += '\x2c';
    put16(out_, left);
    put16(out_, top);
    put16(out_, right - left + 1);
    put16(out_, bottom - top + 1);
    out_ += '\0';
    std::vector<std::uint8_t> region;
    region.reserve(size_t(right - left + 1) * size_t(bottom - top + 1));
    for (int y = top; y <= bottom; ++y)
        region.insert(region.end(), indices.begin() + y * width_ + left, indices.begin() + y * width_ + right + 1);
    compress(out_, region, std::max(2, bits_));
    previous_ = indices;
}

std::string GifWriter::finish() {
    return out_ + ';';
}
} // namespace t64

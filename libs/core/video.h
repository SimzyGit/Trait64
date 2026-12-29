// SPDX-License-Identifier: AGPL-3.0-or-later
// Une vidéo MP4 (H.264) sans encodeur extérieur. Un échiquier n'a rien d'un film : d'une
// image à l'autre presque tout est immobile. Un bloc qui n'a pas changé est « sauté », un
// bloc uni ou rayé se déduit de ses voisins, et les autres s'écrivent tels quels (I_PCM).
// Le résultat est sans perte, se lit partout, et l'encodeur tient en deux cents lignes.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace t64 {
class VideoWriter {
  public:
    VideoWriter(int width, int height, int fps); // dimensions paires
    // pixels : 0xRRGGBB, `width` par ligne.
    void addFrame(const std::uint32_t *pixels);
    // La dernière image dure `frames` images de plus.
    void hold(int frames);
    std::string finish();

  private:
    using Block = std::uint8_t[384]; // luminance 16 × 16, puis les deux chromas 8 × 8
    void convert(const std::uint32_t *pixels, int column, int row, std::uint8_t *out) const;
    bool changed(const std::uint32_t *pixels, int column, int row) const;
    void append(const std::string &unit);
    void encode(const std::uint32_t *pixels);

    int width_, height_, fps_, columns_, rows_;
    std::vector<std::uint32_t> previous_;
    std::vector<std::uint8_t> blocks_; // l'image courante, bloc par bloc
    std::vector<std::uint8_t> raw_;    // 16 si le bloc est écrit tel quel : le codage du voisin en dépend
    std::string data_;
    std::vector<std::uint32_t> sizes_;
};
} // namespace t64

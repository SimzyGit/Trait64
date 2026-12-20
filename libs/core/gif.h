// SPDX-License-Identifier: AGPL-3.0-or-later
// Encodeur GIF animé minimal : palette commune, compression LZW, et pour chaque image
// seul le rectangle qui a changé depuis la précédente.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace t64 {
class GifWriter {
public:
    // palette : couleurs 0xRRGGBB, 256 au plus ; une boucle infinie est demandée.
    GifWriter(int width, int height, std::vector<std::uint32_t> palette);
    // indices : width × height entrées de la palette ; delay en centièmes de seconde.
    void addFrame(const std::vector<std::uint8_t> &indices, int delay);
    std::string finish();

private:
    int width_, height_, bits_;
    std::string out_;
    std::vector<std::uint8_t> previous_;
    std::size_t lastDelay_ = 0; // position du délai de la dernière image, pour l'allonger
};
} // namespace t64

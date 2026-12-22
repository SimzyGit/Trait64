// SPDX-License-Identifier: AGPL-3.0-or-later
#include "parallel.h"
#include <optional>

namespace t64 {
void readPgnParallel(std::istream &input, int workers, const std::function<void(Game &&, uint64_t)> &consume,
                     const std::function<void(uint64_t)> &progress) {
    using Parsed = std::optional<Game>;
    transformPgnParallel<Parsed>(
        input, workers,
        [](const std::string &text) -> Parsed {
            auto games = parsePgn(text, 1);
            return games.empty() ? Parsed() : Parsed(std::move(games[0]));
        },
        [&](Parsed &&game, uint64_t offset) {
            if (game)
                consume(std::move(*game), offset);
        },
        progress);
}
} // namespace t64

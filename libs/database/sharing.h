// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "hardware.h"
#include <QScopeGuard>
#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

namespace t64 {
// Rejouer quelques centaines de parties prend une seconde ou deux sur un cœur : on se les
// partage. `each` ne touche que l'élément qu'on lui donne, et ne lève rien.
inline void shareOut(size_t count, const std::shared_ptr<std::atomic_bool> &canceled,
              const std::function<void(size_t)> &each) {
    std::atomic_size_t next{0};
    const auto work = [&] {
        for (size_t at = next++; at < count && !(canceled && canceled->load()); at = next++)
            each(at);
    };
    {
        std::vector<std::thread> others;
        const auto join = qScopeGuard([&] {
            for (auto &other : others)
                other.join();
        });
        for (int i = 1; i < recommendedImportWorkers() && size_t(i) < count; ++i)
            others.emplace_back([&work] {
                yieldToOthers();
                work();
            });
        work();
    }
    if (canceled && canceled->load())
        throw std::runtime_error("Recherche annulée.");
}
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fsrs.h"
#include <algorithm>
#include <cmath>

namespace t64::fsrs {
namespace {
constexpr double w[]{0.40255, 1.18385, 3.173,   15.69105, 7.1949, 0.5345,  1.4604, 0.0046,  1.54575, 0.1192,
                     1.01925, 1.9395,  0.11,    0.29605,  2.2698, 0.2315,  2.9898, 0.51655, 0.6621};
constexpr double decay = -0.5, factor = 19. / 81;
double first(int grade) {
    return std::clamp(w[4] - std::exp(w[5] * (grade - 1)) + 1, 1., 10.);
}
} // namespace

double recall(const Memory &memory, double elapsed) {
    return memory.stability > 0 ? std::pow(1 + factor * std::max(0., elapsed) / memory.stability, decay) : 0;
}

Memory review(const Memory &before, double elapsed, Grade grade) {
    if (before.stability <= 0)
        return {w[grade - 1], first(grade)};
    Memory after;
    // La difficulté glisse selon la réponse, de moins en moins près de 10, et revient
    // doucement vers celle d'une carte facile.
    const double moved = before.difficulty - w[6] * (grade - 3) * (10 - before.difficulty) / 9;
    after.difficulty = std::clamp(w[7] * first(Easy) + (1 - w[7]) * moved, 1., 10.);
    const double s = before.stability, d = before.difficulty, r = recall(before, elapsed);
    if (elapsed < 1) // revue le même jour
        after.stability = s * std::exp(w[17] * (grade - 3 + w[18]));
    else if (grade == Again)
        after.stability = std::min(s, w[11] * std::pow(d, -w[12]) * (std::pow(s + 1, w[13]) - 1) * std::exp(w[14] * (1 - r)));
    else
        after.stability = s * (1 + std::exp(w[8]) * (11 - d) * std::pow(s, -w[9]) * (std::exp(w[10] * (1 - r)) - 1) *
                                       (grade == Hard ? w[15] : grade == Easy ? w[16] : 1));
    after.stability = std::clamp(after.stability, .01, 36500.);
    return after;
}

int interval(const Memory &memory, double wanted) {
    const double days = memory.stability / factor * (std::pow(std::clamp(wanted, .7, .97), 1 / decay) - 1);
    return int(std::clamp(std::round(days), 1., 3650.));
}

Memory inherited(int interval, int reviews, int successes) {
    if (interval <= 0 || reviews <= 0)
        return {};
    const double failures = 1 - double(successes) / reviews;
    return {double(interval), std::clamp(5 + 5 * failures, 1., 10.)};
}
} // namespace t64::fsrs

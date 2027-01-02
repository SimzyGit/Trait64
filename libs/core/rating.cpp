// SPDX-License-Identifier: AGPL-3.0-or-later
#include "rating.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <map>

namespace t64 {
namespace {
// Table 8.1.1, pour un score de 50 % à 100 % ; en dessous, l'opposé.
constexpr std::array<int, 51> gaps{0,   7,   14,  21,  29,  36,  43,  50,  57,  65,  72,  80,  87,  95,  102, 110, 117,
                                   125, 133, 141, 149, 158, 166, 175, 184, 193, 202, 211, 220, 230, 240, 251, 262, 273,
                                   284, 296, 309, 322, 336, 351, 366, 383, 401, 422, 444, 470, 501, 538, 589, 677, 800};
// Table 8.1.2 : le plus grand écart qui donne encore 50 %, 51 %… 99 % au mieux classé.
constexpr std::array<int, 50> spans{3,   10,  17,  25,  32,  39,  46,  53,  61,  68,  76,  83,  91,  98,  106, 113, 121,
                                    129, 137, 145, 153, 162, 170, 179, 188, 197, 206, 215, 225, 235, 245, 256, 267, 278,
                                    290, 302, 315, 328, 344, 357, 374, 391, 411, 432, 456, 484, 517, 559, 619, 735};

// La même courbe sans l'arrondi au pour cent, pour les fourchettes.
double smoothGap(double share) {
    return share <= 0 ? -800 : share >= 1 ? 800 : std::clamp(-400 * std::log10(1 / share - 1), -800.0, 800.0);
}

struct Title {
    const char *name;
    int performance, average, floor;
    std::vector<std::string> masters;
};
const std::vector<Title> &titles() {
    static const std::vector<Title> all{{"GM", 2600, 2380, 2200, {"GM"}},
                                        {"IM", 2450, 2230, 2050, {"GM", "IM"}},
                                        {"WGM", 2400, 2180, 2000, {"GM", "IM", "WGM"}},
                                        {"WIM", 2250, 2030, 1850, {"GM", "IM", "WGM", "WIM"}}};
    return all;
}
} // namespace

int ratingDifference(double points, int games) {
    if (games <= 0)
        return 0;
    // Le demi pour cent s'arrondit vers le haut (B.01, 1.4.9).
    const int percent = std::clamp(int(std::floor(100 * points / games + .5 + 1e-9)), 0, 100);
    return percent >= 50 ? gaps[size_t(percent - 50)] : -gaps[size_t(50 - percent)];
}

double expectedScore(int rating, int opponent) {
    int gap = std::abs(rating - opponent);
    if (rating < 2650)
        gap = std::min(gap, 400);
    const auto step = std::lower_bound(spans.begin(), spans.end(), gap) - spans.begin();
    const double higher = (50 + double(step)) / 100;
    return rating >= opponent ? higher : 1 - higher;
}

int developmentCoefficient(int rating, bool newcomer, bool junior, bool reached2400, int games) {
    int k = 20;
    if (newcomer || (junior && rating < 2300))
        k = 40;
    else if (reached2400 || rating >= 2400)
        k = 10;
    return games * k > 700 ? 700 / games : k;
}

double pointsToReach(int rating, int target, int opponent, int games, int k) {
    if (games <= 0 || k <= 0)
        return -1;
    const double needed = games * expectedScore(rating, opponent) + double(target - rating) / k;
    const double points = std::ceil(2 * needed - 1e-9) / 2;
    return points > games ? -1 : std::max(0., points);
}

Performance performance(const std::vector<RatedGame> &games) {
    Performance out;
    double sum = 0, squares = 0;
    for (const auto &game : games)
        if (game.opponent > 0 && game.score >= 0)
            ++out.games, sum += game.opponent, out.score += game.score, squares += game.score * game.score;
    if (!out.games)
        return out;
    const double n = out.games, share = out.score / n;
    out.average = int(std::lround(sum / n));
    out.rating = out.average + ratingDifference(out.score, out.games);
    // Intervalle de Wilson. Les nulles rendent le score moins dispersé qu'à pile ou face :
    // la partie compte alors pour plus d'une.
    const double spread = squares / n - share * share, coin = share * (1 - share);
    const double trials = spread > 1e-9 && coin > 0 ? n * std::min(4.0, coin / spread) : n;
    constexpr double z = 1.96;
    const double middle = share + z * z / (2 * trials), scale = 1 + z * z / trials;
    const double reach = z * std::sqrt(coin / trials + z * z / (4 * trials * trials));
    if (share > 0)
        out.low = std::max(1, int(std::lround(sum / n + smoothGap((middle - reach) / scale))));
    if (share < 1)
        out.high = std::max(1, int(std::lround(sum / n + smoothGap((middle + reach) / scale))));
    return out;
}

int initialRating(const std::vector<RatedGame> &games) {
    int count = 0;
    double sum = 0, score = 0;
    for (const auto &game : games)
        if (game.opponent > 0 && game.score >= 0)
            ++count, sum += game.opponent, score += game.score;
    if (count < 5 || score <= 0)
        return 0;
    const int rating = int(std::lround((sum + 3600) / (count + 2))) + ratingDifference(score + 1, count + 2);
    return rating < 1400 ? 0 : std::min(rating, 2200);
}

std::vector<NormCheck> normChecks(const std::vector<RatedGame> &games, const std::string &federation) {
    std::vector<NormCheck> out;
    const int count = int(games.size());
    if (!count)
        return out;
    int titled = 0, played = 0;
    double score = 0;
    std::map<std::string, int> countries;
    for (const auto &game : games) {
        titled += !game.title.empty() && game.title != "CM" && game.title != "WCM";
        if (!game.federation.empty())
            ++countries[game.federation];
        if (game.score >= 0)
            ++played, score += game.score;
    }
    int foreign = 0, largest = 0;
    for (const auto &[name, players] : countries) {
        foreign += name != federation && name != "FID";
        largest = std::max(largest, players);
    }
    const auto own = countries.find(federation);
    const int compatriots = own == countries.end() ? 0 : own->second;
    for (const auto &title : titles()) {
        NormCheck check;
        check.title = title.name;
        std::vector<int> elos;
        int masters = 0;
        for (const auto &game : games) {
            elos.push_back(game.opponent > 0 ? game.opponent : 1400);
            masters += std::ranges::find(title.masters, game.title) != title.masters.end();
        }
        // Un seul adversaire, le plus faible, est relevé au plancher.
        auto &weakest = *std::ranges::min_element(elos);
        weakest = std::max(weakest, title.floor);
        double sum = 0;
        for (const int elo : elos)
            sum += elo;
        check.average = int(std::floor(sum / count + .5));
        const auto reaches = [&](double points) {
            return points >= .35 * count && check.average + ratingDifference(points, count) >= title.performance;
        };
        check.performance = check.average + ratingDifference(score, count);
        check.enoughGames = count >= 9;
        check.titled = 2 * titled >= count;
        check.enoughMasters = masters >= std::max(3, (count + 2) / 3);
        check.enoughCountries = foreign >= 2 && 5 * compatriots <= 3 * count && 3 * largest <= 2 * count;
        check.strongOpponents = check.average >= title.average;
        check.enoughScore = reaches(score);
        for (double more = 0; more <= count - played; more += .5)
            if (reaches(score + more)) {
                check.needed = more;
                break;
            }
        check.achieved = played == count && check.enoughGames && check.titled && check.enoughMasters &&
                         check.enoughCountries && check.strongOpponents && check.enoughScore;
        out.push_back(std::move(check));
    }
    return out;
}
} // namespace t64

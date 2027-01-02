// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pairing.h"
#include "rating.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numeric>
#include <set>

namespace t64 {
std::vector<Round> roundRobin(int players) {
    std::vector<Round> rounds;
    if (players < 2)
        return rounds;
    const int n = players + players % 2; // le dernier, s'il est fictif, est l'exempt
    std::vector<int> seat(static_cast<size_t>(n));
    std::iota(seat.begin(), seat.end(), 0);
    std::vector<int> balance(size_t(n), 0), last(size_t(n), 0);
    for (int r = 0; r < n - 1; ++r) {
        Round round;
        for (int i = 0; i < n / 2; ++i) {
            int a = seat[size_t(i)], b = seat[size_t(n - 1 - i)];
            if (a >= players || b >= players) {
                round.push_back({std::min(a, b), -1, 1});
                continue;
            }
            // Les Blancs à qui en a eu le moins, puis à qui avait les Noirs la dernière fois.
            if (balance[size_t(a)] != balance[size_t(b)] ? balance[size_t(a)] > balance[size_t(b)]
                                                         : last[size_t(a)] > last[size_t(b)] || (last[size_t(a)] == last[size_t(b)] && (r + i) % 2))
                std::swap(a, b);
            ++balance[size_t(a)], --balance[size_t(b)], last[size_t(a)] = 1, last[size_t(b)] = -1;
            round.push_back({a, b});
        }
        // L'exempt en dernier.
        std::stable_partition(round.begin(), round.end(), [](const Pairing &p) { return p.black >= 0; });
        rounds.push_back(round);
        std::rotate(seat.begin() + 1, seat.end() - 1, seat.end());
    }
    return rounds;
}

namespace {
struct Record {
    double score = 0;
    int colour = 0, last = 0; // Blancs +1, Noirs −1
    bool bye = false;
    std::set<int> met;
};
std::vector<Record> records(size_t count, const std::vector<Round> &rounds) {
    std::vector<Record> out(count);
    for (const auto &round : rounds)
        for (const auto &p : round) {
            if (p.white < 0 || size_t(p.white) >= count)
                continue;
            if (p.black < 0) {
                out[size_t(p.white)].score += p.result;
                out[size_t(p.white)].bye = out[size_t(p.white)].bye || p.result == 1;
                continue;
            }
            auto &w = out[size_t(p.white)], &b = out[size_t(p.black)];
            if (!p.forfeit) {
                w.met.insert(p.black), b.met.insert(p.white);
                ++w.colour, --b.colour, w.last = 1, b.last = -1;
            }
            if (p.result >= 0)
                w.score += p.result, b.score += 1 - p.result;
        }
    return out;
}
} // namespace

Round swissRound(const std::vector<Entrant> &entrants, const std::vector<Round> &played,
                 const std::vector<int> &half, const std::vector<int> &away) {
    const auto rec = records(entrants.size(), played);
    const auto in = [](const std::vector<int> &list, int player) { return std::find(list.begin(), list.end(), player) != list.end(); };
    std::vector<int> order;
    for (int i = 0; i < int(entrants.size()); ++i)
        if (!in(half, i) && !in(away, i))
            order.push_back(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) {
        if (rec[size_t(a)].score != rec[size_t(b)].score)
            return rec[size_t(a)].score > rec[size_t(b)].score;
        if (entrants[size_t(a)].rating != entrants[size_t(b)].rating)
            return entrants[size_t(a)].rating > entrants[size_t(b)].rating;
        return a < b;
    });
    // Apparier une liste ordonnée : le premier contre l'adversaire le plus proche de l'idéal
    // (même score, la moitié du groupe plus bas, comme le système hollandais), sans revanche.
    // Retour en arrière si la fin ne s'apparie plus ; au-delà d'un budget, les revanches
    // sont admises plutôt que de bloquer.
    std::vector<std::pair<int, int>> pairs;
    long budget = 200000;
    std::function<bool(std::vector<int> &, bool)> match = [&](std::vector<int> &left, bool rematches) {
        if (left.empty())
            return true;
        if (--budget < 0 && !rematches)
            return false;
        const int p = left.front();
        const double score = rec[size_t(p)].score;
        int group = 0;
        for (const int q : left)
            group += rec[size_t(q)].score == score;
        const int ideal = std::max(1, group / 2);
        std::vector<int> candidates(left.begin() + 1, left.end());
        std::stable_sort(candidates.begin(), candidates.end(), [&](int a, int b) {
            const auto cost = [&](int q) {
                const auto at = std::find(left.begin(), left.end(), q) - left.begin();
                return std::abs(rec[size_t(q)].score - score) * 1000 + std::abs(double(at - ideal));
            };
            return cost(a) < cost(b);
        });
        for (const int q : candidates) {
            if (!rematches && rec[size_t(p)].met.count(q))
                continue;
            std::vector<int> rest;
            for (const int x : left)
                if (x != p && x != q)
                    rest.push_back(x);
            pairs.emplace_back(p, q);
            if (match(rest, rematches))
                return true;
            pairs.pop_back();
        }
        return false;
    };
    Round round;
    // L'exempt : le moins bien classé qui ne l'a pas encore été, tant que le reste s'apparie.
    std::vector<int> candidatesForBye;
    if (order.size() % 2)
        for (auto it = order.rbegin(); it != order.rend(); ++it)
            if (!rec[size_t(*it)].bye)
                candidatesForBye.push_back(*it);
    if (order.size() % 2 && candidatesForBye.empty())
        candidatesForBye.push_back(order.back());
    bool done = false;
    for (const bool rematches : {false, true}) {
        for (size_t i = 0; i < std::max<size_t>(1, candidatesForBye.size()) && !done; ++i) {
            std::vector<int> left;
            for (const int x : order)
                if (order.size() % 2 == 0 || x != candidatesForBye[i])
                    left.push_back(x);
            pairs.clear();
            budget = 200000;
            if (match(left, rematches)) {
                done = true;
                round.clear();
                for (const auto &[a, b] : pairs) {
                    const auto &ra = rec[size_t(a)], &rb = rec[size_t(b)];
                    // Les Blancs à qui en a eu le moins, puis à qui avait les Noirs la dernière
                    // fois ; sinon au mieux classé.
                    const bool aWhite = ra.colour != rb.colour ? ra.colour < rb.colour
                                        : ra.last != rb.last   ? ra.last < rb.last
                                                               : played.size() % 2 == 0;
                    round.push_back(aWhite ? Pairing{a, b} : Pairing{b, a});
                }
                if (order.size() % 2)
                    round.push_back({candidatesForBye[i], -1, 1});
            }
        }
        if (done)
            break;
    }
    for (int i = 0; i < int(entrants.size()); ++i)
        if (in(half, i) && !in(away, i))
            round.push_back({i, -1, .5});
    return round;
}

Round knockoutRound(const std::vector<Entrant> &entrants, const std::vector<Round> &played) {
    std::vector<int> left; // dans l'ordre du tableau ; −1 : place vide
    if (played.empty()) {
        std::vector<int> seeds(entrants.size());
        std::iota(seeds.begin(), seeds.end(), 0);
        std::stable_sort(seeds.begin(), seeds.end(), [&](int a, int b) { return entrants[size_t(a)].rating > entrants[size_t(b)].rating; });
        // 1-8, 4-5, 2-7, 3-6 : les deux premiers ne peuvent se croiser qu'en finale.
        std::vector<size_t> places{0};
        while (places.size() < seeds.size()) {
            std::vector<size_t> wider;
            for (size_t i = 0; i < places.size(); ++i) {
                const size_t other = 2 * places.size() - 1 - places[i];
                wider.push_back(i % 2 ? other : places[i]);
                wider.push_back(i % 2 ? places[i] : other);
            }
            places = wider;
        }
        for (const size_t place : places)
            left.push_back(place < seeds.size() ? seeds[place] : -1);
    } else
        for (const auto &p : played.back())
            left.push_back(p.black < 0 || p.result == 1 ? p.white : p.black);
    Round round;
    if (left.size() < 2)
        return round;
    const auto rec = records(entrants.size(), played);
    for (size_t i = 0; i + 1 < left.size(); i += 2) {
        int a = left[i], b = left[i + 1];
        if (a < 0 || b < 0) {
            round.push_back({std::max(a, b), -1, 1});
            continue;
        }
        const auto &ra = rec[size_t(a)], &rb = rec[size_t(b)];
        if (ra.colour != rb.colour ? ra.colour > rb.colour : ra.last != rb.last ? ra.last > rb.last : i / 2 % 2)
            std::swap(a, b);
        round.push_back({a, b});
    }
    return round;
}

std::vector<Member> clubLadder(const std::vector<ClubEvent> &events) {
    std::vector<Member> members;
    const auto key = [](std::string name) {
        for (auto &c : name)
            if (c >= 'A' && c <= 'Z')
                c = char(c - 'A' + 'a');
        return name;
    };
    std::map<std::string, size_t> known;
    for (const auto &event : events) {
        std::vector<size_t> seat; // la place de chaque inscrit dans le classement
        for (const auto &entrant : event.entrants) {
            const auto [it, fresh] = known.try_emplace(key(entrant.name), members.size());
            if (fresh) {
                const int start = entrant.rating > 0 ? entrant.rating : 1500;
                members.push_back({entrant.name, double(start), 0, start});
            }
            seat.push_back(it->second);
        }
        // Tout un tournoi se compte d'après l'Elo d'entrée, comme à la FIDE.
        std::vector<double> gained(event.entrants.size(), 0);
        std::vector<int> played(event.entrants.size(), 0);
        for (const auto &round : event.rounds)
            for (const auto &p : round) {
                if (p.black < 0 || p.result < 0 || p.forfeit || size_t(std::max(p.white, p.black)) >= seat.size() || p.white < 0)
                    continue;
                for (const bool white : {true, false}) {
                    const auto me = size_t(white ? p.white : p.black), them = size_t(white ? p.black : p.white);
                    const double points = white ? p.result : 1 - p.result;
                    auto &member = members[seat[me]];
                    gained[me] += points - expectedScore(int(std::lround(member.rating)), int(std::lround(members[seat[them]].rating)));
                    ++played[me];
                    ++(points == 1 ? member.wins : points == 0 ? member.losses : member.draws);
                }
            }
        for (size_t i = 0; i < seat.size(); ++i) {
            if (!played[i])
                continue;
            auto &member = members[seat[i]];
            member.change = (member.games < 30 ? 40 : 20) * gained[i];
            member.games += played[i];
            ++member.events;
        }
        for (size_t i = 0; i < seat.size(); ++i)
            if (played[i])
                members[seat[i]].rating = std::max(100., members[seat[i]].rating + members[seat[i]].change);
    }
    std::erase_if(members, [](const Member &m) { return !m.games; });
    std::stable_sort(members.begin(), members.end(), [](const Member &a, const Member &b) { return a.rating > b.rating; });
    return members;
}

std::vector<Standing> standings(const std::vector<Entrant> &entrants, const std::vector<Round> &rounds) {
    const auto rec = records(entrants.size(), rounds);
    std::vector<Standing> out(entrants.size());
    std::vector<double> opponents(entrants.size(), 0);
    std::vector<int> rated(entrants.size(), 0);
    std::vector<double> ratedPoints(entrants.size(), 0);
    for (size_t i = 0; i < out.size(); ++i)
        out[i].player = int(i), out[i].score = rec[i].score;
    for (const auto &round : rounds)
        for (const auto &p : round) {
            if (p.black < 0 || p.result < 0 || p.forfeit)
                continue;
            for (const bool white : {true, false}) {
                const int me = white ? p.white : p.black, them = white ? p.black : p.white;
                const double points = white ? p.result : 1 - p.result;
                auto &s = out[size_t(me)];
                ++s.games;
                s.wins += points == 1;
                s.buchholz += rec[size_t(them)].score;
                s.sonneborn += points * rec[size_t(them)].score;
                if (const int r = entrants[size_t(them)].rating; r > 0)
                    opponents[size_t(me)] += r, ++rated[size_t(me)], ratedPoints[size_t(me)] += points;
            }
        }
    for (size_t i = 0; i < out.size(); ++i)
        if (rated[i]) {
            out[i].performance = int(std::lround(double(opponents[i]) / rated[i])) + ratingDifference(ratedPoints[i], rated[i]);
        }
    const auto key = [&](const Standing &s) {
        return std::make_tuple(s.score, s.buchholz, s.sonneborn, s.wins);
    };
    std::stable_sort(out.begin(), out.end(), [&](const Standing &a, const Standing &b) {
        if (key(a) != key(b))
            return key(a) > key(b);
        return entrants[size_t(a.player)].rating > entrants[size_t(b.player)].rating;
    });
    for (size_t i = 0; i < out.size(); ++i)
        out[i].rank = i > 0 && key(out[i]) == key(out[i - 1]) ? out[i - 1].rank : int(i) + 1;
    return out;
}
} // namespace t64

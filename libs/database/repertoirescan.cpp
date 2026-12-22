// SPDX-License-Identifier: AGPL-3.0-or-later
#include "repertoirescan.h"
#include <algorithm>

namespace t64 {
namespace {
constexpr int fewGames = 10;           // en dessous, des fréquences ne disent rien
constexpr double commonReply = .03;    // une réponse sur trente mérite d'être préparée
constexpr double popularMove = .08;    // un coup « naturel », que beaucoup jouent
constexpr double losingScore = .38;    // et qui rapporte nettement moins que l'égalité
constexpr double rarest = .002;        // les positions atteintes moins souvent sont laissées
void sortByChance(QVariantList &rows) {
    std::stable_sort(rows.begin(), rows.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["chance"].toDouble() > b.toMap()["chance"].toDouble();
    });
}
} // namespace

RepertoireScan::RepertoireScan(Database::RepertoireGraph graph, int limit) : graph_(std::move(graph)), limit_(limit) {
    push(graph_.root, 1);
}
void RepertoireScan::push(const QString &key, double chance) {
    if (chance < rarest || !graph_.positions.contains(key))
        return;
    queue_.emplace_back(chance, key);
    std::push_heap(queue_.begin(), queue_.end());
}
QString RepertoireScan::next() {
    while (!queue_.empty() && asked_ < limit_) {
        std::pop_heap(queue_.begin(), queue_.end());
        const auto [chance, key] = queue_.back();
        queue_.pop_back();
        // Atteinte par deux chemins, une position n'est lue qu'une fois, par le plus fréquent.
        if (seen_.contains(key))
            continue;
        seen_ << key;
        // Une fin de ligne : rien n'y est préparé, donc rien n'y manque.
        const auto &position = graph_.positions[key];
        if (position.moves.empty())
            continue;
        current_ = key;
        chance_ = chance;
        ++asked_;
        return position.fen;
    }
    return {};
}
void RepertoireScan::feed(const QVariantList &moves) {
    const auto &position = graph_.positions[current_];
    const bool mine = position.whiteToMove == graph_.white;
    // Chez soi, on suit son coup principal ; les autres coups préparés sont rares par choix.
    if (mine)
        push(position.moves.front().second, chance_);
    qint64 total = 0;
    for (const auto &value : moves)
        total += value.toMap()["count"].toLongLong();
    if (total < fewGames) {
        // Sans fréquences, on suppose les réponses préparées également probables.
        if (!mine)
            for (const auto &[uci, target] : position.moves)
                push(target, chance_ / double(position.moves.size()));
        return;
    }
    for (const auto &value : moves) {
        auto move = value.toMap();
        const auto uci = move["uci"].toString();
        const auto count = move["count"].toLongLong();
        const double share = double(count) / double(total);
        const double wins = move[position.whiteToMove ? "white" : "black"].toDouble();
        const double score = count ? (wins + move["draw"].toDouble() / 2) / double(count) : 0;
        const auto prepared = std::find_if(position.moves.begin(), position.moves.end(),
                                           [&](const auto &known) { return known.first == uci; });
        const bool known = prepared != position.moves.end();
        if (!mine && known)
            push(prepared->second, chance_ * share);
        const bool trap = share >= popularMove && score <= losingScore && count >= fewGames && !(mine && known);
        if (!trap && (mine || known || share < commonReply))
            continue;
        const QVariantMap row{{"fen", position.fen}, {"san", move["san"]},        {"uci", uci},
                              {"count", count},      {"share", share},            {"chance", chance_ * share},
                              {"score", score},      {"prepared", !mine && known}, {"mine", mine}};
        if (trap)
            traps_ << row;
        if (!mine && !known && share >= commonReply)
            spots_ << row;
    }
}
QVariantMap RepertoireScan::report() const {
    auto spots = spots_, traps = traps_;
    sortByChance(spots);
    sortByChance(traps);
    return {{"spots", spots}, {"traps", traps}};
}
} // namespace t64

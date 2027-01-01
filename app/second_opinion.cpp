// SPDX-License-Identifier: AGPL-3.0-or-later
// Deux regards sur une partie : ce qu'un second moteur juge autrement que le premier, et le
// temps passé sur chaque coup en face des fautes.
#include "controller.h"
#include "accuracy.h"

namespace {
// Deux avis divergent quand l'un voit une vraie faute et l'autre non, ou quand ils s'écartent
// de plus d'un pion sur la perte ou sur la position.
bool differ(const QVariantMap &a, const QVariantMap &b) {
    if (!a["lossKnown"].toBool() || !b["lossKnown"].toBool())
        return false;
    const double first = a["loss"].toDouble(), second = b["loss"].toDouble();
    const bool fault = (first >= 100) != (second >= 100) && std::abs(first - second) >= 50;
    const double x = a["score"].toDouble(), y = b["score"].toDouble();
    return fault || std::abs(first - second) >= 100 || (std::abs(x - y) >= 1 && std::min(std::abs(x), std::abs(y)) < 3);
}
} // namespace

void Controller::askSecondOpinion(const QString &key) {
    if (reviewing_ || review_.isEmpty() || trainingActive())
        return;
    const auto depth = reviewDepth_, milliseconds = reviewMilliseconds_;
    const bool passes = reviewTwoPasses_;
    firstOpinion_ = Verdict{review_, reviewScores_, reviewQuality_, reviewAccuracy_};
    opinionKey_ = key;
    analyseGame(milliseconds, passes, depth);
    opinionKey_.clear();
    if (!reviewing_) // le moteur n'a pas démarré
        settleOpinion(false);
    else
        opinion_ = {{"running", true}};
    emit reviewChanged();
}
void Controller::settleOpinion(bool finished) {
    if (!firstOpinion_)
        return;
    const auto second = std::exchange(review_, firstOpinion_->rows);
    reviewScores_ = firstOpinion_->scores;
    reviewQuality_ = firstOpinion_->quality;
    reviewAccuracy_ = firstOpinion_->accuracy;
    firstOpinion_.reset();
    opinion_.clear();
    if (!finished)
        return;
    QHash<int, QVariantMap> byNode;
    for (const auto &row : second)
        byNode.insert(row.toMap()["node"].toInt(), row.toMap());
    QVariantList rows;
    for (const auto &value : review_) {
        const auto first = value.toMap(), other = byNode.value(first["node"].toInt());
        if (!differ(first, other))
            continue;
        const auto number = reviewGame_.boardAt(first["parent"].toInt()).fullMoveNumber();
        rows << QVariantMap{{"node", first["node"]},
                            {"move", QString::number(number) + (first["white"].toBool() ? ". " : "… ") + first["move"].toString()},
                            {"firstEval", first["eval"]}, {"firstLabel", first["label"]},
                            {"secondEval", other["eval"]}, {"secondLabel", other["label"]}};
    }
    opinion_ = {{"running", false},
                {"first", review_.isEmpty() ? QVariant() : review_.first().toMap()["engine"]},
                {"second", second.isEmpty() ? QVariant() : second.first().toMap()["engine"]},
                {"moves", review_.size()},
                {"rows", rows}};
}
QVariantMap Controller::moveClock() const {
    const auto times = t64::moveTimes(game_);
    const auto line = game_.mainline();
    QHash<int, double> losses;
    for (const auto &value : review_) {
        const auto row = value.toMap();
        losses.insert(row["node"].toInt(), row["loss"].toDouble());
    }
    QVariantList rows;
    std::array<std::vector<double>, 2> bySide;
    for (size_t i = 1; i < line.size(); ++i) {
        const bool white = game_.boardAt(line[i - 1]).sideToMove() == chess::Color::WHITE;
        if (times[i] >= 0)
            bySide[white ? 0 : 1].push_back(times[i]);
        rows << QVariantMap{{"node", line[i]},
                            {"white", white},
                            {"move", QString::fromStdString(game_.nodes[size_t(line[i])].san)},
                            {"seconds", times[i] >= 0 ? QVariant(times[i]) : QVariant()},
                            {"loss", losses.value(line[i])}};
    }
    if (bySide[0].size() + bySide[1].size() < 4)
        return {};
    QVariantMap result{{"rows", rows}};
    for (int side = 0; side < 2; ++side) {
        auto &spent = bySide[side];
        if (spent.empty())
            continue;
        const auto middle = spent.begin() + std::ptrdiff_t(spent.size() / 2);
        std::nth_element(spent.begin(), middle, spent.end());
        const double usual = *middle;
        int faults = 0, hasty = 0;
        for (const auto &value : rows) {
            const auto row = value.toMap();
            if (row["white"].toBool() != (side == 0) || row["seconds"].isNull() || row["loss"].toDouble() < 100)
                continue;
            ++faults;
            hasty += row["seconds"].toDouble() < usual;
        }
        result[side == 0 ? "white" : "black"] = QVariantMap{{"usual", usual}, {"faults", faults}, {"hasty", hasty}};
    }
    return result;
}

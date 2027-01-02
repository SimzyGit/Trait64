// SPDX-License-Identifier: AGPL-3.0-or-later
#include "club_quiz.h"
#include "game.h"
#include <QMap>
#include <algorithm>

namespace t64 {
void ClubQuiz::ask(const QString &fen, const QString &answer, int seconds, qint64 now) {
    fen_ = fen;
    answer_ = answer;
    given_.clear();
    gained_.clear();
    begun_ = now;
    ends_ = now + seconds * 1000LL;
    ++number_;
    open_ = true;
}

bool ClubQuiz::reply(const QString &player, const QString &uci, qint64 now) {
    if (!open_ || now >= ends_ || given_.contains(player))
        return false;
    const auto board = checkedBoard(fen_.toStdString());
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    if (std::ranges::none_of(legal, [&](const chess::Move &m) { return chess::uci::moveToUci(m) == uci.toStdString(); }))
        return false;
    given_[player] = {uci, now};
    return true;
}

void ClubQuiz::close() {
    if (!open_)
        return;
    open_ = false;
    for (auto it = given_.cbegin(); it != given_.cend(); ++it)
        if (it->first == answer_) {
            gained_[it.key()] = 10 + int(5 * (ends_ - it->second) / std::max<qint64>(1, ends_ - begun_));
            points_[it.key()] += gained_[it.key()];
        }
}

QVariantMap ClubQuiz::state(const std::function<QString(const QString &)> &shown) const {
    if (!started())
        return {};
    QVariantMap out{{"open", open_}, {"number", number_}, {"ends", ends_}, {"fen", fen_}, {"answered", answered()}};
    if (open_)
        return out;
    QMap<QString, int> count;
    for (const auto &each : given_)
        ++count[each.first];
    QVariantList moves;
    for (auto it = count.cbegin(); it != count.cend(); ++it)
        moves << QVariantMap{{"move", shown(it.key())}, {"count", it.value()}, {"right", it.key() == answer_}};
    std::ranges::stable_sort(moves, [](const QVariant &a, const QVariant &b) { return a.toMap()["count"].toInt() > b.toMap()["count"].toInt(); });
    out["answer"] = shown(answer_);
    out["last"] = answer_;
    out["moves"] = moves;
    return out;
}
} // namespace t64

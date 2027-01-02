// SPDX-License-Identifier: AGPL-3.0-or-later
// Le quiz du club : une position au tableau, chacun répond sur son téléphone, une seule fois.
// Une bonne réponse vaut dix points, et jusqu'à cinq de plus selon le temps qui restait.
#pragma once
#include <QHash>
#include <QString>
#include <QVariantList>
#include <functional>

namespace t64 {
class ClubQuiz {
  public:
    void ask(const QString &fen, const QString &answer, int seconds, qint64 now);
    // Vrai quand la réponse est retenue : un coup légal, à temps, et le premier de ce joueur.
    bool reply(const QString &player, const QString &uci, qint64 now);
    void close(); // compte les points
    bool open() const { return open_; }
    bool started() const { return number_ > 0; }
    qint64 ends() const { return ends_; }
    int answered() const { return int(given_.size()); }
    QString fen() const { return fen_; }
    QString answer() const { return answer_; }
    QString given(const QString &player) const { return given_.value(player).first; }
    int gained(const QString &player) const { return gained_.value(player); }
    int points(const QString &player) const { return points_.value(player); }
    // {open, number, ends, fen, answered, answer, moves: [{move, count, right}]} ; la réponse et la
    // répartition n'apparaissent qu'une fois la question close.
    QVariantMap state(const std::function<QString(const QString &uci)> &shown) const;

  private:
    QString fen_, answer_;
    QHash<QString, std::pair<QString, qint64>> given_;
    QHash<QString, int> gained_, points_;
    qint64 begun_ = 0, ends_ = 0;
    int number_ = 0;
    bool open_ = false;
};
} // namespace t64

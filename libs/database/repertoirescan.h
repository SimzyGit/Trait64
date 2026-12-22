// SPDX-License-Identifier: AGPL-3.0-or-later
// Parcourt un répertoire avec les coups réellement joués (la bibliothèque, ou l'explorateur
// Lichess à votre niveau) : les réponses fréquentes sans suite préparée, et les pièges, ces
// coups que beaucoup jouent et qui perdent. Les positions sont demandées une à une, de la plus
// probable à la moins probable : une source lente n'interroge que celles qui comptent.
#pragma once
#include "database.h"

namespace t64 {
class RepertoireScan {
  public:
    RepertoireScan(Database::RepertoireGraph graph, int limit);
    // La position à interroger ensuite, vide quand le parcours est fini.
    QString next();
    // Ses coups : [{uci, san, count, white, draw, black}].
    void feed(const QVariantList &moves);
    int asked() const { return asked_; }
    int limit() const { return limit_; }
    // {spots : [{fen, san, uci, count, share, chance, score}], traps : [{…, mine}]}, les plus
    // probables d'abord. `mine` : le coup perdant est de votre camp, donc à éviter.
    QVariantMap report() const;

  private:
    void push(const QString &key, double chance);
    Database::RepertoireGraph graph_;
    int limit_, asked_ = 0;
    std::vector<std::pair<double, QString>> queue_; // un tas, la plus probable en tête
    QSet<QString> seen_;
    QString current_;
    double chance_ = 0;
    QVariantList spots_, traps_;
};
} // namespace t64

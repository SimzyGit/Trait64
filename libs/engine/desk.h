// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "uci.h"
#include <atomic>
#include <memory>

namespace t64 {
// Un moteur que l'on interroge comme une fonction : pour les traitements de fond, qui
// attendent chaque réponse dans leur propre fil. À créer et à détruire dans ce fil.
class EngineDesk {
  public:
    EngineDesk(const QString &executable, int threads, int hash, int lines, const QVariantMap &options = {},
               std::shared_ptr<std::atomic_bool> canceled = {});
    // Les lignes à la profondeur demandée, au plus `milliseconds` ; limitées à `only` s'il
    // n'est pas vide. Lance une exception si le moteur s'arrête ou si l'on annule.
    QVariantList search(const QString &fen, int depth, int milliseconds, const QStringList &only = {});
    // Ce que jouerait un humain, d'après un réseau Maia : coup UCI → probabilité (0 à 1).
    QHash<QString, double> policy(const QString &fen);
    // Une ligne « info string e2e4 (322) N: … (P: 11.85%) … » de lc0.
    static QPair<QString, double> parsePolicy(const QString &line);

  private:
    QVariantList wait(const QString &fen, const std::function<void()> &go, int limit);
    Uci engine_;
    std::shared_ptr<std::atomic_bool> canceled_;
};
} // namespace t64

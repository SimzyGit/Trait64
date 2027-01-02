// SPDX-License-Identifier: AGPL-3.0-or-later
// Quand revoir une carte, une position de répertoire ou un puzzle manqué : FSRS (fsrs.h),
// avec la probabilité de rappel que vise le joueur.
#pragma once
#include "fsrs.h"
#include <QDate>
#include <QSqlQuery>
#include <algorithm>
#include <atomic>

namespace t64 {
inline std::atomic<double> recallTarget{.9}; // réglage « Rappel visé »

struct Schedule {
    fsrs::Memory memory;
    int days = 1;
};
// Les colonnes lues : interval, reviews, successes, due, stability, difficulty.
inline Schedule afterReview(const QSqlQuery &row, bool success, double target = recallTarget) {
    const int interval = row.value(0).toInt();
    fsrs::Memory memory{row.value(4).toDouble(), row.value(5).toDouble()};
    if (memory.stability <= 0) // planifiée avant FSRS
        memory = fsrs::inherited(interval, row.value(1).toInt(), row.value(2).toInt());
    const auto last = QDate::fromString(row.value(3).toString().left(10), Qt::ISODate).addDays(-interval);
    const auto elapsed = std::max<qint64>(0, last.daysTo(QDate::currentDate()));
    Schedule next{fsrs::review(memory, double(elapsed), success ? fsrs::Good : fsrs::Again)};
    // Une réponse manquée se revoit le lendemain, quoi que dise la formule.
    next.days = success ? fsrs::interval(next.memory, target) : 1;
    return next;
}
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
// Les cadences enregistrées, proposées d'un clic au début d'une partie.
#include "controller.h"

QVariantList Controller::clocks() const { return settings_.value("clocks").toList(); }

void Controller::saveClock(const QVariantMap &clock) {
    const auto mode = clock["mode"].toString();
    const int moves = std::clamp(clock["periodMoves"].toInt(), 0, 100);
    const QVariantMap kept{{"minutes", std::clamp(clock["minutes"].toInt(), 1, 180)},
                           {"increment", std::clamp(clock["increment"].toInt(), 0, 120)},
                           {"mode", QStringList{"bronstein", "delay"}.contains(mode) ? mode : QString("fischer")},
                           {"periodMoves", moves},
                           {"periodMinutes", moves ? std::clamp(clock["periodMinutes"].toInt(), 0, 180) : 0}};
    auto list = clocks();
    list.removeAll(kept);
    list.prepend(kept);
    settings_.setValue("clocks", list.mid(0, 12));
    emit clocksChanged();
}

void Controller::removeClock(int index) {
    auto list = clocks();
    if (index < 0 || index >= list.size())
        return;
    list.removeAt(index);
    settings_.setValue("clocks", list);
    emit clocksChanged();
}

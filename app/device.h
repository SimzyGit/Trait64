// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QColor>
#include <QString>

// Ce que seul l'appareil sait faire. Sur ordinateur, tout est sans effet.
namespace t64::device {
bool share(const QString &text); // la feuille de partage ; faux s'il n'y en a pas
void vibrate(bool strong);
void keepAwake(bool on);
void systemBars(const QColor &color, bool light);
bool darkSystem();
void remindDaily(int hour); // moins de zéro : plus de rappel
bool onBattery(); // faux aussi quand le système ne le dit pas
QString inbox(); // où ShareLaunch dépose ce que les autres applications envoient
} // namespace t64::device

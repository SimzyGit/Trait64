// SPDX-License-Identifier: AGPL-3.0-or-later
// Les petites conversions que partagent les fichiers du contrôleur.
#pragma once
#include "require.h"
#include <QSaveFile>
#include <QString>
#include <QStringList>
#include <algorithm>
#include "game.h"

inline QString qs(const std::string &v) {
    return QString::fromStdString(v);
}
inline QString squareName(int index) {
    return QString(QChar('a' + index % 8)) + QChar('1' + index / 8);
}
inline int squareIndex(const QString &sq) {
    return sq.size() == 2 && sq[0] >= 'a' && sq[0] <= 'h' && sq[1] >= '1' && sq[1] <= '8'
               ? (sq[1].unicode() - '1') * 8 + sq[0].unicode() - 'a'
               : -1;
}
inline void atomicWrite(const QString &path, const QByteArray &bytes) {
    QSaveFile f(path);
    t64::require(f.open(QIODevice::WriteOnly), f.errorString());
    t64::require(f.write(bytes) == bytes.size(), f.errorString());
    t64::require(f.commit(), f.errorString());
}
inline QString clockText(qint64 ms) {
    ms = std::max<qint64>(0, ms);
    return QString("%1:%2").arg(ms / 60000).arg((ms / 1000) % 60, 2, 10, QChar('0'));
}
// La commande UCI qui mène le moteur à ce nœud, avec les coups pour qu'il voie les répétitions.
inline QString uciPosition(const t64::Game &g, int node) {
    QStringList moves;
    for (int n = node; n > 0; n = g.nodes[size_t(n)].parent)
        moves.prepend(qs(g.nodes[size_t(n)].uci));
    return "position fen " + qs(g.nodes[0].fen) + (moves.empty() ? "" : " moves " + moves.join(' '));
}

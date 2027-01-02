// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QByteArray>
#include <QString>
#include <functional>
#include <vector>

namespace t64 {
// Ne télécharger d'une version que ce qui change, à la façon de rsync. La publication joint à
// chaque AppImage la liste de ses blocs (packaging/blocks.py) ; ceux que l'ancien fichier a
// déjà, où qu'ils soient, y sont repris. Cette liste n'a pas à être de confiance : le fichier
// reconstitué passe la même empreinte signée qu'un téléchargement entier.
struct BlockList {
    qint64 size = 0;
    int block = 0;
    std::vector<quint32> weak;
    std::vector<QByteArray> strong;
    static BlockList parse(const QByteArray &data, qint64 expected); // vide si illisible
    bool valid() const { return block > 0; }
};
// Pour chaque bloc, où l'ancien fichier le contient ; -1 : à télécharger.
std::vector<qint64> knownBlocks(const QString &old, const BlockList &list, const std::function<bool()> &stop = {});
// Les plages à demander, [début, fin[ ; deux plages proches n'en font qu'une.
std::vector<std::pair<qint64, qint64>> missingRanges(const std::vector<qint64> &known, const BlockList &list);
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "opening_names.h"
#include <QFile>
#include <QHash>
#include <QStringList>

namespace {
struct Words {
    QHash<QString, QStringList> whole, tail, qualifier;
};
const Words &words() {
    static const Words all = [] {
        Words w;
        QFile file(":/assets/openings/names.tsv");
        if (file.open(QIODevice::ReadOnly))
            for (const auto &line : QString::fromUtf8(file.readAll()).split('\n')) {
                const auto fields = line.split('\t');
                if (fields.size() != 8)
                    continue;
                auto &table = fields[0] == "=" ? w.whole : fields[0] == "+" ? w.tail : w.qualifier;
                table.insert(fields[1], fields.mid(2));
            }
        return w;
    }();
    return all;
}
QString segment(const QString &text, int column, bool first) {
    const auto &w = words();
    const auto lower = [&](QString s) {
        // Après les deux-points, l'allemand garde ses majuscules ; ailleurs, la minuscule.
        if (!first && column != 2)
            s[0] = s[0].toLower();
        return s;
    };
    if (const auto whole = w.whole.constFind(text); whole != w.whole.cend())
        return lower(whole->at(column));
    // Le mot final le plus long d'abord : « Gambit Accepted » avant « Accepted ».
    for (qsizetype cut = text.indexOf(' '); cut > 0; cut = text.indexOf(' ', cut + 1)) {
        const auto tail = w.tail.constFind(text.mid(cut + 1));
        if (tail == w.tail.cend())
            continue;
        auto name = text.left(cut);
        const auto pattern = tail->at(column);
        QString out;
        if (const auto known = w.qualifier.constFind(name); known != w.qualifier.cend()) {
            name = known->at(column);
            // « klassische Variante », mais « Zweispringer-Variante ».
            const bool adjective = (name.endsWith('e') && name != "dame") || name == "open" || name == "gesloten";
            out = QString(pattern).replace(column == 2 || column == 5 ? "%1-" : "%1",
                                           adjective && (column == 2 || column == 5) ? name + ' '
                                           : column == 2 || column == 5              ? name + '-'
                                                                                     : name);
        } else {
            if (name.endsWith("'s"))
                name.chop(2);
            out = QString(pattern).replace("%1", name);
        }
        if (first)
            out[0] = out[0].toUpper();
        return out;
    }
    return text;
}
} // namespace

QString t64::openingName(const QString &english, const QString &language) {
    static const QStringList order{"fr", "es", "de", "it", "pt", "nl"};
    const int column = int(order.indexOf(language));
    if (column < 0 || english.isEmpty())
        return english;
    const auto colon = english.indexOf(": ");
    QString out = segment(english.left(colon < 0 ? english.size() : colon), column, true);
    if (colon < 0)
        return out;
    out += column == 0 ? QString::fromUtf8(" : ") : QString(": ");
    QStringList rest;
    for (const auto &part : english.mid(colon + 2).split(", "))
        rest << segment(part, column, false);
    return out + rest.join(", ");
}

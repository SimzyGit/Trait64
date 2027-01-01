// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <QRegularExpression>
#include <QString>
#include <atomic>
namespace t64 {
// La façon de compter de la langue affichée : le français met zéro au singulier, et les
// catalogues allemand et néerlandais écrivent « (e) », « (en) » pour un pluriel.
enum class Counting { Plain, ZeroIsOne, Germanic };
inline Counting countingOf(const QString &language) {
    return language == "fr" || language == "pt"   ? Counting::ZeroIsOne
           : language == "de" || language == "nl" ? Counting::Germanic
                                                  : Counting::Plain;
}
inline std::atomic<Counting> currentCounting = Counting::ZeroIsOne;
// Accorde « 1 partie(s) » et « 5 partie(s) » avec le nombre qui précède, une fois les
// valeurs posées : « 1 partie », « 5 parties ». Sans nombre, le pluriel. Les catalogues
// écrivent la marque à leur façon (« partita/e », « Zug/Züge », « posição(ões) »).
inline QString counted(const QString &text, Counting counting = currentCounting) {
    if (!text.contains(u'(') && !text.contains(u'/'))
        return text;
    static const QRegularExpression mark(
        QString::fromUtf8("(?<number>\\d+(?:[\\x{202f}\\x{a0}.,’ ]\\d{3}(?!\\d))*(?:[.,]\\d+)?)"
                          "|(?<word>\\p{L}+)\\((?<ending>s|es|x|nt|ões|ies|i|n|en|e|ten|ken|’s|ες)\\)"
                          "|(?<one>\\p{L}{3,})/(?!s\\b)(?<many>\\p{Ll}{1,2}(?!\\p{L})|\\p{L}{3,})"),
        QRegularExpression::UseUnicodePropertiesOption);
    QString out;
    bool single = false;
    qsizetype last = 0;
    for (auto found = mark.globalMatch(text); found.hasNext();) {
        const auto m = found.next();
        out += text.mid(last, m.capturedStart() - last);
        last = m.capturedEnd();
        if (const auto number = m.captured("number"); !number.isEmpty()) {
            // Un groupe de trois chiffres après un séparateur, c'est mille ou plus.
            static const QRegularExpression thousands("\\D\\d{3}(?!\\d)");
            const double value = QString(number).replace(',', '.').toDouble();
            single = !number.contains(thousands) && (counting == Counting::ZeroIsOne ? value < 2 : value == 1);
            out += number;
            continue;
        }
        if (auto word = m.captured("word"); !word.isEmpty()) {
            const auto ending = m.captured("ending");
            if (ending.startsWith('e') && ending != "es" && counting != Counting::Germanic) {
                out += m.captured(); // « seul(e) » : un genre, pas un nombre
                continue;
            }
            if (single) {
                out += word;
                continue;
            }
            if (word.endsWith(QString::fromUtf8("ão")))
                word = word.chopped(2) + QString::fromUtf8("ões");
            else if (ending == "ies" || ending == QString::fromUtf8("ες"))
                word = word.chopped(1) + ending;
            else if (ending == "i")
                word = word.chopped(1) + (word.endsWith('a') ? "e" : "i");
            else if (ending == "es" && word.endsWith(QString::fromUtf8("ón")))
                word = word.chopped(2) + "ones";
            else if (ending == "es" && word.endsWith(QString::fromUtf8("és")))
                word = word.chopped(2) + "eses";
            else
                word += ending;
            out += word;
            continue;
        }
        const auto one = m.captured("one"), many = m.captured("many");
        if (many.size() > 2 && one.at(0) != many.at(0))
            out += m.captured(); // « cavallo/alfiere » n'est pas un pluriel
        else
            out += single ? one : many.size() > 2 ? many : one.chopped(1) + many;
    }
    return out + text.mid(last);
}
} // namespace t64

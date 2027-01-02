// SPDX-License-Identifier: AGPL-3.0-or-later
#include "season.h"
#include <QMap>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QUrl>
#include <QUrlQuery>

namespace t64 {
namespace {
// Les noms de mois français et anglais se distinguent à leurs premières lettres.
int monthNumber(const QString &word) {
    static const std::pair<const char *, int> names[]{
        {"jan", 1}, {"fev", 2}, {"feb", 2}, {"mar", 3}, {"avr", 4}, {"apr", 4}, {"mai", 5}, {"may", 5}, {"juin", 6}, {"jun", 6},
        {"juil", 7}, {"jul", 7}, {"aou", 8}, {"aug", 8}, {"sep", 9}, {"oct", 10}, {"nov", 11}, {"dec", 12}};
    auto plain = word.toLower().normalized(QString::NormalizationForm_D);
    plain.removeIf([](QChar c) { return c.category() == QChar::Mark_NonSpacing; });
    for (const auto &[start, month] : names)
        if (plain.startsWith(QLatin1String(start)))
            return month;
    return 0;
}
QString text(const QString &html) {
    return (html.contains('<') || html.contains('&') ? QTextDocumentFragment::fromHtml(html).toPlainText() : html).simplified().left(120);
}
} // namespace

QVariantList pastedRatings(const QString &pasted) {
    static const QRegularExpression iso(R"(\b((?:19|20)\d\d)[-/.](\d{1,2})(?:[-/.]\d{1,2})?\b)"),
        european(R"(\b(?:\d{1,2}[-/.])?(\d{1,2})[-/.]((?:19|20)\d\d)\b)"),
        worded(R"((\p{L}{3,9})\.?\s*((?:19|20)\d\d)\b)", QRegularExpression::UseUnicodePropertiesOption),
        rating(R"((?<![\d.,/-])([1-3]\d{3}|[89]\d\d)(?![\d.,/-]))");
    QMap<QString, int> months;
    for (const auto &raw : pasted.left(200000).split('\n')) {
        auto line = raw.simplified().left(300);
        int year = 0, month = 0;
        if (const auto m = iso.match(line); m.hasMatch()) {
            year = m.captured(1).toInt(), month = m.captured(2).toInt();
            line.remove(m.capturedStart(), m.capturedLength());
        } else if (const auto e = european.match(line); e.hasMatch()) {
            year = e.captured(2).toInt(), month = e.captured(1).toInt();
            line.remove(e.capturedStart(), e.capturedLength());
        } else if (const auto w = worded.match(line); w.hasMatch()) {
            year = w.captured(2).toInt(), month = monthNumber(w.captured(1));
            line.remove(w.capturedStart(), w.capturedLength());
        }
        const auto elo = rating.match(line);
        if (month >= 1 && month <= 12 && elo.hasMatch())
            months[QString("%1-%2").arg(year).arg(month, 2, 10, QChar('0'))] = elo.captured(1).toInt();
    }
    QVariantList out;
    for (auto it = months.cbegin(); it != months.cend(); ++it)
        out << QVariantMap{{"month", it.key()}, {"rating", it.value()}};
    return out;
}

QString playerSheetAddress(const QString &address) {
    QUrl url(address.trimmed().contains("://") ? address.trimmed() : "https://" + address.trimmed());
    static const QRegularExpression page("^/tnr\\d{1,10}\\.aspx$", QRegularExpression::CaseInsensitiveOption);
    const auto host = url.host().toLower();
    const auto player = QUrlQuery(url).queryItemValue("snr");
    if ((host != "chess-results.com" && !host.endsWith(".chess-results.com")) || !page.match(url.path()).hasMatch() || player.toInt() <= 0)
        return {};
    QUrl out("https://" + host + url.path());
    out.setQuery(QUrlQuery{{"lan", "1"}, {"art", "9"}, {"snr", QString::number(player.toInt())}});
    return out.toString();
}

QVariantMap lastPairing(const QByteArray &page) {
    const auto html = QString::fromUtf8(page.left(4 * 1024 * 1024));
    static const QRegularExpression row("<tr[^>]*>(.*?)</tr>", QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption),
        cell("<t[dh][^>]*>(.*?)</t[dh]>", QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption),
        heading("<h2[^>]*>(.*?)</h2>", QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    QStringList titles;
    QVariantMap last;
    for (auto rows = row.globalMatch(html); rows.hasNext();) {
        const auto inside = rows.next().captured(1);
        QStringList raw, cells;
        for (auto it = cell.globalMatch(inside); it.hasNext() && raw.size() < 30;)
            raw << it.next().captured(1);
        // Une page est faite de tableaux dans des tableaux : seules les lignes simples comptent.
        for (const auto &one : std::as_const(raw))
            cells << text(one.left(2000));
        if (cells.value(0) == "Rd." && cells.contains("Name")) {
            titles = cells;
            continue;
        }
        const int round = cells.value(0).toInt();
        if (titles.isEmpty() || round <= 0 || round > 50 || cells.size() < titles.size())
            continue;
        const auto at = [&](const char *title) { return cells.value(titles.indexOf(QLatin1String(title))); };
        const auto opponent = at("Name");
        if (opponent.isEmpty() || (!last.isEmpty() && round < last["round"].toInt()))
            continue;
        // La couleur est un petit carré à part, le résultat la case qui le suit.
        const auto colour = inside.contains("FarbewT") ? "white" : inside.contains("FarbesT") ? "black" : "";
        last = {{"round", round}, {"board", at("Bo.").toInt()}, {"opponent", opponent}, {"elo", at("Rtg").toInt()},
                {"colour", colour}, {"done", !cells.last().isEmpty()}};
    }
    if (last.isEmpty())
        return {};
    last["event"] = text(heading.match(html).captured(1).left(2000));
    const QRegularExpression when(QString(R"(Round %1 on (\d{4}/\d\d/\d\d) at (\d\d:\d\d))").arg(last["round"].toInt()));
    if (const auto m = when.match(html); m.hasMatch())
        last["when"] = QString(m.captured(1)).replace('/', '-') + 'T' + m.captured(2);
    return last;
}
} // namespace t64

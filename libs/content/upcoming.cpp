// SPDX-License-Identifier: AGPL-3.0-or-later
#include "upcoming.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <algorithm>
#include <stdexcept>

namespace t64 {
QVariantList upcomingTournaments(const QByteArray &answer, const QDate &today) {
    const auto body = answer.startsWith("\xEF\xBB\xBF") ? answer.mid(3) : answer;
    const QJsonValue data = QJsonDocument::fromJson(body).object()["data"];
    if (!data.isArray())
        throw std::runtime_error("Réponse de la FIDE illisible.");
    static const QRegularExpression blitz("\\bblitz\\b", QRegularExpression::CaseInsensitiveOption),
        rapid("\\b(rapide?s?|rapid(es|play)?|schnellschach)\\b", QRegularExpression::CaseInsensitiveOption),
        number("^[0-9]{1,12}$");
    // Les tournois rendus portent des liens HTML : seul leur texte compte.
    const auto plain = [](const QJsonValue &v) {
        const auto text = v.toString();
        return (text.contains('<') || text.contains('&') ? QTextDocumentFragment::fromHtml(text).toPlainText() : text)
            .simplified()
            .left(200);
    };
    QVariantList rows;
    for (const auto &value : data.toArray()) {
        const auto row = value.toArray();
        if (row.size() < 6 || !number.match(row[0].toString()).hasMatch())
            continue;
        const auto from = QDate::fromString(plain(row[4]), Qt::ISODate), to = QDate::fromString(plain(row[5]), Qt::ISODate);
        if (!from.isValid() || !to.isValid() || to < today || to < from)
            continue;
        const auto name = plain(row[1]);
        rows << QVariantMap{{"id", row[0].toString()},
                            {"name", name},
                            {"city", plain(row[2])},
                            {"from", from},
                            {"to", to},
                            {"days", int(from.daysTo(to)) + 1},
                            {"team", row[3].toString() == "t"},
                            {"cadence", blitz.match(name).hasMatch() ? "blitz" : rapid.match(name).hasMatch() ? "rapid" : ""}};
    }
    std::stable_sort(rows.begin(), rows.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["from"].toDate() < b.toMap()["from"].toDate();
    });
    return rows;
}
QByteArray tournamentEvent(const QVariantMap &tournament) {
    // Les virgules, points-virgules et barres se protègent ; une ligne ne dépasse pas 75 octets.
    const auto line = [](const char *key, QString text) {
        text.replace('\\', "\\\\").replace(',', "\\,").replace(';', "\\;").replace('\n', ' ').replace('\r', ' ');
        QByteArray out, row = QByteArray(key) + ':';
        for (const auto c : text.toUcs4()) {
            const auto bytes = QString::fromUcs4(reinterpret_cast<const char32_t *>(&c), 1).toUtf8();
            if (row.size() + bytes.size() > 73) {
                out += row + "\r\n";
                row = " ";
            }
            row += bytes;
        }
        return out + row + "\r\n";
    };
    const auto day = [&](const char *key, int more) { return tournament[key].toDate().addDays(more).toString("yyyyMMdd").toLatin1(); };
    bool official = false; // un tournoi ajouté à la main n'a pas de numéro FIDE
    tournament["id"].toString().toLongLong(&official);
    return "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Trait64//FR\r\nBEGIN:VEVENT\r\n" +
           line("UID", "fide-" + tournament["id"].toString() + "@trait64") +
           "DTSTAMP:" + QDateTime::currentDateTimeUtc().toString("yyyyMMdd'T'HHmmss'Z'").toLatin1() + "\r\n" +
           "DTSTART;VALUE=DATE:" + day("from", 0) + "\r\nDTEND;VALUE=DATE:" + day("to", 1) + "\r\n" + // le jour de fin est exclu
           line("SUMMARY", tournament["name"].toString()) + line("LOCATION", tournament["city"].toString()) +
           (official ? "URL:https://ratings.fide.com/tournament_information.phtml?event=" + tournament["id"].toString().toLatin1() + "\r\n" : QByteArray()) +
           "BEGIN:VALARM\r\nACTION:DISPLAY\r\n" + line("DESCRIPTION", tournament["name"].toString()) +
           "TRIGGER:-P7D\r\nEND:VALARM\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
}
} // namespace t64

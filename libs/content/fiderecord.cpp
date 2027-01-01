// SPDX-License-Identifier: AGPL-3.0-or-later
#include "fiderecord.h"
#include "fide.h"
#include "replies.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace t64 {
namespace {
QString plain(const QString &html) {
    return (html.contains('<') || html.contains('&') ? QTextDocumentFragment::fromHtml(html).toPlainText() : html)
        .simplified()
        .left(200);
}
QStringList cells(const QString &row) {
    static const QRegularExpression cell("<td[^>]*>(.*?)</td>", QRegularExpression::DotMatchesEverythingOption);
    QStringList out;
    for (auto all = cell.globalMatch(row); all.hasNext();)
        out << plain(all.next().captured(1));
    return out;
}
// Les titres de la fiche : « g », « m », « f », « c », précédés de « w » chez les femmes.
QString titleName(const QString &mark) {
    static const QHash<QString, QString> names{{"g", "GM"},   {"m", "IM"},   {"f", "FM"},   {"c", "CM"},
                                               {"wg", "WGM"}, {"wm", "WIM"}, {"wf", "WFM"}, {"wc", "WCM"}};
    return names.value(mark.toLower());
}
} // namespace

namespace {
// Les mois de la courbe, avec leur date ; une ligne sans date lisible est passée.
std::vector<std::pair<QDate, QJsonObject>> chartMonths(const QByteArray &chart) {
    const auto body = chart.trimmed();
    const auto document = QJsonDocument::fromJson(body.startsWith("\xEF\xBB\xBF") ? body.mid(3) : body);
    if (!document.isArray())
        throw std::runtime_error("Réponse de la FIDE illisible.");
    std::vector<std::pair<QDate, QJsonObject>> out;
    for (const auto &value : document.array()) {
        const auto row = value.toObject();
        if (const auto month = QLocale::c().toDate("1-" + row["date_2"].toString(), "d-yyyy-MMM"); month.isValid())
            out.emplace_back(month, row);
    }
    return out;
}
} // namespace

QStringList fideSheets(const QByteArray &chart) {
    static const char *const counts[] = {"period_games", "rapid_games", "blitz_games"};
    QStringList out;
    for (const auto &[month, row] : chartMonths(chart))
        for (int speed = 0; speed < 3; ++speed)
            if (row[counts[speed]].toVariant().toInt() > 0)
                out << month.toString(Qt::ISODate) + '/' + QString::number(speed);
    out.removeDuplicates();
    std::ranges::sort(out, std::greater());
    return out;
}

QVariantList fideRatings(const QByteArray &chart) {
    QMap<QString, QVariantMap> months;
    for (const auto &[month, row] : chartMonths(chart)) {
        QVariantMap ratings{{"month", month.toString("yyyy-MM")}};
        for (const auto &[key, field] : {std::pair{"standard", "rating"}, {"rapid", "rapid_rtng"}, {"blitz", "blitz_rtng"}})
            if (const int value = row[field].toVariant().toInt(); value > 0 && value < 4000)
                ratings[key] = value;
        if (ratings.size() > 1)
            months[ratings["month"].toString()] = ratings;
    }
    QVariantList out;
    for (const auto &ratings : std::as_const(months))
        out << ratings;
    return out;
}

QVariantMap latestSheet(const QVariantMap &record) {
    const auto events = record["events"].toMap();
    if (events.isEmpty())
        return {};
    const auto month = events.lastKey().section('/', 0, 0);
    QVariantList rows;
    for (int speed = 0; speed < 3; ++speed) {
        int games = 0;
        double change = 0;
        for (const auto &event : events[month + '/' + QString::number(speed)].toList())
            for (const auto &game : event.toMap()["games"].toList())
                ++games, change += game.toMap()["change"].toDouble();
        if (games)
            rows << QVariantMap{{"speed", speed}, {"games", games}, {"change", std::round(change * 10) / 10}};
    }
    return {{"month", month}, {"rows", rows}};
}

QVariantList fideSheet(const QByteArray &html, int speed, bool *valid) {
    const auto page = QString::fromUtf8(html);
    if (valid)
        *valid = page.contains("rtng_line01") || page.contains("No records found");
    static const QRegularExpression head(R"re(event=(\d{1,12})[^>]*>(.*?)</a>)re", QRegularExpression::DotMatchesEverythingOption),
        place(R"re(rtng_line02"[^>]*>\s*<strong>(.*?)</strong>)re", QRegularExpression::DotMatchesEverythingOption),
        day(R"re(dates_span"[^>]*>\s*(\d{4})-(\d\d)-(\d\d))re"), line("<tr([^>]*)>(.*?)</tr>", QRegularExpression::DotMatchesEverythingOption);
    QVariantList out;
    for (const auto &block : page.split("rtng_line01").mid(1)) {
        const auto named = head.match(block);
        if (!named.hasMatch())
            continue;
        QStringList days;
        for (auto all = day.globalMatch(block); all.hasNext() && days.size() < 2;) {
            const auto m = all.next();
            days << m.captured(1) + '.' + m.captured(2) + '.' + m.captured(3);
        }
        QVariantMap event{{"id", named.captured(1)},
                          {"event", plain(named.captured(2))},
                          {"place", plain(place.match(block).captured(1))},
                          {"start", days.value(0)},
                          {"end", days.value(1, days.value(0))},
                          {"speed", speed}};
        QVariantList games;
        for (auto all = line.globalMatch(block); all.hasNext();) {
            const auto m = all.next();
            const auto row = cells(m.captured(2));
            if (row.size() != 10)
                continue;
            if (m.captured(1).contains("#e6e6e6")) { // le total du tournoi : Rc, Ro, …, K
                event["elo"] = row[1].toInt();
                event["k"] = row[8].toInt();
                continue;
            }
            bool scored = false;
            const double points = row[5].toDouble(&scored);
            if (!scored || row[0].isEmpty() || row[6] != "1" || (points != 0 && points != .5 && points != 1))
                continue;
            const auto title = titleName(row[1]);
            QVariantMap game{{"opponent", row[0]},
                             {"title", title.isEmpty() ? titleName(row[2]) : title},
                             {"elo", row[3].section(' ', 0, 0).toInt()}, // « 2460 * » : écart ramené à 400 points
                             {"federation", row[4].left(3).toUpper()},
                             {"points", points},
                             {"k", row[8].toInt()},
                             {"change", row[9].toDouble()}};
            // La pastille porte sa propre couleur, pas celle de l'adversaire.
            if (m.captured(2).contains("white_note") || m.captured(2).contains("black_note"))
                game["white"] = m.captured(2).contains("white_note");
            games << game;
        }
        if (games.isEmpty())
            continue;
        event["games"] = games;
        out << event;
    }
    return out;
}

FideRecord::FideRecord(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent), network_(network ? network : new QNetworkAccessManager(this)) {}
FideRecord::~FideRecord() {
    if (reply_)
        reply_->disconnect(this);
}

QNetworkReply *FideRecord::ask(const QString &path) {
    QNetworkRequest request(QUrl(qEnvironmentVariable("T64_FIDE_SITE", "https://ratings.fide.com") + path));
    request.setRawHeader("User-Agent", "Mozilla/5.0 (compatible; Trait64)");
    request.setRawHeader("X-Requested-With", "XMLHttpRequest"); // sans lui, le site rend une page d'erreur
    request.setTransferTimeout(25000);
    reply_ = network_->get(request);
    limitReply(reply_, 8 * 1024 * 1024);
    return reply_;
}

void FideRecord::fetch(const QString &fideId, const QVariantMap &known, const QDate &today, int newest) {
    if (busy_ || !FideList::validId(fideId))
        return;
    busy_ = true;
    ++run_;
    id_ = fideId;
    today_ = today;
    settled_ = known["sheets"].toStringList();
    events_ = known["events"].toMap();
    ratings_ = known["ratings"].toList();
    count_ = done_ = missed_ = silent_ = 0;
    queue_.clear();
    emit progress(0, 0);
    auto *reply = ask("/a_chart_data.phtml?period=0&event=" + id_);
    connect(reply, &QNetworkReply::finished, this, [this, reply, newest] {
        reply->deleteLater();
        QString error;
        if (reply->error() == QNetworkReply::NoError)
            try {
                const auto chart = reply->readAll();
                ratings_ = fideRatings(chart);
                const auto sheets = fideSheets(chart);
                for (const auto &sheet : newest > 0 ? sheets.mid(0, newest) : sheets)
                    if (!settled_.contains(sheet))
                        queue_ << sheet;
            } catch (const std::exception &e) {
                error = tr(e.what());
            }
        else if (reply->error() != QNetworkReply::OperationCanceledError || busy_)
            error = tr("La FIDE ne répond pas : ") + reply->errorString();
        if (!busy_)
            return;
        if (!error.isEmpty()) {
            busy_ = false;
            emit failed(error);
            return;
        }
        count_ = int(queue_.size());
        next();
    });
}

void FideRecord::next() {
    if (!busy_)
        return;
    // Trois silences de suite : le site est en peine, on garde ce qu'on a.
    if (queue_.isEmpty() || silent_ == 3) {
        missed_ += int(queue_.size());
        finish();
        return;
    }
    emit progress(done_, count_);
    const auto sheet = queue_.takeFirst();
    const auto month = QDate::fromString(sheet.section('/', 0, 0), Qt::ISODate);
    const int speed = sheet.section('/', 1).toInt();
    auto *reply = ask(QString("/a_indv_calculations.php?id_number=%1&rating_period=%2&t=%3")
                          .arg(id_, month.toString(Qt::ISODate))
                          .arg(speed));
    connect(reply, &QNetworkReply::finished, this, [this, reply, sheet, month, speed] {
        reply->deleteLater();
        if (!busy_)
            return;
        bool valid = false;
        QVariantList found;
        if (reply->error() == QNetworkReply::NoError)
            found = fideSheet(reply->readAll(), speed, &valid);
        // Avant 2008, le détail des parties n'est pas toujours en ligne : inutile d'y revenir, si
        // du moins le site a répondu.
        const bool absent = !valid && month.year() < 2008 && reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).isValid();
        if (valid || absent) {
            silent_ = 0;
            if (found.isEmpty())
                events_.remove(sheet);
            else
                events_[sheet] = found;
            // La fiche du mois peut encore recevoir des tournois.
            if (month.addMonths(1) <= today_)
                settled_ << sheet;
        } else {
            ++missed_;
            ++silent_;
        }
        ++done_;
        QTimer::singleShot(150, this, [this, run = run_] {
            if (run == run_)
                next();
        });
    });
}

void FideRecord::finish() {
    busy_ = false;
    emit finished({{"sheets", settled_}, {"events", events_}, {"ratings", ratings_}, {"updated", today_.toString(Qt::ISODate)}}, missed_);
}

void FideRecord::cancel() {
    if (!busy_)
        return;
    const bool started = count_ > 0;
    missed_ += count_ - done_;
    if (started)
        finish();
    else {
        busy_ = false;
        emit failed({});
    }
    if (reply_)
        reply_->abort();
}
} // namespace t64

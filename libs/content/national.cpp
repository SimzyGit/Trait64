// SPDX-License-Identifier: AGPL-3.0-or-later
#include "national.h"
#include "replies.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QRegularExpression>
#include <QTextDocumentFragment>
#include <QUrlQuery>
#include <algorithm>
#include <utility>

namespace t64 {
namespace {
QString plain(const QString &html) {
    return QTextDocumentFragment::fromHtml(html).toPlainText().simplified().left(120);
}
bool digits(const QString &id) {
    return !id.isEmpty() && id.size() <= 10 && std::ranges::all_of(id, [](QChar c) { return c >= '0' && c <= '9'; });
}
// « 1299 E », ou rien quand la case est vide ou à zéro.
QString rating(const QString &text) {
    return text.toInt() > 0 || text.section(' ', 0, 0).toInt() > 0 ? text : QString();
}
} // namespace

QVariantList ffePlayers(const QByteArray &html) {
    static const QRegularExpression line("<tr[^>]*>(.*?)</tr>", QRegularExpression::DotMatchesEverythingOption),
        cell("<td[^>]*>(.*?)</td>", QRegularExpression::DotMatchesEverythingOption), link(R"(FicheJoueur\.aspx\?Id=(\d{1,10}))");
    QVariantList out;
    for (auto lines = line.globalMatch(QString::fromUtf8(html)); lines.hasNext() && out.size() < 50;) {
        const auto row = lines.next().captured(1);
        const auto id = link.match(row);
        if (!id.hasMatch())
            continue;
        QStringList cells;
        for (auto all = cell.globalMatch(row); all.hasNext();)
            cells << plain(all.next().captured(1));
        if (cells.size() != 10)
            continue;
        out << QVariantMap{{"federation", "FFE"}, {"id", id.captured(1)}, {"number", cells[0]},
                           {"name", cells[1]},    {"club", cells[9]},     {"standard", rating(cells[4])},
                           {"rapid", rating(cells[5])}, {"blitz", rating(cells[6])}};
    }
    return out;
}

QVariantMap ffePlayer(const QByteArray &html, const QString &id) {
    const auto page = QString::fromUtf8(html);
    const auto field = [&](const char *label) {
        const QRegularExpression span(QString(R"(_Label%1"[^>]*>(.*?)</span>)").arg(label), QRegularExpression::DotMatchesEverythingOption);
        return plain(span.match(page).captured(1));
    };
    const auto name = field("Nom");
    if (name.isEmpty())
        return {};
    return {{"federation", "FFE"}, {"id", id}, {"name", name}, {"standard", rating(field("Elo"))},
            {"rapid", rating(field("Rapide"))}, {"blitz", rating(field("Blitz"))}};
}

QVariantMap uscfPlayer(const QByteArray &json) {
    const auto player = QJsonDocument::fromJson(json).object();
    const auto id = player["id"].toString();
    if (!digits(id))
        return {};
    QVariantMap out{{"federation", "USCF"}, {"id", id}, {"number", id},
                    {"name", (player["firstName"].toString() + ' ' + player["lastName"].toString()).simplified().left(120)}};
    for (const auto &value : player["ratings"].toArray()) {
        const auto row = value.toObject();
        for (const auto &[system, key] : {std::pair{"R", "standard"}, {"Q", "rapid"}, {"B", "blitz"}})
            if (row["ratingSystem"] == QLatin1String(system) && row["rating"].toInt() > 0)
                out[key] = QString::number(row["rating"].toInt()) + (row["isProvisional"].toBool() ? " P" : "");
    }
    return out;
}

NationalRating::NationalRating(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent), network_(network ? network : new QNetworkAccessManager(this)) {}

void NationalRating::search(const QString &federation, const QString &text) {
    const auto wanted = text.simplified();
    if (federation == "USCF" || digits(wanted)) {
        read(federation, wanted);
        return;
    }
    if (wanted.size() < 2)
        return;
    QUrl url("https://www.echecs.asso.fr/ListeJoueurs.aspx");
    url.setQuery(QUrlQuery{{"Action", "FFE"}, {"JrNom", wanted.left(60)}});
    ask(url, ffePlayers);
}
void NationalRating::read(const QString &federation, const QString &id) {
    if (!digits(id)) {
        emit failed(tr("Ce numéro ne contient que des chiffres."));
        return;
    }
    if (federation == "USCF")
        ask(QUrl("https://ratings-api.uschess.org/api/v1/members/" + id), [](const QByteArray &body) {
            const auto player = uscfPlayer(body);
            return player.isEmpty() ? QVariantList{} : QVariantList{player};
        });
    else
        ask(QUrl("https://www.echecs.asso.fr/FicheJoueur.aspx?Id=" + id), [id](const QByteArray &body) {
            const auto player = ffePlayer(body, id);
            return player.isEmpty() ? QVariantList{} : QVariantList{player};
        });
}
void NationalRating::ask(const QUrl &url, std::function<QVariantList(const QByteArray &)> parse) {
    if (reply_) {
        reply_->disconnect(this);
        reply_->abort();
        reply_->deleteLater();
    }
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "Mozilla/5.0 (compatible; Trait64)");
    request.setTransferTimeout(20000);
    auto *reply = network_->get(request);
    reply_ = reply;
    limitReply(reply, 4 * 1024 * 1024);
    connect(reply, &QNetworkReply::finished, this, [this, reply, parse = std::move(parse)] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError)
            emit found(parse(reply->readAll()));
        else
            emit failed(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 404 ? tr("Aucun joueur trouvé.") : reply->errorString());
    });
}
} // namespace t64

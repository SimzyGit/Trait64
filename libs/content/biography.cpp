// SPDX-License-Identifier: AGPL-3.0-or-later
#include "biography.h"
#include "replies.h"
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrlQuery>
#include <algorithm>

namespace t64 {
namespace {
// Le mot qui, dans chaque langue, sépare un joueur d'échecs de ses homonymes.
const QHash<QString, QString> &chessWords() {
    static const QHash<QString, QString> words{{"fr", "échecs"}, {"en", "chess"},  {"es", "ajedre"}, {"de", "schach"},
                                               {"it", "scacch"}, {"pt", "xadre"}, {"nl", "schaak"},
                                               {"pl", "szach"},  {"cs", "šach"}};
    return words;
}
QString bare(const QString &text) { // sans accents ni majuscules
    QString out;
    for (const QChar c : text.normalized(QString::NormalizationForm_D))
        if (c.category() != QChar::Mark_NonSpacing)
            out += c.toLower();
    return out;
}
} // namespace

Biography::Biography(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent), network_(network ? network : new QNetworkAccessManager(this)) {}

QString Biography::plainName(const QString &name) {
    const auto comma = name.indexOf(',');
    return (comma < 0 ? name : name.mid(comma + 1) + " " + name.left(comma)).simplified().left(100);
}

QUrl Biography::buildUrl(const QString &name, const QString &language) {
    const auto plain = plainName(name);
    if (plain.size() < 3 || !chessWords().contains(language))
        return {};
    static const QHash<QString, QString> topics{{"fr", "échecs"}, {"en", "chess"},   {"es", "ajedrez"}, {"de", "Schach"},
                                                {"it", "scacchi"}, {"pt", "xadrez"}, {"nl", "schaken"},
                                                {"pl", "szachy"},  {"cs", "šachy"}};
    QUrl url("https://" + language + ".wikipedia.org/w/api.php");
    QUrlQuery query;
    for (const auto &[key, value] : std::initializer_list<std::pair<const char *, QString>>{
             {"action", "query"},     {"format", "json"},         {"formatversion", "2"}, {"generator", "search"},
             {"gsrsearch", plain + " " + topics[language]},       {"gsrlimit", "4"},      {"prop", "extracts|info"},
             {"inprop", "url"},       {"exintro", "1"},           {"explaintext", "1"},   {"exlimit", "max"},
             {"redirects", "1"}})
        query.addQueryItem(key, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    url.setQuery(query);
    return url;
}

QVariantMap Biography::parse(const QByteArray &body, const QString &name, const QString &language) {
    auto pages = QJsonDocument::fromJson(body).object()["query"].toObject()["pages"].toArray().toVariantList();
    std::sort(pages.begin(), pages.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["index"].toInt() < b.toMap()["index"].toInt();
    });
    // Le nom de famille doit être dans le titre, et l'article parler d'échecs : un tournoi,
    // un frère ou un homonyme célèbre ne passent pas.
    const auto comma = name.indexOf(',');
    const auto family = bare(comma < 0 ? name.simplified().section(' ', -1) : name.left(comma)).trimmed();
    for (const auto &value : std::as_const(pages)) {
        const auto page = value.toMap();
        const auto text = page["extract"].toString().trimmed();
        if (family.size() < 2 || !bare(page["title"].toString()).contains(family) ||
            !text.contains(chessWords().value(language), Qt::CaseInsensitive))
            continue;
        const QUrl url(page["fullurl"].toString());
        const bool genuine = url.scheme() == "https" && url.host().endsWith(".wikipedia.org");
        return {{"title", page["title"]}, {"text", text}, {"url", genuine ? url.toString(QUrl::FullyEncoded) : QString()}};
    }
    return {};
}

void Biography::fetch(const QString &name, const QString &language) {
    if (auto *old = reply_.data()) {
        reply_.clear();
        old->abort();
        old->deleteLater();
    }
    const auto spoken = chessWords().contains(language) ? language : QStringLiteral("en");
    const auto url = buildUrl(name, spoken);
    if (url.isEmpty()) {
        emit failed("Nom trop court pour une recherche.");
        return;
    }
    QNetworkRequest request(url);
    request.setTransferTimeout(15000);
    request.setRawHeader("User-Agent", "Trait64-biography/1.0");
    request.setRawHeader("Accept", "application/json");
    auto *reply = network_->get(request);
    reply_ = reply;
    limitReply(reply, 4 * 1024 * 1024);
    connect(reply, &QNetworkReply::finished, this, [this, reply, name, spoken] {
        reply->deleteLater();
        if (reply != reply_)
            return;
        reply_.clear();
        if (reply->error() != QNetworkReply::NoError) {
            emit failed("Wikipédia ne répond pas : " + reply->errorString());
            return;
        }
        auto found = parse(reply->readAll(), name, spoken);
        if (!found.isEmpty())
            emit ready(found);
        else if (spoken != "en")
            fetch(name, "en");
        else
            emit failed("Aucun article de Wikipédia sur ce joueur.");
    });
}
} // namespace t64

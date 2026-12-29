// SPDX-License-Identifier: AGPL-3.0-or-later
#include "portraits.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUrlQuery>
#include <algorithm>

namespace t64 {
namespace {
constexpr int imageLimit = 3 * 1024 * 1024;

// Les mots d'un nom, sans accents, ponctuation ni majuscules.
QStringList wordsOf(const QString &name) {
    QString bare;
    for (const QChar raw : name.normalized(QString::NormalizationForm_D)) {
        const QChar c = raw.toLower();
        if (c.category() == QChar::Mark_NonSpacing)
            continue;
        switch (c.unicode()) {
        case u'ø': bare += 'o'; break;
        case u'ł': bare += 'l'; break;
        case u'đ':
        case u'ð': bare += 'd'; break;
        case u'ı': bare += 'i'; break;
        case u'ß': bare += "ss"; break;
        case u'æ': bare += "ae"; break;
        case u'þ': bare += "th"; break;
        default: bare += c.isLetter() ? c : QChar(' ');
        }
    }
    return bare.split(' ', Qt::SkipEmptyParts);
}

// Une lettre d'écart au plus : Mihail et Mikhail, Victor et Viktor.
bool nearly(const QString &a, const QString &b) {
    if (a == b)
        return true;
    if (std::min(a.size(), b.size()) < 5 || a[0] != b[0] || std::abs(a.size() - b.size()) > 1)
        return false;
    qsizetype head = 0, tail = 0;
    const auto shorter = std::min(a.size(), b.size());
    while (head < shorter && a[head] == b[head])
        ++head;
    while (tail < shorter - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail])
        ++tail;
    return std::max(a.size(), b.size()) - head - tail <= 1;
}
} // namespace

PortraitIndex::PortraitIndex(const QByteArray &table) {
    for (const auto &line : table.split('\n')) {
        const auto cells = QString::fromUtf8(line).split('\t');
        if (cells.size() != 6)
            continue;
        const int row = int(players_.size());
        Player player{wordsOf(cells[0]), cells[2].toInt(), cells[3].toInt(), cells[4] == "G", cells[5]};
        for (const auto &word : player.words)
            if (!byWord_.contains(word, row))
                byWord_.insert(word, row);
        if (!cells[1].isEmpty())
            byFide_.insert(cells[1], row);
        players_.push_back(std::move(player));
    }
}

PortraitIndex::Match PortraitIndex::matches(const QStringList &family, const QStringList &given, const Player &player,
                                            bool &whole) {
    auto left = player.words;
    // Un nom double n'est parfois écrit qu'à moitié : « Dominguez Perez » pour Domínguez.
    bool known = false, missing = false;
    for (const auto &word : family) {
        if (const auto at = left.indexOf(word); at >= 0) {
            left.removeAt(at);
            known |= word.size() > 3 || family.size() == 1;
        } else if (missing || word.size() < 4 || &word == &family.front()) {
            return Match::None;
        } else {
            missing = true;
        }
    }
    whole = !missing;
    if (!known)
        return Match::None;
    if (left.isEmpty()) // Praggnanandhaa n'a qu'un nom
        return Match::Initial;
    for (const auto &word : given) {
        if (word.size() > 1 && std::any_of(left.cbegin(), left.cend(), [&](const QString &w) { return nearly(word, w); }))
            return Match::Full;
        // « Nakamura,Hi » : TWIC abrège, parfois sur plus d'une lettre.
        if (word.size() <= 3 && std::any_of(left.cbegin(), left.cend(), [&](const QString &w) { return w.startsWith(word); }))
            return Match::Initial;
    }
    return Match::None;
}

QString PortraitIndex::find(const PortraitQuery &query) const {
    if (const auto known = byFide_.constFind(query.fideId); !query.fideId.isEmpty() && known != byFide_.constEnd())
        return players_[size_t(*known)].file;

    const auto comma = query.name.indexOf(',');
    auto family = wordsOf(comma < 0 ? query.name : query.name.left(comma));
    const auto given = comma < 0 ? QStringList() : wordsOf(query.name.mid(comma + 1));
    // Un seul mot est un pseudo, ou un nom de famille qui ne dit pas de qui il s'agit.
    if (family.size() + given.size() < 2 || family.isEmpty())
        return {};

    QList<int> rows;
    for (const auto &word : std::as_const(family))
        if (word.size() > 1)
            for (const int row : byWord_.values(word))
                if (!rows.contains(row))
                    rows << row;
    struct Found {
        const Player *player;
        Match match;
        bool whole; // tout le nom de famille, et pas seulement sa moitié
    };
    std::vector<Found> found;
    for (const int row : std::as_const(rows)) {
        const auto &player = players_[size_t(row)];
        if (query.year && ((player.born && query.year < player.born + 5) || (player.died && query.year > player.died)))
            continue;
        if (query.elo && query.elo < 2200 && player.master)
            continue;
        Match match = Match::None;
        bool entire = true;
        if (comma >= 0) {
            match = matches(family, given, player, entire);
        } else if (family.size() == player.words.size()) {
            // Sans virgule, on ignore où est le nom de famille : tous les mots comptent.
            auto left = player.words;
            const bool whole = std::all_of(family.cbegin(), family.cend(), [&left](const QString &word) {
                const auto at = std::find_if(left.begin(), left.end(), [&](const QString &w) { return nearly(word, w); });
                if (at == left.end())
                    return false;
                left.erase(at);
                return true;
            });
            match = whole ? Match::Full : Match::None;
        }
        if (match != Match::None)
            found.push_back({&player, match, entire});
    }
    // À 2500 points et plus, seul un grand maître est vraisemblable.
    const auto keep = [&found](auto &&test) {
        if (std::any_of(found.begin(), found.end(), test))
            std::erase_if(found, [&](const auto &each) { return !test(each); });
    };
    if (query.elo >= 2500)
        keep([](const auto &each) { return each.player->master; });
    keep([](const auto &each) { return each.whole; });
    keep([](const auto &each) { return each.match == Match::Full; });
    if (found.size() != 1)
        return {};
    const auto &[player, match, entire] = found.front();
    // Un joueur de club peut porter le nom d'un joueur connu : le niveau ou l'époque tranche.
    const bool old = query.year && query.year < 1975;
    const bool strong = query.elo >= (match == Match::Full ? 2000 : 2400);
    return strong || old || (match == Match::Full && player->master) ? player->file : QString();
}

PortraitLoader::PortraitLoader(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent), network_(network ? network : new QNetworkAccessManager(this)) {}

QUrl PortraitLoader::imageUrl(const QString &file) {
    QUrl url("https://commons.wikimedia.org");
    url.setPath("/wiki/Special:FilePath/" + file);
    url.setQuery("width=250");
    return url;
}

QUrl PortraitLoader::pageUrl(const QString &file) {
    QUrl url("https://commons.wikimedia.org");
    url.setPath("/wiki/File:" + QString(file).replace(' ', '_'));
    return url;
}

QUrl PortraitLoader::creditUrl(const QString &file) {
    QUrl url("https://commons.wikimedia.org/w/api.php");
    QUrlQuery query;
    for (const auto &[key, value] : std::initializer_list<std::pair<const char *, QString>>{
             {"action", "query"}, {"format", "json"}, {"formatversion", "2"}, {"titles", "File:" + file},
             {"prop", "imageinfo"}, {"iiprop", "extmetadata"}, {"iiextmetadatafilter", "Artist|LicenseShortName"}})
        query.addQueryItem(key, QString::fromLatin1(QUrl::toPercentEncoding(value)));
    url.setQuery(query);
    return url;
}

QString PortraitLoader::parseCredit(const QByteArray &body) {
    const auto info = QJsonDocument::fromJson(body)["query"]["pages"][0]["imageinfo"][0]["extmetadata"];
    QStringList parts;
    // L'auteur arrive souvent avec un lien ou une mise en forme HTML.
    static const QRegularExpression tag("<[^>]*>");
    for (const char *key : {"Artist", "LicenseShortName"}) {
        auto text = info[key]["value"].toString().remove(tag).simplified();
        text.replace("&amp;", "&").replace("&quot;", "\"").replace("&#039;", "'").replace("&nbsp;", " ");
        if (!text.isEmpty())
            parts << text.left(120);
    }
    return parts.join(" · ");
}

QNetworkReply *PortraitLoader::get(const QUrl &url) {
    QNetworkRequest request(url);
    request.setTransferTimeout(20000);
    request.setRawHeader("User-Agent", "Trait64-portraits/1.0");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    auto *reply = network_->get(request);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64 total) {
        if (std::max(received, total) > imageLimit)
            reply->abort();
    });
    return reply;
}

void PortraitLoader::fetch(const QString &file) {
    if (file.isEmpty() || waiting_.contains(file))
        return;
    waiting_ << file;
    if (!busy_)
        next();
}

void PortraitLoader::next() {
    busy_ = !waiting_.isEmpty();
    if (!busy_)
        return;
    const auto file = waiting_.first();
    auto *reply = get(imageUrl(file));
    connect(reply, &QNetworkReply::finished, this, [this, reply, file] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError || !reply->url().host().endsWith(".wikimedia.org")) {
            waiting_.removeFirst();
            emit failed(file, reply->errorString());
            next();
            return;
        }
        emit image(file, reply->readAll());
        auto *details = get(creditUrl(file));
        connect(details, &QNetworkReply::finished, this, [this, details, file] {
            details->deleteLater();
            // Sans réponse, le lien vers la page de Commons donne quand même l'auteur.
            if (const auto text = parseCredit(details->readAll()); !text.isEmpty())
                emit credit(file, text);
            waiting_.removeFirst();
            next();
        });
    });
}
} // namespace t64

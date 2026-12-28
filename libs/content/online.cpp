// SPDX-License-Identifier: AGPL-3.0-or-later
#include "online.h"
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrlQuery>

namespace t64 {
namespace {
constexpr qint64 maxBytes = 256 * 1024 * 1024;
const QByteArray userAgent = "Trait64 (https://github.com/SimzyGit/Trait64)";
} // namespace

OnlineGames::OnlineGames(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent), network_(network ? network : new QNetworkAccessManager(this)) {}

bool OnlineGames::validUser(const QString &user) {
    static const QRegularExpression pattern("^[A-Za-z0-9_-]{2,30}$");
    return pattern.match(user).hasMatch();
}

QByteArray OnlineGames::lastGames(const QByteArray &pgn, int max, int *count) {
    QList<qsizetype> starts;
    for (qsizetype at = 0; (at = pgn.indexOf("[Event ", at)) >= 0; at += 7)
        if (at == 0 || pgn[at - 1] == '\n')
            starts << at;
    if (count)
        *count = int(std::min<qsizetype>(starts.size(), max));
    if (starts.size() <= max)
        return pgn;
    return pgn.mid(starts[starts.size() - max]);
}

void OnlineGames::fetchGame(const QString &id, const QString &destination) {
    if (busy())
        return fail(tr("Un téléchargement est déjà en cours."));
    // Un identifiant Lichess : huit caractères pour une partie, quatre de plus pour un
    // coup d'une partie. On ne demande que la partie.
    static const QRegularExpression shape("^[A-Za-z0-9]{8}$");
    if (!shape.match(id).hasMatch())
        return fail(tr("Identifiant de partie Lichess invalide."));
    empty_.clear();
    user_.clear();
    max_ = 1;
    destination_ = destination;
    since_ = 0;
    collected_.clear();
    archives_.clear();
    QUrl url("https://lichess.org/game/export/" + id);
    url.setQuery(QUrlQuery{{"clocks", "true"}, {"evals", "true"}, {"literate", "false"}});
    get(url, "application/x-chess-pgn", [this](const QByteArray &body) { finish(body); });
}

QUrl OnlineGames::studyUrl(const QString &study, const QString &chapter) {
    static const QRegularExpression shape("^[A-Za-z0-9]{8}$");
    if (!shape.match(study).hasMatch() || (!chapter.isEmpty() && !shape.match(chapter).hasMatch()))
        return {};
    QUrl url("https://lichess.org/api/study/" + study + (chapter.isEmpty() ? QString() : "/" + chapter) +
             ".pgn");
    url.setQuery(QUrlQuery{{"comments", "true"}, {"variations", "true"}, {"clocks", "false"}});
    return url;
}
void OnlineGames::fetchStudy(const QString &study, const QString &chapter, const QString &destination) {
    if (busy())
        return fail(tr("Un téléchargement est déjà en cours."));
    const auto url = studyUrl(study, chapter);
    if (!url.isValid())
        return fail(tr("Lien d’étude Lichess invalide."));
    user_.clear();
    max_ = 5000; // une étude compte au plus 64 chapitres : tous sont gardés, dans l'ordre
    destination_ = destination;
    since_ = 0;
    collected_.clear();
    archives_.clear();
    empty_ = tr("Cette étude est vide ou privée.");
    get(url, "application/x-chess-pgn", [this](const QByteArray &body) { finish(body); });
}

void OnlineGames::fetch(const QString &site, const QString &user, int max, const QString &destination,
                        qint64 sinceMs) {
    if (busy())
        return fail(tr("Un téléchargement est déjà en cours."));
    if (!validUser(user))
        return fail(tr("Pseudo invalide : lettres, chiffres, - et _ uniquement."));
    empty_.clear();
    user_ = user;
    max_ = std::clamp(max, 1, 200000);
    count_ = 0;
    destination_ = destination;
    since_ = sinceMs;
    collected_.clear();
    archives_.clear();
    if (site == "lichess") {
        QUrl url("https://lichess.org/api/games/user/" + user);
        // Sans les variantes (Crazyhouse, Atomic…), que Trait64 ne lit pas : le Chess960 et
        // toutes les cadences restent.
        QUrlQuery query{{"max", QString::number(max_)},
                        {"clocks", "true"},
                        {"evals", "true"},
                        {"perfType", "ultraBullet,bullet,blitz,rapid,classical,correspondence,chess960"}};
        if (sinceMs > 0)
            query.addQueryItem("since", QString::number(sinceMs));
        url.setQuery(query);
        get(url, "application/x-chess-pgn", [this](const QByteArray &body) { finish(body); });
    } else if (site == "chesscom") {
        // Chess.com publishes one archive per month; read the newest ones until `max` games are collected.
        get(QUrl("https://api.chess.com/pub/player/" + user.toLower() + "/games/archives"),
            "application/json", [this](const QByteArray &body) {
                const auto since = QDateTime::fromMSecsSinceEpoch(since_).toUTC().date();
                for (const auto &value : QJsonDocument::fromJson(body).object()["archives"].toArray()) {
                    const auto url = value.toString();
                    // ".../games/2026/10": skip months that ended before the last sync.
                    const int year = url.section('/', -2, -2).toInt(), month = url.section('/', -1).toInt();
                    if (since_ <= 0 || year > since.year() ||
                        (year == since.year() && month >= since.month()))
                        archives_ << url;
                }
                if (archives_.isEmpty()) {
                    if (since_ > 0)
                        return emit upToDate();
                    return fail(tr("Aucune partie publique pour ce joueur."));
                }
                nextArchive();
            });
    } else
        fail(tr("Site inconnu."));
}

void OnlineGames::nextArchive() {
    if (archives_.isEmpty() || count_ >= max_) {
        std::reverse(collected_.begin(), collected_.end());
        return finish(collected_.join());
    }
    const QUrl url(archives_.takeLast() + "/pgn");
    if (url.scheme() != "https" || url.host() != "api.chess.com")
        return fail(tr("Réponse de Chess.com inattendue."));
    get(url, "application/x-chess-pgn", [this](const QByteArray &body) {
        // Compter mois par mois : tout relire à chaque archive coûtait le carré des années.
        int games = 0;
        lastGames(body, max_, &games);
        count_ += games;
        collected_ << body.trimmed() + "\n\n";
        nextArchive();
    });
}

void OnlineGames::get(const QUrl &url, const char *accept, const std::function<void(const QByteArray &)> &done) {
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", userAgent);
    request.setRawHeader("Accept", accept);
    if (!token_.isEmpty() && url.host() == "lichess.org")
        request.setRawHeader("Authorization", "Bearer " + token_.toUtf8());
    request.setTransferTimeout(60000);
    reply_ = network_->get(request);
    connect(reply_, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64) {
        if (received > maxBytes && reply_)
            reply_->abort();
    });
    connect(reply_, &QNetworkReply::finished, this, [this, reply = reply_.data(), done] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto body = reply->readAll();
        const bool canceled = reply->error() == QNetworkReply::OperationCanceledError;
        reply_.clear();
        if (canceled)
            return fail(tr("Téléchargement annulé."));
        if (status == 404)
            return fail(tr("Joueur introuvable : ") + user_);
        if (status == 429)
            return fail(tr("Trop de requêtes : réessayez dans une minute."));
        if (reply->error() != QNetworkReply::NoError || status != 200)
            return fail(tr("Téléchargement impossible : ") + reply->errorString());
        done(body);
    });
}

void OnlineGames::finish(const QByteArray &pgn) {
    int count = 0;
    const auto games = lastGames(pgn.trimmed(), max_, &count);
    if (count == 0) {
        if (since_ > 0)
            return emit upToDate();
        return fail(empty_.isEmpty() ? tr("Aucune partie publique pour ce joueur.") : empty_);
    }
    QSaveFile file(destination_);
    if (!file.open(QIODevice::WriteOnly) || file.write(games + "\n") < 0 || !file.commit())
        return fail(tr("Écriture impossible : ") + destination_);
    emit finished(destination_, count);
}

void OnlineGames::fail(const QString &message) {
    archives_.clear();
    collected_.clear();
    emit failed(message);
}

void OnlineGames::cancel() {
    archives_.clear();
    if (reply_)
        reply_->abort();
}
} // namespace t64

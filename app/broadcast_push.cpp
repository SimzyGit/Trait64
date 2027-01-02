// SPDX-License-Identifier: AGPL-3.0-or-later
#include "broadcast_push.h"
#include "replies.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>

namespace t64 {
BroadcastPush::BroadcastPush(QObject *parent, const QString &site) : QObject(parent), site_(site) {
    wait_.setSingleShot(true);
    connect(&wait_, &QTimer::timeout, this, &BroadcastPush::send);
}

// « https://lichess.org/broadcast/tournoi/ronde-1/AbCd1234 », avec ou sans échiquier derrière.
QString BroadcastPush::roundOf(const QString &address) {
    static const QRegularExpression page("^(?:https://)?lichess\\.org/broadcast/[^/]+/[^/]+/([A-Za-z0-9]{8})(?:[/#?].*)?$"), bare("^[A-Za-z0-9]{8}$");
    const auto text = address.trimmed();
    if (bare.match(text).hasMatch())
        return text;
    return page.match(text).captured(1);
}

void BroadcastPush::start(const QString &round, const QString &token) {
    stop();
    round_ = round;
    token_ = token;
    emit changed();
}

void BroadcastPush::stop() {
    wait_.stop();
    round_.clear();
    token_.clear();
    pgn_.clear();
    done_.clear();
    error_.clear();
    sent_ = 0;
    emit changed();
}

// Les coups rapprochés partent ensemble.
void BroadcastPush::offer(const QString &pgn) {
    if (!on() || pgn == done_)
        return;
    pgn_ = pgn;
    if (!wait_.isActive())
        wait_.start(1500);
}

void BroadcastPush::send() {
    if (!on() || pgn_ == done_)
        return;
    if (reply_) { // l'envoi précédent n'est pas fini
        wait_.start(1500);
        return;
    }
    if (!network_)
        network_ = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl(site_ + "/api/broadcast/round/" + round_ + "/push"));
    request.setRawHeader("User-Agent", "Trait64 (https://github.com/SimzyGit/Trait64)");
    request.setHeader(QNetworkRequest::ContentTypeHeader, "text/plain; charset=utf-8");
    request.setTransferTimeout(20000);
    authorize(request, token_);
    auto *reply = network_->post(request, pgn_.toUtf8());
    reply_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, round = round_, pgn = pgn_] {
        reply->deleteLater();
        reply_ = nullptr;
        if (round != round_)
            return;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto games = QJsonDocument::fromJson(reply->readAll()).object()["games"].toArray();
        if (reply->error() == QNetworkReply::NoError) {
            error_ = games.isEmpty() ? QString() : games.first().toObject()["error"].toString().left(200);
            done_ = pgn;
            ++sent_;
            if (pgn_ != done_)
                wait_.start(1500);
        } else if (status == 401 || status == 403)
            error_ = tr("Lichess refuse l’envoi : il faut le droit « study:write » et être l’organisateur de la ronde.");
        else if (status == 400 || status == 404)
            error_ = tr("Cette ronde n’accepte pas d’envoi : créez-la sur Lichess sans source, puis recopiez son adresse.");
        else {
            error_ = tr("Lichess ne répond pas : nouvel essai bientôt.");
            wait_.start(status == 429 ? 60000 : 10000);
        }
        emit changed();
    });
}
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
// Les arènes de Lichess : ce qui se joue maintenant et bientôt, s'y inscrire, et la partie
// s'ouvre dans la fenêtre « Jouer sur Lichess » dès qu'un adversaire est trouvé.
#include "controller.h"
#include "replies.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>

namespace {
QNetworkRequest asked(const QString &path) {
    QNetworkRequest request(QUrl(qEnvironmentVariable("T64_LICHESS", "https://lichess.org") + path));
    request.setHeader(QNetworkRequest::UserAgentHeader, "Trait64");
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(15000);
    return request;
}
} // namespace

void Controller::fetchArenas() {
    if (arenas_.value("running").toBool())
        return;
    // Une minute entre deux lectures : la liste change lentement.
    if (arenas_.value("at").toDateTime().isValid() && arenas_.value("at").toDateTime().secsTo(QDateTime::currentDateTime()) < 60)
        return;
    arenas_["running"] = true;
    emit arenasChanged();
    if (!arenaNetwork_)
        arenaNetwork_ = new QNetworkAccessManager(this);
    auto *reply = arenaNetwork_->get(asked("/api/tournament"));
    t64::limitReply(reply, 4 * 1024 * 1024);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        arenas_["running"] = false;
        arenas_.remove("error");
        if (reply->error() != QNetworkReply::NoError)
            arenas_["error"] = tr("Lichess ne répond pas : ") + reply->errorString();
        else {
            QVariantList rows;
            const auto lists = QJsonDocument::fromJson(reply->readAll()).object();
            for (const auto *when : {"started", "created"})
                for (const auto &value : lists[when].toArray()) {
                    const auto one = value.toObject();
                    const auto clock = one["clock"].toObject();
                    const int limit = clock["limit"].toInt(), increment = clock["increment"].toInt();
                    if (one["variant"]["key"].toString("standard") != "standard")
                        continue;
                    rows << QVariantMap{{"id", one["id"].toString()},
                                        {"name", one["fullName"].toString().left(120)},
                                        {"started", QLatin1String(when) == "started"},
                                        {"players", one["nbPlayers"].toInt()},
                                        {"minutes", one["minutes"].toInt()},
                                        {"starts", one["startsAt"].toVariant()},
                                        {"ends", one["finishesAt"].toVariant()},
                                        {"rated", one["rated"].toBool()},
                                        {"clock", QString("%1+%2").arg(limit % 60 ? QString::number(limit / 60., 'f', 1) : QString::number(limit / 60)).arg(increment)},
                                        // L'interface de jeu de Lichess refuse les cadences bullet.
                                        {"playable", limit + 40 * increment >= 180}};
                }
            arenas_["rows"] = rows;
            arenas_["at"] = QDateTime::currentDateTime();
        }
        emit arenasChanged();
    });
}

void Controller::joinArena(const QString &id, bool join) {
    static const QRegularExpression valid("^\\w{8}$");
    if (!valid.match(id).hasMatch())
        return;
    QString token;
    for (const auto &value : settings_.value("onlineAccounts").toList())
        if (const auto account = value.toMap(); account["site"] == "lichess" && account["arenas"].toBool())
            token = account["token"].toString();
    if (token.isEmpty()) {
        // L'autorisation de s'inscrire aux tournois se demande à part, quand on en a besoin.
        connectLichess(true);
        return;
    }
    if (!arenaNetwork_)
        arenaNetwork_ = new QNetworkAccessManager(this);
    auto request = asked("/api/tournament/" + id + (join ? "/join" : "/withdraw"));
    t64::authorize(request, token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    auto *reply = arenaNetwork_->post(request, QByteArray());
    t64::limitReply(reply, 64 * 1024);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id, join] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            const auto why = QJsonDocument::fromJson(reply->readAll()).object()["error"].toString().left(200);
            emit message(tr("Lichess a refusé : ") + (why.isEmpty() ? reply->errorString() : why), true);
            return;
        }
        arenas_["joined"] = join ? id : QString();
        emit arenasChanged();
        if (join) {
            openLichessPlay(); // le flux du compte annoncera chaque partie
            emit message(tr("Inscrit : restez dans cette fenêtre, la partie s’ouvrira d’elle-même."));
        } else
            emit message(tr("Vous avez quitté l’arène."));
    });
}

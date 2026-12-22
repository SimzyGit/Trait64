// SPDX-License-Identifier: AGPL-3.0-or-later
// Les parties par correspondance : les relever sur le serveur, les ouvrir, envoyer un coup.
#include "controller.h"
#include "xfcc.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>

QVariantMap Controller::correspondence() const {
    return {{"server", settings_.value("correspondence/server", "https://www.iccf.com/XfccBasic.asmx")},
            {"user", settings_.value("correspondence/user")},
            {"connected", !xfccPassword_.isEmpty() && !xfccGames_.isEmpty()},
            {"busy", xfccBusy_},
            {"open", xfccOpen_},
            {"games", xfccGames_}};
}

void Controller::xfccCall(const QByteArray &body, bool move, std::function<void(const QByteArray &)> done) {
    QNetworkRequest request(QUrl(correspondence()["server"].toString()));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "text/xml; charset=utf-8");
    request.setHeader(QNetworkRequest::UserAgentHeader, "Trait64");
    request.setRawHeader("SOAPAction", t64::xfcc::action(move));
    // Un mot de passe part dans la demande : elle ne suit aucune redirection.
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(30000);
    if (!xfccNetwork_)
        xfccNetwork_ = new QNetworkAccessManager(this);
    xfccBusy_ = true;
    emit correspondenceChanged();
    auto *reply = xfccNetwork_->post(request, body);
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received) {
        if (received > 32 * 1024 * 1024)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, done = std::move(done)] {
        reply->deleteLater();
        xfccBusy_ = false;
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() != QNetworkReply::NoError || status != 200)
            emit message(status == 0 ? tr("Serveur de correspondance injoignable.")
                                     : tr("Le serveur de correspondance a refusé la demande (HTTP %1) : vérifiez "
                                          "l’identifiant et le mot de passe.")
                                           .arg(status),
                         true);
        else
            done(reply->readAll());
        emit correspondenceChanged();
    });
}

void Controller::fetchCorrespondence(const QString &server, const QString &user, const QString &password) {
    if (xfccBusy_)
        return;
    const QUrl url(server.trimmed());
    // Le mot de passe voyage dans la demande : hors de cette machine, il faut du HTTPS.
    if (!url.isValid() || (url.scheme() != "https" && url.host() != "localhost" && url.host() != "127.0.0.1")) {
        emit message(tr("L’adresse du serveur doit commencer par https://."), true);
        return;
    }
    if (!password.isEmpty())
        xfccPassword_ = password;
    if (user.trimmed().isEmpty() || xfccPassword_.isEmpty()) {
        emit message(tr("Indiquez votre identifiant et votre mot de passe."), true);
        return;
    }
    settings_.setValue("correspondence/server", url.toString());
    settings_.setValue("correspondence/user", user.trimmed());
    xfccCall(t64::xfcc::gamesRequest(user.trimmed(), xfccPassword_), false, [this](const QByteArray &answer) {
        const auto games = t64::xfcc::games(answer);
        if (!games) {
            emit message(tr("Réponse illisible : ce serveur parle-t-il Xfcc ?"), true);
            return;
        }
        xfccGames_ = *games;
        // À vous de jouer d'abord, puis le temps restant.
        std::stable_sort(xfccGames_.begin(), xfccGames_.end(), [](const QVariant &a, const QVariant &b) {
            const auto x = a.toMap(), y = b.toMap();
            return std::tuple(!x["myTurn"].toBool(), !x["ongoing"].toBool(), x["days"].toInt(), x["hours"].toInt()) <
                   std::tuple(!y["myTurn"].toBool(), !y["ongoing"].toBool(), y["days"].toInt(), y["hours"].toInt());
        });
        if (xfccGames_.isEmpty())
            emit message(tr("Aucune partie par correspondance sur ce compte."));
    });
}

void Controller::openCorrespondence(int id) {
    try {
        for (const auto &row : xfccGames_)
            if (const auto g = row.toMap(); g["id"].toInt() == id) {
                const auto read = t64::parsePgn(g["pgn"].toString().toStdString(), 1);
                if (read.empty())
                    throw std::runtime_error("Le serveur n’a pas donné de partie lisible.");
                replaceGame(read[0]);
                xfccOpen_ = id;
                xfccStart_ = game_.nodes[size_t(game_.mainline().back())].hash;
                flipped_ = !g["hasWhite"].toBool();
                navigate(game_.mainline().back());
                emit correspondenceChanged();
                return;
            }
        throw std::runtime_error("Cette partie n’est plus dans la liste.");
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Le coup affiché est-il bien la réponse à la dernière position de la partie du serveur ?
QVariantMap Controller::correspondenceMove() const {
    const auto &node = game_.nodes[size_t(node_)];
    if (!xfccOpen_ || node.parent < 0 || game_.nodes[size_t(node.parent)].hash != xfccStart_)
        return {};
    for (const auto &row : xfccGames_)
        if (const auto g = row.toMap(); g["id"].toInt() == xfccOpen_ && g["myTurn"].toBool()) {
            const auto before = game_.boardAt(node.parent);
            if ((before.sideToMove() == chess::Color::WHITE) != g["hasWhite"].toBool())
                return {};
            return {{"id", xfccOpen_}, {"san", QString::fromStdString(node.san)}, {"number", int(before.fullMoveNumber())},
                    {"text", moveText(node.san)}, {"opponent", g[g["hasWhite"].toBool() ? "black" : "white"]},
                    {"drawOffered", g["drawOffered"]}};
        }
    return {};
}

void Controller::sendCorrespondence(const QString &note, bool offerDraw) {
    const auto shown = correspondenceMove();
    if (xfccBusy_ || shown.isEmpty()) {
        emit message(tr("Jouez d’abord votre coup sur l’échiquier, à la fin de la partie."), true);
        return;
    }
    t64::xfcc::Move move{shown["id"].toInt(), shown["number"].toInt(), shown["san"].toString(), note.trimmed()};
    move.offerDraw = offerDraw;
    const auto user = correspondence()["user"].toString();
    xfccCall(t64::xfcc::moveRequest(user, xfccPassword_, move), true, [this, user, text = shown["text"].toString()](const QByteArray &answer) {
        const auto outcome = t64::xfcc::outcome(answer);
        if (outcome != "Success") {
            static const QHash<QString, const char *> reasons{
                {"AuthenticationFailed", QT_TR_NOOP("Identifiant ou mot de passe refusé.")},
                {"NotYourTurn", QT_TR_NOOP("Ce n’est pas à vous de jouer.")},
                {"InvalidMoveNumber", QT_TR_NOOP("La partie a avancé entre-temps : relevez-la de nouveau.")},
                {"InvalidMove", QT_TR_NOOP("Le serveur juge ce coup impossible.")},
                {"LostOnTime", QT_TR_NOOP("Le temps est écoulé.")},
                {"YouAreOnLeave", QT_TR_NOOP("Vous êtes en congé sur ce serveur.")}};
            emit message(reasons.contains(outcome) ? tr(reasons[outcome])
                                                   : tr("Coup non envoyé : %1").arg(outcome.isEmpty() ? "?" : outcome),
                         true);
            return;
        }
        emit message(tr("Coup envoyé : %1").arg(text));
        xfccOpen_ = 0;
        fetchCorrespondence(correspondence()["server"].toString(), user, {});
    });
}

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "friend_game.h"
#include "sealed.h"
#include <QDate>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QUuid>
#include <algorithm>

namespace t64 {
namespace {
constexpr int maxBuffer = 256 * 1024, maxPlies = 800;
constexpr qint64 patience = 15000; // le temps d'un message en retard, avant de réclamer le gain au temps
} // namespace

FriendGame::FriendGame(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent), network_(network ? network : new QNetworkAccessManager(this)) {
    retry_.setSingleShot(true);
    connect(&retry_, &QTimer::timeout, this, &FriendGame::listen);
    repost_.setSingleShot(true);
    connect(&repost_, &QTimer::timeout, this, &FriendGame::send);
    flag_.setInterval(500);
    connect(&flag_, &QTimer::timeout, this, &FriendGame::checkFlag);
}

void FriendGame::set(const QVariantMap &values) {
    state_.insert(values);
    emit stateChanged();
}

// ---- Se retrouver ----

void FriendGame::invite(const QString &name, int minutes, int increment, const QString &colour) {
    if (playing())
        return;
    leave();
    host_ = true;
    white_ = colour == "white" || (colour != "black" && QRandomGenerator::global()->bounded(2));
    minutes_ = std::clamp(minutes, 0, 180);
    increment_ = minutes_ ? std::clamp(increment, 0, 120) : 0;
    begin(freshInvitation(), name, QStringLiteral("10s"));
    send();
}
bool FriendGame::join(const QString &invitation, const QString &name) {
    const auto code = cleanInvitation(QString(invitation).remove("trait64:", Qt::CaseInsensitive));
    if (code.isEmpty() || playing())
        return false;
    leave();
    host_ = false;
    begin(code, name, QStringLiteral("12h"));
    return true;
}
void FriendGame::begin(const QString &code, const QString &name, const QString &since) {
    code_ = code;
    since_ = since;
    name_ = name.simplified().left(40);
    id_ = QUuid::createUuid().toString(QUuid::Id128).left(12);
    other_.clear();
    moves_.clear();
    offered_ = refused_ = false;
    game_ = Game();
    node_ = 0;
    set({{"phase", "waiting"}, {"error", QString()}, {"code", code_}, {"linked", false}, {"host", host_}, {"status", QString()}, {"winner", QString()}});
    listen();
}

void FriendGame::listen() {
    if (code_.isEmpty() || stream_)
        return;
    QNetworkRequest request(QUrl(relay_ + '/' + channelOf(code_) + "/json?since=" + since_));
    request.setRawHeader("User-Agent", "Trait64");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto *stream = network_->get(request);
    stream_ = stream;
    buffer_.clear();
    connect(stream, &QNetworkReply::readyRead, this, [this, stream] {
        buffer_ += stream->readAll();
        for (qsizetype end; (end = buffer_.indexOf('\n')) >= 0;) {
            const auto event = QJsonDocument::fromJson(buffer_.left(end)).object();
            buffer_.remove(0, end + 1);
            if (!state_["linked"].toBool())
                set({{"linked", true}, {"error", QString()}});
            if (event["event"].toString() != "message")
                continue;
            static const QRegularExpression identifier("^[A-Za-z0-9]{1,32}$");
            if (const auto id = event["id"].toString(); identifier.match(id).hasMatch())
                since_ = id;
            receive(QByteArray::fromBase64(event["message"].toString().toLatin1()));
            if (stream != stream_)
                return;
        }
        if (buffer_.size() > maxBuffer)
            stream->abort();
    });
    connect(stream, &QNetworkReply::finished, this, [this, stream] {
        stream->deleteLater();
        if (stream != stream_)
            return;
        stream_ = nullptr;
        const int status = stream->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (state_["phase"] == "over")
            return;
        set({{"linked", false}, {"error", status == 429 ? tr("Le relais limite le nombre de messages : nouvel essai bientôt.") : tr("Liaison perdue, nouvel essai…")}});
        retry_.start(status == 429 ? 60000 : 3000);
    });
}

// Toute la partie, à chaque fois : deux mille caractères au plus.
void FriendGame::send() {
    if (code_.isEmpty())
        return;
    if (sending_) { // un seul envoi à la fois, le dernier état gagne
        resend_ = true;
        return;
    }
    resend_ = false;
    QJsonObject body{{"id", id_}, {"name", name_}, {"host", host_}, {"moves", moves_.join(' ')}, {"offer", offered_}};
    if (host_)
        body.insert("rules", QJsonObject{{"minutes", minutes_}, {"increment", increment_}, {"white", white_}});
    if (!moves_.isEmpty())
        body.insert("left", left_[white_ ? 0 : 1]);
    if (state_["phase"] == "over")
        body.insert("end", QJsonObject{{"status", state_["status"].toString()}, {"winner", state_["winner"].toString()}});
    QNetworkRequest request(QUrl(relay_ + '/' + channelOf(code_)));
    request.setRawHeader("User-Agent", "Trait64");
    request.setHeader(QNetworkRequest::ContentTypeHeader, "text/plain");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(15000);
    auto *reply = network_->post(request, seal(qCompress(QJsonDocument(body).toJson(QJsonDocument::Compact), 9), code_).toBase64());
    sending_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, code = code_] {
        reply->deleteLater();
        if (reply == sending_)
            sending_ = nullptr;
        if (code != code_)
            return;
        if (reply->error() != QNetworkReply::NoError) {
            set({{"error", tr("Votre coup n’est pas encore parti, nouvel essai…")}});
            repost_.start(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() == 429 ? 20000 : 3000);
        } else if (resend_)
            send();
        else if (!state_["error"].toString().isEmpty() && state_["linked"].toBool())
            set({{"error", QString()}});
    });
}

// ---- Jouer ----

// Ce qui arrive peut venir d'un relais malveillant ou d'un logiciel modifié : rien n'est cru
// sans vérification, et seul un coup légal, à son tour, avance la partie.
void FriendGame::receive(const QByteArray &sealed) {
    const auto clear = code_.isEmpty() ? std::nullopt : unseal(sealed, code_);
    if (!clear || clear->size() < 4 || clear->left(2) != QByteArray(2, '\0')) // au plus 64 ko une fois déplié
        return;
    const auto body = QJsonDocument::fromJson(qUncompress(*clear)).object();
    const auto from = body["id"].toString().left(32);
    if (from.isEmpty() || from == id_ || (!other_.isEmpty() && from != other_) || body["host"].toBool() == host_)
        return;
    if (other_.isEmpty()) {
        if (!host_) {
            const auto rules = body["rules"].toObject();
            if (rules.isEmpty())
                return;
            minutes_ = std::clamp(rules["minutes"].toInt(), 0, 180);
            increment_ = std::clamp(rules["increment"].toInt(), 0, 120);
            white_ = !rules["white"].toBool();
        }
        other_ = from;
        start(body["name"].toString().simplified().left(40));
    }
    if (!playing())
        return;
    const auto moves = body["moves"].toString().split(' ', Qt::SkipEmptyParts);
    const qsizetype known = moves_.size();
    // Une proposition refusée le reste, même rappelée avec le coup suivant.
    const bool offer = body["offer"].toBool() && !refused_;
    if (!body["offer"].toBool())
        refused_ = false;
    if (moves.size() == known + 1 && moves.size() <= maxPlies && moves.mid(0, known) == moves_ && !myTurn()) {
        const int side = white_ ? 1 : 0;
        const qint64 before = left_[side];
        if (!play(moves.last()))
            return;
        if (minutes_) // sa pendule, telle qu'il la voit : jamais plus que ce qui lui restait
            left_[side] = std::clamp<qint64>(body["left"].toInteger(), 0, before + (known > 1 ? increment_ * 1000 : 0));
        turn_.restart();
        offered_ = false;
        set({{"drawOffer", offer}, {"drawAsked", false}});
        show();
    } else if (moves == moves_ && state_["drawOffer"].toBool() != offer) {
        set({{"drawOffer", offer}});
    } else if (moves.size() < known && moves == moves_.mid(0, moves.size())) {
        send(); // il a manqué notre dernier coup
    }
    if (const auto over = body["end"].toObject(); !over.isEmpty() && playing()) {
        const auto how = over["status"].toString(), winner = over["winner"].toString();
        const auto me = white_ ? QStringLiteral("white") : QStringLiteral("black"), him = white_ ? QStringLiteral("black") : QStringLiteral("white");
        // Il peut se déclarer battu ; une nulle demande qu'on l'ait proposée ; un gain au temps, que
        // notre pendule soit vraiment à zéro. Le mat et les autres nulles se voient sur l'échiquier.
        if ((how == "resign" || how == "outoftime") && winner == me)
            end(how, me);
        else if (how == "draw" && offered_)
            end(how, {});
        else if (how == "outoftime" && winner == him && clockMs(white_) <= 0)
            end(how, him);
    }
}

void FriendGame::start(const QString &other) {
    const auto mine = name_.isEmpty() ? tr("Vous") : name_, his = other.isEmpty() ? tr("Invité") : other;
    left_[0] = left_[1] = minutes_ * 60000LL;
    game_.tags["Event"] = tr("Partie à distance").toStdString();
    game_.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
    game_.tags["White"] = (white_ ? mine : his).toStdString();
    game_.tags["Black"] = (white_ ? his : mine).toStdString();
    if (minutes_)
        game_.tags["TimeControl"] = std::to_string(minutes_ * 60) + "+" + std::to_string(increment_);
    turn_.start();
    if (minutes_)
        flag_.start();
    set({{"phase", "playing"}, {"white", QVariantMap{{"name", white_ ? mine : his}}}, {"black", QVariantMap{{"name", white_ ? his : mine}}},
         {"myWhite", white_}, {"minutes", minutes_}, {"increment", increment_}, {"drawOffer", false}, {"drawAsked", false}, {"gone", -1}});
    emit started();
    show();
    send(); // l'hôte apprend qu'on est là ; l'invité, que c'est entendu
}

bool FriendGame::myTurn() const { return (game_.boardOf(node_).sideToMove() == chess::Color::WHITE) == white_; }

bool FriendGame::play(const QString &uci) {
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, game_.boardOf(node_));
    if (std::ranges::none_of(legal, [&](const auto &m) { return chess::uci::moveToUci(m) == uci.toStdString(); }))
        return false;
    node_ = game_.play(node_, uci.toStdString());
    moves_ << uci;
    emit moved(QString::fromStdString(game_.nodes[size_t(node_)].san));
    return true;
}

void FriendGame::show() {
    QStringList written;
    for (const int n : game_.mainline())
        if (n)
            written << QString::fromStdString(game_.nodes[size_t(n)].san);
    set({{"fen", QString::fromStdString(game_.nodes[size_t(node_)].fen)},
         {"lastMove", QString::fromStdString(game_.nodes[size_t(node_)].uci)},
         {"moves", written},
         {"myTurn", playing() && myTurn()}});
    if (!playing())
        return;
    auto board = game_.boardAt(node_);
    if (const auto [reason, result] = gameResult(board); result != chess::GameResult::NONE) {
        const bool mate = reason == chess::GameResultReason::CHECKMATE;
        end(mate ? "mate" : reason == chess::GameResultReason::STALEMATE ? "stalemate" : "draw",
            !mate ? QString() : board.sideToMove() == chess::Color::WHITE ? QStringLiteral("black") : QStringLiteral("white"));
    }
}

void FriendGame::move(const QString &uci) {
    if (!playing() || !myTurn())
        return;
    const int side = white_ ? 0 : 1;
    const auto left = clockMs(white_);
    const bool counted = moves_.size() > 1;
    if (!play(uci))
        return;
    if (minutes_)
        left_[side] = left + (counted ? increment_ * 1000 : 0);
    turn_.restart();
    // Jouer refuse sa proposition ; la nôtre tient jusqu'à son prochain coup.
    refused_ = state_["drawOffer"].toBool();
    set({{"drawOffer", false}});
    show();
    send();
}

void FriendGame::draw(bool accept) {
    if (!playing())
        return;
    if (state_["drawOffer"].toBool()) {
        if (accept)
            end("draw", {});
        else {
            refused_ = true;
            set({{"drawOffer", false}});
        }
        send();
    } else if (accept) {
        offered_ = true;
        set({{"drawAsked", true}});
        send();
    }
}

void FriendGame::resign() {
    if (!playing())
        return;
    end("resign", white_ ? "black" : "white");
    send();
}

void FriendGame::checkFlag() {
    if (!playing() || moves_.size() < 2)
        return;
    const bool mine = myTurn();
    const auto left = left_[game_.boardOf(node_).sideToMove() == chess::Color::WHITE ? 0 : 1] - turn_.elapsed();
    if (left > (mine ? 0 : -patience))
        return;
    end("outoftime", mine == white_ ? "black" : "white");
    send();
}

void FriendGame::end(const QString &status, const QString &winner) {
    flag_.stop();
    left_[0] = clockMs(true), left_[1] = clockMs(false);
    game_.tags["Result"] = winner == "white" ? "1-0" : winner == "black" ? "0-1" : "1/2-1/2";
    set({{"phase", "over"}, {"status", status}, {"winner", winner}, {"myTurn", false}, {"error", QString()}});
    emit finished();
}

// Une partie en cours reste ouverte : on ne la quitte qu'en l'abandonnant.
void FriendGame::leave() {
    if (playing())
        return;
    retry_.stop();
    repost_.stop();
    flag_.stop();
    code_.clear();
    if (auto *stream = stream_.data()) {
        stream_ = nullptr;
        stream->disconnect(this);
        stream->abort();
        stream->deleteLater();
    }
    if (state_["phase"] != "idle")
        set({{"phase", "idle"}, {"error", QString()}, {"code", QString()}});
}

QStringList FriendGame::targets(const QString &from) const {
    QStringList found;
    if (!playing() || !myTurn())
        return found;
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, game_.boardOf(node_));
    for (const auto &m : legal)
        if (const auto uci = QString::fromStdString(chess::uci::moveToUci(m)); uci.startsWith(from) && !found.contains(uci.mid(2, 2)))
            found << uci.mid(2, 2);
    return found;
}

// La pendule de chacun part à son deuxième coup, comme sur les sites.
qint64 FriendGame::clockMs(bool white) const {
    const auto left = left_[white ? 0 : 1];
    const bool turn = (game_.boardOf(node_).sideToMove() == chess::Color::WHITE) == white;
    return std::max<qint64>(0, playing() && minutes_ && turn && moves_.size() > 1 ? left - turn_.elapsed() : left);
}
} // namespace t64

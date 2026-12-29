// SPDX-License-Identifier: AGPL-3.0-or-later
// L'analyse à plusieurs par Internet. Chacun bouge les pièces, essaie ses variantes, et l'autre
// les voit. Pas de compte : un relais public (ntfy.sh, ou le sien) passe les messages, chiffrés
// avec la clé contenue dans l'invitation. Il ne voit ni les coups, ni les noms.
#include "controller.h"
#include "sealed.h"
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QUuid>
#include <QtEndian>

namespace {
constexpr int maxMessage = 4000;      // au-delà, ntfy en fait une pièce jointe
constexpr int maxBuffer = 256 * 1024; // une ligne du flux ne dépasse jamais cela

// Le chemin d'un nœud : les coups qui y mènent. Un rang parmi les variantes changerait de sens
// dès que deux arbres se fondent.
QString pathOf(const t64::Game &game, int node) {
    QStringList steps;
    for (int n = node; n > 0; n = game.nodes[size_t(n)].parent)
        steps.prepend(QString::fromStdString(game.nodes[size_t(n)].uci));
    return steps.join(' ');
}
int nodeAt(const t64::Game &game, const QString &path) {
    int node = 0;
    for (const auto &step : path.split(' ', Qt::SkipEmptyParts)) {
        const auto &children = game.nodes[size_t(node)].children;
        const auto next = std::ranges::find_if(children, [&](int c) { return game.nodes[size_t(c)].uci == step.toStdString(); });
        if (next == children.end())
            break;
        node = *next;
    }
    return node;
}
} // namespace

QVariantMap Controller::together() const {
    if (togetherCode_.isEmpty())
        return {{"on", false}};
    QStringList others;
    const auto now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = togetherSeen_.cbegin(); it != togetherSeen_.cend(); ++it)
        if (now - it->first < 30 * 60 * 1000)
            others << it->second;
    others.sort(Qt::CaseInsensitive);
    QString shown;
    for (int i = 0; i < togetherCode_.size(); i += 4)
        shown += (i ? "-" : "") + togetherCode_.mid(i, 4);
    return {{"on", true},       {"code", shown},   {"image", togetherImage_},        {"others", others},
            {"error", togetherError_}, {"linked", togetherLinked_}, {"here", togetherHere()}};
}

// L'onglet partagé est-il sous les yeux ? Les autres études ne quittent jamais l'appareil.
bool Controller::togetherHere() const {
    return !togetherCode_.isEmpty() && activeTab_ < int(studies_.size()) && studies_[size_t(activeTab_)].shared;
}

void Controller::startTogether(const QString &invitation, const QString &name) {
    try {
        if (trainingActive() || playing_ || localGame_)
            throw std::runtime_error("Terminez la partie ou l’exercice avant de partager l’analyse.");
        const bool joining = !invitation.trimmed().isEmpty();
        // Un lien ou un code QR peut porter l'invitation derrière « trait64: ».
        const auto code = joining ? t64::cleanInvitation(QString(invitation).remove("trait64:", Qt::CaseInsensitive)) : t64::freshInvitation();
        if (code.isEmpty())
            throw std::runtime_error("Cette invitation est incomplète : elle compte trente-deux lettres et chiffres.");
        stopTogether();
        if (joining)
            replaceGame(t64::Game()); // un onglet à elle : l'étude ouverte reste intacte
        else
            storeTab();
        for (auto &study : studies_)
            study.shared = false;
        studies_[size_t(activeTab_)].shared = true;
        togetherCode_ = code;
        togetherImage_ = qrImage("trait64:" + code);
        togetherName_ = name.simplified().left(40);
        settings_.setValue("togetherName", togetherName_);
        togetherId_ = QUuid::createUuid().toString(QUuid::Id128).left(12);
        togetherCount_ = 0;
        togetherSent_.clear();
        if (!togetherNetwork_) {
            togetherNetwork_ = new QNetworkAccessManager(this);
            togetherSend_.setSingleShot(true);
            connect(&togetherSend_, &QTimer::timeout, this, [this] { sendTogether(); });
            togetherRetry_.setSingleShot(true);
            connect(&togetherRetry_, &QTimer::timeout, this, &Controller::listenTogether);
        }
        // Celui qui rejoint écoute d'abord : sa page vide ne doit pas effacer l'étude de l'autre.
        togetherWaiting_ = joining;
        togetherSince_ = joining ? QStringLiteral("12h") : QStringLiteral("10s");
        listenTogether();
        if (!joining)
            togetherSend_.start(0);
        emit togetherChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Appelé à chaque changement montré à l'écran : un coup, une variante, un onglet.
void Controller::followTogether() {
    if (togetherCode_.isEmpty())
        return;
    applyTogether(); // un état reçu pendant qu'on regardait un autre onglet
    // Le relais public compte les messages (250 par jour et par connexion) : on attend que la main
    // se pose, plus longtemps quand on ne fait que parcourir les coups.
    if (togetherHere())
        togetherSend_.start(game_.nodes.size() == togetherNodes_ ? 2000 : 900);
}

void Controller::stopTogether() {
    togetherSend_.stop();
    togetherRetry_.stop();
    if (togetherStream_) {
        togetherStream_->disconnect(this);
        togetherStream_->abort();
        togetherStream_->deleteLater();
        togetherStream_ = nullptr;
    }
    if (togetherCode_.isEmpty())
        return;
    togetherCode_.clear();
    togetherSeen_.clear();
    togetherLast_.clear();
    togetherError_.clear();
    togetherHeld_ = {};
    togetherLinked_ = false;
    for (auto &study : studies_)
        study.shared = false;
    emit togetherChanged();
}

QUrl Controller::togetherUrl(const QString &suffix) const {
    auto relay = settings_.value("togetherRelay").toString();
    if (relay.isEmpty())
        relay = "https://ntfy.sh";
    return QUrl(relay + '/' + t64::channelOf(togetherCode_) + suffix);
}
void Controller::setTogetherRelay(const QString &address) {
    auto clean = address.trimmed();
    while (clean.endsWith('/'))
        clean.chop(1);
    static const QRegularExpression shape("^https?://[A-Za-z0-9.-]+(:[0-9]{1,5})?(/[A-Za-z0-9._/-]*)?$");
    if (!clean.isEmpty() && !shape.match(clean).hasMatch()) {
        emit message(tr("Adresse de relais invalide."), true);
        return;
    }
    settings_.setValue("togetherRelay", clean);
    emit togetherChanged();
}
QVariantMap Controller::togetherSettings() const {
    return {{"name", settings_.value("togetherName").toString()}, {"relay", settings_.value("togetherRelay").toString()}};
}

void Controller::listenTogether() {
    if (togetherCode_.isEmpty() || togetherStream_)
        return;
    QNetworkRequest request(togetherUrl("/json?since=" + togetherSince_));
    request.setRawHeader("User-Agent", "Trait64");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto *stream = togetherNetwork_->get(request);
    togetherStream_ = stream;
    togetherBuffer_.clear();
    connect(stream, &QNetworkReply::readyRead, this, [this, stream] {
        togetherBuffer_ += stream->readAll();
        for (qsizetype end; (end = togetherBuffer_.indexOf('\n')) >= 0;) {
            const auto line = togetherBuffer_.left(end);
            togetherBuffer_.remove(0, end + 1);
            const auto event = QJsonDocument::fromJson(line).object();
            if (!togetherLinked_) {
                togetherLinked_ = true;
                togetherError_.clear();
                emit togetherChanged();
            }
            if (event["event"].toString() != "message")
                continue;
            static const QRegularExpression identifier("^[A-Za-z0-9]{1,32}$");
            if (const auto id = event["id"].toString(); identifier.match(id).hasMatch())
                togetherSince_ = id;
            receiveTogether(event["message"].toString().toLatin1());
            if (togetherCode_.isEmpty() || stream != togetherStream_)
                return;
        }
        if (togetherBuffer_.size() > maxBuffer)
            stream->abort();
    });
    connect(stream, &QNetworkReply::finished, this, [this, stream] {
        stream->deleteLater();
        if (stream != togetherStream_)
            return;
        togetherStream_ = nullptr;
        togetherLinked_ = false;
        const int status = stream->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (stream->error() != QNetworkReply::NoError)
            togetherError_ = status == 429 ? tr("Le relais limite le nombre de messages : nouvel essai bientôt.")
                                           : tr("Le relais ne répond pas : nouvel essai bientôt.");
        emit togetherChanged();
        togetherRetry_.start(status == 429 ? 60000 : 4000);
    });
}

void Controller::sendTogether() {
    if (!togetherHere() || togetherWaiting_ || trainingActive() || playing_ || localGame_)
        return;
    const auto pgn = QByteArray::fromStdString(game_.pgn());
    const auto path = pathOf(game_, node_);
    const auto same = pgn + '\n' + path.toLatin1();
    if (same == togetherSent_)
        return;
    QJsonObject body{{"id", togetherId_}, {"n", ++togetherCount_}, {"name", togetherName_}, {"at", path},
                     {"t", QDateTime::currentMSecsSinceEpoch()}, {"pgn", QString::fromUtf8(pgn)}};
    const auto packed = t64::seal(qCompress(QJsonDocument(body).toJson(QJsonDocument::Compact), 9), togetherCode_).toBase64();
    if (packed.size() > maxMessage) {
        // Une étude entière ne passe pas : l'autre garde ce qu'il a, et on le dit une fois.
        if (togetherError_.isEmpty()) {
            togetherError_ = tr("Cette étude est trop grande pour le relais : partagez un seul chapitre, avec moins de commentaires.");
            emit togetherChanged();
        }
        return;
    }
    QNetworkRequest request(togetherUrl());
    request.setRawHeader("User-Agent", "Trait64");
    request.setHeader(QNetworkRequest::ContentTypeHeader, "text/plain");
    request.setTransferTimeout(15000);
    auto *reply = togetherNetwork_->post(request, packed);
    togetherSent_ = same;
    togetherNodes_ = game_.nodes.size();
    connect(reply, &QNetworkReply::finished, this, [this, reply, code = togetherCode_] {
        reply->deleteLater();
        if (code != togetherCode_)
            return;
        const bool failed = reply->error() != QNetworkReply::NoError;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto error = !failed ? QString() : status == 429 ? tr("Le relais limite le nombre de messages : nouvel essai bientôt.")
                                                               : tr("Le relais ne répond pas : nouvel essai bientôt.");
        if (failed) {
            togetherSent_.clear();
            togetherNodes_ = 0;
            togetherSend_.start(status == 429 ? 60000 : 5000);
        }
        if (error != togetherError_) {
            togetherError_ = error;
            emit togetherChanged();
        }
    });
}

void Controller::receiveTogether(const QByteArray &packed) {
    // Tout ce qui n'est pas scellé par la clé de l'invitation n'existe pas.
    const auto clear = t64::unseal(QByteArray::fromBase64(packed), togetherCode_);
    // qUncompress alloue ce que l'en-tête annonce : quatre octets suffiraient à demander des gigaoctets.
    if (!clear || clear->size() < 4 || qFromBigEndian<quint32>(clear->constData()) > 1024 * 1024)
        return;
    const auto body = QJsonDocument::fromJson(qUncompress(*clear)).object();
    const auto id = body["id"].toString().left(32);
    const int count = body["n"].toInt();
    // Le sien, ou un message déjà vu que le relais (ou un curieux) rejoue.
    if (id.isEmpty() || id == togetherId_ || (togetherLast_.contains(id) && togetherLast_[id] >= count) ||
        (!togetherSeen_.contains(id) && togetherSeen_.size() >= 30))
        return;
    togetherLast_[id] = count;
    const auto name = body["name"].toString().simplified().left(40);
    togetherSeen_[id] = {body["t"].toInteger(), name.isEmpty() ? tr("Invité") : name};
    togetherHeld_ = body;
    applyTogether();
    emit togetherChanged();
}

// Applique le dernier état reçu, dès que l'onglet partagé est sous les yeux.
void Controller::applyTogether() {
    if (togetherHeld_.isEmpty() || !togetherHere() || trainingActive() || playing_ || localGame_)
        return;
    const auto body = std::exchange(togetherHeld_, {});
    try {
        auto games = t64::parsePgn(body["pgn"].toString().toStdString());
        if (games.size() != 1)
            return;
        auto game = std::move(games.front());
        const auto mine = QByteArray::fromStdString(game_.pgn());
        // Un coup joué ici pendant que le message voyageait ne se perd pas : les deux arbres
        // se fondent, et le résultat repart.
        const bool unsent = !togetherWaiting_ && !togetherSent_.isEmpty() && !togetherSent_.startsWith(mine + '\n');
        const auto at = body["at"].toString();
        const auto theirs = QByteArray::fromStdString(game.pgn()) + '\n' + pathOf(game, nodeAt(game, at)).toLatin1();
        if (unsent && game.nodes[0].fen == game_.nodes[0].fen) {
            // Le même ordre des deux côtés, sinon chacun garderait sa ligne principale.
            if (body["id"].toString() > togetherId_) {
                auto own = game_;
                own.merge(game);
                game = std::move(own);
            } else
                game.merge(game_);
        }
        togetherWaiting_ = false;
        if (game.pgn() != game_.pgn()) {
            checkpoint();
            game_ = std::move(game);
            node_ = 0;
            selected_ = -1;
            commentNode_ = -1;
            review_.clear();
            reviewQuality_.clear();
            emit reviewChanged();
            dirty_ = true;
        }
        togetherNodes_ = game_.nodes.size();
        togetherSent_ = theirs; // ne pas renvoyer ce qu'on vient de recevoir
        navigate(nodeAt(game_, at));
        refresh();
    } catch (const std::exception &) {
        // Un PGN refusé : l'étude à l'écran reste telle quelle.
    }
}

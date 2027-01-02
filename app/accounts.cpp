// SPDX-License-Identifier: AGPL-3.0-or-later
// Saved Lichess / Chess.com accounts, kept in sync with the library like En Croissant does:
// each sync only asks for the games played since the previous one.
#include "broadcast_push.h"
#include "controller.h"
#include "sounds.h"
#include "replies.h"
#include <QClipboard>
#include <QDesktopServices>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTimer>

QVariantList Controller::onlineAccounts() const {
    QVariantList accounts;
    for (const auto &value : settings_.value("onlineAccounts").toList()) {
        auto account = value.toMap();
        const auto key = "onlineSync/" + account["site"].toString() + "/" + account["user"].toString().toLower();
        account["lastSync"] = settings_.value(key, 0).toLongLong();
        account["syncing"] = online_ && onlineSyncKey_ == key && (online_->busy() || busy_);
        // Le jeton ne repart jamais vers l'interface : seulement le fait qu'il y en a un.
        account["connected"] = !account.take("token").toString().isEmpty();
        account["puzzles"] = !account.take("puzzleToken").toString().isEmpty();
        accounts << account;
    }
    return accounts;
}

void Controller::addOnlineAccount(const QString &site, const QString &user, int months) {
    const auto name = user.trimmed();
    if (!QStringList{"lichess", "chesscom"}.contains(site) || !t64::OnlineGames::validUser(name)) {
        emit message(tr("Pseudo invalide : lettres, chiffres, - et _ uniquement."), true);
        return;
    }
    auto list = settings_.value("onlineAccounts").toList();
    for (const auto &value : list)
        if (value.toMap()["site"] == site && value.toMap()["user"].toString().compare(name, Qt::CaseInsensitive) == 0) {
            emit message(tr("Ce compte est déjà enregistré."));
            return;
        }
    list << QVariantMap{{"site", site}, {"user", name}, {"games", 0}, {"months", std::clamp(months, 0, 120)}};
    settings_.setValue("onlineAccounts", list);
    emit accountsChanged();
    syncOnlineAccount(int(list.size()) - 1);
}

void Controller::setAccountPeriod(int index, int months) {
    auto list = settings_.value("onlineAccounts").toList();
    if (index < 0 || index >= list.size())
        return;
    auto account = list[index].toMap();
    const int before = account["months"].toInt();
    months = std::clamp(months, 0, 120);
    if (before == months)
        return;
    account["months"] = months;
    list[index] = account;
    settings_.setValue("onlineAccounts", list);
    // Une période plus longue : les parties plus anciennes restent à chercher, la date de la
    // dernière synchronisation ne vaut plus. Celles déjà importées ne sont pas doublées.
    if (before != 0 && (months == 0 || months > before))
        settings_.remove("onlineSync/" + account["site"].toString() + "/" + account["user"].toString().toLower());
    emit accountsChanged();
}

void Controller::removeOnlineAccount(int index) {
    auto list = settings_.value("onlineAccounts").toList();
    if (index < 0 || index >= list.size()) return;
    list.removeAt(index);
    settings_.setValue("onlineAccounts", list);
    // Games already imported stay in the library, filed under their source.
    syncQueue_.clear();
    emit accountsChanged();
}

void Controller::syncOnlineAccount(int index) {
    syncQueue_.removeAll(index);
    syncQueue_.prepend(index);
    if (!busy()) nextAccountSync();
    emit accountsChanged();
}

void Controller::syncIfStale() {
    if (!settings_.value("syncDaily", true).toBool() || settings_.value("onlineAccounts").toList().isEmpty() || busy() ||
        !syncQueue_.isEmpty() || playing_ || localGame_ || playingOnline() || trainingActive())
        return;
    const auto last = settings_.value("syncedAt").toDateTime();
    if (last.isValid() && last.secsTo(QDateTime::currentDateTime()) < 24 * 3600)
        return;
    syncAllAccounts();
}

void Controller::syncAllAccounts() {
    settings_.setValue("syncedAt", QDateTime::currentDateTime());
    const int count = int(settings_.value("onlineAccounts").toList().size());
    for (int i = 0; i < count; ++i)
        if (!syncQueue_.contains(i)) syncQueue_ << i;
    if (!busy()) nextAccountSync();
    emit accountsChanged();
}

void Controller::nextAccountSync() {
    const auto list = settings_.value("onlineAccounts").toList();
    while (!syncQueue_.isEmpty()) {
        const int index = syncQueue_.takeFirst();
        if (index < 0 || index >= list.size()) continue;
        const auto account = list[index].toMap();
        syncingAccount_ = index;
        // La première fois, la période choisie ; ensuite, seulement les nouvelles parties.
        importOnlineInto(account["site"].toString(), account["user"].toString(), 200000, false,
                         account["months"].toInt());
        emit accountsChanged();
        return;
    }
    syncingAccount_ = -1;
    emit accountsChanged();
    // Tous les comptes sont à jour : les nouvelles parties passent en bilan, pour que leurs
    // fautes deviennent des exercices sans qu'on ait rien à demander.
    if (std::exchange(syncedGames_, 0) > 0 && settings_.value("reviewNewGames", false).toBool())
        try {
            queueRecentReviews(20);
        } catch (const std::exception &e) {
            fail(e);
        }
}

void Controller::accountSynced(int added) {
    if (syncingAccount_ < 0) return;
    auto list = settings_.value("onlineAccounts").toList();
    if (syncingAccount_ < list.size()) {
        auto account = list[syncingAccount_].toMap();
        syncedGames_ += added;
        account["games"] = account["games"].toInt() + added;
        list[syncingAccount_] = account;
        settings_.setValue("onlineAccounts", list);
    }
    syncingAccount_ = -1;
    emit accountsChanged();
    // Let the library refresh before the next account starts.
    QTimer::singleShot(0, this, [this] { if (!busy()) nextAccountSync(); });
}

void Controller::setLichessToken(const QString &token) {
    const auto clean = token.trimmed();
    // Un jeton Lichess : lettres, chiffres et soulignés (lip_…). Autre chose serait une
    // erreur de copier-coller, et partirait tel quel dans un en-tête HTTP.
    static const QRegularExpression shape("^[A-Za-z0-9_]{8,200}$");
    if (!clean.isEmpty() && !shape.match(clean).hasMatch()) {
        emit message(tr("Ce jeton Lichess ne semble pas valide : copiez-le tel que Lichess l’affiche."));
        return;
    }
    if (clean.isEmpty())
        settings_.remove("lichessToken");
    else
        settings_.setValue("lichessToken", clean);
    emit accountsChanged();
    emit message(clean.isEmpty() ? tr("Jeton Lichess retiré.")
                                 : tr("Jeton Lichess enregistré : le livre Lichess est accessible."));
}

bool Controller::hasLichessToken() const {
    return !lichessToken().isEmpty();
}

QString Controller::accountToken(const QString &user) const {
    for (const auto &value : settings_.value("onlineAccounts").toList()) {
        const auto account = value.toMap();
        if (account["site"] == "lichess" &&
            account["user"].toString().compare(user, Qt::CaseInsensitive) == 0)
            return account["token"].toString();
    }
    return {};
}

QString Controller::lichessToken() const {
    if (const auto own = settings_.value("lichessToken").toString(); !own.isEmpty())
        return own;
    for (const auto &value : settings_.value("onlineAccounts").toList())
        if (const auto token = value.toMap()["token"].toString(); !token.isEmpty())
            return token;
    return {};
}

void Controller::setAccountToken(int index, const QString &token) {
    auto list = settings_.value("onlineAccounts").toList();
    if (index < 0 || index >= list.size() || list[index].toMap()["site"] != "lichess") {
        emit message(tr("Choisissez un compte Lichess enregistré."), true);
        return;
    }
    const auto clean = token.trimmed();
    static const QRegularExpression shape("^[A-Za-z0-9_]{8,200}$");
    if (!clean.isEmpty() && !shape.match(clean).hasMatch()) {
        emit message(tr("Ce jeton Lichess ne semble pas valide : copiez-le tel que Lichess l’affiche."),
                     true);
        return;
    }
    auto account = list[index].toMap();
    if (clean.isEmpty()) {
        account.remove("token");
        account.remove("puzzleToken");
    }
    else
        account["token"] = clean;
    list[index] = account;
    settings_.setValue("onlineAccounts", list);
    emit accountsChanged();
    emit message(clean.isEmpty() ? tr("Compte %1 déconnecté de Lichess.").arg(account["user"].toString())
                                 : tr("Jeton lié au compte %1.").arg(account["user"].toString()));
}

void Controller::connectLichess(bool toPlay) {
    if (!lichessLogin_->start(toPlay ? "board:play challenge:read challenge:write tournament:write" : ""))
        return;
    QDesktopServices::openUrl(lichessLogin_->authorizeUrl());
    emit accountsChanged();
    emit message(tr("Lichess s’ouvre dans votre navigateur : autorisez Trait64, puis revenez ici."));
}

// ---- Jouer sur Lichess ----

bool Controller::openLichessPlay() {
    if (lichessPlay_.playing())
        return true;
    for (const auto &value : settings_.value("onlineAccounts").toList()) {
        const auto account = value.toMap();
        if (account["site"] != "lichess" || !account["play"].toBool() || account["token"].toString().isEmpty())
            continue;
        lichessPlay_.setAccount(account["user"].toString(), account["token"].toString());
        lichessPlay_.connectAccount();
        lichessPlay_.loadSlow();
        return true;
    }
    return false;
}

// Aucune aide pendant une partie contre quelqu'un : le moteur s'arrête, et requestEngine() ne
// le relance pas tant qu'elle dure.
void Controller::beginLichessGame() {
    if (analysis_ || playing_)
        stopPlaying();
    engine_.stop();
    if (drillEngine_)
        drillEngine_->stop();
    forgetEngineLines();
    refresh();
}

// La partie finie, sur Lichess ou avec un ami, s'ouvre sur l'échiquier d'analyse.
void Controller::analyseOnlineGame(bool withFriend) {
    if (playingOnline())
        return;
    try {
        auto games = t64::parsePgn(withFriend ? friendGame_->pgn() : lichessPlay_.pgn(), 1);
        if (games.empty())
            throw std::runtime_error(tr("Aucune partie à ouvrir.").toStdString());
        replaceGame(std::move(games.front()));
        if (withFriend)
            friendGame_->leave();
        else
            lichessPlay_.leave();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}

bool Controller::playingOnline() const { return lichessPlay_.playing() || (friendGame_ && friendGame_->playing()); }

QObject *Controller::friendGame() {
    if (!friendGame_) {
        friendGame_ = new t64::FriendGame(this);
        connect(friendGame_, &t64::FriendGame::started, this, &Controller::beginLichessGame);
        connect(friendGame_, &t64::FriendGame::moved, this, &Controller::soundOnline);
    }
    return friendGame_;
}
void Controller::soundOnline(const QString &san) {
    if (settings_.value("sounds", true).toBool())
        t64::playSound(t64::soundFor(san.toStdString()), settings_.value("soundTheme", "bois").toString(),
                       settings_.value("soundVolume", 80).toInt());
}
void Controller::inviteFriend(int minutes, int increment, const QString &colour) {
    friendGame();
    if (const auto relay = settings_.value("togetherRelay").toString(); !relay.isEmpty())
        friendGame_->setRelay(relay);
    friendGame_->invite(settings_.value("togetherName").toString(), minutes, increment, colour);
}
void Controller::joinFriend(const QString &invitation) {
    friendGame();
    if (const auto relay = settings_.value("togetherRelay").toString(); !relay.isEmpty())
        friendGame_->setRelay(relay);
    if (!friendGame_->join(invitation, settings_.value("togetherName").toString()))
        emit message(tr("Cette invitation est incomplète : elle compte trente-deux lettres et chiffres."), true);
}
void Controller::setFriendName(const QString &name) { settings_.setValue("togetherName", name.simplified().left(40)); }

void Controller::cancelLichessLogin() {
    lichessLogin_->cancel();
    emit accountsChanged();
}

void Controller::previewSound(const QString &theme) {
    const int volume = settings_.value("soundVolume", 80).toInt();
    const t64::BoardSound sequence[] = {t64::BoardSound::Move, t64::BoardSound::Capture,
                                        t64::BoardSound::Check};
    for (int i = 0; i < 3; ++i)
        QTimer::singleShot(i * 350, this,
                           [theme, volume, sound = sequence[i]] { t64::playSound(sound, theme, volume); });
}

QObject *Controller::broadcastPush() {
    if (!broadcastPush_)
        broadcastPush_ = new t64::BroadcastPush(this);
    return broadcastPush_;
}
// La partie affichée, et elle seule : changer d'onglet n'envoie pas autre chose à sa place.
void Controller::startBroadcastPush(const QString &address) {
    const auto round = t64::BroadcastPush::roundOf(address);
    if (round.isEmpty())
        return emit message(tr("Collez l’adresse de la ronde, telle que Lichess l’affiche."), true);
    if (lichessToken().isEmpty())
        return emit message(tr("Ajoutez d’abord un jeton Lichess avec le droit « study:write » (Comptes Lichess et Chess.com)."), true);
    if (trainingActive() || playing_)
        return emit message(tr("Terminez la partie ou l’exercice avant de diffuser."), true);
    storeTab();
    for (auto &study : studies_)
        study.aired = false;
    studies_[size_t(activeTab_)].aired = true;
    broadcastPush();
    broadcastPush_->start(round, lichessToken());
    broadcastPush_->offer(QString::fromStdString(game_.pgn()));
}

// Lichess limite une étude à 64 chapitres ; le premier, vide, est créé d'office puis retiré.
QStringList Controller::lichessStudyBatches(const QStringList &pgns, int perStudy) {
    QStringList batches;
    for (qsizetype i = 0; i < pgns.size(); i += perStudy)
        batches << pgns.mid(i, perStudy).join("\n\n");
    return batches;
}

void Controller::sendToLichessStudy(const QString &visibility) {
    const auto token = lichessToken();
    if (token.isEmpty()) {
        emit message(tr("Ajoutez d’abord un jeton Lichess avec le droit « study:write » (Comptes Lichess et Chess.com)."), true);
        return;
    }
    if (!QStringList{"public", "unlisted", "private"}.contains(visibility)) {
        emit message(tr("Visibilité inconnue."), true);
        return;
    }
    QStringList pgns;
    QString title = state_.value("title").toString();
    try {
        if (const auto chapters = studyNav_.value("chapters").toList(); !chapters.isEmpty()) {
            title = studyNav_.value("title").toString();
            for (const auto &chapter : chapters)
                pgns << QString::fromStdString(db_->load(chapter.toMap()["id"].toLongLong()).pgn());
        } else {
            pgns << QString::fromStdString(game_.pgn());
        }
    } catch (const std::exception &e) {
        fail(e);
        return;
    }
    // Lichess demande un nom de 2 à 100 caractères.
    title = title.trimmed().left(90);
    if (title.size() < 2)
        title = "Trait64";
    if (!opponentNetwork_)
        opponentNetwork_ = new QNetworkAccessManager(this);
    emit message(tr("Envoi vers Lichess…"));
    sendLichessBatch(lichessStudyBatches(pgns), title, visibility, {});
}

void Controller::sendLichessBatch(const QStringList &batches, const QString &title, const QString &visibility,
                                  const QStringList &urls) {
    if (batches.isEmpty()) {
        QGuiApplication::clipboard()->setText(urls.join('\n'));
        emit message(tr("Étude Lichess créée, lien copié : %1").arg(urls.join(", ")));
        return;
    }
    const auto request = [this](const QString &path) {
        QNetworkRequest r(QUrl("https://lichess.org/api/study" + path));
        r.setRawHeader("User-Agent", "Trait64 (https://github.com/SimzyGit/Trait64)");
        t64::authorize(r, lichessToken());
        r.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
        r.setTransferTimeout(30000);
        return r;
    };
    const auto failed = [this](QNetworkReply *reply) {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        emit message(status == 401 || status == 403
                         ? tr("Lichess refuse le jeton : il lui faut le droit « study:write ».")
                         : status == 429 ? tr("Lichess limite le nombre d’études créées : réessayez plus tard.")
                                         : tr("Envoi vers Lichess impossible : %1").arg(reply->errorString()),
                     true);
    };
    const auto name = urls.isEmpty() ? title : QString("%1 (%2)").arg(title).arg(urls.size() + 1);
    // Tout est encodé : un « + » laissé tel quel serait lu comme une espace.
    const auto field = [](const char *key, const QString &value) {
        return QByteArray(key) + '=' + QUrl::toPercentEncoding(value);
    };
    QByteArrayList form{field("name", name), field("visibility", visibility), field("chat", "member")};
    for (const auto *key : {"computer", "explorer", "cloneable", "shareable"})
        form << field(key, "everyone");
    auto *reply = opponentNetwork_->post(request({}), form.join('&'));
    connect(reply, &QNetworkReply::finished, this, [=, this] {
        reply->deleteLater();
        const auto id = QJsonDocument::fromJson(reply->readAll()).object()["id"].toString();
        if (reply->error() != QNetworkReply::NoError || id.isEmpty())
            return failed(reply);
        auto *import = opponentNetwork_->post(request("/" + id + "/import-pgn"), field("pgn", batches.first()));
        connect(import, &QNetworkReply::finished, this, [=, this] {
            import->deleteLater();
            if (import->error() != QNetworkReply::NoError)
                return failed(import);
            // Le chapitre vide créé avec l'étude est le premier de l'export PGN.
            auto *pgnReply = opponentNetwork_->get(request("/" + id + ".pgn"));
            connect(pgnReply, &QNetworkReply::finished, this, [=, this] {
                pgnReply->deleteLater();
                static const QRegularExpression chapterUrl(R"re(\[ChapterURL "[^"]*/(\w{8})"\])re");
                if (const auto m = chapterUrl.match(QString::fromUtf8(pgnReply->readAll())); m.hasMatch()) {
                    auto *removal = opponentNetwork_->deleteResource(request("/" + id + "/" + m.captured(1)));
                    connect(removal, &QNetworkReply::finished, removal, &QObject::deleteLater);
                }
                auto rest = batches;
                rest.removeFirst();
                sendLichessBatch(rest, title, visibility, urls + QStringList{"https://lichess.org/study/" + id});
            });
        });
    });
}

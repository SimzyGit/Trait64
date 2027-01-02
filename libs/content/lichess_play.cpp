// SPDX-License-Identifier: AGPL-3.0-or-later
#include "lichess_play.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <algorithm>

namespace t64 {
namespace {
QVariantMap player(const QJsonObject &from) {
    if (from.contains("aiLevel"))
        return {{"name", "Stockfish"}, {"level", from["aiLevel"].toInt()}};
    return {{"name", from["name"].toString("?")}, {"title", from["title"].toString()}, {"rating", from["rating"].toInt()}};
}
int statusOf(QNetworkReply *reply) {
    return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}
} // namespace

LichessPlay::LichessPlay(QObject *parent, QNetworkAccessManager *network)
    : QObject(parent), network_(network ? network : new QNetworkAccessManager(this)) {}

void LichessPlay::setAccount(const QString &user, const QString &token) {
    if (token == token_ && user == state_["user"].toString())
        return;
    drop(events_);
    token_ = token;
    set({{"user", user}});
}

void LichessPlay::set(const QVariantMap &values) {
    state_.insert(values);
    emit stateChanged();
}

// ---- Le réseau ----

namespace {
QNetworkRequest request(const QString &url, const QString &token) {
    QNetworkRequest r{QUrl(url)};
    r.setRawHeader("User-Agent", "Trait64 (https://github.com/SimzyGit/Trait64)");
    r.setRawHeader("Authorization", "Bearer " + token.toUtf8());
    // Le jeton ne suit pas une redirection vers un autre site.
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    return r;
}
} // namespace

// Un flux : une ligne JSON par nouvelle, des lignes vides pour garder la liaison.
QNetworkReply *LichessPlay::open(const QString &path, std::function<void(const QJsonObject &)> line,
                                 std::function<void(int)> closed) {
    auto r = request(base_ + path, token_);
    r.setRawHeader("Accept", "application/x-ndjson");
    // Lichess écrit au moins toutes les sept secondes : trente de silence, la liaison est perdue.
    r.setTransferTimeout(30000);
    auto *reply = network_->get(r);
    connect(reply, &QNetworkReply::readyRead, this, [reply, line = std::move(line)] {
        while (reply->canReadLine())
            if (const auto text = reply->readLine().trimmed(); !text.isEmpty())
                line(QJsonDocument::fromJson(text).object());
    });
    connect(reply, &QNetworkReply::finished, this, [reply, closed = std::move(closed)] {
        reply->deleteLater();
        closed(statusOf(reply));
    });
    return reply;
}

QNetworkReply *LichessPlay::post(const QString &path, const QUrlQuery &form, Answered done) {
    auto r = request(base_ + path, token_);
    r.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    r.setTransferTimeout(15000);
    auto *reply = network_->post(r, form.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply, done = std::move(done)] {
        reply->deleteLater();
        const auto body = QJsonDocument::fromJson(reply->readAll()).object();
        const int status = statusOf(reply);
        if (done)
            done(status, body);
        else if (status / 100 != 2)
            refuse(status, body);
    });
    return reply;
}

void LichessPlay::drop(QPointer<QNetworkReply> &reply) {
    if (auto *old = reply.data()) {
        reply.clear();
        old->disconnect(this);
        old->abort();
        old->deleteLater();
    }
}

void LichessPlay::refuse(int status, const QJsonObject &body) {
    const auto said = body["error"].toString();
    QString error = status == 401 || status == 403 ? tr("Lichess refuse ce compte : reconnectez-le en autorisant le jeu.")
                    : status == 429               ? tr("Trop de demandes à Lichess : patientez une minute.")
                    : !said.isEmpty()             ? tr("Lichess répond : %1").arg(said.left(200))
                                                  : tr("Lichess ne répond pas.");
    QVariantMap change{{"error", error}, {"sent", QString()}};
    if (state_["phase"] == "waiting")
        change["phase"] = "idle";
    set(change);
}

// ---- Trouver une partie ----

void LichessPlay::connectAccount() {
    if (events_ || token_.isEmpty())
        return;
    events_ = open("/api/stream/event", [this](const QJsonObject &line) { event(line); },
                   [this](int status) {
                       events_.clear();
                       if (status / 100 == 4) {
                           drop(seek_);
                           refuse(status, {});
                       } else if (state_["phase"] == "waiting")
                           // Sans ce flux, l'adversaire trouvé attendrait sans qu'on le sache.
                           QTimer::singleShot(2000, this, &LichessPlay::connectAccount);
                   });
}

void LichessPlay::event(const QJsonObject &line) {
    const auto type = line["type"].toString();
    if (type == "gameStart") {
        const auto game = line["game"].toObject();
        // Une partie par correspondance s'ouvre depuis sa liste, quand on veut.
        if (game["speed"] == "correspondence")
            return loadSlow();
        if (playing() || !line["game"]["compat"]["board"].toBool(true))
            return;
        colour_ = game["color"].toString();
        slow_ = false;
        follow(game["gameId"].toString());
        return;
    }
    const auto challenge = line["challenge"].toObject();
    const auto id = challenge["id"].toString();
    auto waiting = state_["challenges"].toList();
    waiting.removeIf([&](const QVariant &one) { return one.toMap()["id"] == id; });
    if (type == "challenge") {
        const auto from = challenge["challenger"].toObject();
        // Le défi que l'on vient de lancer revient aussi par ici.
        const auto me = state_["user"].toString();
        if (id == pendingChallenge_ || challenge["direction"] == "out" ||
            (!me.isEmpty() && from["name"].toString().compare(me, Qt::CaseInsensitive) == 0) ||
            challenge["variant"]["key"].toString("standard") != "standard")
            return;
        waiting << QVariantMap{{"id", id},
                               {"name", from["name"].toString()},
                               {"rating", from["rating"].toInt()},
                               {"clock", challenge["timeControl"]["show"].toString()},
                               {"rated", challenge["rated"].toBool()}};
    } else if (type == "challengeDeclined" && id == pendingChallenge_) {
        pendingChallenge_.clear();
        set({{"phase", "idle"}, {"error", tr("Défi refusé.")}});
    } else if (type != "challengeCanceled" && type != "challengeDeclined")
        return;
    set({{"challenges", waiting}});
}

void LichessPlay::wait(const QString &challengeId) {
    pendingChallenge_ = challengeId;
    set({{"phase", "waiting"}, {"error", QString()}});
}

void LichessPlay::seek(int minutes, int increment, bool rated) {
    if (playing() || !seekable(minutes, increment))
        return;
    cancel();
    connectAccount(); // d'abord : la partie peut commencer aussitôt
    wait();
    // La recherche dure tant que la liaison reste ouverte ; Lichess la ferme en trouvant.
    auto r = request(base_ + "/api/board/seek", token_);
    r.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
    const QUrlQuery form{{"time", QString::number(minutes)}, {"increment", QString::number(increment)},
                         {"rated", rated ? "true" : "false"}};
    auto *reply = network_->post(r, form.toString(QUrl::FullyEncoded).toUtf8());
    seek_ = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        seek_.clear();
        const int status = statusOf(reply);
        if (status / 100 != 2) {
            refuse(status, QJsonDocument::fromJson(reply->readAll()).object());
            return;
        }
        // Trouvé, ou expiré : la partie s'annonce dans les secondes qui suivent, ou jamais.
        QTimer::singleShot(8000, this, [this] {
            if (state_["phase"] == "waiting" && !seek_ && pendingChallenge_.isEmpty())
                set({{"phase", "idle"}, {"error", tr("Personne n’a répondu : relancez la recherche.")}});
        });
    });
}

void LichessPlay::challenge(const QString &user, int minutes, int increment, bool rated, const QString &colour) {
    static const QRegularExpression shape("^[A-Za-z0-9_-]{2,30}$");
    const auto name = user.trimmed();
    if (playing())
        return;
    if (!shape.match(name).hasMatch()) {
        set({{"error", tr("Ce n’est pas un nom de joueur Lichess.")}});
        return;
    }
    cancel();
    connectAccount();
    wait();
    post("/api/challenge/" + name,
         {{"clock.limit", QString::number(minutes * 60)}, {"clock.increment", QString::number(increment)},
          {"rated", rated ? "true" : "false"}, {"color", colour}},
         [this](int status, const QJsonObject &body) {
             if (status / 100 != 2)
                 refuse(status, body);
             else if (state_["phase"] == "waiting")
                 pendingChallenge_ = body["id"].toString(body["challenge"]["id"].toString());
         });
}

// ---- Par correspondance ----

void LichessPlay::loadSlow() {
    if (token_.isEmpty())
        return;
    auto r = request(base_ + "/api/account/playing?nb=50", token_);
    r.setTransferTimeout(15000);
    auto *reply = network_->get(r);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (statusOf(reply) / 100 != 2)
            return;
        static const QRegularExpression shape("^[A-Za-z0-9]{8,12}$");
        QVariantList slow;
        for (const auto &value : QJsonDocument::fromJson(reply->readAll())["nowPlaying"].toArray()) {
            const auto game = value.toObject();
            if (game["speed"] != "correspondence" || game["variant"]["key"].toString("standard") != "standard" ||
                !shape.match(game["gameId"].toString()).hasMatch())
                continue;
            const auto fen = game["fen"].toString();
            slow << QVariantMap{{"id", game["gameId"].toString()},
                                {"name", game["opponent"]["username"].toString().left(40)},
                                {"rating", game["opponent"]["rating"].toInt()},
                                {"myTurn", game["isMyTurn"].toBool()},
                                {"white", game["color"] == "white"},
                                {"fen", fen.left(100)},
                                {"lastMove", game["lastMove"].toString().left(5)},
                                {"hours", game.contains("secondsLeft") ? int(game["secondsLeft"].toInteger() / 3600) : -1}};
        }
        std::ranges::stable_sort(slow, [](const QVariant &a, const QVariant &b) {
            const auto x = a.toMap(), y = b.toMap();
            return std::pair(!x["myTurn"].toBool(), x["hours"].toInt()) < std::pair(!y["myTurn"].toBool(), y["hours"].toInt());
        });
        set({{"slow", slow}});
    });
}

void LichessPlay::openSlow(const QString &id) {
    if (playing())
        return;
    for (const auto &value : state_.value("slow").toList())
        if (const auto game = value.toMap(); game["id"] == id) {
            colour_ = game["white"].toBool() ? "white" : "black";
            slow_ = true;
            follow(id);
            return;
        }
}

void LichessPlay::seekSlow(int days, bool rated) {
    if (playing())
        return;
    connectAccount();
    // La recherche reste affichée sur Lichess : on n'attend pas devant l'écran.
    post("/api/board/seek", {{"days", QString::number(days)}, {"rated", rated ? "true" : "false"}}, [this](int status, const QJsonObject &body) {
        if (status / 100 != 2)
            refuse(status, body);
        else
            set({{"error", QString()}, {"notice", tr("Recherche publiée sur Lichess : la partie apparaîtra dans la liste.")}});
    });
}

void LichessPlay::challengeSlow(const QString &user, int days, bool rated, const QString &colour) {
    static const QRegularExpression shape("^[A-Za-z0-9_-]{2,30}$");
    const auto name = user.trimmed();
    if (playing())
        return;
    if (!shape.match(name).hasMatch()) {
        set({{"error", tr("Ce n’est pas un nom de joueur Lichess.")}});
        return;
    }
    connectAccount();
    post("/api/challenge/" + name, {{"days", QString::number(days)}, {"rated", rated ? "true" : "false"}, {"color", colour}},
         [this](int status, const QJsonObject &body) {
             if (status / 100 != 2)
                 refuse(status, body);
             else
                 set({{"error", QString()}, {"notice", tr("Défi envoyé : la partie apparaîtra dans la liste.")}});
         });
}

void LichessPlay::playComputer(int level, int minutes, int increment, const QString &colour) {
    if (playing())
        return;
    cancel();
    wait();
    minutes = std::clamp(minutes, 0, 180), increment = std::clamp(increment, 0, 180);
    post("/api/challenge/ai",
         {{"level", QString::number(std::clamp(level, 1, 8))}, {"clock.limit", QString::number(minutes * 60)},
          {"clock.increment", QString::number(increment)}, {"color", colour}},
         [this](int status, const QJsonObject &body) {
             if (status / 100 != 2)
                 return refuse(status, body);
             colour_ = body["player"].toString();
             slow_ = false;
             follow(body["id"].toString());
         });
}

void LichessPlay::answer(const QString &id, bool accept) {
    auto waiting = state_["challenges"].toList();
    waiting.removeIf([&](const QVariant &one) { return one.toMap()["id"] == id; });
    set({{"challenges", waiting}});
    post("/api/challenge/" + id + (accept ? "/accept" : "/decline"), {});
}

void LichessPlay::cancel() {
    drop(seek_);
    if (!pendingChallenge_.isEmpty())
        post("/api/challenge/" + std::exchange(pendingChallenge_, {}) + "/cancel", {}, [](int, const QJsonObject &) {});
    if (state_["phase"] == "waiting")
        set({{"phase", "idle"}});
}

// ---- La partie ----

void LichessPlay::follow(const QString &id) {
    static const QRegularExpression shape("^[A-Za-z0-9]{8,12}$");
    if (!shape.match(id).hasMatch() || (stream_ && id == gameId_))
        return;
    drop(seek_);
    drop(stream_);
    pendingChallenge_.clear();
    if (id != gameId_)
        retries_ = 0;
    gameId_ = id;
    stream_ = open("/api/board/game/stream/" + id, [this](const QJsonObject &line) { gameLine(line); },
                   [this, id](int status) {
                       stream_.clear();
                       if (status / 100 == 4) {
                           set({{"phase", "idle"}});
                           refuse(status, {});
                       } else if (id == gameId_ && state_["phase"] != "over") {
                           // Coupure : la partie continue sans nous, on revient au plus vite.
                           set({{"error", tr("Liaison perdue avec Lichess, nouvel essai…")}});
                           QTimer::singleShot(std::min(500 << std::min(retries_++, 5), 10000), this, [this, id] {
                               if (id == gameId_ && !stream_)
                                   follow(id);
                           });
                       }
                   });
}

void LichessPlay::gameLine(const QJsonObject &line) {
    const auto type = line["type"].toString();
    if (type == "gameFull") {
        const auto start = line["initialFen"].toString("startpos");
        game_ = Game(start == "startpos" ? std::string(chess::constants::STARTPOS) : start.toStdString());
        node_ = 0;
        retries_ = 0;
        const auto white = player(line["white"].toObject()), black = player(line["black"].toObject());
        const auto me = state_["user"].toString();
        const bool mine = colour_.isEmpty() ? white["name"].toString().compare(me, Qt::CaseInsensitive) == 0
                                            : colour_ == "white";
        for (const auto &[side, who] : {std::pair("White", &white), std::pair("Black", &black)}) {
            game_.tags[side] = (*who)["name"].toString().toStdString();
            if (const int rating = (*who)["rating"].toInt())
                game_.tags[std::string(side) + "Elo"] = std::to_string(rating);
        }
        const auto clock = line["clock"].toObject();
        const auto control = QString("%1+%2").arg(clock["initial"].toInteger() / 1000).arg(clock["increment"].toInteger() / 1000);
        game_.tags["Event"] = line["rated"].toBool() ? "Rated game" : "Casual game";
        game_.tags["Site"] = "https://lichess.org/" + gameId_.toStdString();
        game_.tags["Date"] = QDateTime::fromMSecsSinceEpoch(line["createdAt"].toInteger()).toUTC().toString("yyyy.MM.dd").toStdString();
        game_.tags["TimeControl"] = control.toStdString();
        const bool resumed = playing();
        state_.insert({{"phase", "playing"}, {"id", gameId_}, {"white", white}, {"black", black}, {"myWhite", mine}, {"slow", slow_},
                       {"rated", line["rated"].toBool()}, {"error", QString()}, {"status", QString()}, {"winner", QString()},
                       {"gone", -1}, {"sent", QString()}, {"lastMove", QString()}, {"moves", QStringList()}});
        if (!resumed)
            emit started();
        readState(line["state"].toObject());
    } else if (type == "gameState")
        readState(line);
    else if (type == "opponentGone")
        // Secondes avant de pouvoir réclamer le gain ; -1 : il est là.
        set({{"gone", line["gone"].toBool() ? line["claimWinInSeconds"].toInt() : -1}});
}

void LichessPlay::readState(const QJsonObject &from) {
    const auto moves = from["moves"].toString().split(' ', Qt::SkipEmptyParts);
    auto line = game_.mainline();
    // Une reprise accordée raccourcit la partie.
    while (int(line.size()) - 1 > moves.size()) {
        game_.removeVariation(line.back());
        line = game_.mainline();
    }
    node_ = line.back();
    QString san;
    try {
        for (qsizetype i = qsizetype(line.size()) - 1; i < moves.size(); ++i) {
            node_ = game_.play(node_, moves[i].toStdString());
            san = QString::fromStdString(game_.nodes[size_t(node_)].san);
        }
    } catch (const std::exception &) {
        set({{"error", tr("Lichess a envoyé un coup illisible.")}});
        return;
    }
    whiteMs_ = from["wtime"].toInteger();
    blackMs_ = from["btime"].toInteger();
    since_.start();
    const auto status = from["status"].toString();
    const bool running = status == "started" || status == "created";
    // La pendule de chacun part à son premier coup.
    ticking_ = running && moves.size() >= 2 && whiteMs_ >= 0;
    const bool mine = state_["myWhite"].toBool();
    const bool whiteToMove = game_.boardOf(node_).sideToMove() == chess::Color::WHITE;
    QStringList written;
    for (const int n : game_.mainline())
        if (n)
            written << QString::fromStdString(game_.nodes[size_t(n)].san);
    const auto winner = from["winner"].toString();
    if (!running)
        game_.tags["Result"] = winner == "white" ? "1-0" : winner == "black" ? "0-1" : status == "aborted" ? "*" : "1/2-1/2";
    set({{"phase", running ? "playing" : "over"},
         {"fen", QString::fromStdString(game_.nodes[size_t(node_)].fen)},
         {"lastMove", QString::fromStdString(game_.nodes[size_t(node_)].uci)},
         {"moves", written},
         {"myTurn", running && whiteToMove == mine},
         {"sent", QString()},
         {"status", status},
         {"winner", winner},
         {"drawOffer", from[mine ? "bdraw" : "wdraw"].toBool()},
         {"drawAsked", from[mine ? "wdraw" : "bdraw"].toBool()}});
    if (!san.isEmpty())
        emit moved(san);
    if (!running)
        emit finished();
}

void LichessPlay::move(const QString &uci) {
    if (!playing() || !state_["myTurn"].toBool() || !state_["sent"].toString().isEmpty())
        return;
    const auto &board = game_.boardOf(node_);
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    if (std::ranges::none_of(legal, [&](const auto &m) { return chess::uci::moveToUci(m) == uci.toStdString(); }))
        return;
    set({{"sent", uci}});
    post("/api/board/game/" + gameId_ + "/move/" + uci, {});
}

void LichessPlay::resign() {
    if (playing())
        post("/api/board/game/" + gameId_ + (state_["moves"].toStringList().size() < 2 ? "/abort" : "/resign"), {});
}

void LichessPlay::draw(bool accept) {
    if (playing())
        post("/api/board/game/" + gameId_ + (accept ? "/draw/yes" : "/draw/no"), {});
}

void LichessPlay::claimVictory() {
    if (playing())
        post("/api/board/game/" + gameId_ + "/claim-victory", {});
}

void LichessPlay::leave() {
    cancel();
    drop(events_);
    // Une partie en cours reste ouverte : on ne la quitte qu'en l'abandonnant.
    // Celle qui se joue par correspondance nous attendra.
    if (playing() && !slow_)
        return;
    drop(stream_);
    gameId_.clear();
    set({{"phase", "idle"}, {"error", QString()}, {"notice", QString()}, {"challenges", QVariantList()}});
}

QStringList LichessPlay::targets(const QString &from) const {
    QStringList found;
    if (!playing() || !state_["myTurn"].toBool())
        return found;
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, game_.boardOf(node_));
    for (const auto &m : legal)
        if (const auto uci = QString::fromStdString(chess::uci::moveToUci(m)); uci.startsWith(from) && !found.contains(uci.mid(2, 2)))
            found << uci.mid(2, 2);
    return found;
}

qint64 LichessPlay::clockMs(bool white) const {
    const auto left = white ? whiteMs_ : blackMs_;
    const bool whiteToMove = game_.boardOf(node_).sideToMove() == chess::Color::WHITE;
    return std::max<qint64>(0, ticking_ && white == whiteToMove ? left - since_.elapsed() : left);
}
} // namespace t64

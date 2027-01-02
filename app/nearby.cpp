// SPDX-License-Identifier: AGPL-3.0-or-later
// L'échiquier partagé sur le réseau local : une adresse et son code QR, que l'autre ouvre dans
// le navigateur de son téléphone. Il regarde, propose un coup à l'entraîneur, ou joue la partie
// contre celui qui invite. Ni compte ni serveur : rien ne quitte la maison ou le club.
#include "controller.h"
#include "move_notation.h"
#include "require.h"
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrlQuery>

using t64::require;

namespace {
constexpr int maxGuests = 40, maxSockets = 80;

// L'adresse de cet appareil sur le réseau de la maison ; vide s'il n'est relié à rien.
QString homeAddress() {
    QString other;
    for (const auto &interface : QNetworkInterface::allInterfaces()) {
        const auto flags = interface.flags();
        if (!(flags & QNetworkInterface::IsUp) || !(flags & QNetworkInterface::IsRunning) ||
            (flags & QNetworkInterface::IsLoopBack) || (flags & QNetworkInterface::IsPointToPoint))
            continue;
        for (const auto &entry : interface.addressEntries()) {
            const auto ip = entry.ip();
            if (ip.protocol() != QAbstractSocket::IPv4Protocol || ip.isLinkLocal())
                continue;
            if (ip.isInSubnet(QHostAddress("192.168.0.0"), 16))
                return ip.toString();
            // Les réseaux de conteneurs vivent souvent en 172 : en dernier recours seulement.
            if (ip.isInSubnet(QHostAddress("10.0.0.0"), 8) || other.isEmpty())
                other = ip.toString();
        }
    }
    return other;
}

QString freshToken() {
    static const QString letters = "abcdefghjkmnpqrstuvwxyz23456789";
    QString token;
    for (int i = 0; i < 12; ++i)
        token += letters[int(QRandomGenerator::system()->bounded(letters.size()))];
    return token;
}
} // namespace

QVariantMap Controller::nearby() const {
    if (!nearbyServer_)
        return {{"on", false}};
    QVariantList guests;
    for (auto it = nearbyGuests_.begin(); it != nearbyGuests_.end(); ++it)
        guests << QVariantMap{{"name", it->name}, {"move", it->move}, {"seat", it.key() == nearbySeat_}};
    std::sort(guests.begin(), guests.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["name"].toString().localeAwareCompare(b.toMap()["name"].toString()) < 0;
    });
    return {{"on", true}, {"url", nearbyUrl_}, {"image", nearbyImage_}, {"mode", nearbyMode_}, {"guests", guests},
            {"race", raceStandings()}, {"votes", votes()}, {"voting", voting()},
            {"left", voting() ? std::max<qint64>(0, voteEnds_ - QDateTime::currentMSecsSinceEpoch()) / 1000 : 0}};
}

void Controller::openNearby(const QString &mode) {
    if (!QStringList{"watch", "ask", "play", "duel", "vote"}.contains(mode))
        return;
    if (!nearbyServer_) {
        const auto address = homeAddress();
        auto *server = new QTcpServer(this);
        if (address.isEmpty() || (!server->listen(QHostAddress::AnyIPv4, 6465) && !server->listen(QHostAddress::AnyIPv4))) {
            delete server;
            emit message(address.isEmpty() ? tr("Cet appareil n’est relié à aucun réseau local.")
                                           : tr("Impossible d’ouvrir l’échiquier au réseau local."), true);
            return;
        }
        nearbyServer_ = server;
        nearbyToken_ = freshToken();
        nearbyUrl_ = QString("http://%1:%2/%3/").arg(address).arg(server->serverPort()).arg(nearbyToken_);
        nearbyImage_ = qrImage(nearbyUrl_);
        connect(server, &QTcpServer::newConnection, this, [this, server] {
            while (auto *socket = server->nextPendingConnection()) {
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                if (server->findChildren<QTcpSocket *>().size() > maxSockets) {
                    socket->abort();
                    continue;
                }
                connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answerNearby(socket); });
                // Une connexion qui ne demande rien ne garde pas sa place.
                QTimer::singleShot(10000, socket, [socket] { socket->abort(); });
            }
        });
        // Un visiteur parti depuis une minute libère sa place, sauf au milieu d'une partie.
        auto *rounds = new QTimer(server);
        connect(rounds, &QTimer::timeout, this, [this] {
            const auto now = QDateTime::currentMSecsSinceEpoch();
            const auto gone = nearbyGuests_.removeIf([&](const auto &each) {
                return now - each.value().seen > 60000 && !(nearbyPlaying_ && each.key() == nearbySeat_);
            });
            if (!gone)
                return;
            if (!nearbyGuests_.contains(nearbySeat_))
                nearbySeat_.clear();
            emit nearbyChanged();
        });
        rounds->start(15000);
    }
    nearbyMode_ = mode;
    nearbySeat_.clear();
    nearbyPlaying_ = false;
    race_ = {};
    for (auto &guest : nearbyGuests_) {
        guest.move.clear();
        guest.uci.clear();
    }
    emit nearbyChanged();
}

void Controller::closeNearby() {
    if (!nearbyServer_)
        return;
    nearbyServer_->close();
    nearbyServer_->deleteLater();
    nearbyServer_ = nullptr;
    nearbyGuests_.clear();
    nearbySeat_.clear();
    nearbyPlaying_ = false;
    race_ = {};
    emit nearbyChanged();
}

void Controller::startNearbyGame(int minutes, int increment, bool hostWhite) {
    if (nearbySeat_.isEmpty() || trainingActive())
        return;
    newGame();
    game_.tags[hostWhite ? "Black" : "White"] = nearbyGuests_[nearbySeat_].name.toStdString();
    startLocalGame(minutes, increment, 0, hostWhite);
    nearbyPlaying_ = localGame_;
    nearbyHostWhite_ = hostWhite;
}

// Dans une partie à distance, l'hôte ne joue pas les coups de l'autre.
bool Controller::nearbyWaits() const {
    return nearbyPlaying_ && localGame_ && nearbyServer_ &&
           (game_.boardAt(node_).sideToMove() == chess::Color::WHITE) != humanWhite_;
}

// ---- Le club joue par vote, contre le moteur ou contre celui qui tient l'écran ----

bool Controller::voting() const {
    return nearbyServer_ && nearbyMode_ == "vote" && (playing_ || (localGame_ && nearbyPlaying_)) &&
           (game_.boardAt(node_).sideToMove() == chess::Color::WHITE) == clubWhite_;
}
void Controller::startVote(bool clubWhite, bool engine, int seconds) {
    try {
        require(nearbyServer_ && nearbyMode_ == "vote" && !nearbyGuests_.isEmpty(), "Attendez qu’un joueur soit connecté.");
        require(!trainingActive() && !playing_ && !localGame_, "Terminez d’abord la partie en cours.");
        newGame();
        game_.tags["Event"] = tr("Partie par vote").toStdString();
        game_.tags[clubWhite ? "White" : "Black"] = tr("Le club").toStdString();
        game_.tags[clubWhite ? "Black" : "White"] = (engine ? tr("Moteur") : tr("Vous")).toStdString();
        clubWhite_ = clubWhite;
        voteSeconds_ = std::clamp(seconds, 10, 600);
        if (engine)
            playComputer(clubWhite);
        else { // sans pendule : le temps du vote suffit
            stopPlaying();
            beginPlay();
            localGame_ = nearbyPlaying_ = true;
            humanWhite_ = !clubWhite;
            flipped_ = clubWhite;
        }
        nearbyNode_.clear();
        if (!voteTimer_) {
            voteTimer_ = new QTimer(this);
            connect(voteTimer_, &QTimer::timeout, this, [this] {
                if (!nearbyServer_ || nearbyMode_ != "vote" || !(playing_ || localGame_))
                    return voteTimer_->stop();
                if (voting() && QDateTime::currentMSecsSinceEpoch() >= voteEnds_)
                    closeVote();
                else
                    emit nearbyChanged();
            });
        }
        voteTimer_->start(1000);
        refresh(true);
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::openVote() { voteEnds_ = QDateTime::currentMSecsSinceEpoch() + voteSeconds_ * 1000LL; }

// Les coups proposés, du plus demandé au moins demandé.
QVariantList Controller::votes() const {
    if (!voting())
        return {};
    QMap<QString, std::pair<QString, int>> count;
    for (const auto &guest : nearbyGuests_)
        if (!guest.uci.isEmpty()) {
            auto &one = count[guest.uci];
            one.first = guest.move;
            ++one.second;
        }
    QVariantList rows;
    for (auto it = count.cbegin(); it != count.cend(); ++it)
        rows << QVariantMap{{"uci", it.key()}, {"move", it->first}, {"count", it->second}};
    std::ranges::stable_sort(rows, [](const QVariant &a, const QVariant &b) { return a.toMap()["count"].toInt() > b.toMap()["count"].toInt(); });
    return rows;
}
void Controller::closeVote() {
    const auto rows = votes();
    if (rows.isEmpty()) // personne n'a répondu : on laisse encore un tour de pendule
        return openVote();
    const int most = rows.first().toMap()["count"].toInt();
    const auto ties = std::ranges::count_if(rows, [&](const QVariant &row) { return row.toMap()["count"].toInt() == most; });
    const auto chosen = rows[QRandomGenerator::global()->bounded(int(ties))].toMap(); // à égalité, le sort décide
    nearbyAnswering_ = true;
    move(chosen["uci"].toString());
    nearbyAnswering_ = false;
    emit message(tr("Le club a choisi %1 : %2 voix sur %3.").arg(chosen["move"].toString()).arg(most).arg(nearbyGuests_.size()));
}

// Le duel de puzzles : chacun sur son écran, la même suite et le même temps. L'invité n'envoie
// que des coups ; la solution ne quitte pas cet appareil.
void Controller::startNearbyDuel(int seconds) {
    try {
        require(nearbyServer_ && nearbyMode_ == "duel" && !nearbyGuests_.isEmpty(), "Attendez qu’un joueur soit connecté.");
        race_ = {};
        QVariantList ids;
        for (int k = 0; k < 60; ++k) {
            const auto puzzle = db_->nextPuzzle(std::min(2900, 600 + 60 * k), 60, {}, "lichess");
            if (puzzle.isEmpty() || ids.contains(puzzle["id"]))
                continue;
            ids << puzzle["id"];
            race_.puzzles.push_back({puzzle["fen"].toString(), puzzle["solution"].toString().split(' ', Qt::SkipEmptyParts)});
        }
        require(!ids.isEmpty(), "Le duel demande la base de puzzles Lichess : importez-la d’abord.");
        launchRush(std::clamp(seconds, 60, 900), ids);
        if (!rushActive()) {
            race_ = {};
            return;
        }
        race_.deadline = rush_.value("deadline").toLongLong();
        for (auto it = nearbyGuests_.cbegin(); it != nearbyGuests_.cend(); ++it)
            race_.runners[it.key()].fen = race_.puzzles.front().fen;
        QTimer::singleShot(race_.deadline - QDateTime::currentMSecsSinceEpoch() + 500, this, [this, ends = race_.deadline] {
            if (race_.deadline != ends)
                return;
            const auto table = raceStandings();
            const auto first = table.value(0).toMap(), second = table.value(1).toMap();
            emit nearbyChanged();
            emit message(first["score"] == second["score"] ? tr("Duel terminé : égalité, %1 partout.").arg(first["score"].toInt())
                                                           : tr("Duel terminé : %1 gagne, %2 à %3.")
                                                                 .arg(first["name"].toString()).arg(first["score"].toInt()).arg(second["score"].toInt()));
        });
        emit nearbyChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}
QVariantList Controller::raceStandings() const {
    if (race_.puzzles.empty())
        return {};
    QVariantList rows{QVariantMap{{"name", tr("Vous")}, {"score", rush_.value("score").toInt()}, {"errors", rush_.value("errors").toInt()}}};
    for (auto it = race_.runners.cbegin(); it != race_.runners.cend(); ++it)
        rows << QVariantMap{{"name", nearbyGuests_.value(it.key()).name}, {"score", it->score}, {"errors", it->errors}};
    std::ranges::stable_sort(rows, [](const QVariant &a, const QVariant &b) { return a.toMap()["score"].toInt() > b.toMap()["score"].toInt(); });
    return rows;
}
void Controller::raceMove(const QString &id, const QString &uci) {
    const auto found = race_.runners.find(id);
    if (found == race_.runners.end() || found->errors >= 3 || QDateTime::currentMSecsSinceEpoch() >= race_.deadline)
        return;
    auto &runner = *found;
    const auto &line = race_.puzzles[runner.puzzle].solution;
    auto board = t64::checkedBoard(runner.fen.toStdString());
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    const auto played = std::ranges::find_if(legal, [&](const chess::Move &m) { return QString::fromStdString(chess::uci::moveToUci(m)) == uci; });
    if (played == legal.end())
        return;
    bool solved = uci == line.value(runner.step);
    board.makeMove(*played);
    if (!solved) // un autre mat vaut la solution
        solved = board.isGameOver().first == chess::GameResultReason::CHECKMATE;
    if (!solved)
        ++runner.errors;
    else if (runner.step + 2 < line.size() && uci == line[runner.step]) {
        board.makeMove(chess::uci::uciToMove(board, line[runner.step + 1].toStdString()));
        runner.last = line[runner.step + 1];
        runner.step += 2;
        runner.fen = QString::fromStdString(board.getFen());
        return;
    } else
        ++runner.score;
    runner.puzzle = std::min(runner.puzzle + 1, race_.puzzles.size() - 1);
    runner.step = 0;
    runner.last.clear();
    runner.fen = race_.puzzles[runner.puzzle].fen;
    emit nearbyChanged();
}

QJsonObject Controller::raceState(const QString &guest) const {
    const auto runner = race_.runners.value(guest);
    const auto left = std::max<qint64>(0, race_.deadline - QDateTime::currentMSecsSinceEpoch());
    const auto fen = runner.fen.isEmpty() ? QString::fromStdString(chess::constants::STARTPOS) : runner.fen;
    const bool white = fen.section(' ', 1, 1) == "w";
    QJsonArray table, legal;
    for (const auto &row : raceStandings())
        table << QJsonObject::fromVariantMap(row.toMap());
    if (left > 0 && runner.errors < 3 && !runner.fen.isEmpty()) {
        const auto board = t64::checkedBoard(fen.toStdString());
        chess::Movelist moves;
        chess::movegen::legalmoves(moves, board);
        for (const auto &each : moves)
            legal << QString::fromStdString(chess::uci::moveToUci(each));
    }
    QJsonObject out{{"fen", fen}, {"last", runner.last}, {"mode", "duel"}, {"seat", "none"}, {"game", false}, {"result", "*"},
                    {"white", ""}, {"black", ""}, {"whiteTurn", white},
                    {"flipped", !white}, {"race", table}, {"left", int((left + 999) / 1000)}, {"errors", runner.errors},
                    {"light", preferences()["boardLight"].toString()}, {"dark", preferences()["boardDark"].toString()}, {"move", ""}};
    if (!legal.isEmpty())
        out["legal"] = legal;
    return out;
}

QJsonObject Controller::nearbyState(const QString &guest) const {
    if (nearbyMode_ == "duel")
        return raceState(guest);
    const auto board = game_.boardAt(node_);
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    const bool game = nearbyPlaying_ && localGame_, seated = !guest.isEmpty() && guest == nearbySeat_;
    const bool clocks = game && (whiteMs_ > 0 || blackMs_ > 0);
    QJsonObject out{{"fen", fen},
                    {"last", QString::fromStdString(game_.nodes[size_t(node_)].uci)},
                    {"mode", nearbyMode_},
                    {"seat", seated ? "mine" : nearbySeat_.isEmpty() ? "free" : "taken"},
                    {"game", game},
                    {"result", QString::fromStdString(game_.tags.count("Result") ? game_.tags.at("Result") : "*")},
                    {"white", state_.value("whiteName").toString()},
                    {"black", state_.value("blackName").toString()},
                    {"whiteClock", clocks ? state_.value("whiteClock").toString() : QString()},
                    {"blackClock", clocks ? state_.value("blackClock").toString() : QString()},
                    {"whiteTurn", board.sideToMove() == chess::Color::WHITE},
                    {"flipped", nearbyMode_ == "play" ? nearbyHostWhite_ : flipped_},
                    {"light", preferences()["boardLight"].toString()},
                    {"dark", preferences()["boardDark"].toString()},
                    {"move", nearbyGuests_.value(guest).move}};
    if (voting())
        out["left"] = int(std::max<qint64>(0, voteEnds_ - QDateTime::currentMSecsSinceEpoch()) / 1000);
    const bool may = nearbyMode_ == "ask" || voting() ? nearbyGuests_.contains(guest) : seated && nearbyWaits();
    if (may) {
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        QJsonArray moves;
        for (const auto &each : legal)
            moves << QString::fromStdString(chess::uci::moveToUci(each, game_.chess960));
        out["legal"] = moves;
    }
    return out;
}

void Controller::answerNearby(QTcpSocket *socket) {
    const auto request = socket->peek(4096);
    if (!request.contains("\r\n\r\n")) {
        if (request.size() >= 4096)
            socket->abort();
        return;
    }
    socket->readAll();
    const auto target = QUrl::fromEncoded(request.left(request.indexOf('\r')).split(' ').value(1), QUrl::StrictMode);
    const bool post = request.startsWith("POST ");
    QByteArray body, type = "text/html; charset=utf-8", status = "200 OK";
    const auto root = "/" + nearbyToken_ + "/";
    const auto path = target.path();
    // Sans le code de l'adresse, rien ne répond : ni l'échiquier, ni même son existence.
    if (!nearbyServer_ || !path.startsWith(root) || !(post || request.startsWith("GET "))) {
        status = "404 Not Found";
    } else if (const auto page = path.mid(root.size()); page.isEmpty()) {
        QFile file(":/assets/content/nearby.html");
        if (file.open(QIODevice::ReadOnly))
            body = file.readAll();
    } else if (page.startsWith("piece/")) {
        type = "image/svg+xml";
        body = pieceImage(page.mid(6));
        if (body.isEmpty())
            status = "404 Not Found";
    } else if (page == "state" || (post && (page == "move" || page == "join" || page == "resign"))) {
        const QUrlQuery query(target);
        const auto id = query.queryItemValue("id");
        static const QRegularExpression valid("^[a-z0-9]{8,32}$");
        const auto name = query.queryItemValue("name", QUrl::FullyDecoded).simplified().left(30);
        if (valid.match(id).hasMatch() && (nearbyGuests_.contains(id) || (!name.isEmpty() && nearbyGuests_.size() < maxGuests))) {
            auto &guest = nearbyGuests_[id];
            const bool fresh = guest.name.isEmpty() || (!name.isEmpty() && guest.name != name);
            if (fresh)
                guest.name = name;
            guest.seen = QDateTime::currentMSecsSinceEpoch();
            if (page == "join" && nearbyMode_ == "play" && nearbySeat_.isEmpty()) {
                nearbySeat_ = id;
                emit message(tr("%1 est prêt à jouer.").arg(guest.name));
                emit nearbyChanged();
            } else if (page == "resign" && id == nearbySeat_) {
                nearbyResign();
            } else if (page == "move" && nearbyMode_ == "duel") {
                raceMove(id, query.queryItemValue("uci"));
            } else if (page == "move") {
                nearbyMove(id, query.queryItemValue("uci"));
            } else if (fresh)
                emit nearbyChanged();
        }
        type = "application/json";
        body = QJsonDocument(nearbyState(id)).toJson(QJsonDocument::Compact);
    } else
        status = "404 Not Found";
    socket->write("HTTP/1.1 " + status + "\r\nContent-Type: " + type +
                  "\r\nCache-Control: " + (type.startsWith("image") ? "max-age=3600" : "no-store") +
                  "\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\nContent-Length: " +
                  QByteArray::number(body.size()) + "\r\n\r\n" + body);
    socket->disconnectFromHost();
}

void Controller::nearbyMove(const QString &id, const QString &uci) {
    const auto board = game_.boardAt(node_);
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    const auto found = std::find_if(legal.begin(), legal.end(), [&](const chess::Move &each) {
        return QString::fromStdString(chess::uci::moveToUci(each, game_.chess960)) == uci;
    });
    if (found == legal.end())
        return;
    if (nearbyMode_ == "ask" || voting()) {
        nearbyGuests_[id].uci = uci;
        nearbyGuests_[id].move = t64::displaySan(chess::uci::moveToSan(board, *found), frenchNotation());
        emit nearbyChanged();
        if (voting() && std::ranges::none_of(nearbyGuests_, [](const auto &guest) { return guest.uci.isEmpty(); }))
            closeVote();
    } else if (id == nearbySeat_ && nearbyWaits()) {
        nearbyAnswering_ = true;
        move(uci);
        nearbyAnswering_ = false;
    }
}

void Controller::nearbyResign() {
    if (!nearbyPlaying_ || !localGame_)
        return;
    remember();
    stopPlaying();
    game_.tags["Result"] = humanWhite_ ? "1-0" : "0-1";
    clockResult_ = tr("Abandon");
    endedGame(false);
    refresh(true);
}

// Une nouvelle position : les réponses de la précédente ne valent plus rien.
void Controller::forgetNearbyAnswers() {
    if (!nearbyServer_ || (nearbyMode_ != "ask" && nearbyMode_ != "vote") || nearbyNode_ == game_.nodes[size_t(node_)].fen)
        return;
    nearbyNode_ = game_.nodes[size_t(node_)].fen;
    for (auto &guest : nearbyGuests_) {
        guest.move.clear();
        guest.uci.clear();
    }
    if (voting())
        openVote();
    emit nearbyChanged();
}

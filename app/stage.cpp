// SPDX-License-Identifier: AGPL-3.0-or-later
// Montrer ses parties : la simultanée, l'incrustation pour OBS et le site d'un tournoi.
#include "controller.h"
#include "accuracy.h"
#include "simul.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

using namespace t64;

QObject *Controller::simul() {
    if (!simul_) {
        simul_ = new Simul(this);
        connect(simul_, &Simul::failed, this, [this](const QString &reason) { emit message(reason, true); });
    }
    return simul_;
}

QString Controller::startSimul(const QStringList &names, int colour, bool engine, int elo) {
    simul();
    const auto path = engine ? settings_.value("enginePath").toString() : QString();
    if (engine && !QFileInfo(path).isExecutable())
        return tr("Il faut un moteur : installez-en un depuis Moteur → Télécharger un moteur.");
    QStringList players;
    for (const auto &name : names)
        if (const auto clean = name.simplified().left(80); !clean.isEmpty())
            players << clean;
    if (players.isEmpty() || players.size() > 40)
        return tr("Une simultanée compte de 1 à 40 tables.");
    const auto all = profiles();
    const auto me = all.isEmpty() ? QString() : all.first().toMap()["name"].toString();
    simul_->start(me.isEmpty() ? tr("Simultanéiste") : me, players, colour, path, elo);
    return {};
}

void Controller::saveSimul() {
    if (!simul_)
        return;
    try {
        const auto games = simul_->games();
        for (const auto &game : games)
            db_->save(game, 0, tr("Simultanée du %1").arg(QLocale().toString(QDate::currentDate(), QLocale::ShortFormat)));
        refreshLibrary();
        emit message(counted(tr("%1 partie(s) enregistrée(s) dans la bibliothèque.").arg(games.size())));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// L'incrustation : une page sur la boucle locale, que seul cet ordinateur peut ouvrir. OBS la
// charge comme « source navigateur » ; elle suit l'échiquier affiché.
QString Controller::overlayUrl() const {
    return overlay_ ? QString("http://127.0.0.1:%1/").arg(overlay_->serverPort()) : QString();
}

void Controller::setOverlay(bool on) {
    if (on == bool(overlay_))
        return;
    if (!on) {
        overlay_->close();
        overlay_->deleteLater();
        overlay_ = nullptr;
        emit overlayChanged();
        return;
    }
    auto *server = new QTcpServer(this);
    // Toujours le même port quand il est libre : l'adresse donnée à OBS reste bonne.
    if (!server->listen(QHostAddress::LocalHost, 6464) && !server->listen(QHostAddress::LocalHost)) {
        delete server;
        emit message(tr("Impossible d’ouvrir la page d’incrustation sur cet ordinateur."), true);
        return;
    }
    overlay_ = server;
    connect(server, &QTcpServer::newConnection, this, [this, server] {
        while (auto *socket = server->nextPendingConnection()) {
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { answerOverlay(socket); });
            // Une demande tient en quelques millisecondes ; qui se tait ne garde pas sa place.
            QTimer::singleShot(10000, socket, [socket] { socket->abort(); });
        }
    });
    emit overlayChanged();
}

// Le nom vient du réseau : il doit être l'une des douze pièces, sinon rien.
QByteArray Controller::pieceImage(const QString &name) const {
    static const QRegularExpression piece("^[wb][KQRBNP]\\.svg$");
    if (!piece.match(name).hasMatch())
        return {};
    QFile file(":/assets/pieces/" + settings_.value("pieceStyle", "cburnett").toString() + "/" + name);
    if (!file.exists())
        file.setFileName(":/assets/pieces/cburnett/" + name);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

void Controller::answerOverlay(QTcpSocket *socket) {
    const auto request = socket->peek(8192);
    if (!request.contains("\r\n\r\n") && request.size() < 8192)
        return;
    socket->readAll();
    const auto path = QString::fromLatin1(request.left(request.indexOf('\r'))).section(' ', 1, 1).section('?', 0, 0);
    // Une page étrangère ne doit pas lire l'échiquier par un nom de domaine détourné.
    const auto headers = request.toLower();
    const bool local = headers.contains("\r\nhost: 127.0.0.1:") || headers.contains("\r\nhost: localhost:");
    QByteArray body, type = "text/html; charset=utf-8", status = "200 OK";
    if (!local || !request.startsWith("GET ")) {
        status = "403 Forbidden";
    } else if (path == "/state") {
        type = "application/json";
        const auto line = analysis_ && !engineLines_.isEmpty() ? engineLines_.first().toMap() : QVariantMap();
        const bool clocks = clockRunning_ || localGame_ || whiteMs_ > 0 || blackMs_ > 0;
        QJsonObject out{{"fen", state_.value("fen").toString()},
                        {"last", QString::fromStdString(game_.nodes[size_t(node_)].uci)},
                        {"white", state_.value("whiteName").toString()},
                        {"black", state_.value("blackName").toString()},
                        {"whiteClock", clocks ? state_.value("whiteClock").toString() : QString()},
                        {"blackClock", clocks ? state_.value("blackClock").toString() : QString()},
                        {"whiteTurn", state_.value("whiteTurn").toBool()},
                        {"flipped", flipped_},
                        {"light", preferences()["boardLight"].toString()},
                        {"dark", preferences()["boardDark"].toString()},
                        {"pieces", settings_.value("pieceStyle", "cburnett").toString()}};
        out["chances"] = line.isEmpty() ? QJsonValue() : QJsonValue(winPercent(line["score"].toDouble() * 100));
        body = QJsonDocument(out).toJson(QJsonDocument::Compact);
    } else if (path.startsWith("/piece/")) {
        type = "image/svg+xml";
        body = pieceImage(path.mid(7));
        if (body.isEmpty())
            status = "404 Not Found";
    } else if (path == "/") {
        QFile page(":/assets/content/overlay.html");
        if (page.open(QIODevice::ReadOnly))
            body = page.readAll();
    } else
        status = "404 Not Found";
    socket->write("HTTP/1.1 " + status + "\r\nContent-Type: " + type +
                  "\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) +
                  "\r\n\r\n" + body);
    socket->disconnectFromHost();
}

namespace {
void writeText(const QString &path, const QString &text) {
    QSaveFile file(path);
    const auto bytes = text.toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        throw std::runtime_error(file.errorString().toStdString());
}
QString points(double value) {
    const int whole = int(value);
    return (whole || value == whole ? QString::number(whole) : QString()) + (value > whole ? "½" : "");
}
} // namespace

// Le site d'un tournoi : une page d'accueil (classement, rondes), une page par partie saisie,
// et le PGN. Rien d'extérieur : on dépose le dossier tel quel chez son hébergeur.
void Controller::exportClubSite(int index, const QString &folderUrl) {
    try {
        const auto t = clubTournaments().value(index).toMap();
        if (t.isEmpty())
            throw std::runtime_error(tr("Tournoi introuvable.").toStdString());
        const QDir folder(localPath(folderUrl));
        if (!folder.exists())
            throw std::runtime_error(tr("Ce dossier n’existe pas.").toStdString());
        // Jamais par-dessus un autre site : le tournoi va dans son propre dossier.
        QString name = t["name"].toString().normalized(QString::NormalizationForm_D).toLower();
        name.remove(QRegularExpression("[\\x{0300}-\\x{036f}]")).replace(QRegularExpression("[^a-z0-9]+"), "-");
        name = name.trimmed().remove(QRegularExpression("^-|-$")).left(60);
        if (name.isEmpty())
            name = "tournoi";
        if (!folder.mkpath(name))
            throw std::runtime_error(tr("Impossible de créer le dossier du site.").toStdString());
        const QDir site(folder.filePath(name));

        const auto esc = [](const QVariant &text) { return text.toString().toHtmlEscaped(); };
        const auto players = t["players"].toList();
        const auto player = [&](int i) { return players.value(i).toMap(); };
        // Les parties enregistrées de ce tournoi, par « ronde.échiquier ».
        QHash<QString, Game> saved;
        for (const auto id : db_->eventGames(t["name"].toString())) {
            auto game = db_->load(id);
            const auto round = QString::fromStdString(game.tags["Round"]);
            if (game.nodes.size() > 1 && round.count('.') == 1)
                saved[round] = std::move(game);
        }
        const auto language = UiTranslator::resolve(settings_.value("language", "auto").toString());
        QString rounds, pgn;
        const auto pairings = t["pairings"].toList();
        int pages = 0;
        for (int r = int(pairings.size()) - 1; r >= 0; --r) {
            rounds += "<h2>" + tr("Ronde %1").arg(r + 1).toHtmlEscaped() + "</h2><table>";
            const auto games = pairings[r].toList();
            for (int b = 0; b < games.size(); ++b) {
                const auto g = games[b].toMap();
                const double result = g["result"].toDouble();
                const auto white = player(g["white"].toInt());
                if (g["black"].toInt() < 0) {
                    rounds += "<tr><td class=n>" + QString::number(b + 1) + "<td>" + esc(white["name"]) + "<td class=r>1<td>" +
                              tr("exempt").toHtmlEscaped() + "<td></tr>";
                    continue;
                }
                const auto black = player(g["black"].toInt());
                const QString score = result < 0 ? "–" : result == 1 ? "1-0" : result == 0 ? "0-1" : "½-½";
                QString link;
                const auto key = QString("%1.%2").arg(r + 1).arg(b + 1);
                if (const auto found = saved.constFind(key); found != saved.cend()) {
                    const auto page = QString("partie-%1-%2.html").arg(r + 1).arg(b + 1);
                    writeText(site.filePath(page), QString::fromStdString(studyPage(*found)));
                    link = "<a href=\"" + page + "\">" + tr("Voir la partie").toHtmlEscaped() + "</a>";
                    pgn += QString::fromStdString(found->pgn()) + "\n\n";
                    ++pages;
                }
                rounds += "<tr><td class=n>" + QString::number(b + 1) + "<td>" + esc(white["name"]) + "<td class=r>" + score +
                          "<td>" + esc(black["name"]) + "<td>" + link + "</tr>";
            }
            rounds += "</table>";
        }
        QString table = "<table><tr><th class=n>#<th>" + tr("Joueur").toHtmlEscaped() + "<th class=n>Elo<th class=n>" +
                        tr("Points").toHtmlEscaped() + "<th class=n>Buchholz<th class=n>" + tr("Perf.").toHtmlEscaped() + "</tr>";
        for (const auto &value : clubStandings(index)) {
            const auto row = value.toMap();
            const auto number = [](int n) { return n > 0 ? QString::number(n) : QString(); };
            table += "<tr><td class=n>" + row["rank"].toString() + "<td>" + esc(row["name"]) + "<td class=n>" +
                     number(row["rating"].toInt()) + "<td class=n><b>" + points(row["score"].toDouble()) + "</b><td class=n>" +
                     points(row["buchholz"].toDouble()) + "<td class=n>" + number(row["performance"].toInt()) + "</tr>";
        }
        table += "</table>";
        const auto title = esc(t["name"]);
        const auto date = QLocale(language).toString(QDate::fromString(t["date"].toString(), Qt::ISODate), QLocale::LongFormat);
        writeText(site.filePath("index.html"),
                  "<!doctype html><html lang=\"" + language + "\"><meta charset=\"utf-8\">"
                  "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\"><title>" + title + "</title><style>"
                  ":root{color-scheme:light dark;--line:#d5d9dd;--soft:#5b6670;--link:#1f5f8b}"
                  "@media(prefers-color-scheme:dark){:root{--line:#3a424a;--soft:#a3adb6;--link:#8bbfe6}}"
                  "body{font:16px/1.5 Georgia,'Times New Roman',serif;max-width:46rem;margin:0 auto;padding:2rem 16px}"
                  "h1{font-size:2rem;line-height:1.2;margin:0}h2{font-size:1.15rem;margin:2.2rem 0 .5rem}"
                  "p{color:var(--soft);margin:.3rem 0 0}a{color:var(--link)}"
                  "table{width:100%;border-collapse:collapse;font:15px/1.4 system-ui,sans-serif}"
                  "td,th{padding:.42rem .5rem;border-bottom:1px solid var(--line);text-align:left;font-weight:400}"
                  "th{color:var(--soft);font-size:.85em}.n{text-align:right;font-variant-numeric:tabular-nums;width:1%;white-space:nowrap}"
                  ".r{text-align:center;white-space:nowrap}</style><h1>" + title + "</h1><p>" +
                  tr("%1 · %2 joueurs · %3 rondes").arg(date).arg(players.size()).arg(t["rounds"].toInt()).toHtmlEscaped() +
                  (pgn.isEmpty() ? QString() : " · <a href=\"parties.pgn\">PGN</a>") + "</p><h2>" +
                  tr("Classement").toHtmlEscaped() + "</h2>" + table + rounds + "</html>\n");
        if (!pgn.isEmpty())
            writeText(site.filePath("parties.pgn"), pgn);
        emit message(counted(tr("Site du tournoi écrit dans « %1 » : %2 page(s) de partie. Déposez ce dossier chez votre hébergeur.")
                         .arg(QDir::toNativeSeparators(site.path())).arg(pages)));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// La saison du joueur : les tournois qu'il a retenus et ce qu'ils coûtent, la ronde suivante
// guettée sur la page du tournoi, le classement national recopié, la fiche d'un tournoi fini.
#include "controller.h"
#include "replies.h"
#include "require.h"
#include "season.h"
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextDocument>
#include <QTimer>

using t64::require;

// --- Mes tournois ---

QVariantList Controller::myTournaments() const {
    return settings_.value("myTournaments").toList();
}
void Controller::keepTournament(const QVariantMap &tournament) {
    const auto from = tournament["from"].toDate();
    auto to = tournament["to"].toDate();
    const auto name = tournament["name"].toString().simplified().left(200);
    if (!from.isValid() || name.isEmpty())
        return;
    if (!to.isValid() || to < from)
        to = from;
    auto id = tournament["id"].toString().left(40);
    if (id.isEmpty())
        id = "moi-" + QString::number(QDateTime::currentMSecsSinceEpoch());
    QVariantMap kept{{"id", id}, {"name", name}, {"city", tournament["city"].toString().simplified().left(120)}, {"from", from}, {"to", to},
                     {"cadence", tournament["cadence"].toString().left(10)}, {"registered", tournament["registered"].toBool()}};
    for (const auto *cost : {"entry", "travel", "lodging"})
        kept[cost] = std::clamp(tournament[cost].toInt(), 0, 100000);
    auto list = myTournaments();
    list.removeIf([&](const QVariant &t) { return t.toMap()["id"] == id; });
    list << kept;
    std::stable_sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap()["from"].toDate() < b.toMap()["from"].toDate();
    });
    settings_.setValue("myTournaments", list.mid(std::max<qsizetype>(0, list.size() - 500)));
    emit myTournamentsChanged();
}
void Controller::dropTournament(const QString &id) {
    auto list = myTournaments();
    if (list.removeIf([&](const QVariant &t) { return t.toMap()["id"] == id; })) {
        settings_.setValue("myTournaments", list);
        emit myTournamentsChanged();
    }
}

// --- La ronde suivante, guettée ---

QVariantMap Controller::pairingWatch() const {
    auto state = settings_.value("pairingWatch").toMap();
    state["reading"] = pairingReply_ != nullptr;
    state["error"] = pairingError_;
    return state;
}
QString Controller::watchPairings(const QString &address) {
    const auto sheet = t64::playerSheetAddress(address);
    if (sheet.isEmpty())
        return tr("Ouvrez le tournoi sur chess-results.com, cliquez sur votre nom et collez ici l’adresse de la page.");
    if (pairingReply_)
        pairingReply_->abort();
    settings_.setValue("pairingWatch", QVariantMap{{"url", sheet}, {"since", QDateTime::currentDateTime()}});
    pairingError_.clear();
    readPairing();
    return {};
}
void Controller::stopWatchingPairings() {
    if (pairingReply_)
        pairingReply_->abort();
    if (pairingTimer_)
        pairingTimer_->stop();
    pairingError_.clear();
    settings_.remove("pairingWatch");
    emit pairingWatchChanged();
}
// Toutes les cinq minutes tant que le logiciel est ouvert, trois jours au plus sans nouvelle
// ronde : le tournoi est alors fini.
void Controller::readPairing() {
    auto state = settings_.value("pairingWatch").toMap();
    const auto sheet = t64::playerSheetAddress(state["url"].toString());
    if (sheet.isEmpty() || pairingReply_)
        return;
    if (state["since"].toDateTime().daysTo(QDateTime::currentDateTime()) > 3) {
        stopWatchingPairings();
        return;
    }
    if (!pairingTimer_) {
        pairingTimer_ = new QTimer(this);
        pairingTimer_->setInterval(5 * 60 * 1000);
        pairingTimer_->setTimerType(Qt::VeryCoarseTimer);
        connect(pairingTimer_, &QTimer::timeout, this, &Controller::readPairing);
    }
    pairingTimer_->start();
    if (!upcomingNetwork_)
        upcomingNetwork_ = new QNetworkAccessManager(this);
    QNetworkRequest request(QUrl(qEnvironmentVariable("T64_PAIRINGS", sheet)));
    request.setRawHeader("User-Agent", "Mozilla/5.0 (compatible; Trait64)");
    request.setTransferTimeout(20000);
    pairingReply_ = upcomingNetwork_->get(request);
    t64::limitReply(pairingReply_, 4 * 1024 * 1024);
    connect(pairingReply_, &QNetworkReply::finished, this, [this, url = state["url"].toString()] {
        auto *reply = std::exchange(pairingReply_, nullptr);
        reply->deleteLater();
        auto state = settings_.value("pairingWatch").toMap();
        if (state["url"] != url) // arrêté, ou remplacé, pendant la lecture
            return;
        if (reply->error() != QNetworkReply::NoError)
            pairingError_ = tr("La page du tournoi ne répond pas : ") + reply->errorString();
        else {
            pairingError_.clear();
            notePairing(t64::lastPairing(reply->readAll()));
        }
        emit pairingWatchChanged();
    });
    emit pairingWatchChanged();
}
void Controller::notePairing(const QVariantMap &pairing) {
    auto state = settings_.value("pairingWatch").toMap();
    state["checked"] = QDateTime::currentDateTime();
    const int round = pairing["round"].toInt(), known = state["round"].toInt();
    if (round > known) {
        state["since"] = QDateTime::currentDateTime();
        state["round"] = round;
        state["pairing"] = pairing;
        if (!pairing["done"].toBool()) {
            // L'heure vient de la page, sinon de la ronde d'avant, notée à la même heure.
            auto next = settings_.value("nextRound").toMap();
            const auto now = QDateTime::currentDateTime();
            const auto told = QDateTime::fromString(pairing["when"].toString(), Qt::ISODate);
            const auto before = QDateTime::fromString(next["when"].toString(), Qt::ISODate);
            auto when = told.isValid() ? told : QDateTime(now.date(), before.isValid() ? before.time() : QTime(14, 0));
            if (!told.isValid() && when < now)
                when = when.addDays(1);
            next["when"] = when.toString("yyyy-MM-ddTHH:mm");
            next["round"] = round;
            for (const auto *key : {"opponent", "colour"})
                next[key] = pairing[key];
            if (const auto event = pairing["event"].toString(); !event.isEmpty())
                next["event"] = event;
            setPreference("nextRound", next);
            updateWidget();
            const auto side = pairing["colour"] == "white" ? tr("avec les Blancs") : pairing["colour"] == "black" ? tr("avec les Noirs") : QString();
            const auto opponent = pairing["opponent"].toString() + (pairing["elo"].toInt() > 0 ? " (" + pairing["elo"].toString() + ")" : QString());
            const auto detail = tr("Échiquier %1").arg(pairing["board"].toInt()) + (side.isEmpty() ? QString() : ", " + side);
            const auto line = tr("Ronde %1 : vous jouez %2. %3.").arg(QString::number(round), opponent, detail);
            emit message(line);
            emit roundPaired(line);
        }
    }
    settings_.setValue("pairingWatch", state);
}

// --- Le classement national recopié ---

QString Controller::pasteNationalHistory(int profileIndex, const QString &text) {
    auto list = settings_.value("profiles").toList();
    if (profileIndex < 0 || profileIndex >= list.size())
        return tr("Profil introuvable.");
    auto profile = list[profileIndex].toMap();
    QMap<QString, int> months;
    for (const auto &rows : {profile["nationalHistory"].toList(), t64::pastedRatings(text)})
        for (const auto &row : rows)
            months[row.toMap()["month"].toString()] = row.toMap()["rating"].toInt();
    if (text.trimmed().isEmpty())
        profile.remove("nationalHistory");
    else {
        if (t64::pastedRatings(text).isEmpty())
            return tr("Aucune ligne avec une date et un Elo dans ce texte.");
        QVariantList kept;
        for (auto it = months.cbegin(); it != months.cend(); ++it)
            kept << QVariantMap{{"month", it.key()}, {"rating", it.value()}};
        profile["nationalHistory"] = kept;
    }
    list[profileIndex] = profile;
    settings_.setValue("profiles", list);
    emit profilesChanged();
    return {};
}

// --- La fiche d'un tournoi fini ---

void Controller::exportTournamentSheet(int profileIndex, const QVariantMap &event, const QString &url) {
    try {
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        QList<qint64> ids;
        for (const auto &round : event["rounds"].toList())
            if (const auto id = round.toMap()["id"].toLongLong(); id > 0)
                ids << id;
        readSheet(20, [ids](t64::Database &db) { return QVariantMap{{"accuracies", db.accuracies(ids)}}; },
                  [this, profileIndex, event, path](const QVariantMap &read) {
                      try {
                          printTournamentSheet(profiles().value(profileIndex).toMap()["name"].toString(), event, read["accuracies"].toMap(), path);
                          emit message(tr("Fiche du tournoi enregistrée."));
                      } catch (const std::exception &e) {
                          fail(e);
                      }
                  });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::printTournamentSheet(const QString &player, const QVariantMap &event, const QVariantMap &accuracies, const QString &path) {
    const QLocale locale;
    const auto esc = [](const QString &t) { return t.toHtmlEscaped(); };
    const auto points = [](double p) { return p < 0 ? QString("*") : (p >= 1 || p == 0 ? QString::number(int(p)) : QString()) + (p != int(p) ? "½" : ""); };
    const auto signedText = [&](double v) { return (v > 0 ? "+" : v < 0 ? "−" : "") + locale.toString(std::abs(v), 'f', 1); };
    const auto title = event["event"].toString();
    const auto start = event["start"].toString(), end = event["end"].toString();
    QString html = "<h1>" + esc(title) + "</h1><p>" + esc(player) + " · " + esc(start == end ? start : start + " – " + end) + "</p><table cellpadding='8'><tr>";
    const auto figure = [&](const QString &value, const QString &label) {
        html += "<td align='center'><span style='font-size:22pt'><b>" + esc(value) + "</b></span><br>" + esc(label) + "</td>";
    };
    figure(points(event["score"].toDouble()) + "/" + event["games"].toString(), tr("Score"));
    if (event["performance"].toInt() > 0)
        figure(event["performance"].toString(), tr("Performance"));
    if (event["average"].toInt() > 0)
        figure(event["average"].toString(), tr("Elo moyen des adversaires"));
    if (event["change"].toDouble() != 0)
        figure(signedText(event["change"].toDouble()), event["official"].toBool() ? tr("Variation FIDE") : tr("Variation estimée"));
    html += "</tr></table><p>" + esc(tr("%1 gains, %2 nulles, %3 pertes").arg(event["wins"].toInt()).arg(event["draws"].toInt()).arg(event["losses"].toInt())) + "</p>";
    if (const auto norms = event["norms"].toStringList(); !norms.isEmpty())
        html += "<p>" + esc(tr("Conditions d’une norme remplies : %1.").arg(norms.join(", "))) + "</p>";
    html += "<table width='100%' cellpadding='5' cellspacing='0' border='1'><tr><th>" + esc(tr("Ronde")) + "</th><th></th><th align='left'>" + esc(tr("Adversaire")) +
            "</th><th>Elo</th><th>" + esc(tr("Résultat")) + "</th><th>" + esc(tr("Précision")) + "</th></tr>";
    for (const auto &value : event["rounds"].toList()) {
        const auto round = value.toMap();
        const auto sides = accuracies[round["id"].toString()].toList();
        const bool white = round["white"].toBool();
        const auto mine = sides.value(white ? 0 : 1);
        html += "<tr><td align='center'>" + esc(round["round"].toString()) + "</td><td align='center'>" + (!round["colored"].toBool() ? "" : white ? "○" : "●") +
                "</td><td>" + esc((round["title"].toString() + " " + round["opponent"].toString()).trimmed()) + "</td><td align='center'>" +
                (round["opponentElo"].toInt() > 0 ? round["opponentElo"].toString() : "–") + "</td><td align='center'><b>" + points(round["points"].toDouble()) +
                "</b></td><td align='center'>" + (mine.isNull() ? QString("–") : esc(locale.toString(mine.toDouble(), 'f', 1) + " %")) + "</td></tr>";
    }
    html += "</table>";
    QSaveFile file(path);
    file.setDirectWriteFallback(path.startsWith("content:"));
    require(file.open(QIODevice::WriteOnly), file.errorString());
    {
        QPdfWriter writer(&file);
        writer.setResolution(96);
        writer.setPageSize(QPageSize(QPageSize::A4));
        writer.setTitle(title);
        QTextDocument doc;
        doc.setDefaultFont(QFont("DejaVu Sans", 10));
        doc.setHtml(html);
        doc.setPageSize(writer.pageLayout().paintRectPixels(writer.resolution()).size());
        doc.print(&writer);
    }
    require(file.commit(), file.errorString());
}

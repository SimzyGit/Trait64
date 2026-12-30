// SPDX-License-Identifier: AGPL-3.0-or-later
// Les inscrits d'un tournoi, lus dans l'export de Chess-Results, avec le nombre de parties
// que la bibliothèque possède de chacun ; et la roue des ouvertures d'un répertoire.
#include "controller.h"
#include "entrants.h"
#include <QFileInfo>
#include <QFutureWatcher>
#include <QtConcurrent>

void Controller::readEntrants(const QString &url) {
    try {
        const auto path = localPath(url);
        if (path.isEmpty())
            return;
        findEntrants([path] {
            QString title;
            auto players = t64::readEntrants(path, &title);
            return QVariantMap{{"title", title.isEmpty() ? QFileInfo(path).completeBaseName() : title}, {"players", players}};
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

// La dernière liste se retrouve d'une fois sur l'autre, ses parties recomptées.
void Controller::reloadEntrants() {
    const auto kept = settings_.value("entrants").toMap();
    if (!kept.isEmpty() && !entrants_.value("running").toBool())
        findEntrants([kept] { return kept; });
}

void Controller::findEntrants(std::function<QVariantMap()> source) {
    if (entrants_.value("running").toBool())
        return;
    entrants_["running"] = true;
    entrants_.remove("error");
    emit entrantsChanged();
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher] {
        watcher->deleteLater();
        const auto found = watcher->result();
        entrants_["running"] = false;
        if (found.contains("error"))
            entrants_["error"] = found["error"];
        else {
            entrants_ = found;
            settings_.setValue("entrants", found);
        }
        emit entrantsChanged();
    });
    watcher->setFuture(QtConcurrent::run([source = std::move(source), base = db_->path()]() -> QVariantMap {
        try {
            auto found = source();
            auto players = found["players"].toList();
            QStringList names;
            for (const auto &each : players)
                names << each.toMap()["name"].toString();
            const auto games = t64::Database(base).gamesOf(names);
            for (auto &each : players) {
                auto player = each.toMap();
                player["games"] = games.value(player["name"].toString());
                each = player;
            }
            std::stable_sort(players.begin(), players.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap()["elo"].toInt() > b.toMap()["elo"].toInt();
            });
            found["players"] = players;
            return found;
        } catch (const std::exception &e) {
            return {{"error", QString::fromUtf8(e.what())}};
        }
    }));
}

QVariantList Controller::repertoireWheel(qint64 id) const {
    try {
        return db_->repertoireWheel(id);
    } catch (const std::exception &e) {
        qWarning("repertoireWheel : %s", e.what());
        return {}; // base occupée : l'écran se remplira au prochain passage
    }
}

// La suite de coups d'un secteur s'ouvre en étude, arrêtée sur son dernier coup.
void Controller::openRepertoireLine(qint64 id, const QString &line) {
    try {
        const auto repertoire = db_->repertoire(id);
        t64::Game game(repertoire["root"].toString().toStdString(), repertoire["chess960"].toBool());
        int last = 0;
        for (const auto &uci : line.split(' ', Qt::SkipEmptyParts))
            last = game.play(last, uci.toStdString());
        game.tags["Event"] = repertoire["name"].toString().toStdString();
        replaceGame(std::move(game));
        node_ = last;
        flipped_ = !repertoire["white"].toBool();
        selectedRepertoire_ = id;
        refresh();
        refreshRepertoires();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}

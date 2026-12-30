// SPDX-License-Identifier: AGPL-3.0-or-later
// Joueurs suivis : un nom de la bibliothèque, ou un compte Lichess ou Chess.com. Chaque import
// dit lesquels ont de nouvelles parties ; ceux d'un site sont téléchargés à la demande ou au
// lancement. Ils ne comptent jamais comme vos propres comptes.
#include "controller.h"
#include "online.h"
#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrentRun>

namespace {
constexpr int gamesPerCheck = 300;
}

QVariantList Controller::followed() const {
    auto rows = settings_.value("followed/players").toList();
    for (int i = 0; i < rows.size(); ++i) {
        auto row = rows[i].toMap();
        row["checking"] = i == checkingFollowed_;
        rows[i] = row;
    }
    return rows;
}

void Controller::follow(const QString &name, const QString &site) {
    try {
        const auto clean = name.simplified();
        if (clean.isEmpty() || clean.size() > 100 ||
            (!site.isEmpty() &&
             (!QStringList{"lichess", "chesscom"}.contains(site) || !t64::OnlineGames::validUser(clean)))) {
            emit message(tr("Pseudo invalide : lettres, chiffres, - et _ uniquement."), true);
            return;
        }
        auto rows = settings_.value("followed/players").toList();
        for (const auto &row : rows)
            if (row.toMap()["site"] == site &&
                row.toMap()["name"].toString().compare(clean, Qt::CaseInsensitive) == 0) {
                emit message(tr("Ce joueur est déjà suivi."));
                return;
            }
        // Les parties déjà là ne sont pas des nouvelles : on part de la dernière.
        rows << QVariantMap{{"name", clean}, {"site", site}, {"since", db_->lastGameId()}, {"fresh", 0}};
        settings_.setValue("followed/players", rows);
        emit followedChanged();
        if (!site.isEmpty()) {
            followQueue_ << int(rows.size()) - 1;
            nextFollowed();
        }
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::unfollow(int index) {
    auto rows = settings_.value("followed/players").toList();
    if (index < 0 || index >= rows.size())
        return;
    rows.removeAt(index);
    settings_.setValue("followed/players", rows);
    followQueue_.clear();
    checkingFollowed_ = -1;
    emit followedChanged();
}

void Controller::followedSeen(int index) {
    try {
        auto rows = settings_.value("followed/players").toList();
        if (index < 0 || index >= rows.size())
            return;
        auto row = rows[index].toMap();
        row["since"] = db_->lastGameId();
        row["fresh"] = 0;
        row["spellings"] = QStringList();
        rows[index] = row;
        settings_.setValue("followed/players", rows);
        emit followedChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::checkFollowed() {
    const auto rows = settings_.value("followed/players").toList();
    for (int i = 0; i < rows.size(); ++i)
        if (!rows[i].toMap()["site"].toString().isEmpty() && !followQueue_.contains(i))
            followQueue_ << i;
    nextFollowed();
    refreshFollowed();
}

void Controller::nextFollowed() {
    // Vos propres comptes passent d'abord ; la suite repart quand la voie est libre.
    if (busy() || checkingFollowed_ >= 0 || syncingAccount_ >= 0 || !syncQueue_.isEmpty())
        return;
    const auto rows = settings_.value("followed/players").toList();
    while (!followQueue_.isEmpty()) {
        const int index = followQueue_.takeFirst();
        if (index < 0 || index >= rows.size())
            continue;
        checkingFollowed_ = index;
        emit followedChanged();
        const auto row = rows[index].toMap();
        importOnline(row["site"].toString(), row["name"].toString(), gamesPerCheck);
        return;
    }
}

void Controller::followedChecked() {
    if (checkingFollowed_ < 0)
        return;
    checkingFollowed_ = -1;
    emit followedChanged();
    QTimer::singleShot(0, this, &Controller::nextFollowed);
}

void Controller::refreshFollowed() {
    const auto rows = settings_.value("followed/players").toList();
    if (rows.isEmpty())
        return;
    if (countingFollowed_) {
        recountFollowed_ = true;
        return;
    }
    countingFollowed_ = true;
    auto *watcher = new QFutureWatcher<QVariantList>(this);
    connect(watcher, &QFutureWatcher<QVariantList>::finished, this, [this, watcher] {
        watcher->deleteLater();
        countingFollowed_ = false;
        followedCounted(watcher->result());
        if (std::exchange(recountFollowed_, false))
            refreshFollowed();
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), rows]() -> QVariantList {
        try {
            return t64::Database(path).gamesSince(rows);
        } catch (const std::exception &e) {
            qWarning("refreshFollowed : %s", e.what());
            return {};
        }
    }));
}

void Controller::followedCounted(const QVariantList &counted) {
    auto rows = settings_.value("followed/players").toList();
    QStringList news;
    bool changed = false;
    for (auto &value : rows) {
        auto row = value.toMap();
        for (const auto &found : counted) {
            const auto count = found.toMap();
            // La liste a pu changer pendant le calcul : on se fie au nom, pas au rang.
            if (count["name"] != row["name"] || count["site"] != row["site"] || count["since"] != row["since"])
                continue;
            if (count["fresh"].toInt() > row["fresh"].toInt())
                news << t64::counted(tr("%1 : %2 nouvelle(s) partie(s)").arg(row["name"].toString()).arg(count["fresh"].toInt()));
            if (count["fresh"] != row["fresh"]) {
                row["fresh"] = count["fresh"];
                row["spellings"] = count["spellings"];
                value = row;
                changed = true;
            }
        }
    }
    if (!changed)
        return;
    settings_.setValue("followed/players", rows);
    emit followedChanged();
    if (!news.isEmpty())
        emit message(tr("Joueurs suivis — %1").arg(news.join(" · ")));
}

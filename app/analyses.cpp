// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "device.h"
#include <QDateTime>
#include <QFileInfo>
#include <algorithm>

void Controller::initAnalyses() {
    connect(&analysisQueue_, &t64::AnalysisQueue::message, this, &Controller::message);
    connect(&analysisQueue_, &t64::AnalysisQueue::studyReady, this, [this](const QString &pgn) {
        try {
            if (trainingActive())
                throw std::runtime_error("Terminez l’entraînement avant d’ouvrir le résultat.");
            auto games = t64::parsePgn(pgn.toStdString());
            if (games.size() != 1)
                throw std::runtime_error("Résultat d’analyse illisible.");
            replaceGame(std::move(games.front()));
        } catch (const std::exception &e) {
            fail(e);
        }
    });
    analysisQueue_.setLibrary(db_->path());
    nightTimer_.setInterval(5 * 60 * 1000);
    connect(&nightTimer_, &QTimer::timeout, this, &Controller::watchNight);
    nightTimer_.start();
    initMistakes();
}
// La nuit va de l'heure de début à celle de fin. Au matin, ou dès que l'ordinateur passe sur
// batterie, la file de nuit attend ; elle reprend d'elle-même quand elle le peut.
void Controller::watchNight() {
    if (!settings_.value("nightAnalysis").toBool())
        return;
    const auto now = QDateTime::currentDateTime();
    const int hour = now.time().hour(), from = settings_.value("nightHour", 2).toInt(), to = settings_.value("nightEnd", 7).toInt();
    const bool night = from == to || (from < to ? hour >= from && hour < to : hour >= from || hour < to);
    const bool power = !settings_.value("nightPower", true).toBool() || !t64::device::onBattery();
    const auto each = [&](const QStringList &status, void (t64::AnalysisQueue::*act)(qint64)) {
        for (const auto &value : analysisQueue_.jobs()) {
            const auto job = value.toMap();
            if (job["config"].toMap()["night"].toBool() && status.contains(job["status"].toString()))
                (analysisQueue_.*act)(job["id"].toLongLong());
        }
    };
    if (!night || !power) {
        if (!nightHeld_)
            each({"queued", "running"}, &t64::AnalysisQueue::pause);
        nightHeld_ = true;
        return;
    }
    if (std::exchange(nightHeld_, false))
        each({"paused"}, &t64::AnalysisQueue::resume);
    // Après minuit, c'est encore la nuit de la veille.
    const auto started = now.addSecs(-3600 * from).date().toString(Qt::ISODate);
    if (settings_.value("nightAnalysisDate").toString() != started) {
        runNightAnalysis(true);
        settings_.setValue("nightAnalysisDate", started);
    }
}
int Controller::runNightAnalysis(bool scheduled) {
    try {
        const auto names = ownNames();
        auto config = analysisConfig(1000);
        config["night"] = scheduled; // lancée à la main, elle ne s'arrête pas au matin
        if (!QFileInfo(config["enginePath"].toString()).isExecutable())
            throw std::runtime_error(tr("Choisissez un moteur UCI dans les paramètres.").toStdString());
        const auto ids = db_->gameIdsAfter(settings_.value("nightAnalysisLastId", 0).toLongLong(), names,
                                           settings_.value("nightGames", 50).toInt());
        for (const auto id : ids)
            analysisQueue_.enqueue(QString::fromStdString(db_->load(id).pgn()), config, false);
        if (!ids.isEmpty())
            settings_.setValue("nightAnalysisLastId", ids.last());
        emit message(counted(tr("Analyse de nuit : %n partie(s) ajoutée(s) à la file.", nullptr, int(ids.size()))));
        return int(ids.size());
    } catch (const std::exception &e) {
        fail(e);
        return 0;
    }
}
void Controller::enqueueAnalysis(bool variations, int milliseconds) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez l’entraînement avant de créer une analyse.");
        const auto config = analysisConfig(milliseconds);
        analysisQueue_.enqueue(QString::fromStdString(game_.pgn()), config, variations);
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::enqueueLibrary(int milliseconds, int maxGames) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez l’entraînement avant de créer une analyse.");
        const auto config = analysisConfig(milliseconds);
        // One clear message instead of one failed job per game.
        if (!QFileInfo(config["enginePath"].toString()).isExecutable())
            throw std::runtime_error("Choisissez un moteur UCI dans les paramètres.");
        auto filters = advancedFilters_;
        filters.remove("cursor");
        filters["limit"] = std::clamp(maxGames, 1, 5000);
        const auto position = positionFilter_ ? QString::fromStdString(game_.nodes[node_].fen) : QString();
        const auto rows = db_->search(query_, resultFilter_, favoritesOnly_, position, trashFilter_, filters);
        for (const auto &row : rows)
            analysisQueue_.enqueue(QString::fromStdString(db_->load(row.toMap()["id"].toLongLong()).pgn()),
                                   config, false);
        emit message(
            counted(tr("%1 partie(s) ajoutée(s) à la file d’analyse (lignes principales).").arg(rows.size())));
    } catch (const std::exception &e) {
        fail(e);
    }
}
int Controller::reviewTimeCeiling(int depth) const {
    // Ce plafond n'est pas une cible : le moteur s'arrête normalement à la profondeur
    // demandée, bien avant. Il n'existe que pour qu'une position coriace ne retienne pas
    // une file de plusieurs milliers de parties. Il croît avec la profondeur, puisque le
    // temps nécessaire pour l'atteindre croît lui aussi.
    depth = std::clamp(depth, 0, 50);
    return std::clamp(depth * depth * 4, 200, 10000);
}
void Controller::reviewImported(int depth) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez l’entraînement avant de lancer un bilan.");
        const int wanted = std::clamp(depth, 1, 40);
        if (importedGames_ <= 0)
            throw std::runtime_error("Aucune partie récemment importée à passer en revue.");
        auto config = analysisConfig(reviewTimeCeiling(wanted), wanted);
        // Le bilan ne lit que la meilleure suite de chaque position : en demander trois
        // triplait le travail du moteur pour rien.
        config["multiPV"] = 1;
        // Un seul message clair, plutôt qu'un échec par partie.
        if (!QFileInfo(config["enginePath"].toString()).isExecutable())
            throw std::runtime_error("Choisissez un moteur UCI dans les paramètres.");
        const auto ids = db_->recentGamesToReview(importedGames_, wanted);
        if (ids.isEmpty()) {
            emit message(counted(tr("Ces %1 partie(s) ont déjà été passées en revue au moins aussi loin.")
                             .arg(importedGames_)));
            return;
        }
        for (const auto &value : ids) {
            const auto id = value.toLongLong();
            analysisQueue_.enqueue(QString::fromStdString(db_->load(id).pgn()), config, false, id);
        }
        emit message(
            counted(tr("%1 partie(s) ajoutée(s) à la file de bilan, profondeur %2.").arg(ids.size()).arg(wanted)));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::reviewProfile(int profileIndex, int depth, bool again) {
    reviewNames(profileAccountNames(profileIndex), depth, again);
}
void Controller::reviewPlayer(const QString &name, int depth) {
    reviewNames(name.trimmed().isEmpty() ? QStringList{} : QStringList{name.trimmed()}, depth);
}
void Controller::reviewNames(const QStringList &names, int depth, bool again, int most) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez l’entraînement avant de lancer un bilan.");
        if (names.isEmpty())
            throw std::runtime_error("Rattachez un compte à ce profil avant d’analyser ses parties.");
        const int wanted = std::clamp(depth, 1, 40);
        auto config = analysisConfig(reviewTimeCeiling(wanted), wanted);
        config["multiPV"] = 1; // une seule suite suffit au bilan (voir reviewImported)
        // Un seul message clair, plutôt qu'un échec par partie.
        if (!QFileInfo(config["enginePath"].toString()).isExecutable())
            throw std::runtime_error("Choisissez un moteur UCI dans les paramètres.");
        const auto ids = db_->gamesToReviewFor(names, wanted, most, again ? config["enginePath"].toString() : QString());
        if (ids.isEmpty()) {
            emit message(again ? tr("Ce moteur a déjà jugé toutes les parties de ce profil.")
                               : tr("Toutes les parties de ce profil ont déjà été passées en revue au moins aussi loin."));
            return;
        }
        for (const auto &value : ids) {
            const auto id = value.toLongLong();
            analysisQueue_.enqueue(QString::fromStdString(db_->load(id).pgn()), config, false, id);
        }
        emit message(counted(tr("%1 partie(s) de ce profil ajoutée(s) à la file de bilan, profondeur %2.")
                         .arg(ids.size())
                         .arg(wanted)));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::exportPolyglot(const QString &url, int minGames) {
    try {
        runLibraryTask("library", [path = localPath(url), minGames](t64::Database &db, ImportResult &r) {
            r.detail = counted(tr("Livre Polyglot écrit : %1 coup(s) joué(s) au moins %2 fois.")
                           .arg(db.exportPolyglot(path, minGames))
                           .arg(minGames));
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::findNovelty() {
    try {
        const auto result = db_->novelty(game_, gameId_);
        if (!result["found"].toBool()) {
            emit message(result["reason"] == "known"
                             ? tr("Toute la ligne principale est déjà jouée dans votre bibliothèque.")
                             : tr("La partie quitte la bibliothèque dès son départ."));
            return;
        }
        QStringList known;
        for (const auto &move : result["known"].toList())
            known << move.toMap()["san"].toString() + " (" + move.toMap()["count"].toString() + ")";
        const int ply = result["ply"].toInt();
        const auto number = QString::number(ply / 2 + 1) + (ply % 2 == 0 ? ". " : "… ");
        navigate(result["node"].toInt());
        emit message(counted(tr("Nouveauté : %1%2 — position atteinte dans %3 partie(s)%4.")
                         .arg(number, result["san"].toString())
                         .arg(result["reached"].toLongLong())
                         .arg(known.isEmpty() ? QString() : ", suites connues : " + known.join(", "))));
    } catch (const std::exception &e) {
        fail(e);
    }
}
QVariantMap Controller::analysisConfig(int milliseconds, int depth) const {
    auto config = engineSetup(settings_.value("reviewEngine").toString());
    config["milliseconds"] = milliseconds;
    config["depth"] = depth;
    return config;
}

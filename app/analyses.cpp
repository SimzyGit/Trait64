// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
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
    connect(&nightTimer_, &QTimer::timeout, this, [this] {
        const auto now = QDateTime::currentDateTime();
        if (settings_.value("nightAnalysis").toBool() && now.time().hour() == settings_.value("nightHour", 2).toInt() &&
            settings_.value("nightAnalysisDate").toString() != now.date().toString(Qt::ISODate))
            runNightAnalysis();
    });
    nightTimer_.start();
}
int Controller::runNightAnalysis() {
    try {
        QStringList names;
        for (int i = 0; i < profiles().size(); ++i)
            for (const auto &name : profileAccountNames(i) + QStringList{profiles()[i].toMap()["name"].toString().trimmed()})
                if (!name.isEmpty() && !names.contains(name, Qt::CaseInsensitive))
                    names << name;
        const auto config = analysisConfig(1000, -1);
        if (!QFileInfo(config["enginePath"].toString()).isExecutable())
            throw std::runtime_error(tr("Choisissez un moteur UCI dans les paramètres.").toStdString());
        const auto ids = db_->gameIdsAfter(settings_.value("nightAnalysisLastId", 0).toLongLong(), names,
                                           settings_.value("nightGames", 50).toInt());
        for (const auto id : ids)
            analysisQueue_.enqueue(QString::fromStdString(db_->load(id).pgn()), config, false);
        if (!ids.isEmpty())
            settings_.setValue("nightAnalysisLastId", ids.last());
        settings_.setValue("nightAnalysisDate", QDate::currentDate().toString(Qt::ISODate));
        emit message(tr("Analyse de nuit : %n partie(s) ajoutée(s) à la file.", nullptr, int(ids.size())));
        return int(ids.size());
    } catch (const std::exception &e) {
        fail(e);
        return 0;
    }
}
void Controller::enqueueAnalysis(bool variations, int milliseconds, int profile) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez l’entraînement avant de créer une analyse.");
        const auto config = analysisConfig(milliseconds, profile);
        analysisQueue_.enqueue(QString::fromStdString(game_.pgn()), config, variations);
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::enqueueLibrary(int milliseconds, int profile, int maxGames) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez l’entraînement avant de créer une analyse.");
        const auto config = analysisConfig(milliseconds, profile);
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
            tr("%1 partie(s) ajoutée(s) à la file d’analyse (lignes principales).").arg(rows.size()));
    } catch (const std::exception &e) {
        fail(e);
    }
}
int Controller::reviewTimeCeiling(int depth) const {
    // Ce plafond n'est pas une cible : le moteur s'arrête normalement à la profondeur
    // demandée, bien avant. Il n'existe que pour qu'une position coriace ne retienne pas
    // une file de plusieurs milliers de parties. Il croît avec la profondeur, puisque le
    // temps nécessaire pour l'atteindre croît lui aussi.
    return std::clamp(depth * depth * 4, 200, 10000);
}
void Controller::reviewImported(int depth, int profile) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez l’entraînement avant de lancer un bilan.");
        const int wanted = std::clamp(depth, 1, 40);
        if (importedGames_ <= 0)
            throw std::runtime_error("Aucune partie récemment importée à passer en revue.");
        auto config = analysisConfig(reviewTimeCeiling(wanted), profile, wanted);
        // Le bilan ne lit que la meilleure suite de chaque position : en demander trois
        // triplait le travail du moteur pour rien.
        config["multiPV"] = 1;
        // Un seul message clair, plutôt qu'un échec par partie.
        if (!QFileInfo(config["enginePath"].toString()).isExecutable())
            throw std::runtime_error("Choisissez un moteur UCI dans les paramètres.");
        const auto ids = db_->recentGamesToReview(importedGames_, wanted);
        if (ids.isEmpty()) {
            emit message(tr("Ces %1 partie(s) ont déjà été passées en revue au moins aussi loin.")
                             .arg(importedGames_));
            return;
        }
        for (const auto &value : ids) {
            const auto id = value.toLongLong();
            analysisQueue_.enqueue(QString::fromStdString(db_->load(id).pgn()), config, false, id);
        }
        emit message(
            tr("%1 partie(s) ajoutée(s) à la file de bilan, profondeur %2.").arg(ids.size()).arg(wanted));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::reviewProfile(int profileIndex, int depth, int enginePreset) {
    reviewNames(profileAccountNames(profileIndex), depth, enginePreset);
}
void Controller::reviewPlayer(const QString &name, int depth, int enginePreset) {
    reviewNames(name.trimmed().isEmpty() ? QStringList{} : QStringList{name.trimmed()}, depth, enginePreset);
}
void Controller::reviewNames(const QStringList &names, int depth, int enginePreset) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez l’entraînement avant de lancer un bilan.");
        if (names.isEmpty())
            throw std::runtime_error("Rattachez un compte à ce profil avant d’analyser ses parties.");
        const int wanted = std::clamp(depth, 1, 40);
        auto config = analysisConfig(reviewTimeCeiling(wanted), enginePreset, wanted);
        config["multiPV"] = 1; // une seule suite suffit au bilan (voir reviewImported)
        // Un seul message clair, plutôt qu'un échec par partie.
        if (!QFileInfo(config["enginePath"].toString()).isExecutable())
            throw std::runtime_error("Choisissez un moteur UCI dans les paramètres.");
        const auto ids = db_->gamesToReviewFor(names, wanted);
        if (ids.isEmpty()) {
            emit message(tr("Toutes les parties de ce profil ont déjà été passées en revue au moins aussi loin."));
            return;
        }
        for (const auto &value : ids) {
            const auto id = value.toLongLong();
            analysisQueue_.enqueue(QString::fromStdString(db_->load(id).pgn()), config, false, id);
        }
        emit message(tr("%1 partie(s) de ce profil ajoutée(s) à la file de bilan, profondeur %2.")
                         .arg(ids.size())
                         .arg(wanted));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::exportPolyglot(const QString &url, int minGames) {
    try {
        const int entries = db_->exportPolyglot(localPath(url), minGames);
        emit message(
            tr("Livre Polyglot écrit : %1 coup(s) joués au moins %2 fois.").arg(entries).arg(minGames));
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
        emit message(tr("Nouveauté : %1%2 — position atteinte dans %3 partie(s)%4.")
                         .arg(number, result["san"].toString())
                         .arg(result["reached"].toLongLong())
                         .arg(known.isEmpty() ? QString() : ", suites connues : " + known.join(", ")));
    } catch (const std::exception &e) {
        fail(e);
    }
}
QVariantMap Controller::analysisConfig(int milliseconds, int profile, int depth) const {
    QVariantMap config;
    if (profile < 0) {
        for (const auto &key :
             QStringList{"enginePath", "threads", "hash", "multiPV", "syzygyPath", "uciOptions"})
            if (settings_.contains(key))
                config[key] = settings_.value(key);
    } else {
        const auto profiles = settings_.value("engineProfiles").toList();
        if (profile >= profiles.size())
            throw std::runtime_error("Profil moteur introuvable.");
        config = profiles[profile].toMap();
    }
    config["milliseconds"] = milliseconds;
    config["depth"] = depth;
    return config;
}

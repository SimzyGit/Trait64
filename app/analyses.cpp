// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "device.h"
#include "require.h"
#include <QDateTime>
#include <QFileInfo>
#include <algorithm>
using t64::require;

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
    const bool games = settings_.value("nightAnalysis").toBool();
    if (!games && !settings_.value("nightRepertoires").toBool())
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
        holdNightLines();
        return;
    }
    if (std::exchange(nightHeld_, false))
        each({"paused"}, &t64::AnalysisQueue::resume);
    // Après minuit, c'est encore la nuit de la veille.
    const auto started = now.addSecs(-3600 * from).date().toString(Qt::ISODate);
    if (games && settings_.value("nightAnalysisDate").toString() != started) {
        runNightAnalysis(true);
        settings_.setValue("nightAnalysisDate", started);
    }
    judgeAtNight(started);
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
// Jusqu'à mille parties à relire et à réécrire : hors du fil de la fenêtre, puis en file.
void Controller::queueReviews(int depth, std::function<QVariantList(t64::Database &)> choose, std::function<void(int)> tell) {
    require(!trainingActive(), "Terminez l’entraînement avant de lancer un bilan.");
    auto config = analysisConfig(reviewTimeCeiling(depth), depth);
    // Le bilan ne lit que la meilleure suite de chaque position : en demander trois
    // triplait le travail du moteur pour rien.
    config["multiPV"] = 1;
    // Un seul message clair, plutôt qu'un échec par partie.
    require(QFileInfo(config["enginePath"].toString()).isExecutable(), "Choisissez un moteur UCI dans les paramètres.");
    readSheet(18, [choose = std::move(choose)](t64::Database &db) -> QVariantMap {
        const auto ids = choose(db);
        QStringList games;
        for (const auto &id : ids)
            games << QString::fromStdString(db.load(id.toLongLong()).pgn());
        return {{"ids", ids}, {"games", games}};
    }, [this, config, tell = std::move(tell)](const QVariantMap &found) {
        if (found.contains("reason"))
            return fail(std::runtime_error(found["reason"].toString().toStdString()));
        const auto ids = found["ids"].toList();
        const auto games = found["games"].toStringList();
        for (qsizetype i = 0; i < ids.size(); ++i)
            analysisQueue_.enqueue(games[i], config, false, ids[i].toLongLong());
        tell(int(ids.size()));
    });
}
void Controller::reviewImported(int depth) {
    try {
        require(importedGames_ > 0, "Aucune partie récemment importée à passer en revue.");
        const int wanted = std::clamp(depth, 1, 40), last = importedGames_;
        queueReviews(wanted, [last, wanted](t64::Database &db) { return db.recentGamesToReview(last, wanted); }, [this, last, wanted](int added) {
            emit message(counted(added ? tr("%1 partie(s) ajoutée(s) à la file de bilan, profondeur %2.").arg(added).arg(wanted)
                                       : tr("Ces %1 partie(s) ont déjà été passées en revue au moins aussi loin.").arg(last)));
        });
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
        require(!names.isEmpty(), "Rattachez un compte à ce profil avant d’analyser ses parties.");
        const int wanted = std::clamp(depth, 1, 40);
        const auto engine = again ? analysisConfig(0, wanted)["enginePath"].toString() : QString();
        queueReviews(wanted, [=](t64::Database &db) { return db.gamesToReviewFor(names, wanted, most, engine); }, [this, again, wanted](int added) {
            if (added)
                emit message(counted(tr("%1 partie(s) de ce profil ajoutée(s) à la file de bilan, profondeur %2.").arg(added).arg(wanted)));
            else
                emit message(again ? tr("Ce moteur a déjà jugé toutes les parties de ce profil.")
                                   : tr("Toutes les parties de ce profil ont déjà été passées en revue au moins aussi loin."));
        });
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

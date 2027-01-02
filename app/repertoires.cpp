// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "move_notation.h"
#include "require.h"
#include <algorithm>
using t64::require;

namespace {
QString qs(const std::string &text) { return QString::fromStdString(text); }
} // namespace

void Controller::refreshRepertoires(bool overview) {
    if (!repertoiresEnabled_)
        return;
    if (overview) {
        ++repertoireGeneration_;
        if (cancelRepertoireRead_)
            cancelRepertoireRead_->store(true);
        repertoireReadPending_ = true;
        repertoireState_["loading"] = true;
        repertoireState_["error"] = QString();
        repertoireState_["gapsLoaded"] = false;
        repertoireState_["gaps"] = QVariantList();
        repertoireState_["weaknesses"] = QVariantList();
        if (!repertoireReadActive_)
            startRepertoireRead();
    }
    // Hide prepared answers while practising; this small indexed lookup stays on the GUI connection.
    try {
        repertoireState_["moves"] =
            selectedRepertoire_ && !trainingActive() &&
                    repertoireState_.value("chess960").toBool() == game_.chess960
                ? db_->repertoireMoves(selectedRepertoire_, QString::fromStdString(game_.nodes[node_].fen))
                : QVariantList();
    } catch (const std::exception &e) {
        repertoireState_["moves"] = QVariantList();
        repertoireState_["error"] = QString::fromUtf8(e.what());
    }
    emit repertoiresChanged();
}

void Controller::selectRepertoire(qint64 id) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        repertoireState_ = db_->repertoire(id);
        selectedRepertoire_ = id;
        refreshRepertoires();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::renameRepertoire(qint64 id, const QString &name) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        db_->renameRepertoire(id, name);
        refreshRepertoires();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::setTags(const QString &kind, qint64 id, const QString &text) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        require(kind == "base" || kind == "repertoire", "Étiquettes : élément inconnu.");
        db_->setTags(kind == "base" ? "sources" : "repertoires", id, text.split(','));
        if (kind == "base")
            refreshLibrary();
        else
            refreshRepertoires();
    } catch (const std::exception &e) {
        fail(e);
    }
}
QStringList Controller::allTags() const {
    QStringList tags;
    try {
        for (const auto &list : {db_->sources(), db_->repertoires()})
            for (const auto &row : list)
                for (const auto &tag : row.toMap()["tags"].toStringList())
                    if (!tags.contains(tag, Qt::CaseInsensitive))
                        tags << tag;
    } catch (const std::exception &e) {
        qWarning() << "Étiquettes :" << e.what();
    }
    tags.sort(Qt::CaseInsensitive);
    return tags;
}
void Controller::deleteRepertoire(qint64 id) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        db_->deleteRepertoire(id);
        if (studyImages_.contains("r" + QString::number(id)))
            setStudyImage("r" + QString::number(id), {});
        refreshRepertoires();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::editRepertoireMove(qint64 id, const QString &fen, const QString &uci, const QString &note,
                                    bool principal) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        db_->editRepertoireMove(id, fen, uci, note, principal);
        refreshRepertoires();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::removeRepertoireMove(qint64 id, const QString &fen, const QString &uci) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        db_->removeRepertoireMove(id, fen, uci);
        refreshRepertoires();
    } catch (const std::exception &e) {
        fail(e);
    }
}
QVariantMap Controller::compareRepertoires(qint64 first, qint64 second) {
    try {
        auto result = db_->compareRepertoires(first, second);
        result["ready"] = true;
        return result;
    } catch (const std::exception &e) {
        fail(e);
        return {{"ready", false}};
    }
}
void Controller::openRepertoirePosition(qint64 id, const QString &fen) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        const auto rep = db_->repertoire(id);
        setPosition(fen, rep["chess960"].toBool());
        selectedRepertoire_ = id;
        refreshRepertoires();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::startRepertoireTraining(qint64 id, bool includeFuture, bool shuffled, const QString &under) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        // « Position suivante » reste dans la branche demandée au départ.
        if (repertoireExercise_.isEmpty())
            trainedBranch_ = under;
        const auto exercise = db_->nextRepertoirePosition(id, includeFuture, shuffled,
                                                            repertoireExercise_.value("fen").toString(), trainedBranch_);
        if (exercise.isEmpty() && !trainedBranch_.isEmpty() && !repertoireExercise_.isEmpty()) {
            finishTraining();
            emit message(tr("Cette branche est à jour : plus rien à revoir sous cette position."));
            return;
        }
        require(!exercise.isEmpty(), "Aucune position à réviser dans ce répertoire.");
        if (trainingActive())
            finishTraining();
        checkpoint();
        beforeTraining_ = game_;
        beforeNode_ = node_;
        beforeId_ = gameId_;
        beforeDirty_ = dirty_;
        beforeFlipped_ = flipped_;
        cancelReview();
        stopPlaying();
        repertoireExercise_ = exercise;
        shuffledTraining_ = shuffled;
        selectedRepertoire_ = id;
        trainingComplete_ = trainingFailed_ = false;
        trainingMistake_.clear();
        solutionIndex_ = 0;
        game_ = t64::Game(exercise["fen"].toString().toStdString(), exercise["chess960"].toBool());
        game_.tags["Event"] = exercise["name"].toString().toStdString();
        node_ = 0;
        selected_ = -1;
        flipped_ = game_.boardAt(0).sideToMove() == chess::Color::BLACK;
        forgetEngineLines();
        emit engineChanged();
        refreshRepertoires();
        refresh();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}

bool Controller::playRepertoireAnswer(const QString &uci) {
    if (repertoireExercise_.isEmpty())
        return false;
    if (trainingComplete_)
        return true;
    QVariantMap accepted;
    for (const auto &value : repertoireExercise_.value("answers").toList())
        if (value.toMap()["uci"] == uci)
            accepted = value.toMap();
    if (accepted.isEmpty()) {
        trainingFailed_ = true;
        if (sprint_.value("active").toBool()) {
            trainingComplete_ = true;
            db_->reviewRepertoire(repertoireExercise_.value("repertoire").toLongLong(), repertoireExercise_.value("fen").toString(), false);
            revealRepertoireAnswer();
            refresh();
            sprintAnswered(false);
            return true;
        }
        emit message(tr("Ce coup ne figure pas dans les réponses préparées. Réessayez ; cela ne signifie pas "
                        "qu’il est mauvais."));
        return true;
    }
    auto candidate = game_;
    const auto node = candidate.play(node_, uci.toStdString());
    candidate.nodes[node].comment = accepted["note"].toString().toStdString();
    db_->reviewRepertoire(repertoireExercise_.value("repertoire").toLongLong(),
                          repertoireExercise_.value("fen").toString(), !trainingFailed_);
    game_ = std::move(candidate);
    node_ = node;
    selected_ = -1;
    solutionIndex_ = 1;
    trainingComplete_ = true;
    if (sprint_.value("active").toBool()) {
        refresh();
        sprintAnswered(true);
        return true;
    }
    refreshRepertoires();
    refresh();
    emit message(trainingFailed_ ? tr("Position terminée. Nouveau rappel programmé demain.")
                                 : tr("Coup du répertoire retrouvé. Prochaine révision programmée."));
    return true;
}

QVariantMap Controller::repertoireExit() const {
    // Souffler la suite pendant un exercice ou une partie contre le moteur donnerait la réponse.
    if (trainingActive() || playing_)
        return {};
    try {
        std::vector<int> path;
        for (int n = node_; n > 0; n = game_.nodes[size_t(n)].parent)
            path.push_back(n);
        std::reverse(path.begin(), path.end());
        if (path.empty())
            return {};
        // Une position lue une fois l'est pour toute la partie : avancer d'un coup n'en
        // demande qu'une de plus.
        const auto planned = [this](int node) -> const auto & {
            const auto fen = qs(game_.nodes[size_t(node)].fen);
            auto it = plannedMoves_.constFind(fen);
            if (it == plannedMoves_.cend()) {
                if (plannedMoves_.size() > 5000)
                    plannedMoves_.clear();
                it = plannedMoves_.insert(fen, db_->plannedMoves(fen));
            }
            return *it;
        };
        // Le répertoire suivi le plus loin : sa profondeur, et ce qu'il prévoyait à cet endroit.
        qint64 best = 0;
        size_t bestDepth = 0;
        for (const auto &value : repertoires_) { // la liste déjà chargée : la relire compte toutes les positions
            const auto id = value.toMap()["id"].toLongLong();
            size_t depth = 0;
            bool ended = false;
            for (; depth <= path.size(); ++depth) {
                const auto &all = planned(depth == 0 ? 0 : path[depth - 1]);
                const auto moves = all.constFind(id);
                ended = moves == all.cend();
                if (ended || depth == path.size())
                    break; // le répertoire s'arrête ici, ou la partie y est encore
                const auto uci = qs(game_.nodes[size_t(path[depth])].uci);
                if (std::none_of(moves->begin(), moves->end(), [&](const auto &m) { return m.first == uci; }))
                    break;
            }
            if (!ended && (!best || depth > bestDepth))
                best = id, bestDepth = depth;
        }
        if (!best)
            return {};
        const int from = bestDepth == 0 ? 0 : path[bestDepth - 1];
        const auto fields = qs(game_.nodes[size_t(from)].fen).split(' ');
        const bool whiteToMove = fields.value(1) == "w";
        const auto number = fields.value(5, "1") + (whiteToMove ? ". " : "… ");
        const bool french = frenchNotation();
        QStringList expected;
        for (const auto &[uci, san] : planned(from).value(best))
            expected << number + t64::displaySan(san.toStdString(), french);
        QVariantMap out{{"inside", bestDepth == path.size()}, {"expected", expected}, {"ply", int(bestDepth) + 1}, {"id", best}, {"from", from}};
        for (const auto &value : repertoires_)
            if (const auto rep = value.toMap(); rep["id"].toLongLong() == best) {
                out["name"] = rep["name"];
                out["white"] = rep["white"].toBool();
                out["mine"] = rep["white"].toBool() == whiteToMove;
            }
        if (bestDepth < path.size()) {
            out["uci"] = qs(game_.nodes[size_t(path[bestDepth])].uci);
            out["move"] = number + t64::displaySan(game_.nodes[size_t(path[bestDepth])].san, french);
        }
        return out;
    } catch (const std::exception &e) {
        qWarning("repertoireExit : %s", e.what());
        return {};
    }
}

void Controller::buildRepertoireFromGames(int profileIndex, bool white, int plies, int minGames) {
    try {
        const auto all = profiles();
        if (profileIndex < 0 || profileIndex >= all.size())
            throw std::runtime_error(tr("Créez d’abord un profil avec vos comptes.").toStdString());
        const auto names = profileNames(profileIndex);
        const auto name = white ? tr("Mes parties — Blancs") : tr("Mes parties — Noirs");
        // Jusqu'à quatre cents recherches dans la bibliothèque : hors du fil de l'interface.
        startRepertoireTask("Création du répertoire…", [=](auto &db, const auto &progress) {
            t64::Game game;
            // En largeur, chemin par chemin : un nœud de la partie par position retenue.
            std::vector<std::pair<int, QStringList>> queue{{0, {}}};
            int added = 0;
            for (size_t at = 0; at < queue.size() && added < 400; ++at) {
                if (!progress(added))
                    throw std::runtime_error("Traitement du répertoire annulé.");
                const auto [node, path] = queue[at];
                if (path.size() >= plies)
                    continue;
                const auto tree = db.opponentTree(names, white, path);
                const auto moves = tree["moves"].toList();
                const bool mine = tree["hisTurn"].toBool();
                for (int i = 0; i < moves.size() && i < (mine ? 1 : 4); ++i) {
                    const auto m = moves[i].toMap();
                    if (m["games"].toInt() < minGames)
                        break; // triés par fréquence : les suivants sont plus rares encore
                    const int child = game.play(node, m["uci"].toString().toStdString());
                    queue.push_back({child, path + QStringList{m["uci"].toString()}});
                    ++added;
                }
            }
            if (!added)
                throw std::runtime_error(
                    tr("Pas assez de parties avec cette couleur pour bâtir un répertoire.").toStdString());
            RepertoireResult result;
            result.selected = db.createRepertoire(name, white, game, progress);
            result.message = counted(tr("Répertoire « %1 » créé : %n coup(s).", nullptr, added).arg(name));
            return result;
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

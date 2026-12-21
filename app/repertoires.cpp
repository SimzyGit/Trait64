// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "move_notation.h"
#include <algorithm>

namespace {
QString qs(const std::string &text) { return QString::fromStdString(text); }
} // namespace

namespace {
void require(bool ok, const QString &error) {
    if (!ok)
        throw std::runtime_error(error.toStdString());
}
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
                    repertoireState_["chess960"].toBool() == game_.chess960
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
    } catch (const std::exception &) {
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

void Controller::startRepertoireTraining(qint64 id, bool includeFuture) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        const auto exercise = db_->nextRepertoirePosition(id, includeFuture);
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
    for (const auto &value : repertoireExercise_["answers"].toList())
        if (value.toMap()["uci"] == uci)
            accepted = value.toMap();
    if (accepted.isEmpty()) {
        trainingFailed_ = true;
        emit message(tr("Ce coup ne figure pas dans les réponses préparées. Réessayez ; cela ne signifie pas "
                        "qu’il est mauvais."));
        return true;
    }
    auto candidate = game_;
    const auto node = candidate.play(node_, uci.toStdString());
    candidate.nodes[node].comment = accepted["note"].toString().toStdString();
    db_->reviewRepertoire(repertoireExercise_["repertoire"].toLongLong(),
                          repertoireExercise_["fen"].toString(), !trainingFailed_);
    game_ = std::move(candidate);
    node_ = node;
    selected_ = -1;
    solutionIndex_ = 1;
    trainingComplete_ = true;
    refreshRepertoires();
    refresh();
    emit message(trainingFailed_ ? tr("Position terminée. Nouveau rappel programmé demain.")
                                 : tr("Coup du répertoire retrouvé. Prochaine révision programmée."));
    return true;
}

QVariantMap Controller::repertoireExit() const {
    try {
        std::vector<int> path;
        for (int n = node_; n > 0; n = game_.nodes[size_t(n)].parent)
            path.push_back(n);
        std::reverse(path.begin(), path.end());
        if (path.empty())
            return {};
        QVariantMap best;
        int bestDepth = 0;
        for (const auto &value : db_->repertoires()) {
            const auto rep = value.toMap();
            const auto id = rep["id"].toLongLong();
            const bool repWhite = rep["white"].toBool();
            int depth = 0;
            QVariantMap found;
            for (size_t i = 0; i <= path.size(); ++i) {
                const int before = i == 0 ? 0 : path[i - 1];
                const auto fen = qs(game_.nodes[size_t(before)].fen);
                const auto moves = db_->repertoireMoves(id, fen);
                if (moves.isEmpty())
                    break; // le répertoire s'arrête ici : pas une sortie
                QStringList expected;
                bool played = false;
                const bool whiteToMove = fen.contains(" w ");
                const auto board = game_.boardAt(before);
                const auto number = QString::number(board.fullMoveNumber()) + (whiteToMove ? ". " : "… ");
                for (const auto &m : moves) {
                    expected << number + t64::displaySan(m.toMap()["san"].toString().toStdString(), frenchNotation());
                    played = played || (i < path.size() && m.toMap()["uci"].toString() == qs(game_.nodes[size_t(path[i])].uci));
                }
                if (i == path.size()) { // encore dans le répertoire : la suite prévue
                    found = {{"inside", true}, {"expected", expected}, {"mine", whiteToMove == repWhite}};
                    break;
                }
                if (!played) {
                    found = {{"inside", false}, {"expected", expected}, {"mine", whiteToMove == repWhite},
                             {"move", number + t64::displaySan(game_.nodes[size_t(path[i])].san, frenchNotation())}};
                    break;
                }
                ++depth;
            }
            if (!found.isEmpty() && (best.isEmpty() || depth > bestDepth)) {
                bestDepth = depth;
                best = found;
                best["name"] = rep["name"];
                best["white"] = repWhite;
                best["ply"] = depth + 1;
            }
        }
        return best;
    } catch (const std::exception &) {
        return {};
    }
}

void Controller::buildRepertoireFromGames(int profileIndex, bool white, int plies, int minGames) {
    try {
        const auto all = profiles();
        if (profileIndex < 0 || profileIndex >= all.size())
            throw std::runtime_error(tr("Créez d’abord un profil avec vos comptes.").toStdString());
        auto names = profileAccountNames(profileIndex);
        if (const auto own = all[profileIndex].toMap()["name"].toString().trimmed();
            !own.isEmpty() && !names.contains(own, Qt::CaseInsensitive))
            names << own;
        t64::Game game;
        // En largeur, chemin par chemin : un nœud de la partie par position retenue.
        std::vector<std::pair<int, QStringList>> queue{{0, {}}};
        int added = 0;
        for (size_t at = 0; at < queue.size() && added < 400; ++at) {
            const auto [node, path] = queue[at];
            if (path.size() >= plies)
                continue;
            const auto tree = db_->opponentTree(names, white, path);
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
            throw std::runtime_error(tr("Pas assez de parties avec cette couleur pour bâtir un répertoire.").toStdString());
        const auto name = white ? tr("Mes parties — Blancs") : tr("Mes parties — Noirs");
        db_->createRepertoire(name, white, game);
        reloadRepertoires();
        emit message(tr("Répertoire « %1 » créé : %n coup(s).", nullptr, added).arg(name));
    } catch (const std::exception &e) {
        fail(e);
    }
}

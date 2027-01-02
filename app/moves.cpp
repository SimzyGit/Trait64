// SPDX-License-Identifier: AGPL-3.0-or-later
// Jouer et modifier : un clic, un coup, une variante, un commentaire.
#include "controller.h"
#include "helpers.h"
#include "move_notation.h"
#include "tactics.h"
#include "annotations.h"
#include "scheduling.h"
#include <algorithm>
using t64::require;

void Controller::clickSquare(const QString &sq) {
    int index = squareIndex(sq);
    if (index < 0)
        return;
    if (selected_ == index) {
        selected_ = -1;
        refresh();
        return;
    }
    if (premoving()) {
        const auto piece = game_.boardAt(node_).at(chess::Square(index));
        const bool own = piece != chess::Piece::NONE && (piece.color() == chess::Color::WHITE) == humanWhite_;
        if (!own && selected_ >= 0)
            setPremove(selected_, index);
        else {
            // Toucher une autre pièce la choisit ; toucher ailleurs annule le coup prévu.
            premoveFrom_ = premoveTo_ = -1;
            selected_ = own ? index : -1;
            refresh();
        }
        return;
    }
    if (selected_ >= 0) {
        const auto from = squareName(selected_);
        auto b = game_.boardAt(node_);
        auto p = b.at(chess::Square(index));
        if (p == chess::Piece::NONE || p.color() != b.sideToMove() ||
            (game_.chess960 && b.at(chess::Square(selected_)).type() == chess::PieceType::KING &&
             p.type() == chess::PieceType::ROOK)) {
            tryMove(from, sq);
            return;
        }
    }
    const auto b = game_.boardAt(node_);
    auto p = b.at(chess::Square(index));
    if (p != chess::Piece::NONE && p.color() == b.sideToMove())
        selected_ = index;
    else
        selected_ = -1;
    refresh();
}
void Controller::tryMove(const QString &from, const QString &to) {
    if (squareIndex(from) < 0 || squareIndex(to) < 0)
        return;
    if (premoving()) {
        setPremove(squareIndex(from), squareIndex(to));
        return;
    }
    auto b = game_.boardAt(node_);
    chess::Movelist list;
    chess::movegen::legalmoves(list, b);
    QStringList candidates;
    for (auto m : list) {
        auto u = qs(chess::uci::moveToUci(m, game_.chess960));
        if (u.left(4) == from + to)
            candidates << u;
    }
    if (candidates.size() > 1) {
        emit promotionNeeded(from + to);
        return;
    }
    if (candidates.size() == 1)
        move(candidates[0]);
    else {
        selected_ = -1;
        refresh();
        emit message(tr("Ce coup n’est pas légal."));
    }
}
void Controller::move(const QString &uci) {
    try {
        if (playRepertoireAnswer(uci))
            return;
        if (playing_) {
            auto b = game_.boardAt(node_);
            require((b.sideToMove() == chess::Color::WHITE) == humanWhite_, "Le moteur réfléchit.");
            if (duoRefuses(uci)) {
                selected_ = -1;
                return refresh();
            }
        }
        require(nearbyAnswering_ || !nearbyWaits(), "Votre adversaire réfléchit.");
        require(team_.moving || !team_.active || !localGame_ || !team_.names[size_t(teamSeat())].isEmpty(), "C’est à Maia de jouer.");
        if (questions_) {
            if (trainingComplete_ || solutionIndex_ >= solution_.size() || !question_)
                return;
            // Toute réponse à points de l'entraîneur est bonne ; chaque essai manqué et chaque
            // indice coûtent un point, et le troisième essai manqué donne la réponse.
            const auto &answers = question_->answers;
            const auto answer = std::find_if(answers.begin(), answers.end(), [&](const t64::TrainingAnswer &a) {
                return a.points > 0 && QString::fromStdString(a.uci) == uci;
            });
            int best = 0;
            for (const auto &each : answers)
                best = std::max(best, each.points);
            ++questionTries_;
            if (answer == answers.end() && questionTries_ < 3 && uci != "0000") {
                const auto why = questionMistake(uci);
                emit message(tr("Ce n’est pas ce coup.") + (why.isEmpty() ? "" : " " + why) + " " +
                             counted(tr("Encore %n essai(s).", nullptr, 3 - questionTries_)));
                refresh();
                return;
            }
            const int points =
                answer == answers.end() ? 0 : std::max(0, answer->points - (questionTries_ - 1) - hintsUsed_);
            guessFound_ += points;
            guessAsked_ += best;
            const auto mainSan = moveText(beforeTraining_.nodes[beforeTraining_.mainline()[solutionIndex_ + 1]].san);
            if (answer == answers.end()) {
                // Le commentateur peut préférer un autre coup que celui de la partie.
                const auto top = std::max_element(answers.begin(), answers.end(),
                                                  [](const auto &x, const auto &y) { return x.points < y.points; });
                const auto main = std::find_if(answers.begin(), answers.end(), [&](const t64::TrainingAnswer &a) {
                    return QString::fromStdString(a.uci) == solution_[solutionIndex_];
                });
                const auto board = game_.boardAt(node_);
                emit message(tr("Le coup à trouver était %1.")
                                 .arg(main->points < top->points
                                          ? moveText(chess::uci::moveToSan(board, chess::uci::uciToMove(board, top->uci)))
                                          : mainSan));
            }
            else if (QString::fromStdString(answer->uci) != solution_[solutionIndex_])
                emit message(tr("Bonne réponse.") +
                             (answer->feedback.empty() ? "" : " " + QString::fromStdString(answer->feedback)) + " " +
                             tr("L’étude continue par %1.").arg(mainSan));
            else if (!answer->feedback.empty())
                emit message(QString::fromStdString(answer->feedback));
            advanceQuestions();
            return;
        }
        if (guessing_) {
            if (trainingComplete_ || solutionIndex_ >= solution_.size())
                return;
            // Un seul essai : trouvé ou non, c'est le coup de la partie qui est joué, puis
            // la réponse adverse. On compare ce que l'on a cherché, pas ce que l'on a répété.
            const auto expected = solution_[solutionIndex_];
            const bool found = uci == expected;
            ++guessAsked_;
            guessFound_ += found;
            node_ = game_.play(node_, expected.toStdString());
            copyGuessComment(node_, solutionIndex_);
            const auto played = moveText(game_.nodes[node_].san);
            ++solutionIndex_;
            if (solutionIndex_ < solution_.size()) {
                node_ = game_.play(node_, solution_[solutionIndex_].toStdString());
                copyGuessComment(node_, solutionIndex_);
                ++solutionIndex_;
            }
            trainingComplete_ = solutionIndex_ >= solution_.size();
            selected_ = -1;
            refresh();
            if (trainingComplete_)
                emit message(
                    counted(tr("Partie terminée : %1 coup(s) trouvé(s) sur %2.").arg(guessFound_).arg(guessAsked_)));
            else if (!found)
                emit message(tr("Le coup de la partie était %1.").arg(played));
            return;
        }
        if (trainingActive()) {
            if (trainingComplete_)
                return;
            const bool mate = acceptPuzzleMate(uci);
            if (!mate && (solutionIndex_ >= solution_.size() || uci != solution_[solutionIndex_])) {
                trainingFailed_ = true;
                if (rushActive() && puzzleId_) {
                    selected_ = -1;
                    QString answer = solution_.value(solutionIndex_);
                    try {
                        auto copy = game_;
                        answer = moveText(copy.nodes[size_t(copy.play(node_, answer.toStdString()))].san);
                    } catch (...) {
                    }
                    emit message(tr("Raté : la solution était %1.").arg(answer));
                    rushMiss();
                    refresh();
                    return;
                }
                if (seriesStrict()) { // à l'examen, une seule réponse
                    selected_ = -1;
                    skipPuzzle();
                    return;
                }
                // Le parcours après une erreur : le coup tenté, ce qui le punit tout de suite
                // (un mat, sinon la meilleure prise), puis réessayer ou continuer.
                trainingMistake_.clear();
                try {
                    auto copy = game_;
                    const int tried = copy.play(node_, uci.toStdString());
                    int gain = 0;
                    bool mated = false;
                    const auto reply =
                        QString::fromStdString(t64::immediateRefutation(copy.boardAt(tried), &gain, &mated));
                    QVariantList marks{
                        QVariantMap{{"from", uci.left(2)}, {"to", uci.mid(2, 2)}, {"color", "#d75050"}}};
                    QString note;
                    if (!reply.isEmpty()) {
                        const auto answer = moveText(copy.nodes[copy.play(tried, reply.toStdString())].san);
                        marks << QVariantMap{
                            {"from", reply.left(2)}, {"to", reply.mid(2, 2)}, {"color", "#e08a2b"}};
                        note = mated ? tr("%1 ? %2 donne mat.").arg(moveText(copy.nodes[tried].san), answer)
                                     : counted(tr("%1 ? %2 gagne %3 point(s) de matériel.")
                                           .arg(moveText(copy.nodes[tried].san), answer)
                                           .arg(gain));
                    } else
                        note = tr("%1 n’est pas puni tout de suite, mais la solution est plus forte.")
                                   .arg(moveText(copy.nodes[tried].san));
                    trainingMistake_ = {{"move", uci}, {"reply", reply}, {"note", note}, {"marks", marks}};
                } catch (...) {
                    // L'explication est un plus : sans elle, la faute reste signalée.
                }
                refresh();
                emit message(puzzleId_ ? tr("Pas le bon coup. Essaie encore.")
                                       : tr("Ce n’est pas le coup du répertoire. Essaie encore."));
                return;
            }
            trainingMistake_.clear();
            node_ = game_.play(node_, uci.toStdString());
            ++solutionIndex_;
            if (solutionIndex_ < solution_.size()) {
                node_ = game_.play(node_, solution_[solutionIndex_].toStdString());
                ++solutionIndex_;
            }
            if (solutionIndex_ >= solution_.size() && puzzleId_) {
                trainingComplete_ = true;
                finishPuzzle();
            } else if (solutionIndex_ >= solution_.size()) {
                trainingComplete_ = true;
                db_->review(cardId_, !trainingFailed_);
                refreshLibrary();
                emit message(trainingFailed_ ? tr("Ligne terminée. Nouvelle révision demain.")
                                             : tr("Bien joué ! La prochaine révision est programmée."));
            }
            selected_ = -1;
            refresh();
            return;
        }
        if (clockRunning_) {
            tickClock();
            if (!clockRunning_)
                return;
        }
        const bool white = game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
        auto candidate = game_;
        const int target = candidate.play(node_, uci.toStdString());
        remember();
        game_ = std::move(candidate);
        node_ = target;
        clearReview();
        afterClockMove(white);
        selected_ = -1;
        refresh(true);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::navigate(int node) {
    if (trainingActive())
        return;
    if (node < 0 || node >= int(game_.nodes.size()))
        return;
    for (int n = node; n > 0; n = game_.nodes[n].parent) {
        int p = game_.nodes[n].parent;
        if (p < 0 || std::find(game_.nodes[p].children.begin(), game_.nodes[p].children.end(), n) ==
                         game_.nodes[p].children.end())
            return;
    }
    commentNode_ = -1;
    playing_ = false;
    localGame_ = false;
    clockRunning_ = false;
    clock_.stop();
    engine_.stop();
    node_ = node;
    selected_ = -1;
    forkChoice_ = 0;
    // Les lignes de la position quittée restent, estompées, jusqu'aux nouvelles : les
    // effacer laissait le panneau vide à chaque coup.
    refresh();
    autosave_.start();
}
void Controller::step(int direction) {
    if (direction == -2)
        navigate(0);
    else if (direction == -1 && node_ > 0)
        navigate(game_.nodes[node_].parent);
    else if (direction == 1 && !game_.nodes[node_].children.empty()) {
        const auto &children = game_.nodes[node_].children;
        navigate(children[std::clamp(forkChoice_, 0, int(children.size()) - 1)]);
    }
    else if (direction == 2) {
        int n = node_;
        while (!game_.nodes[n].children.empty())
            n = game_.nodes[n].children[0];
        navigate(n);
    }
}
// Haut et bas passent d'une variante à sa voisine : les coups qui répondent à la même
// position, dans l'ordre où la notation les montre.
void Controller::stepVariation(int delta) {
    if (trainingActive())
        return;
    // À une bifurcation, ↑ et ↓ choisissent le coup que → jouera, sans quitter la position.
    if (const auto &children = game_.nodes[node_].children; children.size() > 1) {
        const int count = int(children.size());
        forkChoice_ = ((forkChoice_ + delta) % count + count) % count;
        refresh();
        return;
    }
    if (node_ <= 0)
        return;
    const auto &siblings = game_.nodes[game_.nodes[node_].parent].children;
    const auto here = std::find(siblings.begin(), siblings.end(), node_) - siblings.begin();
    const auto next = here + delta;
    if (next >= 0 && next < std::ssize(siblings))
        navigate(siblings[next]);
}
void Controller::flip() {
    flipped_ = !flipped_;
    settings_.setValue("flipped", flipped_);
    refresh();
}
void Controller::setComment(const QString &comment) {
    if (trainingActive())
        return;
    // Les marques cachées à l'éditeur (titre, question) restent en tête du commentaire.
    const auto markers = t64::commentMarkers(qs(game_.nodes[node_].comment));
    const auto full = markers.isEmpty() ? comment : markers + ' ' + comment;
    if (game_.nodes[node_].comment == full.toStdString())
        return;
    if (commentNode_ != node_ || !commentEdit_.isValid() || commentEdit_.elapsed() > 1200) {
        remember();
        commentNode_ = node_;
    }
    commentEdit_.restart();
    game_.nodes[node_].comment = full.left(100000).trimmed().toStdString();
    refresh(true);
}
void Controller::setNag(int nag) {
    if (trainingActive())
        return;
    remember();
    // Un symbole par famille : celui du coup (1 à 7) et celui de la position (10 à 19)
    // remplacent leur précédent ; les autres (initiative, attaque, nouveauté…) se posent
    // et s'ôtent un à un. 0 efface tout, sauf un diagramme posé après le coup.
    auto &nags = game_.nodes[node_].nags;
    const auto family = [](int n) { return n >= 1 && n <= 7 ? 1 : n >= 10 && n <= 19 ? 2 : 3; };
    const bool diagram = t64::hasDiagram(game_.nodes[node_]);
    std::erase(nags, t64::diagramNag);
    if (nag <= 0 || nag > 255 || nag == t64::diagramNag)
        nags.clear();
    else if (std::find(nags.begin(), nags.end(), nag) != nags.end())
        std::erase(nags, nag);
    else {
        if (family(nag) != 3)
            std::erase_if(nags, [&](int n) { return family(n) == family(nag); });
        nags.push_back(nag);
        // Le coup d'abord, puis la position, puis le reste : l'ordre où on les lit.
        std::stable_sort(nags.begin(), nags.end(), [&](int a, int b) { return family(a) < family(b); });
    }
    if (diagram)
        nags.push_back(t64::diagramNag);
    refresh(true);
}
void Controller::setTags(const QVariantMap &tags) {
    if (trainingActive())
        return;
    if (tags.contains("Result") &&
        !QStringList{"*", "1-0", "0-1", "1/2-1/2"}.contains(tags["Result"].toString())) {
        emit message(tr("Résultat invalide : utilisez *, 1-0, 0-1 ou 1/2-1/2."), true);
        return;
    }
    remember();
    for (const auto &key : QStringList{"White", "Black", "Event", "Site", "Date", "Round", "Result", "ECO",
                                       "WhiteElo", "BlackElo", "Annotator"})
        if (tags.contains(key))
            game_.tags[key.toStdString()] = tags[key].toString().left(1000).toStdString();
    refresh(true);
}
void Controller::promote() {
    try {
        if (trainingActive())
            return;
        remember();
        game_.promote(node_);
        clearReview();
        refresh(true);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::deleteVariation() {
    try {
        if (trainingActive())
            return;
        require(node_ > 0, "La position initiale ne peut pas être supprimée.");
        remember();
        clearReview();
        int parent = game_.nodes[node_].parent;
        game_.removeVariation(node_);
        node_ = parent;
        refresh(true);
        emit message(tr("Coup supprimé avec sa suite. Ctrl+Z pour annuler."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

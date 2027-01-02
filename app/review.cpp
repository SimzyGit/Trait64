// SPDX-License-Identifier: AGPL-3.0-or-later
// Le bilan d'une partie : la file des positions, le jugement de chaque coup, son explication.
#include "controller.h"
#include "helpers.h"
#include "accuracy.h"
#include "diagram_reader.h"
#include "explanation.h"
#include "move_notation.h"
#include "structure.h"
#include <QRegularExpression>
#include <algorithm>
using t64::require;

QVariantMap Controller::reviewState() const {
    const int n = int(reviewNodes_.size());
    // La profondeur réellement atteinte, en moyenne : c'est elle qui dit ce que vaut le
    // bilan, bien plus que la consigne.
    int searched = 0, depths = 0;
    for (const auto &value : reviewScores_)
        if (const int depth = value.toMap()["depth"].toInt(); depth > 0) {
            depths += depth;
            ++searched;
        }
    const QVariant reachedDepth = searched ? QVariant(qRound(10.0 * depths / searched) / 10.) : QVariant();
    return {{"running", reviewing_},
            {"done", reviewDone_},
            {"total", reviewTwoPasses_ && n > 1 ? 2 * n : n},
            {"pass", reviewPass_ + 1},
            {"passes", reviewTwoPasses_ ? 2 : 1},
            {"error", reviewError_},
            {"milliseconds", reviewMilliseconds_},
            {"depth", reviewDepth_},
            {"reachedDepth", reachedDepth}};
}
void Controller::analyseGame(int milliseconds, bool twoPasses, int depth) {
    if (trainingActive())
        return;
    cancelReview();
    stopPlaying();
    review_.clear();
    reviewQuality_.clear();
    reviewError_.clear();
    if (opinionKey_.isEmpty()) {
        firstOpinion_.reset();
        opinion_.clear();
        reviewGame_ = game_;
    }
    ++reviewEpoch_;
    reviewNodes_ = reviewGame_.mainline();
    reviewScores_ = QVariantList(int(reviewNodes_.size()));
    reviewIndex_ = 0;
    reviewPass_ = 0;
    reviewDone_ = 0;
    reviewTwoPasses_ = twoPasses;
    reviewMilliseconds_ = std::clamp(milliseconds, 100, 60000);
    reviewDepth_ = std::clamp(depth, 0, 60);
    reviewing_ = true;
    const auto setup = engineSetup(opinionKey_.isEmpty() ? settings_.value("reviewEngine").toString() : opinionKey_);
    const auto path = setup["enginePath"].toString();
    // Lc0 et Maia comptent leur profondeur autrement : ils n'atteignent jamais 22, et chaque
    // position irait au bout du plafond. Celui des bilans en file leur suffit.
    if (reviewDepth_ > 0 && QFileInfo(path).fileName().contains("lc0", Qt::CaseInsensitive))
        reviewMilliseconds_ = std::min(reviewMilliseconds_, reviewTimeCeiling(reviewDepth_));
    auto options = setup["uciOptions"].toMap();
    options["UCI_LimitStrength"] = false;
    reviewer_.start(path, setup["threads"].toInt(), setup["hash"].toInt(), 1, 20, setup["syzygyPath"].toString(), options);
    if (reviewing_)
        requestReviewPosition();
    emit reviewChanged();
}
void Controller::cancelReview() {
    if (!reviewing_)
        return;
    reviewing_ = false;
    ++reviewEpoch_;
    reviewer_.stop();
    reviewError_ = firstOpinion_ ? "Second avis interrompu." : "Analyse interrompue ; résultats partiels conservés.";
    settleOpinion(false);
    emit reviewChanged();
}
t64::Effort Controller::reviewEffort(int index) const {
    const auto score = [&](int at) -> std::optional<double> {
        const auto row = reviewScores_.value(at).toMap();
        if (row.isEmpty())
            return {};
        return row["scoreType"] == "cp" ? row["cp"].toDouble() : row["score"].toDouble() * 100;
    };
    return t64::searchEffort(score(index - 1), score(index), score(index + 1));
}
void Controller::requestReviewPosition() {
    if (!reviewing_)
        return;
    const int n = int(reviewNodes_.size());
    if (reviewPass_ == 0 && reviewIndex_ >= n && reviewTwoPasses_ && n > 1) {
        // Second pass, from the end: positions near the end are now in the engine's hash,
        // so every earlier position is searched with what was learnt about its future.
        reviewPass_ = 1;
        reviewIndex_ = n - 1;
        emit reviewChanged();
    }
    if ((reviewPass_ == 0 && reviewIndex_ >= n) || (reviewPass_ == 1 && reviewIndex_ < 0)) {
        reviewing_ = false;
        reviewer_.shutdown();
        settleOpinion(true);
        emit reviewChanged();
        emit message(reviewTwoPasses_ ? tr("Bilan terminé (début → fin, puis fin → début).")
                                      : tr("Analyse de la ligne principale terminée."));
        return;
    }
    const int node = reviewNodes_[reviewIndex_];
    auto board = reviewGame_.boardAt(node);
    auto end = t64::gameResult(board);
    if (end.first == chess::GameResultReason::CHECKMATE || end.first == chess::GameResultReason::STALEMATE ||
        end.first == chess::GameResultReason::INSUFFICIENT_MATERIAL) {
        double score = end.first == chess::GameResultReason::CHECKMATE
                           ? (board.sideToMove() == chess::Color::WHITE ? -100. : 100.)
                           : 0.;
        const auto fen = qs(reviewGame_.nodes[node].fen);
        const int epoch = reviewEpoch_;
        QTimer::singleShot(0, this, [this, fen, epoch, score] {
            if (epoch != reviewEpoch_)
                return;
            finishReviewPosition(fen, {QVariantMap{{"score", score},
                                                   {"scoreType", score == 0 ? "cp" : "mate"},
                                                   {"cp", score == 0 ? QVariant(0) : QVariant()},
                                                   {"mate", score == 0 ? QVariant() : QVariant(0)},
                                                   {"eval", score == 0  ? "0.00"
                                                            : score > 0 ? "+M0"
                                                                        : "−M0"},
                                                   {"depth", 0},
                                                   {"uci", ""},
                                                   {"bound", false}}});
        });
        return;
    }
    // The first of two passes is a quick sketch (a third of the budget); the second is the full search,
    // qui passe plus de temps là où l'esquisse a vu l'évaluation bouger, et moins là où rien ne change.
    const auto effort = reviewPass_ == 1 && settings_.value("smartReview", true).toBool() ? reviewEffort(reviewIndex_)
                                                                                          : t64::Effort::Normal;
    const int budget = reviewTwoPasses_ && reviewPass_ == 0 ? std::max(100, reviewMilliseconds_ / 3)
                       : effort == t64::Effort::Critical    ? std::min(60000, reviewMilliseconds_ * 2)
                       : effort == t64::Effort::Quiet && !reviewDepth_ ? std::max(100, reviewMilliseconds_ / 2)
                                                            : reviewMilliseconds_;
    if (reviewDepth_ > 0) {
        // Une profondeur visée, comme l'analyse de Lichess : le premier passage esquisse
        // six demi-coups moins loin, le second va au bout, la table de hachage aidant, et
        // deux demi-coups plus loin dans les moments critiques. Jamais moins que demandé.
        const int target =
            reviewTwoPasses_ && reviewPass_ == 0 ? std::max(8, reviewDepth_ - 6)
                                                 : reviewDepth_ + (effort == t64::Effort::Critical ? 2 : 0);
        reviewer_.analyseToDepth(qs(reviewGame_.nodes[node].fen), uciPosition(reviewGame_, node), target, budget,
                                 reviewGame_.chess960);
    } else
        reviewer_.analyse(qs(reviewGame_.nodes[node].fen), uciPosition(reviewGame_, node), true, budget, 24,
                          reviewGame_.chess960);
}
void Controller::rebuildReview() {
    // One row per move whose position before and after are both evaluated.
    review_.clear();
    reviewQuality_.clear();
    // Évaluations de la ligne principale, remises dans la forme que le module de calcul
    // attend. Les séquences de mat n'y entrent pas : une évaluation en nombre de coups
    // avant mat ne se convertit pas en chances de gain.
    std::vector<t64::NodeScore> scores(reviewScores_.size());
    for (int i = 0; i < reviewScores_.size(); ++i) {
        const auto entry = reviewScores_[i].toMap();
        if (entry.isEmpty() || entry["scoreType"] != "cp")
            continue;
        scores[i] = {true, entry["cp"].toDouble()};
    }
    // La perte du coup d'avant, celui de l'adversaire : une faute qui ne la punit pas
    // est une occasion manquée, comme dans le bilan de Lichess.
    double opponentLoss = 0;
    for (int i = 1; i < int(reviewNodes_.size()); ++i) {
        const auto previous = reviewScores_[i - 1].toMap(), score = reviewScores_[i].toMap();
        if (previous.isEmpty() || score.isEmpty()) {
            opponentLoss = 0;
            continue;
        }
        const int node = reviewNodes_[i], parent = reviewNodes_[i - 1];
        const bool white = reviewGame_.boardAt(parent).sideToMove() == chess::Color::WHITE;
        const bool lossKnown = previous["scoreType"] == "cp" && score["scoreType"] == "cp";
        const double loss =
            lossKnown ? std::max(0., (previous["cp"].toDouble() - score["cp"].toDouble()) * (white ? 1 : -1))
                      : 0.;
        QString label = !lossKnown    ? "Séquence de mat"
                        : loss >= 250 ? "Gaffe"
                        : loss >= 100 ? "Erreur"
                        : loss >= 50  ? "Imprécision"
                                      : "Correct";
        // Le point coloré de l'analyse, à la manière de ChessBase. Les seuils vivent
        // dans accuracy.cpp, avec la précision : une seule table pour les deux.
        const bool playedBest = !previous["uci"].toString().isEmpty() &&
                                previous["uci"].toString() == qs(reviewGame_.nodes[node].uci);
        const char *quality = t64::moveQuality(loss, lossKnown, playedBest);
        // Un sacrifice : le coup offre au moins deux points, et l'évaluation ne baisse pas.
        int offered = 0;
        if (lossKnown && loss >= 100 && opponentLoss >= 100)
            label = "Occasion manquée";
        opponentLoss = lossKnown ? loss : 0;
        if (lossKnown && loss < 50) {
            const auto before = reviewGame_.boardAt(parent);
            offered =
                t64::offeredMaterial(before, chess::uci::uciToMove(before, reviewGame_.nodes[node].uci));
            if (offered >= 2)
                label = "Sacrifice";
        }
        reviewQuality_[QString::number(node)] = QString::fromLatin1(quality);
        QVariant mark;
        if (lossKnown) {
            // Les évaluations sont comptées du point de vue des Blancs : on les retourne
            // pour celui qui joue, car ce sont ses chances de gain qui le notent.
            const double sign = white ? 1 : -1;
            mark = qRound(10 * t64::moveAccuracy(t64::winPercent(previous["cp"].toDouble() * sign),
                                                 t64::winPercent(score["cp"].toDouble() * sign))) /
                   10.;
        }
        review_ << QVariantMap{{"node", node},
                               {"parent", parent},
                               {"move", qs(reviewGame_.nodes[node].san)},
                               {"white", white},
                               {"score", score["score"]},
                               {"eval", score["eval"]},
                               {"loss", lossKnown ? QVariant(qRound(loss)) : QVariant()},
                               {"lossKnown", lossKnown},
                               {"scoreType", score["scoreType"]},
                               {"label", label},
                               {"sacrifice", offered >= 2 ? offered : 0},
                               {"quality", QString::fromLatin1(quality)},
                               {"accuracy", mark},
                               {"best", previous["uci"]},
                               {"played", qs(reviewGame_.nodes[node].uci)},
                               {"reply", score["uci"]},
                               {"variant960", reviewGame_.chess960},
                               {"beforeEval", previous["eval"]},
                               {"beforeDepth", previous["depth"]},
                               {"engine", reviewer_.name()},
                               {"milliseconds", reviewMilliseconds_},
                               {"pass", score["pass"]},
                               {"fen", qs(reviewGame_.nodes[parent].fen)},
                               {"depth", score["depth"]}};
    }
    const auto summary = t64::summarize(reviewGame_, reviewNodes_, scores);
    const char *keys[] = {"opening", "middlegame", "endgame", "all"};
    reviewAccuracy_.clear();
    for (int side = 0; side < 2; ++side) {
        // -1 se lit « pas mesurable » : une phase que la partie n'a pas atteinte, ou dont
        // aucun coup n'a reçu d'évaluation exacte des deux côtés.
        auto reading = [](double value) {
            return value < 0 ? QVariant() : QVariant(qRound(value * 10) / 10.);
        };
        QVariantMap side_;
        for (int part = 0; part < 3; ++part) {
            side_[keys[part]] = reading(summary.phase[side][part]);
            side_[QString(keys[part]) + "Moves"] = summary.moves[side][part];
        }
        side_["all"] = reading(summary.all[side]);
        side_["allMoves"] = summary.moves[side][3];
        side_["blunders"] = summary.blunders[side];
        side_["mistakes"] = summary.mistakes[side];
        side_["inaccuracies"] = summary.inaccuracies[side];
        reviewAccuracy_[side == 0 ? "white" : "black"] = side_;
    }
    // Le récit de la partie : où elle se décide. La sortie d'ouverture dit qui en sort
    // mieux, les moments clés les coups qui font basculer les chances, chacun avec le
    // coup que le moteur préférait. Le texte est écrit par l'interface, dans sa langue.
    QVariantList moments;
    for (const auto &moment : t64::keyMoments(reviewGame_, reviewNodes_, scores)) {
        const int node = reviewNodes_[size_t(moment.index)], parent = reviewNodes_[size_t(moment.index - 1)];
        const auto board = reviewGame_.boardAt(parent);
        const auto number = QString::number(board.fullMoveNumber()) + (moment.side == 0 ? ". " : "... ");
        QString best;
        const auto bestUci = reviewScores_[moment.index - 1].toMap()["uci"].toString();
        if (!bestUci.isEmpty()) {
            const auto move = chess::uci::uciToMove(board, bestUci.toStdString());
            if (move != chess::Move::NO_MOVE)
                best = number + t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation());
        }
        moments << QVariantMap{{"node", node},
                               {"side", moment.side == 0 ? "white" : "black"},
                               {"move", number + t64::displaySan(reviewGame_.nodes[size_t(node)].san, frenchNotation())},
                               {"best", best},
                               {"before", qRound(moment.before)},
                               {"after", qRound(moment.after)}};
    }
    const auto &opening = summary.skills[0].openingExit;
    reviewAccuracy_["story"] = QVariantMap{
        {"moments", moments},
        {"openingExit", opening < 0 ? QVariant() : QVariant(qRound(opening))},
        {"result", qs(reviewGame_.tags.count("Result") ? reviewGame_.tags.at("Result") : std::string("*"))},
        {"whiteWinning", summary.skills[0].winning},
        {"blackWinning", summary.skills[1].winning}};
}
void Controller::finishReviewPosition(const QString &fen, const QVariantList &lines) {
    if (!reviewing_ || reviewIndex_ < 0 || reviewIndex_ >= int(reviewNodes_.size()) ||
        fen != qs(reviewGame_.nodes[reviewNodes_[reviewIndex_]].fen))
        return;
    if (lines.empty() || lines.first().toMap()["bound"].toBool()) {
        // A second-pass miss keeps the first pass's figure instead of stopping the review.
        if (reviewPass_ == 1 && !reviewScores_[reviewIndex_].toMap().isEmpty()) {
            --reviewIndex_;
            ++reviewDone_;
        } else {
            reviewing_ = false;
            reviewError_ =
                "Le moteur n’a pas fourni une évaluation exacte ; relancez avec davantage de temps.";
            settleOpinion(false);
            emit reviewChanged();
            return;
        }
    } else {
        auto score = lines.first().toMap();
        score["pass"] = reviewPass_ + 1;
        reviewScores_[reviewIndex_] = score;
        rebuildReview();
        reviewPass_ == 0 ? ++reviewIndex_ : --reviewIndex_;
        ++reviewDone_;
    }
    emit reviewChanged();
    const int epoch = reviewEpoch_;
    QTimer::singleShot(0, this, [this, epoch] {
        if (epoch == reviewEpoch_)
            requestReviewPosition();
    });
}
QVariantMap Controller::explainReview(int index, bool alternative) const {
    try {
        require(index >= 0 && index < review_.size(), "Sélectionnez un coup analysé.");
        const auto row = review_[index].toMap();
        require(!row["played"].toString().isEmpty(), "Relancez le bilan pour obtenir les suites.");
        return explainRow(row, alternative);
    } catch (const std::exception &e) {
        return {{"available", false}, {"error", QString::fromUtf8(e.what())}};
    }
}
// `row` : {fen, variant960, played, reply, best}, les suites en UCI.
QVariantMap Controller::explainRow(const QVariantMap &row, bool alternative) const {
    try {
        QStringList line =
            (alternative ? row["best"].toString() : row["played"].toString() + " " + row["reply"].toString())
                .split(' ', Qt::SkipEmptyParts);
        require(!line.empty(), "Aucune suite moteur disponible pour cette position.");
        const bool truncated = line.size() > 128;
        line = line.mid(0, 128);
        std::vector<std::string> moves;
        for (const auto &move : line)
            moves.push_back(move.toStdString());
        const auto facts = t64::explainLine(
            t64::checkedBoard(row["fen"].toString().toStdString(), row["variant960"].toBool()), moves);
        const QStringList names{tr("pion"), tr("cavalier"), tr("fou"), tr("tour"), tr("dame"), tr("roi"), ""};
        const auto motifName = [](t64::TacticalKind kind) {
            switch (kind) {
            case t64::TacticalKind::Fork:
                return tr("Fourchette / attaque multiple");
            case t64::TacticalKind::AbsolutePin:
                return tr("Clouage au roi (déplacement limité à cet alignement)");
            case t64::TacticalKind::KingSkewer:
                return tr("Enfilade du roi");
            case t64::TacticalKind::DiscoveredCheck:
                return tr("Échec à la découverte");
            case t64::TacticalKind::DoubleCheck:
                return tr("Échec double");
            case t64::TacticalKind::Hanging:
                return tr("Pièce en prise");
            case t64::TacticalKind::DiscoveredAttack:
                return tr("Attaque à la découverte");
            case t64::TacticalKind::MateThreat:
                return tr("Menace de mat en un coup");
            case t64::TacticalKind::Overloaded:
                return tr("Surcharge (seul défenseur de plusieurs pièces attaquées)");
            case t64::TacticalKind::RelativePin:
                return tr("Clouage relatif (une pièce plus chère est derrière)");
            case t64::TacticalKind::Skewer:
                return tr("Enfilade");
            case t64::TacticalKind::TrappedPiece:
                return tr("Pièce enfermée");
            case t64::TacticalKind::PromotionThreat:
                return tr("Menace de promotion");
            case t64::TacticalKind::RemovedDefender:
                return tr("Défenseur éliminé");
            case t64::TacticalKind::Interference:
                return tr("Interception (la ligne du défenseur est coupée)");
            }
            return QString();
        };
        const auto mateName = [](t64::MatePattern pattern) {
            switch (pattern) {
            case t64::MatePattern::None:
                break;
            case t64::MatePattern::Smothered:
                return tr("mat à l’étouffée");
            case t64::MatePattern::Corner:
                return tr("mat du coin");
            case t64::MatePattern::BackRank:
                return tr("mat du couloir");
            case t64::MatePattern::Ladder:
                return tr("mat de l’échelle");
            case t64::MatePattern::BlindSwine:
                return tr("mat des deux tours sur la septième");
            case t64::MatePattern::Arabian:
                return tr("mat arabe");
            case t64::MatePattern::Hook:
                return tr("mat de l’hameçon");
            case t64::MatePattern::Anastasia:
                return tr("mat d’Anastasie");
            case t64::MatePattern::Vukovic:
                return tr("mat de Vuković");
            case t64::MatePattern::Opera:
                return tr("mat de l’opéra");
            case t64::MatePattern::Boden:
                return tr("mat de Boden");
            case t64::MatePattern::DoubleBishop:
                return tr("mat des deux fous");
            case t64::MatePattern::Greco:
                return tr("mat de Greco");
            case t64::MatePattern::Epaulette:
                return tr("mat des épaulettes");
            case t64::MatePattern::Dovetail:
                return tr("mat de Cozio");
            case t64::MatePattern::SwallowTail:
                return tr("mat du guéridon");
            case t64::MatePattern::Lolli:
                return tr("mat de Lolli");
            case t64::MatePattern::Damiano:
                return tr("mat de Damiano");
            case t64::MatePattern::Legal:
                return tr("mat de Légal");
            }
            return QString();
        };
        QVariantList steps;
        for (const auto &move : facts.moves) {
            QStringList events;
            if (move.castle)
                events << tr("Roque : déplacement du roi et de la tour.");
            if (move.captured != chess::PieceType::NONE)
                events << (move.enPassant ? tr("Capture en passant : %1 en %2.") : tr("Capture : %1 en %2."))
                              .arg(names[int(move.captured)], qs(move.captureSquare));
            if (move.promotion != chess::PieceType::NONE)
                events << tr("Promotion en %1.").arg(names[int(move.promotion)]);
            if (move.mate) {
                events << tr("Échec et mat : aucune réponse légale.");
                if (const auto name = mateName(move.pattern); !name.isEmpty())
                    events << tr("Figure connue : %1.").arg(name);
            }
            else if (move.check)
                events << tr("Échec au roi adverse.");
            else if (move.stalemate)
                events << tr("Pat : aucun coup légal, sans échec.");
            if (move.offered >= 2 && !move.mate)
                events << counted(tr("Offre %1 point(s) de matériel.").arg(move.offered));
            for (const auto &tactic : move.tactics) {
                QStringList attackers, targets;
                for (const auto &piece : tactic.attackers)
                    attackers << names[int(piece.type)] + " " + qs(piece.square);
                for (const auto &piece : tactic.targets)
                    targets << names[int(piece.type)] + " " + qs(piece.square);
                const auto label = motifName(tactic.kind);
                events << QString("%1 : %2 → %3.").arg(label, attackers.join(", "), targets.join(", "));
            }
            if (!move.tactics.empty())
                events << tr("Motifs observés ; aucun gain matériel forcé n’est démontré.");
            if (events.empty())
                events << tr("Le matériel ne change pas.");
            steps << QVariantMap{{"uci", qs(move.uci)},
                                 {"san", qs(move.san)},
                                 {"fen", qs(move.fen)},
                                 {"side", move.white ? tr("Blancs") : tr("Noirs")},
                                 {"facts", events.join(' ')},
                                 {"material", move.material},
                                 {"marks", qs(t64::tacticalAnnotations(move.tactics))},
                                 {"motifCount", int(move.tactics.size())}};
        }
        // Le « pourquoi » : les deux suites rejouées côte à côte, quelle que soit celle affichée.
        QString why;
        const auto bestLine = row["best"].toString().split(' ', Qt::SkipEmptyParts).mid(0, 128);
        const auto playedLine = (row["played"].toString() + " " + row["reply"].toString())
                                    .split(' ', Qt::SkipEmptyParts)
                                    .mid(0, 128);
        if (!bestLine.isEmpty() && !playedLine.isEmpty() && bestLine.first() == playedLine.first())
            why = tr("C’est le coup que le moteur proposait.");
        else if (!bestLine.isEmpty() && !playedLine.isEmpty()) {
            const auto replay = [&](const QStringList &ucis) {
                std::vector<std::string> list;
                for (const auto &uci : ucis)
                    list.push_back(uci.toStdString());
                return t64::explainLine(
                    t64::checkedBoard(row["fen"].toString().toStdString(), row["variant960"].toBool()), list);
            };
            const auto playedFacts = replay(playedLine);
            const auto verdict = t64::explainMistake(playedFacts, replay(bestLine));
            const auto &piece = names[int(verdict.piece)], square = qs(verdict.square),
                       proof = qs(verdict.proof);
            switch (verdict.reason) {
            case t64::MistakeReason::AllowsMate:
                why = tr("Ce coup permet un mat en %1 : %2.").arg(verdict.mateIn).arg(proof);
                break;
            case t64::MistakeReason::MissesMate:
                why = tr("Il y avait un mat en %1 : %2.").arg(verdict.mateIn).arg(proof);
                break;
            case t64::MistakeReason::LosesMaterial:
                why = proof.isEmpty() ? tr("Ce coup perd du matériel dans la suite calculée.")
                      : verdict.leftHanging
                          ? tr("Ce coup laisse en prise : %1 en %2, que prend %3.").arg(piece, square, proof)
                          : tr("Ce coup perd du matériel : %1 en %2, sur %3.").arg(piece, square, proof);
                break;
            case t64::MistakeReason::MissesMaterial:
                why = verdict.piece == chess::PieceType::NONE
                          ? tr("Il y avait mieux : %1 gagnait du matériel.").arg(proof)
                          : tr("Il y avait mieux : %1 gagnait du matériel (%2 en %3).")
                                .arg(proof, piece, square);
                break;
            case t64::MistakeReason::Positional:
                why = tr("Aucune différence de matériel entre les deux suites calculées : l’écart est "
                         "positionnel.");
                break;
            }
            if (verdict.cause) {
                const auto &cause = *verdict.cause;
                const auto named = [&](const t64::TacticalPiece &unit) {
                    return names[int(unit.type)] + " " + qs(unit.square);
                };
                if (cause.kind == t64::TacticalKind::Overloaded) {
                    QStringList guarded;
                    for (const auto &target : cause.targets)
                        guarded << named(target);
                    why += " " + tr("Pièce surchargée : %1 défendait seul(e) %2 et ne pouvait pas tout garder.")
                                     .arg(named(cause.attackers.front()), guarded.join(tr(" et ")));
                } else
                    why += " " + tr("Pièce clouée : %1 semblait défendre %2, mais ne peut pas quitter la ligne de %3 "
                                    "sans exposer son roi.")
                                     .arg(named(cause.targets.front()), square, named(cause.attackers.front()));
            }
            if (verdict.material > 0)
                why +=
                    " " + counted(tr("Écart entre les deux suites : %1 point(s) de matériel.").arg(verdict.material));
            QStringList motifs;
            for (const auto kind : verdict.motifs)
                motifs << motifName(kind);
            if (!motifs.isEmpty())
                why += " " + tr("Motifs dans la suite : %1.").arg(motifs.join(", "));
            // Une réfutation qui n'enchaîne que des échecs et des prises ne laisse pas le choix :
            // c'est une suite forcée, et c'est pour cela qu'elle se calcule.
            {
                QStringList forcing;
                for (size_t i = 1; i < playedFacts.moves.size(); ++i) {
                    const auto &move = playedFacts.moves[i];
                    if (!move.check && move.captured == chess::PieceType::NONE)
                        break;
                    forcing << qs(move.san);
                }
                if (forcing.size() >= 3)
                    why += " " + tr("La réfutation est une suite forcée de %1 coups, échecs et prises : %2.")
                                     .arg(forcing.size())
                                     .arg(forcing.join(' '));
            }
            // Ce que le coup change à la structure : des faits de géométrie, donnés à côté
            // du verdict et non à sa place.
            {
                const auto before =
                    t64::checkedBoard(row["fen"].toString().toStdString(), row["variant960"].toBool());
                auto after = before;
                after.makeMove(chess::uci::uciToMove(before, playedLine.first().toStdString()));
                QStringList changes;
                for (const auto &change : t64::structureChanges(before, after)) {
                    const auto where = qs(change.where);
                    switch (change.kind) {
                    case t64::StructureKind::IsolatedPawn:
                        changes << tr("isole le pion %1").arg(where);
                        break;
                    case t64::StructureKind::DoubledPawns:
                        changes << tr("double les pions sur la colonne %1").arg(where);
                        break;
                    case t64::StructureKind::PassedPawn:
                        changes << tr("crée un pion passé en %1").arg(where);
                        break;
                    case t64::StructureKind::EnemyPassedPawn:
                        changes << tr("laisse un pion passé adverse en %1").arg(where);
                        break;
                    case t64::StructureKind::WeakenedShield:
                        changes << tr("retire un pion de devant le roi");
                        break;
                    case t64::StructureKind::OpenFileNearKing:
                        changes << tr("ouvre la colonne %1 près du roi").arg(where);
                        break;
                    case t64::StructureKind::OpenedFile:
                        changes << tr("ouvre la colonne %1 aux tours").arg(where);
                        break;
                    case t64::StructureKind::WeakSquare:
                        changes << tr("laisse la case %1 sans défense de pion").arg(where);
                        break;
                    case t64::StructureKind::BackwardPawn:
                        changes << tr("rend le pion %1 arriéré").arg(where);
                        break;
                    case t64::StructureKind::MorePawnIslands:
                        changes << tr("divise ses pions en %1 îlots").arg(where);
                        break;
                    }
                }
                if (!changes.isEmpty())
                    why += " " + tr("Sur l’échiquier, ce coup %1.").arg(changes.join(", "));
            }
            why += " " + tr("Établi en rejouant les deux suites du moteur ; un calcul plus long peut dire "
                            "autre chose.");
        }
        return {{"available", true},
                {"why", why},
                {"steps", steps},
                {"uci", line.join(' ')},
                {"fen", row["fen"]},
                {"variant960", row["variant960"]},
                {"move", row["move"]},
                {"label", row["label"]},
                {"beforeEval", row["beforeEval"]},
                {"afterEval", row["eval"]},
                {"lossKnown", row["lossKnown"]},
                {"loss", row["loss"]},
                {"engine", row["engine"]},
                {"milliseconds", row["milliseconds"]},
                {"depth", row[alternative ? "beforeDepth" : "depth"]},
                {"initialMaterial", facts.initialMaterial},
                {"finalMaterial", facts.moves.back().material},
                {"truncated", truncated}};
    } catch (const std::exception &e) {
        return {{"available", false}, {"error", QString::fromUtf8(e.what())}};
    }
}
bool Controller::openReviewLine(int index, bool alternative) {
    try {
        require(!trainingActive() && !reviewing_, "Terminez l’exercice ou le bilan avant d’ouvrir une copie.");
        const auto details = explainReview(index, alternative);
        require(details["available"].toBool(), details["error"].toString());
        t64::Game copy(details["fen"].toString().toStdString(), details["variant960"].toBool());
        copy.tags["Event"] = alternative ? "Proposition moteur avant le coup" : "Coup joué et réponse moteur";
        copy.tags["Annotator"] = details["engine"].toString().toStdString();
        copy.nodes[0].comment = QString("Suite calculée par %1, %2 ms par position, profondeur %3. "
                                        "Départ depuis un diagramme ; historique antérieur non reproduit.")
                                    .arg(details["engine"].toString())
                                    .arg(details["milliseconds"].toInt())
                                    .arg(details["depth"].toInt())
                                    .toStdString();
        int node = 0;
        for (const auto &value : details["steps"].toList()) {
            const auto step = value.toMap();
            node = copy.play(node, step["uci"].toString().toStdString());
            copy.nodes[node].comment =
                (step["facts"].toString() + " " + step["marks"].toString()).trimmed().toStdString();
        }
        replaceGame(std::move(copy));
        return true;
    } catch (const std::exception &e) {
        fail(e);
        return false;
    }
}
void Controller::annotateReview() {
    if (reviewing_ || review_.empty() || trainingActive())
        return;
    remember();
    for (const auto &v : review_) {
        auto row = v.toMap();
        int node = row["node"].toInt();
        if (node < 0 || node >= int(game_.nodes.size()))
            continue;
        QString comment = qs(game_.nodes[node].comment);
        comment.remove(QRegularExpression("\\[%eval\\s+[^\\]]+\\]"));
        QString eval = row["eval"].toString();
        eval.replace("−M", "#-");
        eval.replace("+M", "#");
        comment += " [%eval " + eval + "]";
        game_.nodes[node].comment = comment.trimmed().toStdString();
        int nag = row["loss"].toInt() >= 250     ? 4
                  : row["loss"].toInt() >= 100   ? 2
                  : row["loss"].toInt() >= 50    ? 6
                  : row["sacrifice"].toInt() > 0 ? 1 // un sacrifice qui tient : !
                                                 : 0;
        if (nag && game_.nodes[node].nags.empty())
            game_.nodes[node].nags.push_back(nag);
    }
    refresh(true);
    emit message(tr("Évaluations et erreurs ajoutées aux annotations PGN."));
}
void Controller::createMistakeCards() {
    try {
        require(!busy_, "Traitement en cours.");
        require(!game_.chess960, "Les cartes de tactique sont limitées aux échecs classiques.");
        int count = 0;
        for (const auto &v : review_) {
            auto row = v.toMap();
            if (row["loss"].toInt() < 100 || row["best"].toString().isEmpty())
                continue;
            QStringList line = row["best"].toString().split(' ', Qt::SkipEmptyParts);
            while (line.size() > 5)
                line.removeLast();
            db_->addCard("Après " + row["move"].toString() + " : trouver mieux", row["fen"].toString(),
                         line.join(' '));
            ++count;
        }
        refreshLibrary();
        emit message(counted(tr("%1 carte(s) créée(s) depuis les erreurs analysées.").arg(count)));
    } catch (const std::exception &e) {
        fail(e);
    }
}

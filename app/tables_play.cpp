// SPDX-License-Identifier: AGPL-3.0-or-later
// Une finale jouée contre les tables : elles répondent à la place du moteur, disent combien de
// coups restent avant le mat, et signalent le coup qui laisse filer le gain ou la nulle.
#include "controller.h"
#include "syzygy.h"
#include <QTimer>

namespace {
constexpr int covered = 7; // pièces que Lichess sait juger à coup sûr

// 1 gagné, 0 nul, −1 perdu, vu du camp au trait ; 2 quand la table ne tranche pas.
int verdictOf(const QString &category) {
    if (category == "win")
        return 1;
    if (category == "loss")
        return -1;
    return QStringList{"draw", "cursed-win", "blessed-loss"}.contains(category) ? 0 : 2;
}
} // namespace

bool Controller::tablesPlay() const {
    return playing_ && !endgame_.isEmpty() && !game_.chess960 && settings_.value("endgameTables").toBool() &&
           game_.boardAt(node_).occ().count() <= covered;
}

// Rend vrai quand la table se charge de la position ; faux, c'est au moteur de répondre.
bool Controller::askTables() {
    if (!tablesPlay()) {
        if (!tablePlay_.isEmpty()) {
            tablePlay_.clear();
            emit tablePlayChanged();
        }
        return false;
    }
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    t64::syzygy::open(syzygyFolder());
    if (const auto local = t64::syzygy::probe(fen); !local.isEmpty()) {
        tablesAnswered(fen, local);
        return true;
    }
    if (!tablesOnline_) {
        tablesOnline_ = new t64::OpeningExplorer(this);
        connect(tablesOnline_, &t64::OpeningExplorer::ready, this, [this](const QVariantMap &report) { tablesAnswered(tablesAsked_, report); });
        // Sans réseau, le moteur prend la suite : la finale n'attend personne.
        connect(tablesOnline_, &t64::OpeningExplorer::failed, this, [this](const QString &) { tablesAnswered(tablesAsked_, {}); });
    }
    tablesAsked_ = fen;
    tablesOnline_->query("tablebase", fen, {});
    return true;
}

void Controller::tablesAnswered(const QString &fen, const QVariantMap &report) {
    if (!tablesPlay() || fen != QString::fromStdString(game_.nodes[size_t(node_)].fen))
        return; // reprise, abandon ou partie finie pendant la lecture
    const bool mine = (game_.boardAt(node_).sideToMove() == chess::Color::WHITE) == humanWhite_;
    const auto moves = report["moves"].toList();
    if (moves.isEmpty()) {
        tablePlay_ = {{"fen", fen}, {"missing", true}};
        emit tablePlayChanged();
        if (!mine)
            askEngineReply();
        return;
    }
    const int seen = verdictOf(report["verdict"].toString()), verdict = seen == 2 ? 2 : mine ? seen : -seen;
    // Ce que le coup joué a changé : seul celui du joueur peut perdre quelque chose.
    const int before = tablePlay_.value("verdict", 2).toInt();
    const bool slip = !mine && before != 2 && verdict != 2 && verdict < before;
    const auto plies = report["dtm"];
    tablePlay_ = {{"fen", fen}, {"verdict", verdict}, {"slip", slip}, {"was", before},
                  {"mate", plies.isNull() ? QVariant() : QVariant((plies.toInt() + 1) / 2)},
                  {"zeroing", report["dtz"]}, {"local", report["local"]}};
    emit tablePlayChanged();
    if (mine)
        return;
    // Le meilleur coup de la table ; perdant, celui qui tient le plus longtemps.
    QTimer::singleShot(std::min(playMoveTime(), 700), this, [this, fen, uci = moves.first().toMap()["uci"].toString()] { playEngineMove(uci, fen); });
}

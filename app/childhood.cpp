// SPDX-License-Identifier: AGPL-3.0-or-later
// Le mode enfant : devant une position qui dure, l'aide vient d'elle-même ; chaque effort
// rapporte des étoiles ; et ce qui s'écrit est aussi dit à voix haute.
#include "controller.h"

namespace {
constexpr int patience = 25000; // ms devant la même position avant l'indice
}

void Controller::watchChild() {
    if (!childMode())
        return;
    const bool puzzle = puzzleId_ && !trainingComplete_ && !rushActive();
    const bool mine = playing_ && (game_.boardAt(node_).sideToMove() == chess::Color::WHITE) == humanWhite_;
    if (!puzzle && !mine) {
        childWait_.stop();
        childSeen_.clear();
        return;
    }
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    if (fen == childSeen_)
        return; // la même position : le compte continue, une seule aide
    childSeen_ = fen;
    if (!childWait_.isSingleShot()) {
        childWait_.setSingleShot(true);
        connect(&childWait_, &QTimer::timeout, this, [this] {
            if (playing_) {
                askHint();
                return;
            }
            // Sans la compter comme une faute : c'est le logiciel qui l'a proposée.
            const bool failed = trainingFailed_;
            puzzleHint();
            trainingFailed_ = failed;
        });
        connect(this, &Controller::hintReady, this, [this](const QVariantMap &hint) {
            if (childMode())
                say(tr("Regarde la pièce en %1.").arg(hint["from"].toString()));
        });
    }
    childWait_.start(patience);
}

void Controller::giveStars(int count) {
    settings_.setValue("childStars", settings_.value("childStars").toInt() + count);
    const QStringList words{tr("Bien essayé !"), tr("Bien joué !"), tr("Bravo, parfait !")};
    const auto text = words.value(count - 1);
    emit preferencesChanged();
    emit message(QString("★★★").first(count) + QString("☆☆☆").first(3 - count) + "  " + text);
    say(text);
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// L'échiquier électronique dans la partie : ses coups se jouent à l'écran, et ceux de l'écran
// s'allument sur le bois.
#include "controller.h"
#include "electronic_board.h"

ElectronicBoard &Controller::eboard() {
    if (!eboard_) {
        eboard_ = new ElectronicBoard(this);
        connect(eboard_, &ElectronicBoard::changed, this, &Controller::electronicBoardChanged);
        connect(eboard_, &ElectronicBoard::settled, this, &Controller::readElectronicBoard);
        connect(eboard_, &ElectronicBoard::failed, this, [this](const QString &why) { emit message(why, true); });
        connect(this, &Controller::changed, this, &Controller::followElectronicBoard);
    }
    return *eboard_;
}

QVariantMap Controller::electronicBoard() const {
    QVariantMap out{{"serial", ElectronicBoard::serialAvailable()},
                    {"bluetooth", ElectronicBoard::bluetoothAvailable()},
                    {"connected", false}};
    if (!eboard_)
        return out;
    const auto &seen = eboard_->placement();
    out["connected"] = eboard_->connected();
    out["searching"] = eboard_->searching();
    out["devices"] = eboard_->devices();
    out["turned"] = eboardTurned_;
    out["ready"] = !seen.empty();
    if (seen.empty())
        return out;
    QString fen;
    for (int i = 0; i < 64; ++i) {
        const char piece = seen[size_t(eboardTurned_ ? 63 - i : i)];
        if (i && i % 8 == 0)
            fen += '/';
        if (piece != '.')
            fen += piece;
        else if (!fen.isEmpty() && fen.back().isDigit())
            fen.back() = QChar(fen.back().unicode() + 1);
        else
            fen += '1';
    }
    out["fen"] = fen + " w - - 0 1";
    out["same"] = seen == t64::placementOf(game_.boardAt(node_), eboardTurned_);
    return out;
}

void Controller::searchElectronicBoards() { eboard().search(); }
void Controller::connectElectronicBoard(const QVariantMap &device, int kind) {
    eboard().open(device, t64::BoardKind(std::clamp(kind, 0, 2)));
}
void Controller::disconnectElectronicBoard() {
    if (eboard_)
        eboard_->close();
}

void Controller::readElectronicBoard() {
    const auto seen = eboard_->placement();
    const auto board = game_.boardAt(node_);
    // Le côté du plateau se devine à la première position reconnue, départ compris.
    if (seen != t64::placementOf(board, eboardTurned_) && seen == t64::placementOf(board, !eboardTurned_))
        eboardTurned_ = !eboardTurned_;
    if (seen != t64::placementOf(board, eboardTurned_)) {
        const auto played = t64::moveTo(board, seen, eboardTurned_);
        const int parent = game_.nodes[size_t(node_)].parent;
        if (played)
            move(QString::fromStdString(chess::uci::moveToUci(*played, board.chess960())));
        else if (parent >= 0 && !playing_ && !clockRunning_ && !trainingActive() &&
                 seen == t64::placementOf(game_.boardAt(parent), eboardTurned_))
            navigate(parent); // le coup a été repris sur le bois
    }
    followElectronicBoard();
}

void Controller::followElectronicBoard() {
    if (!eboard_ || !eboard_->connected() || eboard_->placement().empty())
        return;
    // Ce qui diffère s'allume : après un coup de l'ordinateur, ses deux cases.
    const auto wanted = t64::placementOf(game_.boardAt(node_), eboardTurned_);
    std::vector<int> squares;
    for (int i = 0; i < 64; ++i)
        if (wanted[size_t(i)] != eboard_->placement()[size_t(i)])
            squares.push_back(i);
    // Une pièce en l'air ou un autre jeu sur la table : allumer tout le plateau n'aide pas.
    eboard_->light(squares.size() <= 6 ? squares : std::vector<int>{});
    emit electronicBoardChanged();
}

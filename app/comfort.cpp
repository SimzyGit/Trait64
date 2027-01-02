// SPDX-License-Identifier: AGPL-3.0-or-later
// Le confort de tous les jours : coup anticipé et offre de nulle contre l'ordinateur,
// noms proposés pendant la saisie, bilan retiré d'un geste, coordonnées case par case.
#include "controller.h"
#include <QDateTime>
#include <QFile>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QTimer>
#include <QtConcurrent>
#include <cmath>
#include <cstdlib>

namespace {
// Un coup anticipé se juge sur la seule marche de la pièce : l'échiquier aura changé. Le pion
// peut prendre en diagonale, le roi viser une case de roque.
bool couldMove(chess::Piece piece, int from, int to) {
    const int files = std::abs(to % 8 - from % 8), up = to / 8 - from / 8, ranks = std::abs(up);
    if (from == to)
        return false;
    const auto type = piece.type();
    if (type == chess::PieceType::KNIGHT)
        return files * ranks == 2;
    if (type == chess::PieceType::BISHOP)
        return files == ranks;
    if (type == chess::PieceType::ROOK)
        return files == 0 || ranks == 0;
    if (type == chess::PieceType::QUEEN)
        return files == ranks || files == 0 || ranks == 0;
    if (type == chess::PieceType::KING)
        return (files <= 1 && ranks <= 1) || (ranks == 0 && (from / 8 == 0 || from / 8 == 7));
    const bool white = piece.color() == chess::Color::WHITE;
    const int forward = white ? up : -up;
    return (forward == 1 && files <= 1) || (forward == 2 && files == 0 && from / 8 == (white ? 1 : 6));
}
} // namespace

bool Controller::premoving() const {
    return playing_ && !trainingActive() && settings_.value("premove", true).toBool() &&
           (game_.boardAt(node_).sideToMove() == chess::Color::WHITE) != humanWhite_;
}

void Controller::setPremove(int from, int to) {
    const auto piece = game_.boardAt(node_).at(chess::Square(from));
    const bool own = piece != chess::Piece::NONE && (piece.color() == chess::Color::WHITE) == humanWhite_;
    const bool possible = own && couldMove(piece, from, to);
    premoveFrom_ = possible ? from : -1;
    premoveTo_ = possible ? to : -1;
    selected_ = -1;
    refresh();
}

void Controller::playPremove() {
    if (premoveFrom_ < 0)
        return;
    const auto wanted = std::pair(premoveFrom_, premoveTo_);
    premoveFrom_ = premoveTo_ = -1;
    if (!playing_)
        return refresh();
    // Au tour suivant de la boucle : le coup du moteur se voit avant la réponse.
    QTimer::singleShot(120, this, [this, wanted, fen = game_.nodes[node_].fen] {
        if (!playing_ || game_.nodes[node_].fen != fen)
            return;
        const auto board = game_.boardAt(node_);
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        for (const auto &each : legal) {
            const auto uci = QString::fromStdString(chess::uci::moveToUci(each, game_.chess960));
            const auto index = [&uci](int at) { return uci[at].unicode() - 'a' + (uci[at + 1].unicode() - '1') * 8; };
            // Une promotion anticipée donne une dame.
            if (index(0) == wanted.first && index(2) == wanted.second && (uci.size() == 4 || uci[4] == 'q')) {
                move(uci);
                return;
            }
        }
        refresh(); // devenu illégal : on l'efface, sans reproche
    });
}

void Controller::offerDraw() {
    if (!playing_)
        return;
    const auto board = game_.boardAt(node_);
    if ((board.sideToMove() == chess::Color::WHITE) != humanWhite_) {
        emit message(tr("Proposez la nulle à votre tour de jouer."));
        return;
    }
    int ply = 0;
    for (int n = node_; n > 0; n = game_.nodes[n].parent)
        ++ply;
    if (ply - drawOfferedAt_ < 10) {
        emit message(tr("Nulle déjà refusée : jouez encore quelques coups avant de la proposer à nouveau."));
        return;
    }
    // La dernière évaluation du moteur, si elle vient bien des derniers coups de cette partie.
    bool known = false;
    const auto from = heldEval_.value("fen").toString().toStdString();
    for (int n = node_, back = 0; n >= 0 && back < 3; n = game_.nodes[n].parent, ++back)
        known = known || game_.nodes[n].fen == from;
    int score = 0; // en centipions, du point de vue du moteur
    if (known) {
        score = heldEval_["scoreType"] == "mate" ? (heldEval_.value("winner").toInt() > 0 ? 10000 : -10000)
                                                 : heldEval_.value("cp").toInt();
        if (humanWhite_)
            score = -score;
    }
    if (maiaStyle()) {
        // Maia juge à ses propres chances : une demi-unité d'espérance vaut deux pions.
        const auto view = t64::Maia::instance().look(QString::fromStdString(game_.nodes[size_t(node_)].fen), maiaElo(), maiaElo());
        known = true;
        score = int(400 * (view.loss + view.draw / 2 - .5));
    }
    const bool endgame = board.occ().count() <= 8;
    // Mal en point, il accepte toujours ; à égalité, seulement une fois la partie avancée.
    const bool accepted = known && (score <= -80 || (score <= 20 && (ply >= 60 || endgame)));
    if (!accepted) {
        drawOfferedAt_ = ply;
        emit message(tr("L’ordinateur refuse la nulle."));
        return;
    }
    remember();
    stopPlaying();
    game_.tags["Result"] = "1/2-1/2";
    clockResult_ = tr("Nulle par accord mutuel");
    endedGame(true);
    refresh(true);
}

void Controller::clearAnalysis() {
    if (trainingActive() || reviewing_)
        return;
    static const QRegularExpression marks(R"(\[%(?:eval|depth)\s+[^\]]*\])");
    // Les phrases que Lichess glisse dans ses parties analysées.
    static const QRegularExpression verdict(
        R"((?:\([^()]*→[^()]*\)\s*)?(?:Blunder|Mistake|Inaccuracy|Checkmate is now unavoidable|Lost forced checkmate sequence|Missed forced checkmate sequence)\.?(?:\s+\S+ was best\.)?)");
    auto cleaned = game_;
    bool changed = false;
    for (auto &node : cleaned.nodes) {
        if (!node.comment.empty()) {
            auto text = QString::fromStdString(node.comment);
            const auto before = text.size();
            text.remove(marks).remove(verdict);
            if (text.size() != before) {
                node.comment = text.simplified().toStdString();
                changed = true;
            }
        }
        // !, ?, !!, ??, !?, ?! et les signes d'évaluation ; les autres notes sont de la main
        // de l'annotateur.
        changed |= std::erase_if(node.nags, [](int nag) { return (nag >= 1 && nag <= 6) || (nag >= 10 && nag <= 19); }) > 0;
    }
    if (!changed && review_.isEmpty()) {
        emit message(tr("Cette partie ne porte aucune analyse."));
        return;
    }
    remember();
    game_ = std::move(cleaned);
    clearReview();
    refresh(true);
    emit message(tr("Analyse effacée. Ctrl+Z la rétablit."));
}

void Controller::loadNames() {
    // Relu au plus une fois par minute : ouvrir et fermer la fiche ne coûte rien.
    const auto now = QDateTime::currentMSecsSinceEpoch();
    if (now - namesRead_ < 60000)
        return;
    namesRead_ = now;
    using Lists = QHash<QString, t64::NameList>;
    auto *watcher = new QFutureWatcher<Lists>(this);
    connect(watcher, &QFutureWatcher<Lists>::finished, this, [this, watcher] {
        watcher->deleteLater();
        nameLists_ = watcher->result();
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path()] {
        Lists lists;
        try {
            const t64::Database db(path);
            for (const auto *field : {"player", "event", "site", "annotator"})
                lists[field] = db.nameList(field);
        } catch (const std::exception &) {
            // Sans la base, restent les joueurs connus de tous.
        }
        QFile known(":/assets/names/players.txt");
        if (known.open(QIODevice::ReadOnly))
            for (const auto &name : QString::fromUtf8(known.readAll()).split('\n', Qt::SkipEmptyParts))
                lists["player"].add(name.trimmed());
        return lists;
    }));
}

QStringList Controller::suggestNames(const QString &field, const QString &typed) const {
    const auto list = nameLists_.constFind(field);
    return list == nameLists_.constEnd() ? QStringList() : list->matching(typed);
}

QVariantMap Controller::coordinateStats() const {
    return settings_.value("coordinateStats").toMap();
}

void Controller::saveCoordinates(const QVariantMap &series) {
    auto all = coordinateStats();
    static const QRegularExpression square("^[a-h][1-8]$");
    for (auto it = series.begin(); it != series.end(); ++it) {
        if (!square.match(it.key()).hasMatch())
            continue;
        const auto add = it.value().toMap();
        auto kept = all[it.key()].toMap();
        // Les vingt derniers essais comptent : les progrès doivent se voir.
        const double weight = kept["n"].toDouble() > 20 ? 20 / kept["n"].toDouble() : 1;
        for (const auto *key : {"n", "errors", "ms"})
            kept[key] = std::round(kept[key].toDouble() * weight * 100) / 100 + add[key].toDouble();
        all[it.key()] = kept;
    }
    settings_.setValue("coordinateStats", all);
}

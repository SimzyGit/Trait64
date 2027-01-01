// SPDX-License-Identifier: AGPL-3.0-or-later
// Les parties à la pendule, à deux ou contre le moteur, et l'Armageddon.
#include "controller.h"
#include "helpers.h"

#include <algorithm>
using t64::require;

void Controller::startTimedGame(int minutes, int increment, int opponent, bool humanWhite, const QString &mode,
                                int periodMoves, int periodMinutes) {
    startLocalGame(minutes, increment, opponent, humanWhite);
    if (!clockRunning_)
        return;
    clockMode_ = QStringList{"bronstein", "delay"}.contains(mode) ? mode : QStringLiteral("fischer");
    periodMoves_ = periodMinutes > 0 ? std::clamp(periodMoves, 0, 100) : 0;
    periodMs_ = periodMoves_ ? std::clamp(periodMinutes, 1, 180) * 60000LL : 0;
    lastClock_ = {minutes, increment, periodMoves_, periodMoves_ ? periodMinutes : 0, clockMode_, 0};
    // Notation PGN : « 40/5400:1800 » pour une période, « d » ou « b » signalent le délai.
    const auto seconds = std::to_string(std::clamp(minutes, 1, 180) * 60);
    const auto bonus = std::to_string(std::clamp(increment, 0, 120));
    const std::string base = clockMode_ == "delay"       ? seconds + "d" + bonus
                             : clockMode_ == "bronstein" ? seconds + "b" + bonus
                                                         : seconds + "+" + bonus;
    game_.tags["TimeControl"] =
        periodMoves_ ? std::to_string(periodMoves_) + "/" + base + ":" + std::to_string(periodMs_ / 1000) : base;
    refresh(true);
}

void Controller::startArmageddon(int whiteMinutes, int blackMinutes, int opponent, bool humanWhite) {
    startLocalGame(whiteMinutes, 0, opponent, humanWhite);
    if (!clockRunning_)
        return;
    armageddon_ = true;
    lastClock_.black = std::clamp(blackMinutes, 1, 180);
    blackMs_ = lastClock_.black * 60000LL;
    game_.tags["Event"] = "Armageddon";
    refresh(true);
}

void Controller::playFromHere(bool humanWhite) {
    try {
        require(!trainingActive(), "Terminez d’abord l’exercice en cours.");
        QStringList path;
        for (int n = node_; n > 0; n = game_.nodes[n].parent)
            path.prepend(qs(game_.nodes[n].uci));
        const auto origin = QString("%1 – %2").arg(qs(game_.tags["White"]), qs(game_.tags["Black"]));
        t64::Game copy(game_.nodes[0].fen, game_.chess960);
        int at = 0;
        for (const auto &uci : path)
            at = copy.play(at, uci.toStdString());
        copy.tags["Event"] = tr("Reprise de %1").arg(origin).toStdString();
        copy.tags["White"] = (humanWhite ? tr("Vous") : tr("Moteur")).toStdString();
        copy.tags["Black"] = (humanWhite ? tr("Moteur") : tr("Vous")).toStdString();
        replaceGame(std::move(copy));
        node_ = at;
        playComputer(humanWhite);
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::startLocalGame(int minutes, int increment, int opponent, bool humanWhite, bool spar) {
    if (trainingActive())
        return;
    clockMode_ = "fischer";
    periodMoves_ = 0;
    periodMs_ = moveUsedMs_ = 0;
    stopPlaying();
    sparring_ = spar && opponent != 0;
    leagueGame_ = std::exchange(nextLeague_, {});
    rulePraise_ = 0;
    ruleHeld_ = -1;
    remember();
    clearReview();
    game_.tags["Result"] = "*";
    clockResult_.clear();
    armageddon_ = false;
    minutes = std::clamp(minutes, 1, 180);
    increment = std::clamp(increment, 0, 120);
    whiteMs_ = blackMs_ = minutes * 60000;
    incrementMs_ = increment * 1000;
    localGame_ = opponent == 0;
    playing_ = !localGame_;
    humanWhite_ = humanWhite;
    flipped_ = !humanWhite;
    analysis_ = false;
    clockRunning_ = true;
    clockElapsed_.start();
    clock_.start();
    game_.tags["TimeControl"] = std::to_string(minutes * 60) + "+" + std::to_string(increment);
    lastClock_ = {minutes, increment, 0, 0, clockMode_, 0};
    if (playing_)
        startEngine();
    refresh(true);
}
void Controller::tickClock() {
    if (!clockRunning_)
        return;
    const auto elapsed = clockElapsed_.restart();
    const bool white = game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
    auto &remaining = white ? whiteMs_ : blackMs_;
    // En délai simple, les premières secondes de chaque coup ne sont pas décomptées.
    const qint64 free = clockMode_ == "delay" ? incrementMs_ : 0;
    const qint64 charged = std::max<qint64>(0, moveUsedMs_ + elapsed - free) - std::max<qint64>(0, moveUsedMs_ - free);
    moveUsedMs_ += elapsed;
    remaining = std::max<qint64>(0, remaining - charged);
    if (!remaining) {
        endedGame(playing_);
        clockRunning_ = false;
        playing_ = false;
        localGame_ = false;
        clock_.stop();
        engine_.stop();
        auto board = game_.boardAt(node_);
        bool opponentHasPiece = false;
        for (int i = 0; i < 64; ++i) {
            auto piece = board.at(chess::Square(i));
            if (piece != chess::Piece::NONE && piece.color() != board.sideToMove() &&
                piece.type() != chess::PieceType::KING)
                opponentHasPiece = true;
        }
        game_.tags["Result"] = opponentHasPiece ? (white ? "0-1" : "1-0") : "1/2-1/2";
        // Sans matériel pour mater, le temps écoulé ne fait pas perdre : la partie est nulle.
        clockResult_ = !opponentHasPiece ? tr("Nulle : temps écoulé, sans matériel pour mater")
                       : white           ? tr("Les Blancs perdent au temps")
                                         : tr("Les Noirs perdent au temps");
        refresh(true);
    }
    state_["whiteClock"] = clockText(whiteMs_);
    state_["blackClock"] = clockText(blackMs_);
    state_["clockRunning"] = clockRunning_;
    publish();
}
void Controller::afterClockMove(bool white) {
    if (!clockRunning_)
        return;
    auto &remaining = white ? whiteMs_ : blackMs_;
    if (clockMode_ == "fischer")
        remaining += incrementMs_;
    else if (clockMode_ == "bronstein")
        remaining += std::min<qint64>(incrementMs_, moveUsedMs_);
    if (periodMoves_) {
        // Le coup qui vient d'être joué est le n-ième de ce camp : à chaque multiple de la
        // période, le temps de la suivante s'ajoute.
        int plies = 0;
        for (int n = node_; n > 0; n = game_.nodes[n].parent)
            ++plies;
        const bool whiteStarted = game_.boardAt(0).sideToMove() == chess::Color::WHITE;
        const int own = white == whiteStarted ? (plies + 1) / 2 : plies / 2;
        if (own > 0 && own % periodMoves_ == 0)
            remaining += periodMs_;
    }
    moveUsedMs_ = 0;
    clockElapsed_.restart();
}
void Controller::resignGame() {
    if (!playing_ && !localGame_)
        return;
    const bool engine = playing_;
    remember();
    bool white = playing_ || nearbyPlaying_ ? humanWhite_ : game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
    stopPlaying();
    game_.tags["Result"] = white ? "0-1" : "1-0";
    clockResult_ = tr("Abandon");
    endedGame(engine);
    refresh(true);
}
void Controller::claimDraw() {
    if (!playing_ && !localGame_)
        return;
    auto b = game_.boardAt(node_);
    auto e = t64::gameResult(b);
    if (e.second == chess::GameResult::NONE) {
        emit message(tr("Aucune nulle réclamable dans cette position."));
        return;
    }
    const bool engine = playing_;
    remember();
    stopPlaying();
    game_.tags["Result"] = "1/2-1/2";
    clockResult_ = tr("Partie nulle");
    endedGame(engine);
    refresh(true);
}

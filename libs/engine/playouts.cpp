// SPDX-License-Identifier: AGPL-3.0-or-later
#include "playouts.h"
#include "chess.hpp"
#include "game.h"
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>

namespace t64 {
void Playouts::start(const QString &enginePath, const QString &fen, bool chess960, int games, int workers) {
    stop();
    startFen_ = fen;
    chess960_ = chess960;
    target_ = std::clamp(games, 1, 1000);
    launched_ = white = draws = black = 0;
    moves_.clear();
    games_.clear();
    tables_.resize(size_t(std::clamp(workers, 1, std::min(8, target_))));
    for (size_t i = 0; i < tables_.size(); ++i) {
        auto *engine = tables_[i].engine = new Uci(this);
        connect(engine, &Uci::completed, this, [this, i, engine](const QString &reached, const QVariantList &lines) {
            if (i < tables_.size() && tables_[i].engine == engine && tables_[i].fen == reached)
                step(i, lines);
        });
        connect(engine, &Uci::failed, this, [this](const QString &reason) {
            if (running()) {
                stop();
                emit failed(reason);
            }
        });
        engine->start(enginePath, 1, 16, 3);
        if (tables_.empty()) // le moteur n'a pas démarré, tout est déjà rangé
            return;
        deal(i);
    }
    emit changed();
}

void Playouts::stop() {
    for (auto &table : tables_)
        if (table.engine) {
            table.engine->disconnect(this);
            table.engine->shutdown();
            table.engine->deleteLater();
        }
    tables_.clear();
}

void Playouts::deal(size_t index) {
    auto &table = tables_[index];
    if (launched_ >= target_) {
        table.fen.clear();
        if (std::all_of(tables_.begin(), tables_.end(), [](const Table &t) { return t.fen.isEmpty(); })) {
            // Hors du signal du moteur qu'on ferme.
            QMetaObject::invokeMethod(this, [this] {
                stop();
                emit changed();
            }, Qt::QueuedConnection);
        }
        return;
    }
    ++launched_;
    table.fen = startFen_;
    table.first.clear();
    table.line.clear();
    table.uci.clear();
    table.seen.clear();
    table.decided = 0;
    table.engine->analyseToDepth(table.fen, "position fen " + table.fen, 9, 90, chess960_);
}

void Playouts::step(size_t index, const QVariantList &lines) {
    auto &table = tables_[index];
    auto board = checkedBoard(table.fen.toStdString(), chess960_);
    if (lines.isEmpty())
        return finish(index, .5);
    const double score = lines[0].toMap()["score"].toDouble();
    const bool whiteToMove = board.sideToMove() == chess::Color::WHITE;
    // Les premiers coups varient, sinon le moteur rejouerait toujours la même partie : un coup
    // un peu moins bon garde une chance, d'autant plus mince qu'il perd davantage.
    int pick = 0;
    if (table.line.size() < 10) {
        std::vector<double> weights;
        double sum = 0;
        for (const auto &line : lines) {
            const double loss = std::abs(score - line.toMap()["score"].toDouble());
            sum += weights.emplace_back(std::exp(-loss / .2));
        }
        double draw = QRandomGenerator::global()->generateDouble() * sum;
        while (pick + 1 < int(weights.size()) && (draw -= weights[size_t(pick)]) > 0)
            ++pick;
    }
    const auto uci = lines[pick].toMap()["uci"].toString().section(' ', 0, 0);
    const auto move = chess::uci::uciToMove(board, uci.toStdString());
    if (move == chess::Move::NO_MOVE)
        return finish(index, .5);
    const auto san = QString::fromStdString(chess::uci::moveToSan(board, move));
    if (table.line.isEmpty()) {
        table.first = uci;
        if (std::none_of(moves_.begin(), moves_.end(), [&](const First &m) { return m.uci == uci; }))
            moves_.push_back({uci, san, 0, 0, {}});
    }
    table.line << san;
    table.uci << uci;
    board.makeMove(move);
    const auto [reason, result] = gameResult(board);
    if (result == chess::GameResult::LOSE)
        return finish(index, whiteToMove ? 1 : 0);
    const auto fen = board.getFen();
    const auto key = positionKey(fen);
    const auto repeated = std::count(table.seen.begin(), table.seen.end(), key);
    if (result != chess::GameResult::NONE || repeated >= 2)
        return finish(index, .5);
    table.seen.push_back(key);
    // Une partie gagnée quatre demi-coups de suite ne se joue pas jusqu'au mat.
    const int side = score > 5 ? 1 : score < -5 ? -1 : 0;
    table.decided = side == 0 ? 0 : (table.decided * side > 0 ? table.decided + side : side);
    if (std::abs(table.decided) >= 4)
        return finish(index, side > 0 ? 1 : 0);
    if (table.line.size() >= 160)
        return finish(index, std::abs(score) < 1.5 ? .5 : score > 0 ? 1 : 0);
    table.fen = QString::fromStdString(fen);
    table.engine->analyseToDepth(table.fen, "position fen " + table.fen, 9, 90, chess960_);
}

void Playouts::finish(size_t index, double points) {
    auto &table = tables_[index];
    (points == 1 ? white : points == 0 ? black : draws)++;
    for (auto &move : moves_)
        if (move.uci == table.first) {
            ++move.games;
            move.points += points;
            if (move.sample.isEmpty())
                move.sample = table.line;
        }
    games_.push_back({points == 1 ? "1-0" : points == 0 ? "0-1" : "1/2-1/2", table.uci, table.line});
    deal(index);
    emit changed();
}
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "simul.h"
#include <QDate>
#include <algorithm>

namespace t64 {
namespace {
constexpr int thinkingTime = 500; // millisecondes par réponse : à vingt tables, dix secondes le tour
}

Simul::Simul(QObject *parent) : QObject(parent) {
    connect(&engine_, &Uci::bestMove, this, [this](const QString &uci, const QString &fen) {
        const int board = std::exchange(thinking_, -1);
        if (board >= 0 && board < int(tables_.size())) {
            auto &table = tables_[size_t(board)];
            // La table a pu être arrêtée ou reprise pendant que le moteur cherchait.
            if (table.result.isEmpty() && !waiting(table) &&
                fen == QString::fromStdString(table.game.nodes[size_t(table.node)].fen))
                advance(board, uci.toStdString());
        }
        think();
    });
    connect(&engine_, &Uci::failed, this, [this](const QString &reason) {
        thinking_ = -1;
        queue_.clear();
        emit failed(reason);
    });
}

void Simul::start(const QString &master, const QStringList &names, int colour, const QString &path, int elo) {
    stop();
    path_ = path;
    master_ = master;
    for (int i = 0; i < names.size(); ++i) {
        Table table;
        table.masterWhite = colour == 0 || (colour == 2 && i % 2 == 0);
        table.name = names[i];
        table.game.tags["Event"] = tr("Simultanée").toStdString();
        table.game.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
        table.game.tags["Round"] = std::to_string(i + 1);
        table.game.tags[table.masterWhite ? "White" : "Black"] = master.toStdString();
        table.game.tags[table.masterWhite ? "Black" : "White"] = names[i].toStdString();
        tables_.push_back(std::move(table));
        if (againstEngine() && !tables_.back().masterWhite)
            queue_.push_back(i);
    }
    if (againstEngine()) {
        engine_.setLimitElo(elo);
        engine_.start(path_, 1, 32, 1, 20, {}, elo > 0 ? QVariantMap() : QVariantMap{{"UCI_LimitStrength", false}});
        think();
    }
    emit changed();
}

void Simul::stop() {
    engine_.shutdown();
    tables_.clear();
    queue_.clear();
    thinking_ = -1;
    path_.clear();
    emit changed();
}

bool Simul::waiting(const Table &table) const {
    const bool white = table.game.boardOf(table.node).sideToMove() == chess::Color::WHITE;
    return !againstEngine() || white == table.masterWhite;
}

void Simul::advance(int board, const std::string &uci) {
    auto &table = tables_[size_t(board)];
    table.node = table.game.play(table.node, uci);
    const auto position = table.game.boardAt(table.node);
    if (const auto end = gameResult(position); end.second == chess::GameResult::DRAW)
        table.result = "1/2-1/2";
    else if (end.second != chess::GameResult::NONE)
        table.result = position.sideToMove() == chess::Color::WHITE ? "0-1" : "1-0";
    if (table.result.isEmpty() && !waiting(table))
        queue_.push_back(board);
    emit changed();
}

bool Simul::play(int board, const QString &uci) {
    if (board < 0 || board >= int(tables_.size()))
        return false;
    const auto &table = tables_[size_t(board)];
    if (!table.result.isEmpty() || !waiting(table))
        return false;
    try {
        advance(board, uci.toStdString());
    } catch (const std::exception &) {
        return false; // coup illégal : rien ne bouge
    }
    think();
    return true;
}

// Au club, un coup mal noté ; contre le moteur, le coup et sa réponse.
void Simul::takeBack(int board) {
    if (board < 0 || board >= int(tables_.size()))
        return;
    auto &table = tables_[size_t(board)];
    for (int i = againstEngine() ? 2 : 1; i > 0 && table.node > 0; --i) {
        const int gone = table.node;
        table.node = table.game.nodes[size_t(gone)].parent;
        table.game.removeVariation(gone);
    }
    table.result.clear();
    std::erase(queue_, board);
    if (!waiting(table))
        queue_.push_back(board);
    think();
    emit changed();
}

void Simul::setResult(int board, const QString &result) {
    if (board < 0 || board >= int(tables_.size()))
        return;
    auto &table = tables_[size_t(board)];
    table.result = result;
    std::erase(queue_, board);
    if (result.isEmpty() && !waiting(table))
        queue_.push_back(board);
    think();
    emit changed();
}

void Simul::think() {
    if (thinking_ >= 0 || queue_.empty())
        return;
    thinking_ = queue_.front();
    queue_.pop_front();
    const auto &table = tables_[size_t(thinking_)];
    QStringList moves;
    for (const int node : table.game.mainline())
        if (node > 0)
            moves << QString::fromStdString(table.game.nodes[size_t(node)].uci);
    const auto fen = QString::fromStdString(table.game.nodes[size_t(table.node)].fen);
    engine_.analyse(fen, "position startpos" + (moves.isEmpty() ? QString() : " moves " + moves.join(' ')), true,
                    thinkingTime);
}

int Simul::nextBoard(int from) const {
    const int count = int(tables_.size());
    for (int step = 1; step <= count; ++step)
        if (const int at = (from + step) % count; tables_[size_t(at)].result.isEmpty() && waiting(tables_[size_t(at)]))
            return at;
    return -1;
}

QStringList Simul::targets(int board, const QString &square) const {
    QStringList out;
    if (board < 0 || board >= int(tables_.size()) || !tables_[size_t(board)].result.isEmpty())
        return out;
    const auto &table = tables_[size_t(board)];
    const auto &position = table.game.boardOf(table.node);
    chess::Movelist moves;
    chess::movegen::legalmoves(moves, position);
    for (const auto &move : moves)
        if (const auto uci = QString::fromStdString(chess::uci::moveToUci(move)); uci.startsWith(square))
            out << uci;
    return out;
}

QVariantList Simul::boards() const {
    QVariantList out;
    for (const auto &table : tables_) {
        const auto &node = table.game.nodes[size_t(table.node)];
        out << QVariantMap{{"name", table.name},
                           {"fen", QString::fromStdString(node.fen)},
                           {"last", QString::fromStdString(node.uci)},
                           {"masterWhite", table.masterWhite},
                           {"result", table.result},
                           {"moves", (int(table.game.mainline().size())) / 2},
                           {"waiting", table.result.isEmpty() && waiting(table)}};
    }
    return out;
}

QVariantMap Simul::score() const {
    double points = 0;
    int over = 0;
    for (const auto &table : tables_) {
        if (table.result.isEmpty())
            continue;
        ++over;
        points += table.result == "1/2-1/2" ? .5 : (table.result == "1-0") == table.masterWhite ? 1 : 0;
    }
    return {{"points", points}, {"finished", over}, {"total", int(tables_.size())}};
}

std::vector<Game> Simul::games() const {
    std::vector<Game> out;
    for (const auto &table : tables_)
        if (table.node > 0) {
            out.push_back(table.game);
            out.back().tags["Result"] = table.result.isEmpty() ? "*" : table.result.toStdString();
        }
    return out;
}
} // namespace t64

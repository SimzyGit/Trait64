// SPDX-License-Identifier: AGPL-3.0-or-later
#include "deepening.h"
#include "game.h"
#include <QJsonArray>
#include <algorithm>
#include <cmath>
#include <functional>

namespace t64 {
namespace {
bool whiteToMove(const QString &fen) { return fen.section(' ', 1, 1) == "w"; }
// Les compteurs de coups ne changent pas la position.
QString positionOf(const QString &fen) { return fen.section(' ', 0, 3); }
} // namespace

Deepening::Deepening(QObject *parent) : QObject(parent) {
    connect(&engine_, &Uci::completed, this, [this](const QString &fen, const QVariantList &lines) {
        if (!running_ || current_ < 0 || nodes_[size_t(current_)].fen != fen)
            return;
        known_.insert(positionOf(fen), lines);
        grow(std::exchange(current_, -1), lines);
        emit changed();
        if (running_)
            step();
    });
    connect(&engine_, &Uci::failed, this, [this](const QString &reason) {
        running_ = false;
        current_ = -1;
        emit failed(reason);
        emit changed();
    });
}
double Deepening::chances(double score) { return 1 / (1 + std::exp(-0.368208 * std::clamp(score, -20., 20.))); }
double Deepening::value(int node, bool white) const {
    const double won = chances(nodes_[size_t(node)].score);
    return white ? won : 1 - won;
}
void Deepening::begin(const QString &fen, bool chess960) {
    clear();
    chess960_ = chess960;
    nodes_.push_back({fen, {}, {}});
}
void Deepening::clear() {
    pause();
    nodes_.clear();
    known_.clear();
    deepest_ = 0;
}
void Deepening::run(const QString &executable, int threads, int hash, int lines, int milliseconds, int most) {
    if (nodes_.empty() || running_)
        return;
    milliseconds_ = milliseconds;
    most_ = most;
    running_ = true;
    engine_.setBackground(true);
    engine_.start(executable, threads, hash, lines);
    if (running_) // un moteur introuvable a déjà tout arrêté
        step();
}
void Deepening::pause() {
    running_ = false;
    current_ = -1;
    engine_.shutdown();
}
std::vector<int> Deepening::ranked(int node) const {
    auto list = nodes_[size_t(node)].children;
    const bool white = whiteToMove(nodes_[size_t(node)].fen);
    std::stable_sort(list.begin(), list.end(), [&](int a, int b) { return value(a, white) > value(b, white); });
    return list;
}
bool Deepening::worth(int node, double loss) const {
    const int parent = nodes_[size_t(node)].parent;
    if (parent < 0)
        return true;
    const bool white = whiteToMove(nodes_[size_t(parent)].fen);
    double best = 0;
    for (const int child : nodes_[size_t(parent)].children)
        best = std::max(best, value(child, white));
    return best - value(node, white) <= loss;
}
// La feuille la moins « chère » : un point par demi-coup, un de plus pour chaque tranche de
// cinq pour cent de chances de gain abandonnée en route.
int Deepening::next() const {
    int found = -1;
    double cheapest = 1e9;
    std::function<void(int, double)> walk = [&](int node, double cost) {
        const auto &here = nodes_[size_t(node)];
        if (cost >= cheapest || here.closed)
            return;
        if (!here.searched) {
            found = node;
            cheapest = cost;
            return;
        }
        const bool white = whiteToMove(here.fen);
        double best = 0;
        for (const int child : here.children)
            best = std::max(best, value(child, white));
        for (const int child : here.children)
            walk(child, cost + 1 + (best - value(child, white)) * 20);
    };
    if (!nodes_.empty())
        walk(0, 0);
    return found;
}
void Deepening::step() {
    for (;;) {
        const int leaf = studied() < most_ ? next() : -1;
        if (leaf < 0) {
            pause();
            emit changed();
            return;
        }
        const auto &fen = nodes_[size_t(leaf)].fen;
        if (const auto same = known_.constFind(positionOf(fen)); same != known_.cend()) {
            grow(leaf, *same);
            continue;
        }
        current_ = leaf;
        engine_.analyseToDepth(fen, "position fen " + fen, 40, milliseconds_, chess960_);
        return;
    }
}
void Deepening::grow(int node, const QVariantList &lines) {
    nodes_[size_t(node)].searched = true;
    const auto fen = nodes_[size_t(node)].fen;
    const auto board = checkedBoard(fen.toStdString(), chess960_);
    for (const auto &each : lines) {
        const auto line = each.toMap();
        const auto uci = line["uci"].toString().section(' ', 0, 0);
        if (uci.isEmpty())
            continue;
        const auto move = chess::uci::uciToMove(board, uci.toStdString());
        auto after = board;
        after.makeMove(move);
        Node child;
        child.fen = QString::fromStdString(after.getFen());
        child.uci = uci;
        child.san = QString::fromStdString(chess::uci::moveToSan(board, move));
        child.parent = node;
        child.ply = nodes_[size_t(node)].ply + 1;
        child.score = line["score"].toDouble();
        child.eval = line["eval"].toString();
        // Un mat annoncé est clos ; une position déjà vue sur ce chemin vaut une nulle.
        child.closed = line["scoreType"] == "mate" || gameResult(after).second != chess::GameResult::NONE;
        for (int up = node; up >= 0; up = nodes_[size_t(up)].parent)
            if (positionOf(nodes_[size_t(up)].fen) == positionOf(child.fen)) {
                child.closed = true;
                child.score = 0;
                child.eval = "0.00";
                break;
            }
        nodes_[size_t(node)].children.push_back(int(nodes_.size()));
        nodes_.push_back(std::move(child));
        deepest_ = std::max(deepest_, nodes_.back().ply);
    }
    rise(node);
}
void Deepening::rise(int node) {
    for (int at = node; at >= 0; at = nodes_[size_t(at)].parent) {
        ++nodes_[size_t(at)].size;
        const auto order = ranked(at);
        if (order.empty())
            continue;
        nodes_[size_t(at)].score = nodes_[size_t(order[0])].score;
        nodes_[size_t(at)].eval = nodes_[size_t(order[0])].eval;
        // Tout est clos dessous : inutile d'y revenir.
        nodes_[size_t(at)].closed =
            std::all_of(order.begin(), order.end(), [&](int child) { return nodes_[size_t(child)].closed; });
    }
}
QJsonObject Deepening::saved() const {
    QJsonArray list;
    for (const auto &node : nodes_)
        list << QJsonArray{node.fen,  node.uci,  node.san,     node.parent, node.ply,
                           node.score, node.eval, node.size, node.searched, node.closed};
    return {{"version", 1}, {"chess960", chess960_}, {"nodes", list}};
}
bool Deepening::restore(const QJsonObject &file) {
    clear();
    chess960_ = file["chess960"].toBool();
    const auto list = file["nodes"].toArray();
    for (const auto &each : list) {
        const auto row = each.toArray();
        const int parent = row[3].toInt(-1), at = int(nodes_.size());
        // Un parent précède toujours ses enfants : un fichier abîmé s'arrête ici.
        if (row.size() != 10 || (at == 0) != (parent < 0) || parent >= at) {
            clear();
            return false;
        }
        Node node{row[0].toString(), row[1].toString(), row[2].toString(), parent, row[4].toInt()};
        node.score = row[5].toDouble();
        node.eval = row[6].toString();
        node.size = row[7].toInt();
        node.searched = row[8].toBool();
        node.closed = row[9].toBool();
        if (parent >= 0)
            nodes_[size_t(parent)].children.push_back(at);
        deepest_ = std::max(deepest_, node.ply);
        nodes_.push_back(std::move(node));
    }
    return !nodes_.empty();
}
} // namespace t64

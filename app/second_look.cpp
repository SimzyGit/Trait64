// SPDX-License-Identifier: AGPL-3.0-or-later
// Regarder une position de plus près : le coup que l'on voulait jouer et pourquoi il ne va pas,
// l'avis du moteur à mesure qu'il creuse, un second moteur qui veille, deux positions côte à
// côte et la frise de la partie.
#include "accuracy.h"
#include "controller.h"
#include "move_notation.h"
#include "require.h"
#include "structure.h"
#include <QFileInfo>
#include <algorithm>
using t64::require;

namespace {
QString text(const std::string &value) {
    return QString::fromStdString(value);
}
constexpr int keptTrails = 60;
} // namespace

// « Et si je jouais cela ? » : le moteur cherche d'abord le meilleur coup, puis la réponse au coup
// proposé ; les deux suites rejouées disent ce qui les sépare.
void Controller::tryMove(const QString &uci) {
    const auto path = settings_.value("enginePath").toString();
    if (!QFileInfo(path).isExecutable()) {
        emit message(tr("Choisissez d’abord un moteur."), true);
        return;
    }
    if (tried_.value("running").toBool())
        return;
    const auto fen = text(game_.nodes[size_t(node_)].fen);
    const bool variant = game_.chess960;
    const auto board = t64::checkedBoard(fen.toStdString(), variant);
    const auto move = chess::uci::uciToMove(board, uci.toStdString());
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    if (std::ranges::find(legal, move) == legal.end())
        return;
    auto after = board;
    after.makeMove(move);
    const auto next = text(after.getFen());
    const int side = board.sideToMove() == chess::Color::WHITE ? 1 : -1;
    if (analysis_)
        toggleAnalysis();
    tried_ = {{"running", true}, {"fen", fen}, {"uci", uci}, {"san", t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation())}};
    emit triedChanged();
    auto *engine = new t64::Uci(this);
    const auto close = [this, engine] {
        tried_["running"] = false;
        engine->shutdown();
        engine->deleteLater();
        emit triedChanged();
    };
    connect(engine, &t64::Uci::failed, this, [this, close](const QString &reason) {
        close();
        emit message(reason, true);
    });
    auto best = std::make_shared<QVariantMap>();
    connect(engine, &t64::Uci::completed, this, [=, this](const QString &, const QVariantList &lines) {
        const auto line = lines.isEmpty() ? QVariantMap() : lines.first().toMap();
        if (best->isEmpty()) {
            *best = line;
            if (line.isEmpty() || t64::checkedBoard(next.toStdString(), variant).isGameOver().second != chess::GameResult::NONE) {
                tried_["why"] = tr("Ce coup termine la partie.");
                close();
                return;
            }
            engine->analyseToDepth(next, "position fen " + next, 18, 3000, variant);
            return;
        }
        const double loss = std::max(0., side * ((*best)["score"].toDouble() - line["score"].toDouble()));
        const auto top = (*best)["uci"].toString();
        tried_["best"] = t64::displaySan((*best)["san"].toString().section(' ', 0, 0).toStdString(), frenchNotation());
        tried_["bestEval"] = (*best)["eval"];
        tried_["eval"] = line["eval"];
        tried_["loss"] = loss;
        // Les suites se rejouent coup par coup sur l'échiquier de la fenêtre.
        const QVariantMap row{{"fen", fen}, {"variant960", variant}, {"played", uci}, {"reply", line["uci"]}, {"best", top}};
        const auto story = explainRow(row, false);
        tried_["steps"] = story["steps"];
        tried_["bestSteps"] = explainRow(row, true)["steps"];
        tried_["why"] = top.section(' ', 0, 0) == uci ? tr("C’est le coup que le moteur proposait.")
                        : loss < .3                   ? tr("Ce coup se joue : il vaut presque le meilleur.")
                                                      : story["why"].toString();
        close();
    });
    engine->start(path, engineThreads(), 128, 1);
    engine->analyseToDepth(fen, "position fen " + fen, 18, 3000, variant);
}

// Une ligne par profondeur, la dernière reçue : on y lit le moment où le moteur change d'avis.
void Controller::followDepth(const QString &fen, const QVariantMap &first) {
    const int depth = first["depth"].toInt();
    if (depth < 1 || fen.isEmpty() || first["bound"].toBool())
        return;
    auto known = depthTrails_.find(fen);
    if (known == depthTrails_.end()) {
        if (depthTrails_.size() >= keptTrails)
            depthTrails_.clear();
        known = depthTrails_.insert(fen, {});
    }
    (*known)[depth] = {first["uci"].toString().section(' ', 0, 0), first["san"].toString().section(' ', 0, 0),
                       first["eval"].toString(), first["score"].toDouble()};
}
QVariantList Controller::depthTrail() const {
    QVariantList rows;
    QString last;
    const auto known = depthTrails_.constFind(text(game_.nodes[size_t(node_)].fen));
    if (known == depthTrails_.cend())
        return rows;
    for (auto at = known->cbegin(); at != known->cend(); ++at) {
        rows << QVariantMap{{"depth", at.key()}, {"uci", at->uci}, {"san", t64::displaySan(at->san.toStdString(), frenchNotation())},
                            {"eval", at->eval}, {"score", at->score}, {"changed", !last.isEmpty() && last != at->uci}};
        last = at->uci;
    }
    return rows;
}

// Le témoin suit l'analyse sur un seul fil ; on ne l'entend que lorsqu'il n'est pas d'accord.
void Controller::askWitness() {
    const auto key = settings_.value("witnessEngine").toString();
    const bool wanted = !key.isEmpty() && analysis_ && !playing_ && !away_ && !trainingActive() && !threatActive();
    if (!wanted) {
        if (witness_)
            witness_->stop();
        if (!witnessView_.isEmpty()) {
            witnessView_.clear();
            emit witnessChanged();
        }
        return;
    }
    if (witness_ && witnessKey_ != key) {
        witness_->shutdown();
        std::exchange(witness_, nullptr)->deleteLater();
    }
    if (!witness_) {
        const auto setup = engineSetup(key);
        witnessKey_ = key;
        witness_ = new t64::Uci(this);
        connect(witness_, &t64::Uci::lines, this, [this](const QVariantList &lines) {
            if (lines.isEmpty())
                return;
            const auto first = lines.first().toMap();
            if (first["bound"].toBool() || first["fen"].toString() != text(game_.nodes[size_t(node_)].fen))
                return;
            witnessView_ = {{"name", witness_->name()}, {"uci", first["uci"].toString().section(' ', 0, 0)},
                            {"san", t64::displaySan(first["san"].toString().section(' ', 0, 0).toStdString(), frenchNotation())},
                            {"eval", first["eval"]}, {"score", first["score"]}, {"depth", first["depth"]}, {"fen", first["fen"]}};
            emit witnessChanged();
        });
        connect(witness_, &t64::Uci::failed, this, [this](const QString &reason) {
            settings_.remove("witnessEngine"); // sans quoi l'échec reviendrait à chaque coup
            emit preferencesChanged();
            emit message(reason, true);
        });
        witness_->start(setup["enginePath"].toString(), 1, std::min(128, setup.value("hash", 128).toInt()), 1, 20,
                        setup["syzygyPath"].toString(), setup["uciOptions"].toMap());
    }
    witness_->analyse(text(game_.nodes[size_t(node_)].fen), positionCommand(), false, 800, settings_.value("analysisDepth", 0).toInt(), game_.chess960);
}
// Ce que dit le témoin, et s'il contredit le moteur affiché : un autre coup, à une demi-pièce près.
QVariantMap Controller::witness() const {
    auto view = witnessView_;
    if (view.isEmpty() || engineLines_.isEmpty())
        return view;
    const auto first = engineLines_.first().toMap();
    if (first["fen"] != view["fen"])
        return {};
    const double a = first["score"].toDouble(), b = view["score"].toDouble();
    const bool decided = std::min(std::abs(a), std::abs(b)) > 4 && a * b > 0;
    view["differs"] = !decided && view["depth"].toInt() >= 10 && std::abs(a - b) >= 1;
    view["otherMove"] = first["uci"].toString().section(' ', 0, 0) != view["uci"].toString();
    return view;
}

QVariantMap Controller::comparePositions(const QString &first, const QString &second) const {
    try {
        const std::array boards{t64::checkedBoard(first.toStdString(), true), t64::checkedBoard(second.toStdString(), true)};
        struct Facts {
            int value[2]{}, reach[2]{}, pressure[2]{}, shield[2]{}, weak[2]{}, centre[2]{};
        };
        std::array<Facts, 2> facts;
        for (size_t i = 0; i < 2; ++i) {
            const auto &board = boards[i];
            auto &f = facts[i];
            const auto seen = t64::radiography(board);
            static constexpr int worth[]{1, 3, 3, 5, 9, 0};
            for (int at = 0; at < 64; ++at) {
                const auto square = chess::Square(at);
                const auto piece = board.at(square);
                if (piece == chess::Piece::NONE)
                    continue;
                const int side = piece.color() == chess::Color::WHITE ? 0 : 1;
                f.value[side] += worth[int(piece.type())];
                chess::Bitboard reached;
                switch (int(piece.type())) {
                case int(chess::PieceType::KNIGHT): reached = chess::attacks::knight(square); break;
                case int(chess::PieceType::BISHOP): reached = chess::attacks::bishop(square, board.occ()); break;
                case int(chess::PieceType::ROOK): reached = chess::attacks::rook(square, board.occ()); break;
                case int(chess::PieceType::QUEEN): reached = chess::attacks::queen(square, board.occ()); break;
                default: break; // pions et roi ne disent rien de l'activité
                }
                f.reach[side] += (reached & ~board.us(piece.color())).count();
            }
            for (const auto &square : seen.centre)
                f.centre[0] += square.white, f.centre[1] += square.black;
            for (int side = 0; side < 2; ++side) {
                const auto &of = side ? seen.black : seen.white;
                f.shield[side] = of.shield;
                f.weak[side] = int(of.weak.size());
                for (const auto &square : of.kingZone)
                    f.pressure[side] += side ? square.white : square.black;
            }
        }
        QVariantList rows;
        const auto add = [&](const char *key, int (Facts::*field)[2]) {
            rows << QVariantMap{{"key", key},
                                {"first", QVariantList{(facts[0].*field)[0], (facts[0].*field)[1]}},
                                {"second", QVariantList{(facts[1].*field)[0], (facts[1].*field)[1]}}};
        };
        add("material", &Facts::value);
        add("activity", &Facts::reach);
        add("centre", &Facts::centre);
        add("shield", &Facts::shield);
        add("pressure", &Facts::pressure);
        add("weak", &Facts::weak);
        QStringList squares;
        for (int at = 0; at < 64; ++at)
            if (boards[0].at(chess::Square(at)) != boards[1].at(chess::Square(at)))
                squares << text(std::string(chess::Square(at)));
        return {{"rows", rows}, {"squares", squares}, {"turns", QVariantList{boards[0].sideToMove() == chess::Color::WHITE, boards[1].sideToMove() == chess::Color::WHITE}}};
    } catch (const std::exception &e) {
        return {{"error", QString::fromUtf8(e.what())}};
    }
}

// La partie d'un coup d'œil : ses phases, et les moments qui l'ont faite.
QVariantMap Controller::gameTimeline() const {
    const auto line = game_.mainline();
    if (line.size() < 3)
        return {};
    QVariantList phases, marks;
    int phase = -1, from = 0;
    const auto close = [&](int to) {
        if (phase >= 0 && to >= from)
            phases << QVariantMap{{"phase", phase}, {"from", from}, {"to", to}};
    };
    const auto add = [&](size_t at, const char *kind, const QString &more = {}) {
        const auto number = game_.boardOf(line[at - 1]).fullMoveNumber();
        const bool white = game_.boardOf(line[at - 1]).sideToMove() == chess::Color::WHITE;
        marks << QVariantMap{{"ply", int(at)}, {"node", line[at]}, {"kind", kind}, {"white", white}, {"more", more},
                             {"move", QString::number(number) + (white ? ". " : "… ") + moveText(game_.nodes[size_t(line[at])].san)}};
    };
    QHash<int, double> losses;
    for (const auto &value : review_) {
        const auto row = value.toMap();
        if (row["lossKnown"].toBool())
            losses.insert(row["node"].toInt(), row["loss"].toDouble());
    }
    bool queens = true, short_[2]{};
    const auto clocks = t64::moveTimes(game_);
    for (size_t i = 0; i < line.size(); ++i) {
        const auto board = game_.boardOf(line[i]);
        const int now = int(t64::phaseOf(board, int(i)));
        if (now != phase) {
            close(int(i) - 1);
            phase = now;
            from = int(i);
        }
        if (!i)
            continue;
        const auto &node = game_.nodes[size_t(line[i])];
        if (node.san.starts_with("O-O"))
            add(i, "castle");
        if (queens && board.pieces(chess::PieceType::QUEEN).empty()) {
            queens = false;
            add(i, "queens");
        }
        if (node.san.find('=') != std::string::npos)
            add(i, "promotion");
        const double loss = losses.value(line[i]);
        if (loss >= 200)
            add(i, "blunder", QString::number(qRound(loss)));
        else if (loss >= 100)
            add(i, "mistake", QString::number(qRound(loss)));
        const size_t side = i % 2 ? 0 : 1;
        if (i > 20 && clocks[i] >= 300 && !short_[side]) {
            short_[side] = true; // une longue réflexion par joueur suffit à dire où il a hésité
            add(i, "think", QString::number(qRound(clocks[i] / 60)));
        }
    }
    close(int(line.size()) - 1);
    return {{"plies", int(line.size()) - 1}, {"phases", phases}, {"marks", marks}, {"reviewed", !losses.isEmpty()}};
}

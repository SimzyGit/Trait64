// SPDX-License-Identifier: AGPL-3.0-or-later
// Le moteur au-delà de la ligne affichée : l'analyse profonde, qui construit seule l'arbre
// des suites ; la recherche limitée à quelques coups ; l'avis du moteur dans l'arbre
// d'ouvertures ; l'aperçu d'une position plus loin dans une ligne.
#include "deepening.h"
#include "controller.h"
#include "move_notation.h"
#include "require.h"
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QThread>
#include <algorithm>
#include <functional>
using t64::require;

namespace {
constexpr double shownLoss = .07; // chances de gain qu'un coup montré peut perdre sur le meilleur
constexpr int shownRows = 150;
} // namespace

// Une ligne par suite : la principale, puis, en retrait, les écarts qui se valent.
void Controller::showDeepening() {
    if (!deepening_ || deepening_->nodes().empty()) {
        deep_.clear();
        emit deepAnalysisChanged();
        return;
    }
    const auto &nodes = deepening_->nodes();
    QVariantList rows;
    std::function<void(int, int)> branch = [&](int start, int level) {
        std::vector<int> line{start};
        while (!nodes[size_t(line.back())].children.empty() && nodes[size_t(line.back())].searched)
            line.push_back(deepening_->ranked(line.back()).front());
        QStringList sans, moves;
        for (const int at : line)
            if (nodes[size_t(at)].parent >= 0) {
                sans << nodes[size_t(at)].san;
                moves << nodes[size_t(at)].uci;
            }
        if (sans.isEmpty() || rows.size() >= shownRows)
            return;
        const int from = nodes[size_t(start)].parent < 0 ? start : nodes[size_t(start)].parent;
        rows << QVariantMap{{"level", level},
                            {"line", t64::numberedLine(nodes[size_t(from)].fen, sans, frenchNotation(), 16)},
                            {"eval", nodes[size_t(line[0])].eval},
                            {"size", nodes[size_t(line[0])].size},
                            {"fen", nodes[size_t(from)].fen},
                            {"uci", moves.join(' ')}};
        if (level >= 3)
            return;
        for (const int at : line)
            if (nodes[size_t(at)].searched && nodes[size_t(at)].children.size() > 1) {
                const auto order = deepening_->ranked(at);
                for (size_t i = 1; i < order.size(); ++i)
                    if (deepening_->worth(order[i], shownLoss) && (level == 0 || nodes[size_t(order[i])].searched))
                        branch(order[i], level + 1);
            }
    };
    branch(0, 0);
    deep_ = {{"fen", nodes[0].fen},
             {"running", deepening_->running()},
             {"studied", deepening_->studied()},
             {"depth", deepening_->deepest()},
             {"eval", nodes[0].eval},
             {"rows", rows}};
    emit deepAnalysisChanged();
}
void Controller::saveDeepening() const {
    QSaveFile file(deepeningFile());
    if (deepening_ && !deepening_->nodes().empty() && file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(deepening_->saved()).toJson(QJsonDocument::Compact));
        file.commit();
    }
}
void Controller::startDeepAnalysis(int lines, double seconds, int positions) {
    try {
        const auto path = settings_.value("enginePath").toString();
        require(QFileInfo(path).isExecutable(), "Choisissez d’abord un moteur.");
        require(!trainingActive() && !playing_, "Terminez l’entraînement ou la partie.");
        if (!deepening_) {
            deepening_ = new t64::Deepening(this);
            deepRefresh_.setSingleShot(true);
            deepRefresh_.setInterval(400);
            connect(&deepRefresh_, &QTimer::timeout, this, &Controller::showDeepening);
            connect(deepening_, &t64::Deepening::changed, this, [this] {
                if (!deepening_->running() || deepening_->studied() % 20 == 0)
                    saveDeepening();
                if (!deepRefresh_.isActive())
                    deepRefresh_.start();
            });
            connect(deepening_, &t64::Deepening::failed, this, [this](const QString &why) { emit message(why, true); });
            if (QFile file(deepeningFile()); file.open(QIODevice::ReadOnly))
                deepening_->restore(QJsonDocument::fromJson(file.readAll()).object());
        }
        if (deepening_->running())
            return;
        const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
        require(t64::gameResult(game_.boardAt(node_)).second == chess::GameResult::NONE, "La partie est finie dans cette position.");
        // La même position : on reprend où l'on en était. Une autre : on recommence.
        if (deepening_->nodes().empty() || deepening_->nodes()[0].fen != fen)
            deepening_->begin(fen, game_.chess960);
        if (analysis_) // deux moteurs se partageraient les cœurs
            toggleAnalysis();
        deepening_->run(path, engineThreads(), engineHashMb(), std::clamp(lines, 2, 8), std::clamp(int(seconds * 1000), 100, 10000),
                        std::clamp(positions, 10, 20000));
        showDeepening();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::pauseDeepAnalysis() {
    if (!deepening_)
        return;
    deepening_->pause();
    saveDeepening();
    showDeepening();
}
void Controller::clearDeepAnalysis() {
    if (deepening_)
        deepening_->clear();
    QFile::remove(deepeningFile());
    showDeepening();
}
// Les suites retenues entrent dans l'étude comme des variantes, l'évaluation au bout de chacune.
void Controller::insertDeepAnalysis() {
    try {
        require(deepening_ && !deepening_->nodes().empty(), "Aucune analyse à ajouter.");
        require(!trainingActive(), "Terminez l’entraînement.");
        const auto &nodes = deepening_->nodes();
        int root = -1;
        if (QString::fromStdString(game_.nodes[size_t(node_)].fen) == nodes[0].fen)
            root = node_;
        for (size_t i = 0; root < 0 && i < game_.nodes.size(); ++i)
            if (QString::fromStdString(game_.nodes[i].fen) == nodes[0].fen)
                root = int(i);
        require(root >= 0, "Cette analyse porte sur une position absente de l’étude ouverte.");
        remember();
        int added = 0;
        std::function<void(int, int)> add = [&](int from, int into) {
            bool leaf = true;
            for (const int child : deepening_->ranked(from)) {
                const bool best = child == deepening_->ranked(from).front();
                if (!nodes[size_t(from)].searched || added >= 600 || (!best && !(nodes[size_t(child)].searched && deepening_->worth(child, shownLoss / 2))))
                    continue;
                leaf = false;
                ++added;
                add(child, game_.play(into, nodes[size_t(child)].uci.toStdString()));
            }
            auto &comment = game_.nodes[size_t(into)].comment;
            if (leaf && into != root && comment.find("[%eval") == std::string::npos) {
                auto eval = nodes[size_t(from)].eval;
                eval.remove(" ≈").replace("−M", "#-").replace("+M", "#");
                comment += (comment.empty() ? "" : " ") + ("[%eval " + eval + "]").toStdString();
            }
        };
        add(0, root);
        node_ = root;
        refresh(true);
        emit message(counted(tr("%1 coup(s) ajouté(s) à l’étude.").arg(added)));
    } catch (const std::exception &e) {
        fail(e);
    }
}

QStringList Controller::searchMoves() const {
    return searchMovesFen_ == QString::fromStdString(game_.nodes[size_t(node_)].fen) ? searchMoves_ : QStringList();
}
void Controller::limitAnalysis(const QStringList &moves) {
    searchMoves_ = moves;
    searchMovesFen_ = moves.isEmpty() ? QString() : QString::fromStdString(game_.nodes[size_t(node_)].fen);
    forgetEngineLines();
    if (analysis_)
        requestEngine();
    else
        emit engineChanged();
}
QVariantList Controller::playableMoves() const {
    const auto board = game_.boardAt(node_);
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    QVariantList list;
    for (const auto move : legal)
        list << QVariantMap{{"uci", QString::fromStdString(chess::uci::moveToUci(move, game_.chess960))},
                            {"san", t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation())}};
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) { return a.toMap()["san"].toString() < b.toMap()["san"].toString(); });
    return list;
}
QVariantMap Controller::lineFen(const QString &fen, const QString &line, int count) const {
    try {
        auto board = t64::checkedBoard(fen.toStdString(), game_.chess960);
        const auto moves = line.split(' ', Qt::SkipEmptyParts);
        QString last;
        for (int i = 0; i < count && i < moves.size(); ++i) {
            chess::Movelist legal;
            chess::movegen::legalmoves(legal, board);
            const auto wanted = moves[i].toStdString();
            const auto found = std::find_if(legal.begin(), legal.end(), [&](chess::Move m) { return chess::uci::moveToUci(m, game_.chess960) == wanted; });
            if (found == legal.end())
                break;
            board.makeMove(*found);
            last = moves[i];
        }
        return {{"fen", QString::fromStdString(board.getFen())}, {"uci", last}};
    } catch (const std::exception &) {
        return {};
    }
}

// Un second moteur, sur un seul cœur, note les coups de l'arbre pendant qu'on lit : la même
// recherche pour tous, limitée à ces coups. Ce qui est noté est gardé pour la séance.
void Controller::requestTreeEvals() {
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    const auto path = settings_.value("enginePath").toString();
    if (!settings_.value("treeEval", false).toBool() || trainingActive() || playing_ || openings_.isEmpty() || !QFileInfo(path).isExecutable()) {
        if (treeEngine_)
            treeEngine_->stop();
        return;
    }
    if (treeEvals_["fen"] == fen)
        return;
    treeEvals_ = {{"fen", fen}, {"moves", treeEvalCache_.value(fen)}};
    emit treeEvalsChanged();
    if (treeEvalCache_.contains(fen))
        return;
    if (!treeEngine_) {
        treeEngine_ = new t64::Uci(this);
        const auto take = [this](const QString &searched, const QVariantList &lines) {
            QVariantMap moves;
            for (const auto &each : lines) {
                const auto line = each.toMap();
                moves[line["uci"].toString().section(' ', 0, 0)] = QVariantMap{{"eval", line["eval"]}, {"score", line["score"]}, {"depth", line["depth"]}};
            }
            if (treeEvals_["fen"] != searched || moves.isEmpty())
                return;
            treeEvals_["moves"] = moves;
            emit treeEvalsChanged();
        };
        connect(treeEngine_, &t64::Uci::lines, this, [take](const QVariantList &lines) {
            if (!lines.isEmpty())
                take(lines.first().toMap()["fen"].toString(), lines);
        });
        connect(treeEngine_, &t64::Uci::completed, this, [this, take](const QString &searched, const QVariantList &lines) {
            take(searched, lines);
            if (treeEvalCache_.size() > 2000)
                treeEvalCache_.clear();
            if (treeEvals_["fen"] == searched)
                treeEvalCache_[searched] = treeEvals_.value("moves").toMap();
        });
    }
    constexpr int most = 12;
    if (treeEnginePath_ != path || !treeEngine_->ready()) {
        treeEnginePath_ = path;
        treeEngine_->start(path, 1, 64, most);
    }
    QStringList moves;
    for (const auto &row : openings_)
        if (moves.size() < most)
            moves << row.toMap()["uci"].toString();
    treeEngine_->setSearchMoves(moves);
    treeEngine_->analyseToDepth(fen, "position fen " + fen, 20, 5000, game_.chess960);
}

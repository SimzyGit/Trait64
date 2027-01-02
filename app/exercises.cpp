// SPDX-License-Identifier: AGPL-3.0-or-later
// Des exercices que le logiciel fabrique : une finale au hasard jugée par les tables, les
// tactiques manquées ou trouvées dans les parties récentes, et le puzzle dicté à voix haute.
#include "controller.h"
#include "drill_positions.h"
#include "require.h"
#include "syzygy.h"
#include "tactics.h"
#include "voice.h"
#include "explorer.h"
#include <QCryptographicHash>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRandomGenerator>
#include <QtConcurrent>
using t64::require;

namespace {
constexpr int endgameTries = 25, localTries = 4000, scoutDepth = 15;

// Une position légale avec ce matériel (« KRPvKR », Blancs d'abord), vide si le tirage échoue.
std::string scattered(const QString &material, bool whiteToMove) {
    auto *random = QRandomGenerator::global();
    std::array<char, 64> board{};
    for (const bool white : {true, false})
        for (const QChar piece : material.section('v', white ? 0 : 1, white ? 0 : 1)) {
            int square;
            do
                square = piece == 'P' ? random->bounded(8, 56) : random->bounded(64);
            while (board[size_t(square)]);
            board[size_t(square)] = white ? piece.toLatin1() : char(std::tolower(piece.toLatin1()));
        }
    std::string fen;
    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;
        for (int file = 0; file < 8; ++file) {
            const char piece = board[size_t(rank * 8 + file)];
            if (!piece) {
                ++empty;
                continue;
            }
            if (empty)
                fen += std::to_string(std::exchange(empty, 0));
            fen += piece;
        }
        if (empty)
            fen += std::to_string(empty);
        if (rank)
            fen += '/';
    }
    return fen + (whiteToMove ? " w - - 0 1" : " b - - 0 1");
}
// Ni échec ni prise gagnante d'entrée : il reste une finale à jouer.
bool quiet(const std::string &fen) {
    try {
        const auto board = t64::checkedBoard(fen);
        return !board.inCheck() && t64::bestCaptureGain(board) <= 0;
    } catch (const std::exception &) {
        return false;
    }
}
} // namespace

void Controller::requestRandomEndgame(const QString &material, const QString &goal, int elo) {
    static const QRegularExpression valid("^K[QRBNP]{0,3}vK[QRBNP]{0,3}$");
    if (!valid.match(material).hasMatch() || !QStringList{"win", "draw"}.contains(goal) || trainingActive())
        return;
    emit message(tr("Recherche d’une finale…"));
    tryRandomEndgame(material, goal, elo, endgameTries);
}
void Controller::tryRandomEndgame(const QString &material, const QString &goal, int elo, int left) {
    // Pour gagner, on a le camp le plus fort ; pour tenir, l'autre. On commence toujours.
    const bool white = goal == "win";
    const auto begin = [=, this](const QString &fen) {
        emit drillReady({{"kind", "random"}, {"fen", fen}});
        startEndgame("random:" + material + ":" + goal, fen, white, goal, 0, elo);
    };
    QString candidate;
    t64::syzygy::open(syzygyFolder());
    for (int i = 0; i < localTries; ++i) {
        const auto fen = scattered(material, white);
        if (!quiet(fen))
            continue;
        candidate = QString::fromStdString(fen);
        const auto seen = t64::syzygy::probe(candidate);
        if (seen.isEmpty())
            break; // pas de table sur l'ordinateur : Lichess tranchera
        if (seen["verdict"] == goal)
            return begin(candidate);
        candidate.clear();
    }
    if (candidate.isEmpty() || left <= 0) {
        emit drillReady({});
        emit message(goal == "draw" ? tr("Aucune nulle trouvée avec ce matériel.") : tr("Aucun gain trouvé avec ce matériel."), true);
        return;
    }
    auto *judge = new t64::OpeningExplorer(this);
    connect(judge, &t64::OpeningExplorer::ready, this, [=, this](const QVariantMap &report) {
        judge->deleteLater();
        report["verdict"] == goal ? begin(candidate) : tryRandomEndgame(material, goal, elo, left - 1);
    });
    connect(judge, &t64::OpeningExplorer::failed, this, [this, judge](const QString &error) {
        judge->deleteLater();
        emit drillReady({});
        emit message(error, true);
    });
    judge->query("tablebase", candidate, {});
}

// Les parties récentes, relues sans moteur pour repérer où un coup gagne du matériel ou mate ;
// le moteur ne vérifie que ces positions-là : un seul coup doit gagner.
void Controller::harvestRecentTactics(int games) {
    try {
        require(!scouting(), "Une recherche est déjà en cours.");
        require(!playingOnline(), "Pas de moteur pendant une partie contre quelqu’un.");
        const auto setup = engineSetup({});
        require(QFileInfo(setup["enginePath"].toString()).isExecutable(), "Installez d’abord un moteur.");
        scout_ = {{"running", true}, {"found", 0}, {"seen", 0}, {"total", 0}};
        emit scoutChanged();
        auto *watcher = new QFutureWatcher<QStringList>(this);
        connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, setup] {
            watcher->deleteLater();
            if (!scouting())
                return;
            scoutTodo_ = watcher->result();
            scout_["total"] = scoutTodo_.size();
            if (scoutTodo_.isEmpty())
                return endScout();
            connect(&scoutEngine_, &t64::Uci::completed, this, &Controller::scouted, Qt::UniqueConnection);
            connect(&scoutEngine_, &t64::Uci::failed, this, &Controller::scoutFailed, Qt::UniqueConnection);
            scoutEngine_.setBackground(true);
            scoutEngine_.start(setup["enginePath"].toString(), 1, 64, 2);
            nextScout();
        });
        watcher->setFuture(QtConcurrent::run([path = db_->path(), games] {
            QStringList out;
            try {
                t64::Database db(path);
                for (const auto &pgn : db.recentPgns(std::clamp(games, 10, 2000))) {
                    try {
                        const auto game = t64::parsePgn(pgn.toStdString()).front();
                        if (game.chess960)
                            continue;
                        const auto line = game.mainline();
                        for (size_t i = 9; i < line.size(); ++i) {
                            const auto board = game.boardAt(line[i]);
                            int gain = 0;
                            bool mate = false;
                            const auto uci = t64::immediateRefutation(board, &gain, &mate);
                            const auto &last = game.nodes[size_t(line[i])];
                            // Reprendre sur la case où l'on vient de prendre n'apprend rien.
                            if (uci.empty() || (!mate && (gain < 3 || uci.substr(2, 2) == last.uci.substr(2, 2))))
                                continue;
                            out << QString::fromStdString(last.fen);
                            ++i; // la position suivante est la même occasion
                        }
                    } catch (const std::exception &) {
                        // Une partie illisible n'arrête pas les autres.
                    }
                    if (out.size() >= 400)
                        break;
                }
            } catch (const std::exception &e) {
                qWarning("parties récentes : %s", e.what());
            }
            return out;
        }));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::nextScout() {
    if (!scouting())
        return;
    if (scoutTodo_.isEmpty())
        return endScout();
    scoutFen_ = scoutRoot_ = scoutTodo_.takeFirst();
    scoutLine_.clear();
    scout_["seen"] = scout_.value("total").toInt() - scoutTodo_.size();
    emit scoutChanged();
    scoutEngine_.analyseToDepth(scoutFen_, "position fen " + scoutFen_, scoutDepth, 1500);
}
void Controller::scouted(const QString &fen, const QVariantList &lines) {
    if (!scouting() || fen != scoutFen_)
        return;
    try {
        auto board = t64::checkedBoard(fen.toStdString());
        const int side = board.sideToMove() == chess::Color::WHITE ? 1 : -1;
        const auto worth = [&](int i) { return i < lines.size() ? side * lines[i].toMap()["score"].toDouble() : -100.0; };
        const auto best = lines.value(0).toMap();
        const auto moves = best["uci"].toString().split(' ', Qt::SkipEmptyParts);
        const bool alone = !moves.isEmpty() && worth(0) >= 2 && worth(0) - worth(1) >= 1.5;
        if (alone) {
            scoutLine_ << moves.first();
            board.makeMove(chess::uci::uciToMove(board, moves.first().toStdString()));
            const auto reply = moves.value(1);
            // La suite, tant qu'un seul coup gagne, jusqu'à trois coups du camp au trait.
            if (!reply.isEmpty() && scoutLine_.size() < 5) {
                scoutLine_ << reply;
                board.makeMove(chess::uci::uciToMove(board, reply.toStdString()));
                scoutFen_ = QString::fromStdString(board.getFen());
                scoutEngine_.analyseToDepth(scoutFen_, "position fen " + scoutFen_, scoutDepth, 1500);
                return;
            }
        }
        if (scoutLine_.size() % 2 == 0 && !scoutLine_.isEmpty())
            scoutLine_.removeLast(); // finir sur un coup de celui qui cherche
        if (!scoutLine_.isEmpty()) {
            const int length = int(scoutLine_.size() + 1) / 2;
            const auto pieces = t64::checkedBoard(scoutRoot_.toStdString()).occ().count();
            const auto solution = scoutLine_.join(' ');
            const auto ref = "recent:" + QCryptographicHash::hash((scoutRoot_ + ' ' + solution).toUtf8(), QCryptographicHash::Sha1).toHex();
            const int added = db_->addPuzzles({{ref, scoutRoot_, solution,
                                                QString(pieces <= 12 ? "endgame" : "middlegame") + (std::abs(worth(0)) > 50 ? " mate" : " advantage"),
                                                "recent", 1100 + 300 * length, 0, {}}});
            scout_["found"] = scout_.value("found").toInt() + added;
        }
    } catch (const std::exception &e) {
        qWarning("puzzle écarté : %s", e.what());
    }
    nextScout();
}
void Controller::scoutFailed(const QString &error) {
    if (!scouting())
        return;
    emit message(error, true);
    endScout();
}
void Controller::endScout() {
    if (!scouting())
        return;
    scoutEngine_.shutdown();
    scoutTodo_.clear();
    scout_["running"] = false;
    emit scoutChanged();
    refreshPuzzleStats();
    emit puzzlesChanged();
    emit message(counted(tr("%1 puzzle(s) tiré(s) des parties récentes.").arg(scout_.value("found").toInt())));
}

// Peu de pièces, dites à voix haute : on garde la position en tête et l'on annonce le coup.
QVariantMap Controller::voiceQuiz(int level) {
    level = std::clamp(level, 1, 3);
    try {
        const int most = level <= 1 ? 7 : level == 2 ? 11 : 16;
        for (const auto &theme : level <= 1 ? QStringList{"mateIn1", "mateIn2", "endgame"} : QStringList{"mateIn2", "endgame", ""})
            for (const auto id : db_->pickPuzzles(60, 700 + 300 * level, 700, theme, {})) {
                const auto puzzle = db_->puzzle(id);
                const auto fen = puzzle["fen"].toString();
                const auto board = t64::checkedBoard(fen.toStdString());
                if (board.occ().count() > most)
                    continue;
                const auto solution = puzzle["solution"].toString().section(' ', 0, 0);
                return {{"fen", fen}, {"spoken", positionInWords(fen)}, {"answer", solution},
                        {"line", moveLabel(QString::fromStdString(chess::uci::moveToSan(board, chess::uci::uciToMove(board, solution.toStdString()))))},
                        {"flipped", board.sideToMove() == chess::Color::BLACK}};
            }
        require(false, "Aucune position assez légère : importez d’abord la base de puzzles.");
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}
// Tant qu'un exercice écoute, le coup dit lui revient au lieu de se jouer sur l'échiquier.
void Controller::listenFor(const QString &fen) {
    dictated_.clear();
    if (fen.isEmpty())
        return;
    try {
        t64::checkedBoard(fen.toStdString());
        dictated_ = fen;
    } catch (const std::exception &e) {
        fail(e);
    }
}

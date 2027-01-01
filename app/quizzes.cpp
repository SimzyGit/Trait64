// SPDX-License-Identifier: AGPL-3.0-or-later
// Les exercices de tête. De la banque de puzzles : la visualisation (une suite de coups lue
// sans bouger les pièces, puis une question sur la position d'arrivée), le plan (trois idées
// décrites en mots, une seule est la bonne) et le puzzle précédé de coups écrits. Des parties
// de la bibliothèque : la position à reconstituer, les défenseurs à désigner, la partie à
// suivre pendant que les pièces s'effacent.
#include "controller.h"
#include "drills.h"
#include "drill_positions.h"
#include "tactics.h"
#include "move_notation.h"
#include <algorithm>
#include <QFutureWatcher>
#include <QRandomGenerator>
#include <QtConcurrent>

namespace {
QString squareName(int index) {
    return QString(QChar('a' + index % 8)) + QChar('1' + index / 8);
}
QString pieceCode(const chess::Piece &piece) {
    if (piece == chess::Piece::NONE)
        return {};
    static const char letters[] = "PNBRQK";
    return QString(piece.color() == chess::Color::WHITE ? "w" : "b") + letters[int(piece.type())];
}
QStringList squareNames(const std::vector<int> &squares) {
    QStringList names;
    for (const int at : squares)
        names << squareName(at);
    return names;
}
} // namespace
namespace t64 {
std::string drillPosition(const Database &db, const std::function<bool(const chess::Board &)> &accept) {
    auto *random = QRandomGenerator::global();
    for (const auto &pgn : db.randomPgns(12, 30)) {
        const auto games = parsePgn(pgn.toStdString());
        const auto &game = games.front();
        const auto line = game.mainline();
        if (game.chess960 || line.size() < 20)
            continue;
        // Toutes les positions après l'ouverture, en partant de l'une d'elles au hasard.
        const int span = int(line.size()) - 12, from = random->bounded(span);
        for (int i = 0; i < span; ++i) {
            const auto &fen = game.nodes[size_t(line[size_t(12 + (from + i) % span)])].fen;
            if (accept(chess::Board(fen)))
                return fen;
        }
    }
    for (const auto id : db.pickPuzzles(40, 1500, 1500, {}, {})) {
        const auto fen = db.puzzle(id)["fen"].toString().toStdString();
        if (accept(chess::Board(fen)))
            return fen;
    }
    return {};
}
void requirePosition(const std::string &fen) {
    if (fen.empty())
        throw std::runtime_error(
            Controller::tr("Aucune position : importez des parties, ou la base de puzzles Lichess.").toStdString());
}
} // namespace t64
using t64::drillPosition;
using t64::requirePosition;

QVariantMap Controller::visualisationQuiz(int level) {
    try {
        level = std::clamp(level, 1, 3);
        const int plies = 2 * level;
        const QString theme = level == 1 ? QString() : level == 2 ? "long" : "veryLong";
        const int rating = settings_.value("puzzleRating", 1500).toInt();
        auto *random = QRandomGenerator::global();
        for (const auto id : db_->pickPuzzles(30, rating, 600, theme, {})) {
            const auto puzzle = db_->puzzle(id);
            const auto line = puzzle["solution"].toString().split(' ', Qt::SkipEmptyParts);
            if (line.size() < plies)
                continue;
            chess::Board board(puzzle["fen"].toString().toStdString());
            const chess::Board start = board;
            QStringList moves;
            QList<int> touched;
            for (int i = 0; i < plies; ++i) {
                const auto move = chess::uci::uciToMove(board, line[i].toStdString());
                moves << t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation());
                touched << move.from().index() << move.to().index();
                board.makeMove(move);
            }
            // Une case dont le contenu a changé, de préférence : c'est là que l'œil se trompe.
            QList<int> changed;
            for (const int sq : touched)
                if (start.at(chess::Square(sq)) != board.at(chess::Square(sq)) && !changed.contains(sq))
                    changed << sq;
            const auto &pool = changed.isEmpty() ? touched : changed;
            const int square = pool[random->bounded(int(pool.size()))];
            return {{"fen", puzzle["fen"]},
                    {"flipped", start.sideToMove() == chess::Color::BLACK},
                    {"moves", moves},
                    {"firstMove", int(start.fullMoveNumber())},
                    {"whiteFirst", start.sideToMove() == chess::Color::WHITE},
                    {"square", squareName(square)},
                    {"answer", pieceCode(board.at(chess::Square(square)))}};
        }
        throw std::runtime_error(
            tr("Pas de puzzle assez long : importez la base Lichess, ou choisissez un niveau plus facile.").toStdString());
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}

// Une idée décrite comme on la dirait : la pièce, sa case d'arrivée, ce qu'elle y attaque.
QString Controller::describeMove(const chess::Board &board, const chess::Move &move) const {
    static const char *names[] = {QT_TR_NOOP("Le pion"), QT_TR_NOOP("Le cavalier"), QT_TR_NOOP("Le fou"),
                                  QT_TR_NOOP("La tour"), QT_TR_NOOP("La dame"),     QT_TR_NOOP("Le roi")};
    const auto piece = board.at(move.from());
    auto after = board;
    after.makeMove(move);
    const auto us = piece.color(), them = ~us;
    QStringList targets;
    for (int sq = 0; sq < 64; ++sq) {
        const auto target = after.at(chess::Square(sq));
        if (target == chess::Piece::NONE || target.color() != them || target.type() == chess::PieceType::PAWN)
            continue;
        if (chess::attacks::attackers(after, us, chess::Square(sq)).getBits() & (1ULL << move.to().index()))
            targets << squareName(sq);
    }
    auto text = tr("%1 va en %2").arg(tr(names[int(piece.type())]), squareName(move.to().index()));
    if (!targets.isEmpty())
        text += tr(" et vise %1").arg(targets.join(", "));
    return text;
}

QVariantMap Controller::planQuiz() {
    try {
        const int rating = settings_.value("puzzleRating", 1500).toInt();
        auto *random = QRandomGenerator::global();
        for (const char *theme : {"quietMove", "defensiveMove", ""}) {
            for (const auto id : db_->pickPuzzles(20, rating, 500, theme, {})) {
                const auto puzzle = db_->puzzle(id);
                const auto line = puzzle["solution"].toString().split(' ', Qt::SkipEmptyParts);
                chess::Board board(puzzle["fen"].toString().toStdString());
                const auto best = chess::uci::uciToMove(board, line.value(0).toStdString());
                if (best == chess::Move::NO_MOVE)
                    continue;
                // Les leurres : des coups tranquilles, d'une autre pièce si possible, pour
                // que la question porte sur l'idée et non sur la case.
                chess::Movelist legal;
                chess::movegen::legalmoves(legal, board);
                QList<chess::Move> quiet;
                for (const auto &m : legal)
                    if (m != best && !board.isCapture(m) && board.givesCheck(m) == chess::CheckType::NO_CHECK)
                        quiet << m;
                if (quiet.size() < 2)
                    continue;
                std::shuffle(quiet.begin(), quiet.end(), *random);
                std::stable_partition(quiet.begin(), quiet.end(), [&](const chess::Move &m) {
                    return m.from() != best.from();
                });
                QVariantList choices;
                for (const auto &m : {best, quiet[0], quiet[1]})
                    choices << QVariantMap{{"uci", QString::fromStdString(chess::uci::moveToUci(m))},
                                           {"text", describeMove(board, m)}};
                const int answer = random->bounded(3);
                choices.swapItemsAt(0, answer);
                QStringList san;
                auto walk = board;
                for (const auto &uci : line) {
                    const auto m = chess::uci::uciToMove(walk, uci.toStdString());
                    san << t64::displaySan(chess::uci::moveToSan(walk, m), frenchNotation());
                    walk.makeMove(m);
                }
                return {{"fen", puzzle["fen"]},
                        {"flipped", board.sideToMove() == chess::Color::BLACK},
                        {"choices", choices},
                        {"answer", answer},
                        {"line", san.join(' ')},
                        {"id", id}};
            }
        }
        throw std::runtime_error(tr("Aucune position : importez la base Lichess.").toStdString());
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}

QVariantMap Controller::memoryQuiz(int level) {
    try {
        level = std::clamp(level, 1, 3);
        static constexpr int fewest[]{5, 11, 19}, most[]{10, 18, 32};
        const auto fen = drillPosition(*db_, [&](const chess::Board &board) {
            const int count = board.occ().count();
            return count >= fewest[level - 1] && count <= most[level - 1];
        });
        requirePosition(fen);
        // Une seconde par pièce, à peu près : le temps de la regarder une fois.
        const int count = chess::Board(fen).occ().count();
        return {{"fen", QString::fromStdString(fen)}, {"seconds", std::max(6, count)}, {"pieces", count}};
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}
QVariantMap Controller::defenceQuiz() {
    try {
        auto *random = QRandomGenerator::global();
        const auto side = random->bounded(2) ? chess::Color::WHITE : chess::Color::BLACK;
        std::vector<int> answer;
        int square = -1;
        const auto accept = [&](int kind, const chess::Board &board) {
            square = -1;
            answer.clear();
            if (kind == 0)
                answer = t64::undefendedPieces(board, side);
            else if (kind == 1)
                for (const auto at : t64::hangingPieces(board, side))
                    answer.push_back(at.index());
            else {
                // Une pièce que plusieurs autres protègent : la question vaut la peine.
                std::vector<int> candidates;
                for (int at = 0; at < 64; ++at)
                    if (const auto piece = board.at(chess::Square(at));
                        piece != chess::Piece::NONE && piece.color() == side && t64::guards(board, side, at).size() >= 2)
                        candidates.push_back(at);
                if (candidates.empty())
                    return false;
                square = candidates[size_t(random->bounded(int(candidates.size())))];
                answer = t64::guards(board, side, square);
            }
            return !answer.empty() && answer.size() <= 5;
        };
        // Une petite bibliothèque peut n'avoir aucune pièce en prise : on passe alors à la
        // question suivante.
        int kind = random->bounded(3);
        std::string fen;
        for (int attempt = 0; attempt < 3 && fen.empty(); ++attempt) {
            kind = (kind + (attempt > 0)) % 3;
            fen = drillPosition(*db_, [&](const chess::Board &board) { return accept(kind, board); });
        }
        requirePosition(fen);
        static const char *kinds[]{"undefended", "hanging", "guards"};
        return {{"fen", QString::fromStdString(fen)},
                {"kind", kinds[kind]},
                {"white", side == chess::Color::WHITE},
                {"square", square < 0 ? QString() : squareName(square)},
                {"answer", squareNames(answer)}};
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}
QVariantMap Controller::followQuiz() {
    try {
        auto *random = QRandomGenerator::global();
        for (const auto &pgn : db_->randomPgns(12, 40)) {
            const auto games = t64::parsePgn(pgn.toStdString());
            const auto &game = games.front();
            const auto line = game.mainline();
            if (game.chess960 || line.size() < 31 || game.tags.contains("FEN"))
                continue;
            // Soixante demi-coups au plus : au-delà, c'est une épreuve de patience.
            const int plies = std::min(60, int(line.size()) - 1);
            QVariantList steps;
            QVariantMap questions;
            QList<int> touched;
            for (int ply = 1; ply <= plies; ++ply) {
                const auto &node = game.nodes[size_t(line[size_t(ply)])];
                const auto &board = game.boardOf(line[size_t(ply - 1)]);
                const auto move = chess::uci::uciToMove(board, node.uci);
                touched << move.from().index() << move.to().index();
                steps << QVariantMap{{"san", t64::displaySan(node.san, frenchNotation())},
                                     {"fen", QString::fromStdString(node.fen)}};
                if (ply % 10 == 0) {
                    const int at = touched[random->bounded(int(touched.size()))];
                    questions[QString::number(ply)] =
                        QVariantMap{{"square", squareName(at)},
                                    {"answer", pieceCode(chess::Board(node.fen).at(chess::Square(at)))}};
                    touched.clear();
                }
            }
            const auto tag = [&](const char *name) {
                const auto found = game.tags.find(name);
                return found == game.tags.end() ? QString("?") : QString::fromStdString(found->second);
            };
            return {{"fen", QString::fromStdString(game.nodes.front().fen)},
                    {"title", QString("%1 – %2, %3").arg(tag("White"), tag("Black"), tag("Date").left(4))},
                    {"steps", steps},
                    {"questions", questions}};
        }
        throw std::runtime_error(tr("Il faut quelques parties d’au moins quinze coups dans la bibliothèque.").toStdString());
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}
QVariantMap Controller::stepsQuiz(int level) {
    try {
        const int plies = 2 * std::clamp(level, 1, 3);
        const int rating = settings_.value("puzzleRating", 1500).toInt();
        std::mt19937 random(QRandomGenerator::global()->generate());
        for (const auto id : db_->pickPuzzles(30, rating, 400, {}, {})) {
            const auto puzzle = db_->puzzle(id);
            const auto target = puzzle["fen"].toString().toStdString();
            const auto solution = puzzle["solution"].toString().split(' ', Qt::SkipEmptyParts);
            const auto approach = t64::approachTo(target, plies, random);
            if (solution.isEmpty() || approach.moves.empty())
                continue;
            const auto write = [&](chess::Board board, const auto &line) {
                QStringList out;
                for (const auto &uci : line) {
                    const auto move = chess::uci::uciToMove(board, QString(uci).toStdString());
                    out << t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation());
                    board.makeMove(move);
                }
                return out;
            };
            QStringList moves;
            for (const auto &uci : approach.moves)
                moves << QString::fromStdString(uci);
            const chess::Board start(approach.fen);
            return {{"fen", QString::fromStdString(approach.fen)},
                    {"moves", write(start, moves)},
                    {"firstMove", 1},
                    {"whiteFirst", start.sideToMove() == chess::Color::WHITE},
                    {"flipped", start.sideToMove() == chess::Color::BLACK},
                    {"target", puzzle["fen"]},
                    {"answer", solution.first()},
                    {"line", write(chess::Board(target), solution).join(' ')}};
        }
        throw std::runtime_error(tr("Aucune position : importez la base Lichess.").toStdString());
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}
int Controller::judgeTyped(const QString &fen, const QString &typed, const QString &uci) const {
    try {
        const auto found = t64::typedMatches(t64::checkedBoard(fen.toStdString()), typed, frenchNotation());
        return found.size() != 1 ? -1 : found.first() == uci;
    } catch (const std::exception &) {
        return -1;
    }
}
void Controller::requestWastedWins(int profileIndex) {
    const auto names = profileNames(profileIndex);
    using Turned = std::pair<QVariantList, QVariantList>;
    auto *watcher = new QFutureWatcher<Turned>(this);
    connect(watcher, &QFutureWatcher<Turned>::finished, this, [this, watcher, profileIndex] {
        watcher->deleteLater();
        const auto turned = watcher->result();
        emit wastedWinsReady(profileIndex, turned.first, turned.second);
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), names]() -> Turned {
        try {
            t64::Database db(path);
            db.fillWinningPositions();
            return {db.wastedWins(names), db.savedGames(names)};
        } catch (const std::exception &e) {
            qWarning("requestWastedWins : %s", e.what());
            return {};
        }
    }));
}
void Controller::replayPosition(qint64 id, int ply, bool white) {
    loadGameAtPly(id, ply);
    if (gameId_ == id)
        playFromHere(white);
}

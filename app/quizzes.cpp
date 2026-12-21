// SPDX-License-Identifier: AGPL-3.0-or-later
// Deux exercices tirés de la banque de puzzles : la visualisation (une suite de coups lue
// sans bouger les pièces, puis une question sur la position d'arrivée) et le plan (trois
// idées décrites en mots pour une position calme, une seule est la bonne).
#include "controller.h"
#include "move_notation.h"
#include <algorithm>
#include <QRandomGenerator>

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
} // namespace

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

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "desk.h"
#include "game.h"
#include <QEventLoop>
#include <QRegularExpression>
#include <QTimer>
#include <stdexcept>

namespace t64 {
EngineDesk::EngineDesk(const QString &executable, int threads, int hash, int lines, const QVariantMap &options,
                       std::shared_ptr<std::atomic_bool> canceled)
    : canceled_(std::move(canceled)) {
    engine_.start(executable, threads, hash, lines, 20, {}, options);
}
QVariantList EngineDesk::wait(const QString &fen, const std::function<void()> &go, int limit) {
    QEventLoop loop;
    QVariantList found;
    QString problem;
    QObject here; // les connexions s'en vont avec lui
    QObject::connect(&engine_, &Uci::completed, &here, [&](const QString &searched, const QVariantList &lines) {
        if (searched != fen)
            return;
        found = lines;
        loop.quit();
    });
    QObject::connect(&engine_, &Uci::failed, &here, [&](const QString &reason) {
        problem = reason;
        loop.quit();
    });
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &here, [&] {
        if (canceled_ && canceled_->load()) {
            problem = "Annulé.";
            loop.quit();
        }
    });
    poll.start(100);
    QTimer::singleShot(limit, &here, [&] {
        problem = "Le moteur ne répond pas.";
        loop.quit();
    });
    go();
    // Un moteur introuvable échoue avant même que la boucle ne tourne.
    if (problem.isEmpty() && found.isEmpty())
        loop.exec();
    if (!problem.isEmpty())
        throw std::runtime_error(problem.toStdString());
    return found;
}
QVariantList EngineDesk::search(const QString &fen, int depth, int milliseconds, const QStringList &only) {
    engine_.setSearchMoves(only);
    return wait(fen, [&] { engine_.analyseToDepth(fen, "position fen " + fen, depth, milliseconds); }, milliseconds + 20000);
}
QHash<QString, double> EngineDesk::policy(const QString &fen) {
    QHash<QString, double> raw;
    const auto listening = QObject::connect(&engine_, &Uci::note, &engine_, [&](const QString &line) {
        if (const auto [move, share] = parsePolicy(line); !move.isEmpty())
            raw[move] = share;
    });
    engine_.setNodeLimit(1);
    wait(fen, [&] { engine_.analyse(fen, "position fen " + fen); }, 30000);
    QObject::disconnect(listening);
    // Selon sa version, lc0 écrit le roque « e1g1 » ou « e1h1 » : on ramène tout au premier.
    QHash<QString, double> clean;
    const auto board = checkedBoard(fen.toStdString());
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    for (const auto move : legal) {
        const auto plain = QString::fromStdString(chess::uci::moveToUci(move)),
                   rook = QString::fromStdString(chess::uci::moveToUci(move, true));
        if (const double share = raw.value(plain, raw.value(rook)); share > 0)
            clean[plain] = share;
    }
    return clean;
}
QPair<QString, double> EngineDesk::parsePolicy(const QString &line) {
    static const QRegularExpression stats(R"(^info string ([a-h][1-8][a-h][1-8][qrbn]?)\s.*\(P:\s*([\d.]+)%\))");
    const auto match = stats.match(line);
    return match.hasMatch() ? qMakePair(match.captured(1), match.captured(2).toDouble() / 100) : QPair<QString, double>();
}
} // namespace t64

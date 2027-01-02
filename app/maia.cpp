// SPDX-License-Identifier: AGPL-3.0-or-later
// Maia-3 dans le logiciel : l'adversaire qui joue comme un humain, et l'avis « humain » posé
// à côté de celui du moteur. Tout passe par un fil à part, une demande chassant la précédente.
#include "controller.h"
#include "desk.h"
#include "hardware.h"
#include "move_notation.h"
#include <QFileInfo>
#include <QRandomGenerator>
#include <QTimer>
#include <QtConcurrent>

bool Controller::maiaStyle() const {
    if (!playing_ || !endgame_.isEmpty() || game_.chess960)
        return false;
    if (!maiaGame_.kind.isEmpty())
        return true;
    if (sparring_)
        return sparElo_ <= t64::Maia::highest;
    if (rival_.active)
        return rival_.style == "maia" && rival_.rule.isEmpty();
    return !leagueGame_.elo && playRule().isEmpty() && settings_.value("playStyle").toString() == "maia";
}

int Controller::maiaElo() const {
    const int elo = team_.active ? team_.elo : maiaGame_.kind.isEmpty() ? playElo() : maiaGame_.elo;
    return elo > 0 ? std::clamp(elo, t64::Maia::lowest, t64::Maia::highest) : t64::Maia::highest;
}

void Controller::playMaiaMove() {
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, fen] {
        watcher->deleteLater();
        // Une réponse immédiate n'a rien d'humain ; avec une pendule, il garde du temps.
        const auto left = game_.boardAt(node_).sideToMove() == chess::Color::WHITE ? whiteMs_ : blackMs_;
        const int wait = clockRunning_ ? int(std::min<qint64>(playMoveTime(), left / 30)) : playMoveTime();
        QTimer::singleShot(wait, this, [this, fen, uci = watcher->result()] {
            if (maiaStyle())
                playEngineMove(uci, fen);
        });
    });
    watcher->setFuture(QtConcurrent::run(&humanPool_, [fen, elo = maiaElo(), luck = QRandomGenerator::global()->generateDouble()] {
        try {
            return t64::Maia::instance().look(fen, elo, elo).pick(luck);
        } catch (const std::exception &e) {
            qWarning("Maia : %s", e.what());
            return QString();
        }
    }));
}

int Controller::levelFor(int rating) {
    return rating > 0 ? std::clamp(rating, t64::Maia::lowest, t64::Maia::highest) : 1500;
}
int Controller::humanLevel() {
    if (const int chosen = settings_.value("humanElo", 0).toInt(); chosen > 0)
        return chosen;
    // Le sien, d'après ses dernières parties classées ; 1500 pour qui n'en a pas. Il faut lire
    // toutes ses parties pour les trouver : le dernier connu sert en attendant.
    if (std::exchange(ownLevelStale_, false)) {
        readSheet(4, [names = ownNames()](t64::Database &db) { return QVariantMap{{"rating", db.recentRating(names)}}; },
                  [this](const QVariantMap &found) {
            const int before = levelFor(ownLevel_);
            ownLevel_ = found["rating"].toInt();
            if (levelFor(ownLevel_) == before)
                return;
            if (human_.isEmpty())
                emit humanChanged();
            else
                lookHuman();
            if (!peers_.isEmpty())
                lookMistakes();
        });
    }
    return levelFor(ownLevel_);
}

void Controller::lookHuman() {
    // Pendant une partie ou un exercice, ce serait souffler la réponse.
    const int run = ++humanRun_;
    if (playing_ || localGame_ || trainingActive() || playingOnline() || game_.chess960) {
        human_.clear();
        emit humanChanged();
        return;
    }
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    const int elo = humanLevel();
    if (human_["fen"] == fen && human_["elo"] == elo && human_.contains("curve"))
        return;
    const auto show = [this, run](const QVariantMap &found) {
        if (run != humanRun_)
            return;
        human_ = found;
        emit humanChanged();
    };
    humanPool_.start([this, run, fen, elo, show, notation = frenchNotation()] {
        t64::yieldToOthers();
        const auto stale = [&] { return run != humanRun_; };
        if (stale())
            return;
        try {
            auto &maia = t64::Maia::instance();
            const auto view = maia.look(fen, elo, elo);
            const auto board = t64::checkedBoard(fen.toStdString());
            const bool white = board.sideToMove() == chess::Color::WHITE;
            QVariantList moves;
            for (const auto &move : view.moves)
                moves << QVariantMap{{"uci", move.uci},
                                     {"share", move.share},
                                     {"san", t64::displaySan(chess::uci::moveToSan(board, chess::uci::uciToMove(board, move.uci.toStdString())), notation)}};
            QVariantMap out{{"fen", fen}, {"elo", elo}, {"moves", moves}, {"draw", view.draw},
                            {"white", white ? view.win : view.loss}, {"black", white ? view.loss : view.win}};
            QMetaObject::invokeMethod(this, [show, out] { show(out); });
            // La courbe ensuite : la même position vue par chaque niveau.
            QVariantList curve;
            for (int level = t64::Maia::lowest; level <= t64::Maia::highest; level += 200) {
                if (stale())
                    return;
                QVariantMap shares;
                for (const auto &move : maia.look(fen, level, level).moves)
                    if (move.share >= .005)
                        shares[move.uci] = move.share;
                curve << QVariantMap{{"elo", level}, {"shares", shares}};
            }
            out["curve"] = curve;
            QMetaObject::invokeMethod(this, [show, out] { show(out); });
        } catch (const std::exception &e) {
            QMetaObject::invokeMethod(this, [show, fen, elo, error = QString::fromUtf8(e.what())] {
                show({{"fen", fen}, {"elo", elo}, {"error", error}});
            });
        }
    });
}

// — Les parties avec Maia : répéter une position, ou faire équipe avec elle —

namespace {
constexpr auto pieceLetters = "pnbrqk";
QString pieceAt(const chess::Board &board, const QString &uci) {
    if (uci.size() < 4)
        return {};
    const auto square = chess::Square(uci.left(2).toStdString());
    return QString(QChar(pieceLetters[int(board.at(square).type())]));
}
QString pieceName(const QString &piece) {
    static const char *names[]{QT_TRANSLATE_NOOP("Controller", "pion"),  QT_TRANSLATE_NOOP("Controller", "cavalier"),
                               QT_TRANSLATE_NOOP("Controller", "fou"),   QT_TRANSLATE_NOOP("Controller", "tour"),
                               QT_TRANSLATE_NOOP("Controller", "dame"),  QT_TRANSLATE_NOOP("Controller", "roi")};
    const auto at = QString(pieceLetters).indexOf(piece);
    return at < 0 || piece.isEmpty() ? QString() : Controller::tr(names[at]);
}
} // namespace

void Controller::startMaia(const QString &kind, bool humanWhite, int elo, int moves, bool copy) {
    try {
        if (trainingActive())
            throw std::runtime_error("Terminez d’abord l’exercice en cours.");
        if (game_.chess960)
            throw std::runtime_error("Maia ne joue qu’aux échecs classiques.");
        if (!QStringList{"rehearse", "hand", "brain"}.contains(kind))
            throw std::runtime_error("Mode de jeu inconnu.");
        nextMaia_ = {kind, std::clamp(elo, t64::Maia::lowest, t64::Maia::highest), std::clamp(moves, 1, 60)};
        if (copy)
            playFromHere(humanWhite);
        else
            playComputer(humanWhite);
        nextMaia_ = {};
        if (!playing_)
            return;
        const auto maia = QString("Maia-3 (%1)").arg(maiaGame_.elo).toStdString();
        game_.tags[humanWhite ? "White" : "Black"] = (kind == "rehearse" ? tr("Vous") : tr("Vous et Maia")).toStdString();
        game_.tags[humanWhite ? "Black" : "White"] = maia;
        refresh(true);
    } catch (const std::exception &e) {
        nextMaia_ = {};
        fail(e);
    }
}

QVariantMap Controller::maiaGame() const {
    if (!playing_ || maiaGame_.kind.isEmpty())
        return {};
    QVariantMap out{{"kind", maiaGame_.kind}, {"elo", maiaGame_.elo}};
    const auto board = game_.boardAt(node_);
    const bool mine = (board.sideToMove() == chess::Color::WHITE) == humanWhite_;
    if (maiaGame_.kind == "rehearse")
        out["left"] = std::max(0, maiaGame_.moves - rehearsed());
    else if (maiaGame_.kind == "hand")
        out["piece"] = mine ? pieceName(duoPiece_) : QString();
    else if (mine) {
        QVariantList pieces;
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        for (int type = 0; type < 6; ++type) {
            const QString letter{QChar(pieceLetters[type])};
            if (std::any_of(legal.begin(), legal.end(), [&](const auto &m) { return int(board.at(m.from()).type()) == type; }))
                pieces << QVariantMap{{"piece", letter}, {"name", pieceName(letter)}};
        }
        out["pieces"] = pieces;
    }
    return out;
}

int Controller::rehearsed() const {
    int plies = 0;
    for (int at = node_; at > 0 && at != maiaGame_.start; at = game_.nodes[size_t(at)].parent)
        ++plies;
    return plies / 2;
}

void Controller::maiaTurn() {
    if (maiaGame_.kind == "rehearse" && rehearsed() >= maiaGame_.moves) {
        // Au tour suivant : on est au milieu d'un coup.
        QTimer::singleShot(0, this, [this] {
            if (maiaGame().value("left", 1).toInt() > 0)
                return;
            stopPlaying();
            emit message(tr("Répétition terminée : voyons ce qui a coûté des points."));
            emit rehearsalEnded();
            analyseGame();
        });
        return;
    }
    if (maiaGame_.kind != "hand" || (game_.boardAt(node_).sideToMove() == chess::Color::WHITE) != humanWhite_)
        return;
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    if (duoFen_ == fen)
        return;
    duoFen_ = fen;
    duoPiece_.clear();
    askMaia(fen, [this, fen](const t64::Maia::View &view) {
        if (!playing_ || fen != QString::fromStdString(game_.nodes[size_t(node_)].fen))
            return;
        duoPiece_ = pieceAt(game_.boardAt(node_), view.pick(QRandomGenerator::global()->generateDouble()));
        emit changed();
        if (settings_.value("announceMoves").toBool())
            say(pieceName(duoPiece_));
    });
}

// Ce que l'équipe permet : la main suit le cerveau, le cerveau ne touche pas aux pièces.
bool Controller::duoRefuses(const QString &uci) {
    if (maiaGame_.kind == "brain" && !duoMoving_) {
        emit message(tr("Vous êtes le cerveau : choisissez une pièce, Maia joue le coup."));
        return true;
    }
    if (maiaGame_.kind != "hand" || (!duoPiece_.isEmpty() && pieceAt(game_.boardAt(node_), uci) == duoPiece_))
        return false;
    emit message(duoPiece_.isEmpty() ? tr("Maia réfléchit à la pièce.") : tr("Maia a dit : %1.").arg(pieceName(duoPiece_)));
    return true;
}

void Controller::choosePiece(const QString &piece) {
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    if (!playing_ || maiaGame_.kind != "brain" || (game_.boardAt(node_).sideToMove() == chess::Color::WHITE) != humanWhite_)
        return;
    askMaia(fen, [this, fen, piece](const t64::Maia::View &view) {
        if (!playing_ || fen != QString::fromStdString(game_.nodes[size_t(node_)].fen))
            return;
        const auto board = game_.boardAt(node_);
        for (const auto &each : view.moves) // du plus probable au moins probable
            if (pieceAt(board, each.uci) == piece) {
                duoMoving_ = true;
                move(each.uci);
                duoMoving_ = false;
                return;
            }
    });
}

void Controller::askMaia(const QString &fen, const std::function<void(const t64::Maia::View &)> &then) {
    humanPool_.start([this, fen, then, elo = maiaElo()] {
        try {
            QMetaObject::invokeMethod(this, [then, view = t64::Maia::instance().look(fen, elo, elo)] { then(view); });
        } catch (const std::exception &e) {
            qWarning("Maia : %s", e.what());
        }
    });
}

// Les fautes du bilan qu'un joueur de ce niveau évite d'ordinaire : celles à travailler d'abord.
void Controller::lookMistakes() {
    struct Slip {
        int node;
        QString fen, best, played;
    };
    std::vector<Slip> slips;
    QVariantList nodes;
    for (const auto &value : review_) {
        const auto row = value.toMap();
        const auto best = row["best"].toString().section(' ', 0, 0);
        if (row["loss"].toInt() < 100 || best.isEmpty() || row["variant960"].toBool())
            continue;
        slips.push_back({row["node"].toInt(), row["fen"].toString(), best, row["played"].toString()});
        nodes << row["node"];
    }
    const int elo = humanLevel();
    if (peers_["elo"] == elo && peers_.value("nodes").toList() == nodes)
        return;
    peers_ = {{"elo", elo}, {"nodes", nodes}, {"rows", QVariantList()}};
    emit peersChanged();
    if (slips.empty())
        return;
    humanPool_.start([this, slips = std::move(slips), nodes, elo, closing = closing_] {
        QVariantList rows;
        try {
            for (const auto &slip : slips) {
                if (*closing)
                    return;
                const auto view = t64::Maia::instance().look(slip.fen, elo, elo);
                rows << QVariantMap{{"node", slip.node}, {"found", view.share(slip.best)}, {"same", view.share(slip.played)}};
            }
        } catch (const std::exception &e) {
            qWarning("lookMistakes : %s", e.what());
        }
        std::stable_sort(rows.begin(), rows.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap()["found"].toDouble() > b.toMap()["found"].toDouble();
        });
        QMetaObject::invokeMethod(this, [this, rows, nodes, elo] {
            if (peers_["elo"] != elo || peers_.value("nodes").toList() != nodes)
                return;
            peers_["rows"] = rows;
            emit peersChanged();
        });
    });
}

// — Humain ou machine ? —

void Controller::askTuring() {
    const auto engine = settings_.value("enginePath").toString();
    if (!QFileInfo(engine).isExecutable()) {
        QTimer::singleShot(0, this, [this] { emit turingReady({{"error", tr("Choisissez un moteur UCI dans les paramètres.")}}); });
        return;
    }
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher] {
        watcher->deleteLater();
        emit turingReady(watcher->result());
    });
    // Dans la réserve que la fermeture attend : le moteur a besoin de l'application pour s'arrêter.
    watcher->setFuture(QtConcurrent::run(&humanPool_, [path = db_->path(), engine, threads = engineThreads(), notation = frenchNotation(), closing = closing_]() -> QVariantMap {
        constexpr int plies = 12;
        try {
            const t64::Database db(path);
            t64::EngineDesk desk(engine, threads, 32, 1, {}, closing);
            for (int attempt = 0; attempt < 4; ++attempt) {
                const auto id = db.randomRatedGame();
                if (!id)
                    break;
                const auto game = db.load(id);
                const auto line = game.mainline();
                if (game.chess960 || line.size() < 17 + plies)
                    continue;
                // Après l'ouverture, et assez tôt pour que douze demi-coups restent à voir.
                const size_t from = size_t(QRandomGenerator::global()->bounded(16, int(std::min<size_t>(line.size() - plies, 60))));
                const auto side = [&](const auto &next) {
                    QStringList fens{QString::fromStdString(game.nodes[size_t(line[from])].fen)}, moves{QString()}, sans{QString()};
                    auto board = game.boardAt(line[from]);
                    for (int k = 0; k < plies; ++k) {
                        const auto uci = next(k, fens.last());
                        if (uci.isEmpty())
                            break;
                        const auto played = chess::uci::uciToMove(board, uci.toStdString());
                        sans << t64::displaySan(chess::uci::moveToSan(board, played), notation);
                        board.makeMove(played);
                        fens << QString::fromStdString(board.getFen());
                        moves << uci;
                        if (t64::gameResult(board).second != chess::GameResult::NONE)
                            break;
                    }
                    return QVariantMap{{"fens", fens}, {"moves", moves}, {"sans", sans}};
                };
                const auto human = side([&](int k, const QString &) { return QString::fromStdString(game.nodes[size_t(line[from + 1 + size_t(k)])].uci); });
                const auto machine = side([&](int, const QString &fen) {
                    return desk.search(fen, 16, 200).value(0).toMap()["uci"].toString().section(' ', 0, 0);
                });
                // Deux suites identiques ne se départagent pas ; une ligne trop courte trahirait la machine.
                if (human["moves"] == machine["moves"] || human["moves"].toList().size() != machine["moves"].toList().size())
                    continue;
                const int first = QRandomGenerator::global()->bounded(2);
                const auto tag = [&](const char *name) {
                    const auto it = game.tags.find(name);
                    return it == game.tags.end() ? QString() : QString::fromStdString(it->second);
                };
                return {{"id", id}, {"human", first}, {"white", tag("White")}, {"black", tag("Black")}, {"date", tag("Date")},
                        {"lines", first ? QVariantList{machine, human} : QVariantList{human, machine}}};
            }
        } catch (const std::exception &e) {
            return {{"error", QString::fromUtf8(e.what())}};
        }
        return {};
    }));
}

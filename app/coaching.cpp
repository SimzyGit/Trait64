// SPDX-License-Identifier: AGPL-3.0-or-later
// Les exercices que le moteur prépare : juger une position, sentir s'il y a une tactique,
// convertir un avantage ou tenir une position difficile. Une position est tirée au hasard,
// le moteur dit si elle convient, et l'on en essaie une autre sinon. Puis l'entraînement par
// structure de pions, sur les parties de la bibliothèque.
#include "controller.h"
#include "drill_positions.h"
#include "formations.h"
#include "move_notation.h"
#include "tactics.h"
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRandomGenerator>
#include <QThreadPool>
#include <QtConcurrent>
#include <algorithm>
#include <array>

using namespace t64;

namespace {
constexpr int drillAttempts = 14;

// Les cinq verdicts, de « les Noirs gagnent » (-2) à « les Blancs gagnent » (2).
int verdict(double score) {
    return score > 2.5 ? 2 : score > .6 ? 1 : score < -2.5 ? -2 : score < -.6 ? -1 : 0;
}
// Le camp qui a ce déséquilibre : 1 les Blancs, -1 les Noirs, 0 personne.
int advantaged(const chess::Board &board, const QString &kind) {
    const auto lead = [&](chess::PieceType type) {
        return board.pieces(type, chess::Color::WHITE).count() - board.pieces(type, chess::Color::BLACK).count();
    };
    const int pawns = lead(chess::PieceType::PAWN), knights = lead(chess::PieceType::KNIGHT),
              bishops = lead(chess::PieceType::BISHOP), rooks = lead(chess::PieceType::ROOK),
              queens = lead(chess::PieceType::QUEEN), minors = knights + bishops;
    if (queens)
        return 0;
    for (const int side : {1, -1}) {
        if (kind == "pawn" && !knights && !bishops && !rooks && pawns == side)
            return side;
        if (kind == "exchange" && rooks == side && minors == -side && std::abs(pawns) <= 1)
            return side;
        if (kind == "piece" && !rooks && minors == side && pawns * side >= -2 && pawns * side <= 0)
            return side;
        if (kind == "bishops" && !rooks && !pawns && bishops == side && knights == -side &&
            board.pieces(chess::PieceType::BISHOP, side > 0 ? chess::Color::WHITE : chess::Color::BLACK).count() == 2)
            return side;
    }
    return 0;
}
// Une situation type, à peu près équilibrée, à jouer jusqu'au bout.
bool scene(const chess::Board &board, const QString &kind) {
    using chess::Color, chess::PieceType;
    const auto count = [&](PieceType type) { return board.pieces(type).count(); };
    const int minors = count(PieceType::KNIGHT) + count(PieceType::BISHOP), rooks = count(PieceType::ROOK), queens = count(PieceType::QUEEN);
    const auto file = [&](Color side) { return int(board.kingSq(side).file()); };
    if (kind == "castling") // un roi de chaque côté, les dames encore là
        return queens == 2 && rooks == 4 && minors >= 3 && std::min(file(Color::WHITE), file(Color::BLACK)) <= 2 &&
               std::max(file(Color::WHITE), file(Color::BLACK)) >= 6;
    if (kind == "rooks")
        return !queens && !minors && board.pieces(PieceType::ROOK, Color::WHITE).count() == 1 && rooks == 2 && count(PieceType::PAWN) >= 4;
    if (kind == "minor") // un cavalier d'un côté, un fou de l'autre
        return !queens && !rooks && minors == 2 && count(PieceType::KNIGHT) == 1 &&
               board.pieces(PieceType::KNIGHT, Color::WHITE).count() != board.pieces(PieceType::BISHOP, Color::WHITE).count();
    if (kind == "isolani" && queens == 2 && rooks >= 2) {
        for (const auto side : {Color(Color::WHITE), Color(Color::BLACK)}) {
            std::array<int, 8> files{};
            for (auto pawns = board.pieces(PieceType::PAWN, side); pawns;)
                ++files[size_t(pawns.pop() % 8)];
            if (files[3] == 1 && !files[2] && !files[4])
                return true;
        }
    }
    return kind == "queenless" && !queens && rooks == 4 && minors >= 4;
}
} // namespace

void Controller::probe(const QString &fen, std::function<void(const QVariantList &)> done) {
    if (playingOnline())
        throw std::runtime_error(tr("Pas de moteur pendant une partie contre quelqu’un.").toStdString());
    const auto path = settings_.value("enginePath").toString();
    if (!QFileInfo(path).isExecutable())
        throw std::runtime_error(tr("Cet exercice demande un moteur : installez-en un depuis Moteur → Télécharger un moteur.").toStdString());
    if (drillEngine_ && drillEngine_->property("t64Path").toString() != path) {
        drillEngine_->deleteLater();
        drillEngine_ = nullptr;
    }
    drillFen_ = fen;
    drillDone_ = std::move(done);
    if (!drillEngine_) {
        drillEngine_ = new Uci(this);
        drillEngine_->setProperty("t64Path", path);
        connect(drillEngine_, &Uci::completed, this, [this](const QString &seen, const QVariantList &lines) {
            if (seen == drillFen_ && drillDone_)
                std::exchange(drillDone_, nullptr)(lines);
        });
        connect(drillEngine_, &Uci::failed, this, [this](const QString &error) {
            drillDone_ = nullptr;
            drillEngine_->setProperty("t64Path", QString());
            emit drillReady({});
            emit message(error, true);
        });
        drillEngine_->start(path, std::min(2, engineThreads()), 64, 2);
    }
    drillEngine_->analyseToDepth(fen, "position fen " + fen, 14, 1200);
}

void Controller::requestDrill(const QString &kind, const QString &theme, int elo) {
    drill_ = {kind, theme, elo, kind == "judge" ? QRandomGenerator::global()->bounded(5) - 2 : 0, 0};
    tryDrill();
}

// Un puzzle où il faut se défendre, servi comme un exercice « only » ; faux s'il n'y en a pas.
bool Controller::offerDefence() {
    for (const auto id : db_->pickPuzzles(1, settings_.value("puzzleRating", 1500).toInt(), 500, "defensiveMove", {})) {
        const auto puzzle = db_->puzzle(id);
        const auto fen = puzzle["fen"].toString();
        auto board = checkedBoard(fen.toStdString());
        QStringList line;
        for (const auto &uci : puzzle["solution"].toString().split(' ', Qt::SkipEmptyParts)) {
            const auto move = chess::uci::uciToMove(board, uci.toStdString());
            if (move == chess::Move::NO_MOVE)
                break;
            line << displaySan(chess::uci::moveToSan(board, move), frenchNotation());
            board.makeMove(move);
        }
        emit drillReady({{"kind", "only"}, {"fen", fen}, {"answer", puzzle["solution"].toString().section(' ', 0, 0)}, {"line", line.join(' ')}});
        return true;
    }
    return false;
}

void Controller::tryDrill() {
    try {
        // Une fois sur deux, une vraie tactique : sa position ressemble aux autres, et c'est
        // tout l'exercice.
        if (drill_.kind == "calm" && !drill_.attempts && QRandomGenerator::global()->bounded(2)) {
            const int rating = settings_.value("puzzleRating", 1500).toInt();
            for (const auto id : db_->pickPuzzles(1, rating, 400, "middlegame", {})) {
                const auto puzzle = db_->puzzle(id);
                const auto fen = puzzle["fen"].toString();
                auto board = checkedBoard(fen.toStdString());
                QStringList line;
                for (const auto &uci : puzzle["solution"].toString().split(' ', Qt::SkipEmptyParts)) {
                    const auto move = chess::uci::uciToMove(board, uci.toStdString());
                    line << displaySan(chess::uci::moveToSan(board, move), frenchNotation());
                    board.makeMove(move);
                }
                emit drillReady({{"kind", drill_.kind},
                                 {"fen", fen},
                                 {"tactic", true},
                                 {"answer", puzzle["solution"].toString().section(' ', 0, 0)},
                                 {"line", line.join(' ')}});
                return;
            }
        }
        // Le seul coup : un puzzle de défense une fois sur deux, et quand la base n'en donne pas.
        const bool only = drill_.kind == "only";
        if (only && (drill_.attempts >= drillAttempts || (!drill_.attempts && QRandomGenerator::global()->bounded(2))) && offerDefence())
            return;
        if (only && drill_.attempts >= drillAttempts) {
            emit drillReady({});
            emit message(tr("Aucune position de ce genre pour l’instant : une bibliothèque plus fournie en donnera."), true);
            return;
        }
        const bool resist = drill_.kind == "resist";
        const bool material = drill_.kind == "convert" || drill_.kind == "hold";
        const auto fen = drillPosition(*db_, [&](const chess::Board &board) {
            if (board.inCheck())
                return false;
            if (drill_.kind == "scene")
                return scene(board, drill_.theme) && bestCaptureGain(board) == 0;
            if (board.occ().count() < 8)
                return false;
            return material ? advantaged(board, drill_.theme) != 0 : (drill_.kind != "calm" && drill_.kind != "only") || bestCaptureGain(board) == 0;
        });
        requirePosition(fen);
        probe(QString::fromStdString(fen), [this, fen, material, resist](const QVariantList &lines) {
            const auto best = lines.value(0).toMap();
            const double score = best["score"].toDouble();
            const auto board = checkedBoard(fen);
            const bool last = ++drill_.attempts >= (drill_.kind == "scene" ? 3 * drillAttempts : drillAttempts);
            QVariantMap out{{"kind", drill_.kind},
                            {"fen", QString::fromStdString(fen)},
                            {"score", score},
                            {"eval", best["eval"]},
                            {"line", moveLabel(best["san"].toString())}};
            bool fits = false;
            if (drill_.kind == "judge") {
                out["answer"] = verdict(score);
                fits = verdict(score) == drill_.target || last;
            } else if (drill_.kind == "calm") {
                // Calme : rien ne gagne, et le deuxième coup vaut presque le premier.
                const double second = lines.size() > 1 ? lines[1].toMap()["score"].toDouble() : 100;
                out["tactic"] = false;
                fits = std::abs(score) < 1.5 && std::abs(score - second) < .4;
            } else if (drill_.kind == "only") {
                // Un coup garde l'équilibre, le suivant perd.
                const int side = board.sideToMove() == chess::Color::WHITE ? 1 : -1;
                const double second = lines.size() > 1 ? side * lines[1].toMap()["score"].toDouble() : 0;
                out["answer"] = best["uci"].toString().section(' ', 0, 0);
                out["other"] = lines.value(1).toMap()["eval"];
                fits = lines.size() > 1 && std::abs(score) <= 1 && second <= -1.5 && side * score - second >= 1.5;
            } else if (drill_.kind == "scene") {
                fits = std::abs(score) <= 1;
                out["white"] = board.sideToMove() == chess::Color::WHITE;
            } else if (resist) {
                // Perdu, mais pas mat dans trois coups : il doit rester de quoi lutter.
                fits = std::abs(score) >= 2.5 && std::abs(score) <= 7;
                out["white"] = score < 0;
            } else if (material) {
                const int side = advantaged(board, drill_.theme);
                const double lead = side * score;
                const bool convert = drill_.kind == "convert";
                fits = convert ? lead >= 1.2 && lead <= 6 : lead >= .5 && lead <= 1.8;
                out["white"] = (side > 0) == convert;
            }
            if (lines.isEmpty() || !fits) {
                if (!last || drill_.kind == "only")
                    return tryDrill();
                emit drillReady({});
                emit message(tr("Aucune position de ce genre pour l’instant : une bibliothèque plus fournie en donnera."), true);
                return;
            }
            if (material || resist || drill_.kind == "scene")
                startEndgame(resist ? "resist:" + QString::number(drill_.elo) : drill_.kind + ":" + drill_.theme, out["fen"].toString(),
                             out["white"].toBool(), drill_.kind == "convert" ? "win" : resist ? "resist" : "hold", 0, drill_.elo);
            emit drillReady(out);
        });
    } catch (const std::exception &e) {
        emit drillReady({});
        fail(e);
    }
}

// La structure choisie dans la bibliothèque et dans les parties du joueur : les parties où
// elle s'est installée, leur bilan pour le camp qui la porte. Au plus deux secondes et demie
// de lecture de chaque côté, en arrière-plan.
void Controller::requestFormation(int index, int profileIndex) {
    if (index < 0 || index >= formationCount)
        return;
    const auto names = profileNames(profileIndex);
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    // Une structure chasse la précédente : sa lecture s'arrête et sa réponse se perd.
    const int run = ++*formationRun_;
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, run] {
        watcher->deleteLater();
        if (run != *formationRun_)
            return;
        const auto report = watcher->result();
        formationGames_ = report["games"].toList();
        emit formationReady(report);
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), index, names, run, latest = formationRun_]() -> QVariantMap {
        const auto formation = Formation(index);
        QVariantList games;
        struct Record {
            int games = 0;
            double points = 0;
            QVariantMap map() const {
                return {{"games", games}, {"score", games ? qRound(100 * points / games) : -1}};
            }
        } library, mine, against;
        try {
            Database db(path);
            const auto points = [](const QString &result, bool white) {
                return result == "1-0" ? double(white) : result == "0-1" ? double(!white) : result == "1/2-1/2" ? .5 : -1;
            };
            // La base se lit dans ce fil ; relire les coups, qui prend tout le temps, se partage
            // entre les cœurs par paquets.
            // Une réserve à part : attendre des tâches de la réserve commune depuis l'une d'elles
            // bloquerait tout dès que quatre lectures l'occupent.
            QThreadPool workers;
            workers.setMaxThreadCount(std::max(1, QThread::idealThreadCount() / 2));
            struct Candidate {
                Database::ScannedGame row;
                FormationSpan span;
            };
            const auto read = [&](const QStringList &players, const auto &found) {
                QElapsedTimer time;
                time.start();
                std::vector<Candidate> batch;
                const auto flush = [&] {
                    QtConcurrent::blockingMap(&workers, batch, [formation](Candidate &game) {
                        try {
                            game.span = findFormation(parsePgn(game.row.pgn.toStdString()).front(), formation);
                        } catch (const std::exception &) {
                            // Une partie illisible n'arrête pas la lecture des autres.
                        }
                    });
                    for (const auto &game : batch)
                        if (game.span.ply)
                            found(game.row, game.span);
                    batch.clear();
                };
                db.scanGames(players, [&](const Database::ScannedGame &row) {
                    batch.push_back({row, {}});
                    if (batch.size() == 256)
                        flush();
                    return time.elapsed() < 2500 && run == *latest;
                });
                flush();
            };
            read({}, [&](const Database::ScannedGame &row, const FormationSpan &span) {
                if (const double p = points(row.result, span.white); p >= 0)
                    ++library.games, library.points += p;
                games << QVariantMap{{"id", row.id},         {"white", row.white}, {"black", row.black},
                                     {"result", row.result}, {"elo", row.elo},     {"ply", span.ply},
                                     {"plies", span.plies},  {"owner", span.white}};
            });
            if (!names.isEmpty())
                read(names, [&](const Database::ScannedGame &row, const FormationSpan &span) {
                    const bool white = names.contains(row.white, Qt::CaseInsensitive);
                    auto &record = white == span.white ? mine : against;
                    if (const double p = points(row.result, white); p >= 0)
                        ++record.games, record.points += p;
                });
        } catch (const std::exception &e) {
            return {{"index", index}, {"error", QString::fromUtf8(e.what())}};
        }
        std::ranges::stable_sort(games, [](const QVariant &a, const QVariant &b) {
            return a.toMap()["elo"].toInt() > b.toMap()["elo"].toInt();
        });
        return {{"index", index},
                {"games", games.mid(0, 40)},
                {"library", library.map()},
                {"mine", mine.map()},
                {"against", against.map()}};
    }));
}

QVariantList Controller::repertoireFormations() const {
    std::array<QStringList, formationCount> names;
    try {
        for (const auto &value : repertoires()) {
            const auto row = value.toMap();
            const auto graph = db_->repertoireGraph(row["id"].toLongLong());
            unsigned seen = 0;
            for (const auto &position : graph.positions) {
                if (!position.moves.empty())
                    continue;
                const chess::Board board(position.fen.toStdString());
                for (int i = 0; i < formationCount; ++i)
                    if (!(seen >> i & 1) && formationSides(board, Formation(i)))
                        seen |= 1u << i;
            }
            for (int i = 0; i < formationCount; ++i)
                if (seen >> i & 1)
                    names[size_t(i)] << row["name"].toString();
        }
    } catch (const std::exception &) {
        // Un répertoire illisible ne prive que de cette aide.
    }
    QVariantList out;
    for (const auto &list : names)
        out << QVariant(list);
    return out;
}

// Une position de la structure, tirée des parties trouvées : on en devine la suite, ou on la
// joue contre le moteur, du côté choisi.
void Controller::trainFormation(bool owner, bool guess) {
    try {
        if (formationGames_.isEmpty())
            throw std::runtime_error(tr("Aucune partie de la bibliothèque n’a cette structure.").toStdString());
        const auto row = formationGames_[QRandomGenerator::global()->bounded(int(formationGames_.size()))].toMap();
        const auto source = db_->load(row["id"].toLongLong());
        const auto line = source.mainline();
        const size_t start = size_t(row["ply"].toInt());
        const bool white = row["owner"].toBool() == owner;
        if (!guess) {
            setPosition(QString::fromStdString(source.nodes[size_t(line[start])].fen), source.chess960);
            playComputer(white);
            return;
        }
        // Vingt-quatre demi-coups au plus : une douzaine de décisions, le temps d'un plan.
        Game excerpt(source.nodes[size_t(line[start])].fen, source.chess960);
        excerpt.tags = source.tags;
        excerpt.tags["FEN"] = excerpt.nodes.front().fen;
        excerpt.tags["SetUp"] = "1";
        int at = 0;
        for (size_t ply = start + 1; ply < std::min(line.size(), start + 25); ++ply)
            at = excerpt.play(at, source.nodes[size_t(line[ply])].uci);
        remember();
        replaceGame(std::move(excerpt));
        startGuessing(white);
    } catch (const std::exception &e) {
        fail(e);
    }
}

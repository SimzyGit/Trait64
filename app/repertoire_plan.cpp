// SPDX-License-Identifier: AGPL-3.0-or-later
// Autour des ouvertures : le plan d'un répertoire, la suite des joueurs forts, plusieurs livres
// côte à côte, et les questions libres que l'on pose à ses parties.
#include "controller.h"
#include "move_notation.h"
#include "opening_names.h"
#include "ui_translator.h"
#include "require.h"
#include <QFileInfo>
#include <QRandomGenerator>
#include <QUrl>
using t64::require;

namespace {
void writeSan(QVariantMap &row, int notation) {
    if (row.contains("san"))
        row["san"] = t64::displaySan(row["san"].toString().toStdString(), notation);
}
} // namespace

void Controller::planRepertoire(qint64 id, const QString &part) {
    repertoirePlan_ = {{"repertoire", id}, {"part", part}, {"running", true}};
    emit repertoirePlanChanged();
    readSheet(9, [id, part, names = ownNames(), notation = frenchNotation()](t64::Database &db) -> QVariantMap {
        const auto written = [notation](QVariantList rows, const QString &root) {
            for (auto &value : rows) {
                auto row = value.toMap();
                if (row.contains("sans"))
                    row["line"] = t64::numberedLine(root, row["sans"].toStringList(), notation, int(row["sans"].toStringList().size()));
                writeSan(row, notation);
                for (const auto *move : {"main", "second"})
                    if (row.contains(move)) {
                        auto one = row[move].toMap();
                        writeSan(one, notation);
                        row[move] = one;
                    }
                value = row;
            }
            return rows;
        };
        const auto root = db.repertoire(id)["root"].toString();
        if (part == "orders")
            return {{"rows", written(db.moveOrders(id), root)}};
        if (part == "unmet")
            return {{"rows", written(db.neverMet(id, names), root)}};
        if (part == "backup")
            return {{"rows", written(db.backupMoves(id), root)}};
        if (part == "history") {
            auto days = db.repertoireHistory(id);
            for (auto &value : days) {
                auto day = value.toMap();
                day["changes"] = written(day["changes"].toList(), root);
                value = day;
            }
            return {{"rows", days}};
        }
        auto plan = db.repertoirePlan(id);
        plan["lines"] = written(plan["lines"].toList(), root);
        plan["gaps"] = written(plan["gaps"].toList(), root);
        return plan;
    }, [this, id, part](QVariantMap found) {
        if (repertoirePlan_.value("repertoire").toLongLong() != id || repertoirePlan_.value("part").toString() != part)
            return; // on regarde déjà autre chose
        found.insert("repertoire", id);
        found.insert("part", part);
        repertoirePlan_ = std::move(found);
        emit repertoirePlanChanged();
    });
}

void Controller::setRepertoireAside(qint64 id, const QString &fen, const QString &uci) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        const auto name = tr("%1 (de côté)").arg(db_->repertoire(id)["name"].toString());
        const int gone = db_->setAside(id, fen, uci, name);
        plannedMoves_.clear();
        reloadRepertoires();
        emit message(counted(tr("%1 position(s) passée(s) dans « %2 ».").arg(gone).arg(name)));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Une position au hasard, prise où l'on doit jouer et au-delà des tout premiers coups.
void Controller::requestSurprise() {
    readSheet(25, [notation = frenchNotation()](t64::Database &db) -> QVariantMap {
        auto all = db.repertoires();
        all.removeIf([](const QVariant &one) { return one.toMap()["chess960"].toBool() || one.toMap()["positions"].toInt() < 2; });
        if (all.isEmpty())
            return {};
        const auto chosen = all[QRandomGenerator::global()->bounded(all.size())].toMap();
        const auto id = chosen["id"].toLongLong();
        const auto graph = db.repertoireGraph(id);
        QStringList keys;
        for (auto at = graph.positions.cbegin(); at != graph.positions.cend(); ++at)
            if (at->whiteToMove == graph.white && !at->moves.empty() && (at->fen.section(' ', 5, 5).toInt() > 3 || graph.positions.size() < 20))
                keys << at.key();
        if (keys.isEmpty())
            return {};
        const auto &at = graph.positions[keys[QRandomGenerator::global()->bounded(keys.size())]];
        const auto board = t64::checkedBoard(at.fen.toStdString());
        QVariantList answers;
        for (const auto &[uci, target] : at.moves)
            answers << QVariantMap{{"uci", uci}, {"san", t64::displaySan(chess::uci::moveToSan(board, chess::uci::uciToMove(board, uci.toStdString())), notation)}};
        return {{"id", id}, {"name", chosen["name"]}, {"fen", at.fen}, {"white", graph.white}, {"answers", answers}};
    }, [this](QVariantMap position) {
        if (position.contains("fen"))
            position["opening"] = t64::openingName(openingAt(position["fen"].toString().toStdString()).second, translator_->language());
        emit surpriseReady(position);
    });
}

// Un second choix : le coup entre au répertoire derrière celui qu'on y joue déjà.
void Controller::addBackupMove(qint64 id, const QString &fen, const QString &uci) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        t64::Game line(fen.toStdString(), db_->repertoire(id)["chess960"].toBool());
        line.play(0, uci.toStdString());
        db_->addToRepertoire(id, line);
        plannedMoves_.clear();
        reloadRepertoires();
    } catch (const std::exception &e) {
        fail(e);
    }
}

int Controller::borrowMoves(qint64 into, qint64 from, const QString &fen) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        const int added = db_->borrowMoves(into, from, fen);
        plannedMoves_.clear();
        reloadRepertoires();
        emit message(counted(tr("%n coup(s) repris.", nullptr, added)));
        return added;
    } catch (const std::exception &e) {
        fail(e);
        return 0;
    }
}

// Ajoute au répertoire suivi le coup qui en sort, et pose l'échiquier à cet endroit.
void Controller::completeRepertoire() {
    try {
        const auto exit = repertoireExit();
        require(!exit["id"].isNull() && !exit["inside"].toBool(), "La partie n’a pas quitté ce répertoire.");
        const auto parent = exit["from"].toInt();
        t64::Game line(game_.nodes[size_t(parent)].fen, game_.chess960);
        const auto uci = exit["uci"].toString();
        line.play(0, uci.toStdString());
        db_->addToRepertoire(exit["id"].toLongLong(), line);
        selectedRepertoire_ = exit["id"].toLongLong();
        plannedMoves_.clear();
        reloadRepertoires();
        emit message(tr("%1 est ajouté à « %2 ».").arg(exit["move"].toString(), exit["name"].toString()));
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::requestStrongLine(int elo) {
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    strongLine_ = {{"running", true}, {"fen", fen}, {"elo", elo}};
    emit strongLineChanged();
    readSheet(10, [fen, elo, own = ownNames(), notation = frenchNotation()](t64::Database &db) -> QVariantMap {
        const auto moves = db.strongLine(fen, elo);
        QStringList sans, path;
        for (const auto &value : moves) {
            sans << value.toMap()["san"].toString();
            path << value.toMap()["uci"].toString();
        }
        QVariantMap mine;
        for (const int side : {1, -1}) {
            t64::Database::TreeFilter filter;
            filter.names = own;
            filter.side = side;
            int games = 0;
            double points = 0;
            if (!own.isEmpty())
                for (const auto &value : db.filteredTree(fen, filter)) {
                    const auto move = value.toMap();
                    games += move["white"].toInt() + move["draw"].toInt() + move["black"].toInt();
                    points += move[side > 0 ? "white" : "black"].toInt() + move["draw"].toInt() / 2.;
                }
            mine[side > 0 ? "white" : "black"] = QVariantMap{{"games", games}, {"score", games ? 100 * points / games : 0}};
        }
        return {{"mine", mine}, {"path", path}, {"games", moves.isEmpty() ? 0 : moves.first().toMap()["total"]},
                {"line", t64::numberedLine(fen, sans, notation, int(sans.size()))}};
    }, [this, fen, elo](QVariantMap found) {
        found.insert("fen", fen);
        found.insert("elo", elo);
        strongLine_ = std::move(found);
        emit strongLineChanged();
    });
}
// La suite devient une variante de la partie affichée ; on reste où l'on était.
void Controller::addStrongLine() {
    try {
        require(!trainingActive() && !playing_, "Terminez la partie ou l’entraînement en cours.");
        require(strongLine_.value("fen").toString().toStdString() == game_.nodes[size_t(node_)].fen, "La position a changé.");
        remember();
        int at = node_;
        for (const auto &uci : strongLine_.value("path").toStringList())
            at = game_.play(at, uci.toStdString());
        refresh(true);
    } catch (const std::exception &e) {
        fail(e);
    }
}

QVariantList Controller::bookRows() {
    const auto paths = settings_.value("comparedBooks").toStringList();
    // Un livre se rouvre quand la liste change, pas à chaque coup.
    if (paths != comparedPaths_) {
        comparedPaths_ = paths;
        compared_.clear();
        for (const auto &path : paths)
            if (t64::OpeningBook book; book.open(path.toStdU16String()))
                compared_.push_back({path, std::move(book)});
    }
    const auto board = game_.boardAt(node_);
    QVariantList rows;
    for (const auto &[path, book] : compared_) {
        const auto moves = book.moves(board);
        double total = 0;
        for (const auto &entry : moves)
            total += entry.weight;
        QVariantList list;
        for (const auto &entry : moves)
            list << QVariantMap{{"uci", QString::fromStdString(chess::uci::moveToUci(entry.move, game_.chess960))},
                                {"san", t64::displaySan(chess::uci::moveToSan(board, entry.move), frenchNotation())},
                                {"percent", total > 0 ? qRound(100 * entry.weight / total) : 0}};
        rows << QVariantMap{{"path", path}, {"name", QFileInfo(path).completeBaseName()}, {"moves", list}};
    }
    return rows;
}
void Controller::addComparedBook(const QString &url) {
    const auto path = QUrl(url).isLocalFile() ? QUrl(url).toLocalFile() : url;
    auto paths = settings_.value("comparedBooks").toStringList();
    if (paths.contains(path))
        return;
    t64::OpeningBook book;
    if (!book.open(path.toStdU16String())) {
        emit message(tr("Ce fichier n’est pas un livre d’ouvertures lisible."), true);
        return;
    }
    if (paths.size() >= 4) {
        emit message(tr("Quatre livres au plus : retirez-en un."), true);
        return;
    }
    settings_.setValue("comparedBooks", paths << path);
    emit booksChanged();
}
void Controller::removeComparedBook(const QString &path) {
    auto paths = settings_.value("comparedBooks").toStringList();
    paths.removeAll(path);
    settings_.setValue("comparedBooks", paths);
    emit booksChanged();
}

void Controller::askStats(int profileIndex, const QString &rows, const QString &columns, const QVariantMap &filter) {
    statsAnswer_["running"] = true;
    emit statsAnswerChanged();
    readSheet(11, [names = profileNames(profileIndex), rows, columns, filter = t64::StatsFilter{filter["days"].toInt(), filter["side"].toInt(), filter["cadence"].toString(),
                                              filter["ending"].toString(), filter["strength"].toString()}](t64::Database &db) {
        return db.crossStats(names, rows, columns, filter);
    }, [this, rows, columns](QVariantMap found) {
        found.insert("rowKind", rows);
        found.insert("columnKind", columns);
        QVariantMap titles;
        for (const auto *axis : {"rows", "columns"})
            if (found[*axis == 'r' ? "rowKind" : "columnKind"] == "opening")
                for (const auto &eco : found[axis].toStringList())
                    titles[eco] = t64::openingName(ecoName(eco), translator_->language());
        found.insert("names", titles);
        statsAnswer_ = std::move(found);
        emit statsAnswerChanged();
    });
}
void Controller::requestInteresting(bool mine) {
    interesting_["running"] = true;
    emit interestingChanged();
    readSheet(12, [names = mine ? ownNames() : QStringList()](t64::Database &db) -> QVariantMap {
        return {{"games", db.interestingGames(names)}};
    }, [this, mine](QVariantMap found) {
        found.insert("mine", mine);
        interesting_ = std::move(found);
        emit interestingChanged();
    });
}

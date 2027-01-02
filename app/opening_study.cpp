// SPDX-License-Identifier: AGPL-3.0-or-later
// Comparer ce que jouent plusieurs groupes de joueurs à la même position, et rédiger
// l'étude d'une ouverture d'après les parties de la bibliothèque.
#include "controller.h"
#include "move_notation.h"
#include <QFutureWatcher>
#include <QtConcurrentRun>
#include <algorithm>
#include <optional>

void Controller::compareTrees(const QVariantList &columns) {
    const auto fen = QString::fromStdString(game_.nodes[size_t(node_)].fen);
    const auto asked = ++sideTreesAsked_;
    std::vector<std::optional<t64::Database::TreeFilter>> filters;
    for (const auto &value : columns.mid(0, 4)) {
        const auto column = value.toMap();
        t64::Database::TreeFilter filter;
        const bool mine = column["mine"].toBool();
        filter.names = mine ? ownNames() : column["names"].toStringList();
        filter.names.removeAll(QString());
        if (column.contains("white"))
            filter.side = column["white"].toBool() ? 1 : -1;
        filter.eloMin = column["eloMin"].toInt();
        filter.eloMax = column["eloMax"].toInt();
        // Une colonne à un nom sans nom reste vide, au lieu de montrer tout le monde.
        const bool empty = filter.names.isEmpty() && (mine || column.contains("names"));
        filters.push_back(empty ? std::nullopt : std::optional(filter));
    }
    // L'ancien résultat reste affiché pendant la recherche : la page ne clignote pas.
    sideTrees_["running"] = true;
    emit sideTreesChanged();
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, asked] {
        watcher->deleteLater();
        if (asked != sideTreesAsked_)
            return; // la position a changé entre-temps
        sideTrees_ = watcher->result();
        emit sideTreesChanged();
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), fen, filters, notation = frenchNotation()] {
        QVariantMap out{{"fen", fen}, {"running", false}};
        QVariantList trees;
        try {
            const t64::Database db(path);
            for (const auto &filter : filters) {
                auto moves = filter ? db.filteredTree(fen, *filter) : QVariantList();
                qint64 total = 0;
                for (auto &value : moves) {
                    auto move = value.toMap();
                    total += move["count"].toLongLong();
                    move["san"] = t64::displaySan(move["san"].toString().toStdString(), notation);
                    value = move;
                }
                trees << QVariantMap{{"total", total}, {"moves", moves}};
            }
        } catch (const std::exception &e) {
            out["error"] = QString::fromUtf8(e.what());
        }
        out["columns"] = trees;
        return out;
    }));
}

namespace {
int scoreOf(const QVariantMap &move, bool white) {
    const double finished = move["white"].toDouble() + move["draw"].toDouble() + move["black"].toDouble();
    return finished > 0 ? qRound(100 * (move[white ? "white" : "black"].toDouble() + move["draw"].toDouble() / 2) / finished) : 50;
}
} // namespace

void Controller::writeOpeningStudy() {
    if (studyWriting_)
        return;
    std::vector<std::string> lead;
    for (int at = node_; at > 0; at = game_.nodes[size_t(at)].parent)
        lead.insert(lead.begin(), game_.nodes[size_t(at)].uci);
    const auto start = game_.nodes[0].fen;
    const auto opening = state_.value("opening").toString();
    const int notation = frenchNotation();
    struct Written {
        t64::Game game;
        QString error;
    };
    studyWriting_ = true;
    emit message(tr("Rédaction de l’étude…"));
    auto *watcher = new QFutureWatcher<Written>(this);
    connect(watcher, &QFutureWatcher<Written>::finished, this, [this, watcher] {
        watcher->deleteLater();
        studyWriting_ = false;
        auto written = watcher->result();
        try {
            if (!written.error.isEmpty())
                throw std::runtime_error(written.error.toStdString());
            replaceGame(std::move(written.game), 0);
            dirty_ = true;
            refresh();
            emit message(tr("Étude rédigée. Elle est à vous : corrigez, complétez, enregistrez."));
        } catch (const std::exception &e) {
            fail(e);
        }
    });
    watcher->setFuture(QtConcurrent::run([=, path = db_->path()] {
        Written out;
        try {
            const t64::Database db(path);
            auto &study = out.game;
            study = t64::Game(start);
            int root = 0;
            for (const auto &uci : lead)
                root = study.play(root, uci);
            const auto title = opening.isEmpty() ? tr("Étude d’ouverture") : tr("Étude : %1").arg(opening);
            study.tags["Event"] = title.toStdString();
            study.tags["Result"] = "*";
            const auto fen = QString::fromStdString(study.nodes[size_t(root)].fen);
            const bool white = fen.section(' ', 1, 1) == "w";
            const auto report = db.openingReport(fen, 5, {}, {});
            const auto total = report["total"].toLongLong();
            if (total < 10)
                throw std::runtime_error(tr("Moins de dix parties passent par cette position : pas de quoi écrire une étude.").toStdString());
            const auto san = [&](const QVariant &move) { return t64::displaySan(move.toMap()["san"].toString().toStdString(), notation); };
            const auto moves = report["moves"].toList();
            const auto side = white ? tr("les Blancs") : tr("les Noirs");
            QStringList text{tr("%1 parties de la bibliothèque passent par ici, et les Blancs y marquent %2 %.").arg(total).arg(scoreOf(
                {{"white", report["whiteWins"]}, {"draw", report["draws"]}, {"black", report["blackWins"]}}, true))};
            // Le coup le plus joué, celui qui réussit le mieux, celui qui monte : trois questions
            // différentes, et souvent trois réponses.
            QVariantMap best, rising;
            for (const auto &value : moves) {
                const auto move = value.toMap();
                if (move["count"].toLongLong() < std::max<qint64>(10, total / 50))
                    continue;
                if (best.isEmpty() || scoreOf(move, white) > scoreOf(best, white))
                    best = move;
                if (move["trend"].toInt() >= 5 && move["trend"].toInt() > rising["trend"].toInt())
                    rising = move;
            }
            if (!moves.isEmpty()) {
                const auto first = moves.first().toMap();
                text << tr("Le plus joué est %1 (%2 %).").arg(san(first)).arg(qRound(100. * first["count"].toDouble() / double(total)));
                if (!best.isEmpty() && best["san"] != first["san"])
                    text << tr("Celui qui réussit le mieux pour %1 est %2, avec %3 %.").arg(side, san(best)).arg(scoreOf(best, white));
                if (!rising.isEmpty())
                    text << tr("%1 gagne du terrain ces dernières années (+%2 points).").arg(san(rising)).arg(rising["trend"].toInt());
            }
            const auto routes = db.pieceRoutes(fen.toStdString(), 300, {})["routes"].toList();
            for (const bool mine : {true, false}) {
                QStringList plans;
                for (const auto &value : routes) {
                    const auto route = value.toMap();
                    if (route["white"].toBool() == mine && route["share"].toInt() >= 25 && plans.size() < 3)
                        plans << QString("%1 %2 (%3 %)")
                                     .arg(t64::displaySan(route["piece"].toString().toStdString(), notation),
                                          route["squares"].toStringList().join("–"))
                                     .arg(route["share"].toInt());
                }
                if (!plans.isEmpty())
                    text << (mine ? tr("Les pièces blanches vont souvent là : %1.") : tr("Les pièces noires vont souvent là : %1.")).arg(plans.join(", "));
            }
            QStringList models;
            for (const auto &value : report["models"].toList()) {
                const auto game = value.toMap();
                models << QString("%1 – %2, %3, %4").arg(game["white"].toString(), game["black"].toString(),
                                                         game["date"].toString().left(4), game["result"].toString());
            }
            if (!models.isEmpty())
                text << tr("À revoir : %1.").arg(models.join(" ; "));
            study.nodes[size_t(root)].comment = text.join(' ').toStdString();

            for (const auto &value : moves.mid(0, 5)) {
                const auto move = value.toMap();
                const auto count = move["count"].toLongLong();
                if (count < 5 || count * 25 < total)
                    break; // triés par fréquence
                int node = study.play(root, move["uci"].toString().toStdString());
                QStringList note{counted(tr("%1 partie(s), %2 % pour %3.").arg(count)).arg(scoreOf(move, white)).arg(side)};
                if (move["trend"].toInt() <= -5)
                    note << tr("On le joue moins qu’avant.");
                study.nodes[size_t(node)].comment = note.join(' ').toStdString();
                // La suite la plus courante, tant qu'assez de parties la suivent.
                qint64 left = count;
                int score = scoreOf(move, true);
                for (int ply = 0; ply < 9; ++ply) {
                    const auto next = db.filteredTree(QString::fromStdString(study.nodes[size_t(node)].fen), {});
                    if (next.isEmpty() || next.first().toMap()["count"].toLongLong() < 5)
                        break;
                    const auto main = next.first().toMap();
                    if (next.size() > 1 && ply < 4) { // l'autre réponse qui compte
                        const auto other = next[1].toMap();
                        if (const auto seen = other["count"].toLongLong(); seen >= 5 && seen * 4 >= main["count"].toLongLong()) {
                            const int trunk = study.play(node, main["uci"].toString().toStdString());
                            const int branch = study.play(node, other["uci"].toString().toStdString());
                            study.nodes[size_t(branch)].comment =
                                counted(tr("L’autre choix : %1 partie(s), %2 % pour les Blancs.").arg(seen)).arg(scoreOf(other, true)).toStdString();
                            node = trunk;
                            left = main["count"].toLongLong();
                            score = scoreOf(main, true);
                            continue;
                        }
                    }
                    node = study.play(node, main["uci"].toString().toStdString());
                    left = main["count"].toLongLong();
                    score = scoreOf(main, true);
                }
                if (left != count)
                    study.nodes[size_t(node)].comment =
                        tr("%1 parties vont jusqu’ici ; les Blancs y marquent %2 %.").arg(left).arg(score).toStdString();
            }
        } catch (const std::exception &e) {
            out.error = QString::fromUtf8(e.what());
        }
        return out;
    }));
}

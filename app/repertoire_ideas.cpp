// SPDX-License-Identifier: AGPL-3.0-or-later
// Bâtir un répertoire à partir de ce qui marche à son niveau, et trouver les réponses
// qu'un adversaire humain jouerait sans qu'on les ait préparées.
#include "controller.h"
#include "desk.h"
#include "move_notation.h"
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>
#include <queue>

namespace {
double chances(double score) { return 1 / (1 + std::exp(-0.368208 * std::clamp(score, -20., 20.))); }
// Un chemin dans l'arbre et la probabilité que la partie le suive ; les plus probables d'abord.
struct Path {
    double reach;
    int node;
    QStringList sans;
    QString key;
    bool operator<(const Path &other) const { return reach < other.reach; }
};
} // namespace

void Controller::suggestRepertoire(const QVariantMap &options) {
    try {
        const bool white = options["white"].toBool(), here = options["here"].toBool();
        const int low = std::max(0, options["eloMin"].toInt()), high = std::max(0, options["eloMax"].toInt());
        const int plies = std::clamp(options.value("plies", 16).toInt(), 2, 40), least = std::max(2, options.value("minGames", 10).toInt());
        // Depuis la position affichée : les coups qui y mènent ouvrent le répertoire.
        std::vector<std::string> lead;
        if (here) {
            if (game_.nodes[0].fen != t64::Game().nodes[0].fen)
                throw std::runtime_error(tr("Un répertoire proposé part de la position initiale.").toStdString());
            for (int at = node_; at > 0; at = game_.nodes[size_t(at)].parent)
                lead.insert(lead.begin(), game_.nodes[size_t(at)].uci);
        }
        const auto engine = QFileInfo(settings_.value("enginePath").toString()).isExecutable() ? settings_.value("enginePath").toString() : QString();
        const int threads = engineThreads(), hash = engineHashMb();
        const auto name = (white ? tr("Répertoire proposé — Blancs") : tr("Répertoire proposé — Noirs")) +
                          (low || high ? QString(" (%1–%2)").arg(low).arg(high ? QString::number(high) : "…") : QString());
        startRepertoireTask(tr("Création du répertoire…"), [=](auto &db, const auto &progress) {
            t64::Game game;
            int root = 0;
            for (const auto &uci : lead)
                root = game.play(root, uci);
            std::unique_ptr<t64::EngineDesk> desk;
            if (!engine.isEmpty())
                desk = std::make_unique<t64::EngineDesk>(engine, threads, hash, 8);
            t64::Database::TreeFilter filter;
            filter.eloMin = low;
            filter.eloMax = high;
            std::priority_queue<Path> queue;
            queue.push({1, root, {}, {}});
            QSet<QString> seen; // une transposition ne se prépare qu'une fois
            int added = 0;
            while (!queue.empty() && added < 400) {
                if (!progress(added))
                    throw std::runtime_error("Traitement du répertoire annulé.");
                const auto [reach, node, sans, unused] = queue.top();
                queue.pop();
                const auto fen = QString::fromStdString(game.nodes[size_t(node)].fen);
                const auto position = fen.section(' ', 0, 3);
                if (sans.size() >= plies || seen.contains(position))
                    continue;
                seen << position;
                const auto tree = db.filteredTree(fen, filter);
                qint64 total = 0;
                for (const auto &row : tree)
                    total += row.toMap()["count"].toLongLong();
                const bool mine = (fen.section(' ', 1, 1) == "w") == white;
                if (!mine) {
                    int kept = 0;
                    for (const auto &row : tree) {
                        const auto move = row.toMap();
                        const auto count = move["count"].toLongLong();
                        const double share = double(count) / double(total);
                        if (count < least || share < .05 || kept >= 6 || reach * share < .004)
                            break; // triés par fréquence
                        const int child = game.play(node, move["uci"].toString().toStdString());
                        queue.push({reach * share, child, sans + QStringList{move["san"].toString()}, {}});
                        ++kept, ++added;
                    }
                    continue;
                }
                QStringList candidates;
                for (const auto &row : tree)
                    if (candidates.size() < 8 && row.toMap()["count"].toLongLong() >= least)
                        candidates << row.toMap()["uci"].toString();
                if (candidates.isEmpty())
                    continue;
                QHash<QString, QVariantMap> verdicts;
                double best = 0;
                if (desk)
                    for (const auto &each : desk->search(fen, 18, 700, candidates)) {
                        const auto line = each.toMap();
                        verdicts[line["uci"].toString().section(' ', 0, 0)] = line;
                        const double won = chances(line["score"].toDouble());
                        best = std::max(best, white ? won : 1 - won);
                    }
                QVariantMap chosen;
                double top = -1;
                for (const auto &row : tree) {
                    auto move = row.toMap();
                    const auto uci = move["uci"].toString();
                    if (!candidates.contains(uci) || (desk && !verdicts.contains(uci)))
                        continue;
                    const double count = move["count"].toDouble(),
                                 points = move[white ? "white" : "black"].toDouble() + move["draw"].toDouble() / 2,
                                 finished = move["white"].toDouble() + move["draw"].toDouble() + move["black"].toDouble();
                    // Vingt parties fictives à égalité : trois victoires sur trois ne prouvent rien.
                    double merit = (points + 10) / (finished + 20);
                    if (desk) {
                        const double won = chances(verdicts[uci]["score"].toDouble()), ours = white ? won : 1 - won;
                        if (best - ours > .05)
                            continue; // le moteur le réfute : il ne marche que contre qui ne sait pas
                        merit = .6 * merit + .4 * ours;
                        move["eval"] = verdicts[uci]["eval"];
                    }
                    if (merit > top) {
                        top = merit;
                        move["score"] = finished > 0 ? int(std::lround(100 * points / finished)) : 50;
                        move["games"] = count;
                        chosen = move;
                    }
                }
                if (chosen.isEmpty())
                    continue;
                const int child = game.play(node, chosen["uci"].toString().toStdString());
                auto note = tr("%1 % sur %2 parties").arg(chosen["score"].toInt()).arg(chosen["games"].toLongLong());
                if (chosen.contains("eval"))
                    note += tr(", moteur %1").arg(chosen["eval"].toString());
                game.nodes[size_t(child)].comment = note.toStdString();
                queue.push({reach, child, sans + QStringList{chosen["san"].toString()}, {}});
                ++added;
            }
            if (!added)
                throw std::runtime_error(tr("Pas assez de parties à ce niveau dans la bibliothèque. Élargissez la tranche d’Elo, ou ajoutez une base.").toStdString());
            RepertoireResult result;
            result.selected = db.createRepertoire(name, white, game, progress);
            result.message = counted(tr("Répertoire « %1 » créé : %n coup(s).", nullptr, added).arg(name));
            return result;
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::findHumanGaps(qint64 repertoireId, int elo) {
    if (humanGaps_["running"].toBool())
        return;
    elo = std::clamp(elo, 0, 4000);
    // Le Maia installé le plus proche de ce niveau.
    QString maia, title;
    int distance = 1 << 30;
    static const QRegularExpression level("^Maia (\\d{4})");
    for (const auto &value : settings_.value("engineProfiles").toList()) {
        const auto profile = value.toMap();
        const auto match = level.match(profile["name"].toString());
        const auto path = profile["enginePath"].toString();
        if (const int gap = std::abs(match.captured(1).toInt() - elo); match.hasMatch() && gap < distance && QFileInfo(path).isExecutable()) {
            distance = gap;
            maia = path;
            title = profile["name"].toString();
        }
    }
    humanGaps_ = {{"running", true}, {"repertoire", repertoireId}, {"source", title}};
    emit humanGapsChanged();
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher] {
        watcher->deleteLater();
        humanGaps_ = watcher->result();
        emit humanGapsChanged();
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), repertoireId, elo, maia, title, notation = frenchNotation()]() -> QVariantMap {
        QVariantMap out{{"running", false}, {"repertoire", repertoireId}, {"source", title}, {"elo", elo}};
        try {
            t64::Database db(path);
            const auto graph = db.repertoireGraph(repertoireId);
            std::unique_ptr<t64::EngineDesk> desk;
            if (!maia.isEmpty())
                desk = std::make_unique<t64::EngineDesk>(maia, 1, 16, 1, QVariantMap{{"VerboseMoveStats", true}});
            t64::Database::TreeFilter filter;
            filter.eloMin = std::max(1, elo - 200);
            filter.eloMax = elo + 200;
            std::priority_queue<Path> queue;
            queue.push({1, 0, {}, graph.root});
            QSet<QString> seen;
            QVariantList gaps;
            const auto rootFen = graph.positions.value(graph.root).fen;
            int asked = 0;
            while (!queue.empty() && asked < 400) {
                const auto [reach, unused, sans, key] = queue.top();
                queue.pop();
                const auto found = graph.positions.constFind(key);
                if (found == graph.positions.cend() || seen.contains(key))
                    continue;
                seen << key;
                const auto board = t64::checkedBoard(found->fen.toStdString());
                const auto sanOf = [&](const QString &uci) {
                    return QString::fromStdString(chess::uci::moveToSan(board, chess::uci::uciToMove(board, uci.toStdString())));
                };
                if (found->whiteToMove == graph.white) {
                    // À nous : le coup principal, sinon l'on suivrait des lignes qu'on ne joue pas.
                    if (!found->moves.empty())
                        queue.push({reach, 0, sans + QStringList{sanOf(found->moves.front().first)}, found->moves.front().second});
                    continue;
                }
                if (found->moves.empty())
                    continue; // la préparation s'arrête là, ce n'est pas un trou
                ++asked;
                QHash<QString, double> likely;
                if (desk)
                    likely = desk->policy(found->fen);
                else {
                    qint64 total = 0;
                    const auto tree = db.filteredTree(found->fen, filter);
                    for (const auto &row : tree)
                        total += row.toMap()["count"].toLongLong();
                    // Moins de vingt parties : trop peu pour parler de probabilité.
                    for (const auto &row : tree)
                        if (total >= 20)
                            likely[row.toMap()["uci"].toString()] = row.toMap()["count"].toDouble() / double(total);
                }
                QSet<QString> ready;
                for (const auto &[uci, target] : found->moves) {
                    ready << uci;
                    if (const double chance = reach * likely.value(uci, .02); chance > .002)
                        queue.push({chance, 0, sans + QStringList{sanOf(uci)}, target});
                }
                for (auto it = likely.cbegin(); it != likely.cend(); ++it)
                    if (!ready.contains(it.key()) && reach * it.value() >= .003) {
                        const auto san = sanOf(it.key());
                        gaps << QVariantMap{{"fen", found->fen},
                                            {"uci", it.key()},
                                            {"san", t64::displaySan(san.toStdString(), notation)},
                                            {"share", it.value()},
                                            {"chance", reach * it.value()},
                                            {"line", t64::numberedLine(rootFen, sans + QStringList{san}, notation, 40)}};
                    }
            }
            std::sort(gaps.begin(), gaps.end(), [](const QVariant &a, const QVariant &b) { return a.toMap()["chance"].toDouble() > b.toMap()["chance"].toDouble(); });
            out["rows"] = gaps.mid(0, 60);
            out["asked"] = asked;
        } catch (const std::exception &e) {
            out["error"] = QString::fromUtf8(e.what());
        }
        return out;
    }));
}

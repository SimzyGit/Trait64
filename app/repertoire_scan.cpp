// SPDX-License-Identifier: AGPL-3.0-or-later
// Angles morts et pièges d'un répertoire, et le répertoire (ou une ouverture choisie par son
// nom) comme point de départ d'une partie contre le moteur.
#include "controller.h"
#include "explorer.h"
#include "repertoirescan.h"
#include "accuracy.h"
#include <QRandomGenerator>
#include <QFile>
#include <QFutureWatcher>
#include <QTimer>
#include <QtConcurrentRun>

namespace {
void require(bool ok, const char *error) {
    if (!ok)
        throw std::runtime_error(error);
}
// Une requête par position : au-delà, l'attente et la patience de Lichess s'épuisent.
constexpr int onlinePositions = 60;
constexpr int localPositions = 5000;
constexpr int betweenQueries = 350; // ms

struct NamedOpening {
    QString eco, name, moves, folded;
    int plies = 0;
};
const std::vector<NamedOpening> &namedOpenings() {
    static const std::vector<NamedOpening> all = [] {
        std::vector<NamedOpening> rows;
        for (const auto *volume : {"a", "b", "c", "d", "e"}) {
            QFile file(":/assets/openings/" + QString(volume) + ".tsv");
            if (!file.open(QIODevice::ReadOnly))
                continue;
            file.readLine(); // en-tête
            while (!file.atEnd()) {
                const auto columns = QString::fromUtf8(file.readLine()).trimmed().split('\t');
                if (columns.size() < 3)
                    continue;
                const auto words = columns[2].split(' ', Qt::SkipEmptyParts);
                const auto numbers = std::count_if(words.begin(), words.end(),
                                                   [](const QString &w) { return w.endsWith('.'); });
                rows.push_back({columns[0], columns[1], columns[2],
                                (columns[0] + ' ' + columns[1]).toLower(), int(words.size() - numbers)});
            }
        }
        return rows;
    }();
    return all;
}
} // namespace

int Controller::usualElo() const {
    try {
        return db_->recentElo(profileNames(0));
    } catch (const std::exception &) {
        return 0;
    }
}

void Controller::cancelRepertoireScan() {
    ++scanGeneration_;
    if (scanFeed_)
        scanFeed_->cancel();
    if (scan_ && repertoireScan_.value("running").toBool())
        publishScan(false);
}

void Controller::publishScan(bool running, const QString &error) {
    repertoireScan_["running"] = running;
    repertoireScan_["error"] = error;
    if (scan_) {
        repertoireScan_["asked"] = scan_->asked();
        repertoireScan_.insert(scan_->report());
    }
    emit repertoireScanChanged();
}

void Controller::scanRepertoire(qint64 id, bool online, const QStringList &ratings) {
    cancelRepertoireScan();
    scan_.reset();
    const auto generation = scanGeneration_;
    repertoireScan_ = {{"repertoire", id}, {"online", online}, {"limit", onlinePositions}};
    try {
        if (!online) {
            // La bibliothèque répond vite, mais une requête par position sur un gros répertoire
            // se compte en dixièmes de seconde : hors de la fenêtre.
            publishScan(true);
            auto *watcher = new QFutureWatcher<QVariantMap>(this);
            connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, generation] {
                watcher->deleteLater();
                if (generation != scanGeneration_)
                    return;
                repertoireScan_.insert(watcher->result());
                repertoireScan_["running"] = false;
                emit repertoireScanChanged();
            });
            watcher->setFuture(QtConcurrent::run([path = db_->path(), id]() -> QVariantMap {
                try {
                    t64::Database db(path);
                    t64::RepertoireScan scan(db.repertoireGraph(id), localPositions);
                    for (auto fen = scan.next(); !fen.isEmpty(); fen = scan.next())
                        scan.feed(db.explorer(fen));
                    auto report = scan.report();
                    report["asked"] = scan.asked();
                    return report;
                } catch (const std::exception &e) {
                    return {{"error", QString::fromUtf8(e.what())}};
                }
            }));
            return;
        }
        require(!db_->repertoire(id)["chess960"].toBool(), "Lichess ne couvre que les échecs classiques.");
        scan_ = std::make_unique<t64::RepertoireScan>(db_->repertoireGraph(id), onlinePositions);
        scanFilters_ = {{"ratings", ratings}, {"speeds", QStringList{"blitz", "rapid", "classical"}}};
        if (!scanFeed_) {
            scanFeed_ = new t64::OpeningExplorer(this);
            connect(scanFeed_, &t64::OpeningExplorer::ready, this, [this](const QVariantMap &report) {
                if (!scan_)
                    return;
                scan_->feed(report["moves"].toList());
                publishScan(true);
                QTimer::singleShot(betweenQueries, this, [this, generation = scanGeneration_] {
                    if (generation == scanGeneration_)
                        nextScanQuery();
                });
            });
            // Ce qui est déjà trouvé reste affiché : une coupure ne perd que la suite.
            connect(scanFeed_, &t64::OpeningExplorer::failed, this,
                    [this](const QString &text) { publishScan(false, text); });
        }
        scanFeed_->setToken(lichessToken());
        publishScan(true);
        nextScanQuery();
    } catch (const std::exception &e) {
        publishScan(false, QString::fromUtf8(e.what()));
    }
}

void Controller::nextScanQuery() {
    const auto fen = scan_->next();
    if (fen.isEmpty())
        publishScan(false);
    else
        scanFeed_->query("lichess", fen, scanFilters_);
}

QVariantList Controller::openingChoices(const QString &text) const {
    const auto words = text.toLower().split(' ', Qt::SkipEmptyParts);
    std::vector<const NamedOpening *> found;
    for (const auto &opening : namedOpenings())
        if (std::all_of(words.begin(), words.end(),
                        [&](const QString &word) { return opening.folded.contains(word); }))
            found.push_back(&opening);
    // La ligne la plus courte d'abord : c'est l'ouverture elle-même, avant ses variantes.
    const auto shown = found.begin() + std::min<qsizetype>(60, qsizetype(found.size()));
    std::partial_sort(found.begin(), shown, found.end(), [](const auto *a, const auto *b) {
        return std::tie(a->plies, a->folded) < std::tie(b->plies, b->folded);
    });
    QVariantList rows;
    for (auto it = found.begin(); it != shown; ++it)
        rows << QVariantMap{{"eco", (*it)->eco}, {"name", (*it)->name}, {"moves", (*it)->moves}};
    return rows;
}

bool Controller::openOpening(const QString &eco, const QString &name, const QString &moves) {
    try {
        require(!trainingActive(), "Terminez l’exercice en cours.");
        auto games = t64::parsePgn(moves.toStdString() + " *");
        require(games.size() == 1 && games.front().nodes.size() > 1, "Ouverture illisible.");
        auto &game = games.front();
        game.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
        game.tags["ECO"] = eco.toStdString();
        game.tags["Opening"] = name.toStdString();
        const int last = int(game.nodes.size()) - 1;
        replaceGame(std::move(game));
        node_ = last;
        refresh();
        writeSession();
        return true;
    } catch (const std::exception &e) {
        fail(e);
        return false;
    }
}

// Tant que la position est dans le répertoire choisi, le moteur en joue les coups : le coup
// préparé pour votre camp, et pour l'autre une réponse tirée selon sa fréquence.
QString Controller::repertoireReply() const {
    const auto id = settings_.value("playRepertoire", 0).toLongLong();
    if (id <= 0 || sparring_ || game_.chess960)
        return {};
    try {
        const auto fen = QString::fromStdString(game_.nodes[node_].fen);
        const auto moves = db_->repertoireMoves(id, fen);
        if (moves.isEmpty())
            return {};
        QHash<QString, double> played;
        for (const auto &row : db_->explorer(fen))
            played[row.toMap()["uci"].toString()] = row.toMap()["count"].toDouble();
        const bool ownSide = db_->repertoire(id)["white"].toBool() != humanWhite_;
        std::vector<double> weights;
        for (const auto &row : moves)
            weights.push_back(ownSide ? (weights.empty() ? 3 : 1)
                                      : 1 + played.value(row.toMap()["uci"].toString()));
        return moves[t64::weightedChoice(weights, QRandomGenerator::global()->generateDouble())]
            .toMap()["uci"].toString();
    } catch (const std::exception &) {
        return {};
    }
}

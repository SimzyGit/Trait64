// SPDX-License-Identifier: AGPL-3.0-or-later
// Le parcours : apprendre une ligne avant de la réciter, retravailler les coups qui échappent,
// suspendre les révisions, suivre ses propres cours, gagner des positions de plus en plus
// dures, et se comparer aux joueurs de son niveau.
#include "controller.h"
#include "helpers.h"
#include "peers.h"
#include <QDate>
#include <QFileInfo>
#include <QRandomGenerator>
#include <algorithm>
using t64::require;

namespace {
constexpr int perTier = 20, most = 60; // positions par palier ; éléments par cours
struct Tier {
    int from, to;
    const char *theme;
    int elo; // la force du moteur d'en face, 0 pour toute
};
constexpr Tier tiers[]{{400, 1200, "crushing", 1400}, {1200, 1500, "crushing", 1700}, {1500, 1800, "crushing", 2000},
                       {1800, 2100, "advantage", 2300}, {2100, 3200, "advantage", 0}};
} // namespace

QVariantMap Controller::peerMarks(bool rapid, int elo) const {
    QVariantMap out{{"elo", std::clamp(elo, t64::lowestPeer, t64::highestPeer)}, {"rapid", rapid}};
    const auto marks = t64::peersAt(rapid, elo);
    for (size_t i = 0; i < marks.size(); ++i)
        out[t64::peerKeys[i]] = qRound(10 * marks[i]) / 10.;
    return out;
}

QVariantMap Controller::reviewedLevel(int profileIndex) const {
    try {
        return db_->reviewedLevel(profileNames(profileIndex));
    } catch (const std::exception &e) {
        qWarning("reviewedLevel : %s", e.what());
        return {};
    }
}

// ---- Le parcours par niveau ----

QVariantMap Controller::path() const {
    const auto marks = settings_.value("pathMarks").toMap();
    return {{"level", settings_.value("pathLevel", -1).toInt()}, {"marks", marks}};
}

void Controller::setPathLevel(int level) {
    settings_.setValue("pathLevel", std::clamp(level, 0, 3));
    emit courseChanged();
}

void Controller::tickPath(const QString &skill) {
    auto marks = settings_.value("pathMarks").toMap();
    if (marks.remove(skill) == 0)
        marks[skill] = QDate::currentDate().toString(Qt::ISODate);
    settings_.setValue("pathMarks", marks);
    emit courseChanged();
}

// ---- Répertoire : apprendre, puis réciter ----

QVariantMap Controller::learnLine(qint64 repertoire, bool fromHere) const {
    try {
        auto line = db_->lineToLearn(repertoire, fromHere ? QString::fromStdString(game_.nodes[size_t(node_)].fen) : QString());
        auto steps = line["steps"].toList();
        for (auto &step : steps) {
            auto map = step.toMap();
            map["text"] = moveLabel(map["san"].toString());
            step = map;
        }
        line["steps"] = steps;
        return line;
    } catch (const std::exception &e) {
        qWarning("learnLine : %s", e.what());
        return {};
    }
}

void Controller::learnedMove(qint64 repertoire, const QString &fen, bool success) {
    try {
        db_->reviewRepertoire(repertoire, fen, success);
        learnedTimer_.start();
    } catch (const std::exception &e) {
        fail(e);
    }
}

QVariantList Controller::hardMoves() const {
    try {
        auto rows = db_->hardPositions(60);
        for (auto &row : rows) {
            auto map = row.toMap();
            QStringList moves;
            auto answers = map["answers"].toList();
            for (const auto &answer : std::as_const(answers))
                moves << moveLabel(answer.toMap()["san"].toString());
            map["moves"] = moves;
            row = map;
        }
        return rows;
    } catch (const std::exception &e) {
        qWarning("hardMoves : %s", e.what());
        return {};
    }
}

int Controller::repertoirePace(qint64 id) const {
    try {
        return db_->repertoirePace(id);
    } catch (const std::exception &) {
        return 0;
    }
}

void Controller::setRepertoirePace(qint64 id, int target) {
    try {
        db_->setRepertoirePace(id, target);
        emit message(target > 0 ? tr("Rythme propre à ce répertoire : rappel visé %1 %.").arg(target) : tr("Ce répertoire suit de nouveau le rythme général."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// ---- Pause ----

QVariantMap Controller::reviewPause() const {
    const auto until = QDate::fromString(settings_.value("pauseUntil").toString(), Qt::ISODate);
    const auto left = until.isValid() ? QDate::currentDate().daysTo(until) : 0;
    return {{"active", left > 0}, {"left", left}, {"until", until.toString(Qt::ISODate)}};
}

void Controller::pauseReviews(int days) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        const int left = reviewPause()["left"].toInt();
        if (days > 0) {
            require(left <= 0, "Une pause est déjà en cours.");
            db_->pauseReviews(days);
            settings_.setValue("pauseUntil", QDate::currentDate().addDays(days).toString(Qt::ISODate));
            emit message(counted(tr("Révisions en pause pour %1 jour(s). Le retard sera étalé au retour.").arg(days)));
        } else if (left > 0) {
            db_->pauseReviews(-left);
            settings_.remove("pauseUntil");
            emit message(tr("Les révisions reprennent aujourd’hui."));
        }
        refreshLibrary();
        refreshRepertoires();
        emit courseChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

// ---- Parties modèles ----

void Controller::playModelGame() {
    try {
        require(!busy_ && !trainingActive() && !playing_, "Terminez le traitement ou l’entraînement.");
        readSheet(19, [names = ownNames()](t64::Database &db) -> QVariantMap { return {{"games", db.modelGames(names, 36)}}; },
                  [this](const QVariantMap &found) { startModelGame(found["games"].toList()); });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::startModelGame(const QVariantList &rows) {
    try {
        require(!busy_ && !trainingActive() && !playing_, "Terminez le traitement ou l’entraînement.");
        require(!rows.isEmpty(), "Aucune partie de fort joueur dans vos ouvertures : ajoutez une base de maîtres, et rattachez vos parties à un profil.");
        // Celles déjà devinées ne reviennent qu'une fois toutes les autres vues.
        auto seen = settings_.value("modelSeen").toStringList();
        QVariantList fresh;
        for (const auto &row : rows)
            if (!seen.contains(row.toMap()["id"].toString()))
                fresh << row;
        if (fresh.isEmpty())
            seen.clear(), fresh = rows;
        const auto row = fresh[QRandomGenerator::global()->bounded(std::min(fresh.size(), qsizetype(6)))].toMap();
        seen << row["id"].toString();
        settings_.setValue("modelSeen", seen.mid(std::max(qsizetype(0), seen.size() - 200)));
        remember();
        replaceGame(db_->load(row["id"].toLongLong()), row["id"].toLongLong());
        startGuessing(row["side"].toBool());
        emit message(counted(tr("%1 : une ouverture que vous avez jouée %2 fois. Trouvez les coups du vainqueur.").arg(row["eco"].toString()).arg(row["mine"].toInt())));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// ---- Positions à gagner ----

QVariantList Controller::winningTiers() const {
    const auto results = endgameResults();
    QVariantList out;
    for (int t = 0; t < int(std::size(tiers)); ++t) {
        int won = 0, tries = 0, moves = 0;
        for (int n = 0; n < perTier; ++n) {
            const auto one = results[QString("gain:%1:%2").arg(t).arg(n)].toMap();
            tries += one["tries"].toInt();
            if (one["wins"].toInt())
                ++won, moves += one["best"].toInt();
        }
        out << QVariantMap{{"tier", t}, {"won", won}, {"tries", tries}, {"count", perTier}, {"moves", moves}, {"elo", tiers[t].elo}};
    }
    return out;
}

void Controller::playWinning(int tier) {
    try {
        require(tier >= 0 && tier < int(std::size(tiers)), "Palier inconnu.");
        const auto &step = tiers[tier];
        const auto results = endgameResults();
        // La première qui reste à gagner ; toutes gagnées, la plus lente, pour battre son record.
        int pick = -1, slowest = -1;
        const auto rows = db_->winningPuzzles(step.from, step.to, step.theme, perTier);
        for (int n = 0; n < rows.size(); ++n) {
            const auto one = results[QString("gain:%1:%2").arg(tier).arg(n)].toMap();
            if (!one["wins"].toInt()) {
                pick = n;
                break;
            }
            if (one["best"].toInt() > slowest)
                slowest = one["best"].toInt(), pick = n;
        }
        require(pick >= 0, "Les positions à gagner viennent des puzzles inclus : ils sont encore en cours d’installation.");
        const auto row = rows[pick].toMap();
        // La combinaison est jouée : il reste à convertir ce qu'elle a gagné.
        auto board = t64::checkedBoard(row["fen"].toString().toStdString());
        const bool white = board.sideToMove() == chess::Color::WHITE;
        for (const auto &uci : row["solution"].toString().split(' ', Qt::SkipEmptyParts)) {
            const auto move = chess::uci::uciToMove(board, uci.toStdString());
            require(move != chess::Move::NO_MOVE, "Puzzle illisible.");
            board.makeMove(move);
        }
        startEndgame(QString("gain:%1:%2").arg(tier).arg(pick), QString::fromStdString(board.getFen()), white, "win", 0, step.elo);
    } catch (const std::exception &e) {
        fail(e);
    }
}

// ---- Cours personnels ----

QVariantList Controller::courses() const {
    return settings_.value("courses").toList();
}

void Controller::keepCourses(const QVariantList &rows) {
    settings_.setValue("courses", rows);
    emit courseChanged();
}

void Controller::saveCourse(int index, const QString &name) {
    auto all = courses();
    const auto clean = name.simplified().left(80);
    if (index >= all.size() || (index < 0 && (clean.isEmpty() || all.size() >= 50)))
        return;
    if (index < 0)
        all << QVariantMap{{"name", clean}, {"steps", QVariantList()}};
    else if (clean.isEmpty())
        all.removeAt(index);
    else {
        auto one = all[index].toMap();
        one["name"] = clean;
        all[index] = one;
    }
    keepCourses(all);
}

// Les fautes de ses parties sont déjà des puzzles : le cours les range par thème, celui qui en
// garde le plus à résoudre d'abord, puis les reprend toutes ensemble.
void Controller::courseFromMistakes(const QString &name, const QVariantList &themes) {
    auto all = courses();
    QVariantList steps;
    for (const auto &value : themes) {
        const auto theme = value.toMap();
        const auto title = theme["title"].toString().simplified().left(160);
        if (!title.isEmpty() && steps.size() < most)
            steps << QVariantMap{{"kind", "mistakes"}, {"title", title}, {"tag", theme["tag"].toString().left(40)}, {"done", false}};
    }
    if (steps.isEmpty() || all.size() >= 50) {
        emit message(steps.isEmpty() ? tr("Aucune faute à travailler : passez d’abord des parties au bilan.") : tr("Cinquante cours au plus : supprimez-en un."), true);
        return;
    }
    all << QVariantMap{{"name", name.simplified().left(80)}, {"steps", steps}};
    keepCourses(all);
}

void Controller::addCourseStep(int index, const QVariantMap &step) {
    auto all = courses();
    if (index < 0 || index >= all.size())
        return;
    auto one = all[index].toMap();
    auto steps = one["steps"].toList();
    const auto title = step["title"].toString().simplified().left(160);
    const bool book = step["kind"] == "book";
    if (title.isEmpty() || (book ? step["path"].toString().isEmpty() : step["game"].toLongLong() <= 0)) {
        emit message(tr("Rien à ajouter : ouvrez d’abord un chapitre enregistré ou un livre."), true);
        return;
    }
    if (steps.size() >= most) {
        emit message(tr("Un cours compte soixante étapes au plus : commencez-en un autre."), true);
        return;
    }
    steps << (book ? QVariantMap{{"kind", "book"}, {"title", title}, {"path", step["path"]}, {"page", step["page"].toInt()}, {"done", false}}
                   : QVariantMap{{"kind", "game"}, {"title", title}, {"game", step["game"].toLongLong()}, {"done", false}});
    one["steps"] = steps;
    all[index] = one;
    keepCourses(all);
}

void Controller::changeCourseStep(int index, int step, const QString &change) {
    auto all = courses();
    if (index < 0 || index >= all.size())
        return;
    auto one = all[index].toMap();
    auto steps = one["steps"].toList();
    if (step < 0 || step >= steps.size())
        return;
    if (change == "remove")
        steps.removeAt(step);
    else if (change == "up" && step > 0)
        steps.swapItemsAt(step, step - 1);
    else if (change == "done") {
        auto map = steps[step].toMap();
        map["done"] = !map["done"].toBool();
        steps[step] = map;
    }
    one["steps"] = steps;
    all[index] = one;
    keepCourses(all);
}

// « book » quand c'est le lecteur qu'il faut montrer, « game » pour l'échiquier, vide si l'étape
// a disparu.
QString Controller::openCourseStep(int index, int step) {
    const auto map = courses().value(index).toMap()["steps"].toList().value(step).toMap();
    if (map.isEmpty())
        return {};
    if (map["kind"] == "mistakes") {
        startPuzzle(map["tag"].toString(), "mine");
        return trainingActive() ? "game" : "";
    }
    if (map["kind"] == "book") {
        const auto path = map["path"].toString();
        if (!QFileInfo(path).isFile()) {
            emit message(tr("Ce livre n’est plus à sa place : %1").arg(path), true);
            return {};
        }
        reader()->openAt(path, map["page"].toInt());
        return "book";
    }
    try {
        require(!busy_ && !trainingActive() && !playing_, "Terminez le traitement ou l’entraînement.");
        replaceGame(db_->load(map["game"].toLongLong()), map["game"].toLongLong());
        emit showAnalysis();
        return "game";
    } catch (const std::exception &e) {
        fail(e);
        return {};
    }
}

// Ce qu'on a sous les yeux, prêt à entrer dans un cours.
QVariantMap Controller::courseCandidate(bool book) const {
    if (book) {
        const auto path = reader_ ? reader_->path() : QString();
        if (path.isEmpty())
            return {};
        const auto info = reader_->book();
        const auto title = info["title"].toString().isEmpty() ? QFileInfo(path).completeBaseName() : info["title"].toString();
        return {{"kind", "book"}, {"path", path}, {"title", title}, {"page", info["page"]}};
    }
    if (gameId_ <= 0)
        return {};
    const auto tag = [this](const char *name) { const auto it = game_.tags.find(name); return it == game_.tags.end() ? QString() : QString::fromStdString(it->second); };
    const auto event = tag("Event"), white = tag("White"), black = tag("Black");
    auto title = white.isEmpty() || white == "?" ? event : black.isEmpty() || black == "?" ? white : white + " – " + black;
    if (const auto chapter = tag("ChapterName"); !chapter.isEmpty())
        title = chapter;
    return {{"kind", "game"}, {"game", gameId_}, {"title", title}};
}

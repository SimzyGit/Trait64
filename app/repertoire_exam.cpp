// SPDX-License-Identifier: AGPL-3.0-or-later
// L'examen du répertoire : la liste de ce qui n'y va pas, le moteur qui juge chaque coup
// préparé en arrière-plan, et l'alerte quand une nouvelle version de ce moteur est arrivée.
#include "controller.h"
#include "desk.h"
#include "move_notation.h"
#include <QFileInfo>
#include <QFutureWatcher>
#include <QtConcurrent>

void Controller::examineRepertoire(qint64 id) {
    if (repertoireExam_.value("repertoire").toLongLong() != id) {
        stopJudging();
        repertoireExam_ = {{"repertoire", id}};
    }
    repertoireExam_["loading"] = true;
    emit repertoireExamChanged();
    auto *watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, id] {
        watcher->deleteLater();
        if (repertoireExam_.value("repertoire").toLongLong() != id)
            return;
        repertoireExam_.insert(watcher->result());
        repertoireExam_["loading"] = false;
        emit repertoireExamChanged();
    });
    watcher->setFuture(QtConcurrent::run([path = db_->path(), id, notation = frenchNotation()]() -> QVariantMap {
        try {
            auto report = t64::Database(path).repertoireExam(id);
            auto rows = report["rows"].toList();
            for (auto &value : rows) {
                auto row = value.toMap();
                for (const auto *field : {"san", "bestSan"})
                    if (row.contains(field))
                        row[field] = t64::displaySan(row[field].toString().toStdString(), notation);
                value = row;
            }
            report["rows"] = rows;
            return report;
        } catch (const std::exception &e) {
            return {{"error", QString::fromUtf8(e.what())}};
        }
    }));
}

void Controller::stopJudging() {
    stopJudging_->store(true);
}

void Controller::judgeRepertoire(qint64 id) {
    if (repertoireExam_.value("judging").toBool())
        return;
    const auto engine = settings_.value("enginePath").toString();
    if (!QFileInfo(engine).isExecutable()) {
        emit message(tr("Choisissez d’abord un moteur."), true);
        return;
    }
    judging_.waitForFinished(); // l'examen d'un autre répertoire, déjà prié de s'arrêter
    stopJudging_ = std::make_shared<std::atomic_bool>(false);
    if (repertoireExam_.value("repertoire").toLongLong() != id)
        repertoireExam_ = {{"repertoire", id}};
    repertoireExam_.insert({{"judging", true}, {"done", 0}, {"total", 0}, {"error", QString()}});
    emit repertoireExamChanged();
    // Le fil rend compte par la boucle d'événements ; le contrôleur l'attend avant de partir.
    const auto tell = [this, id](auto change) {
        QMetaObject::invokeMethod(this, [this, id, change] {
            if (repertoireExam_.value("repertoire").toLongLong() != id)
                return;
            change(repertoireExam_);
            emit repertoireExamChanged();
        }, Qt::QueuedConnection);
    };
    judging_ = QtConcurrent::run([this, tell, engine, id, path = db_->path(), stop = stopJudging_, hash = std::min(256, engineHashMb())] {
        QString problem;
        try {
            t64::Database db(path);
            t64::EngineDesk desk(engine, t64::Uci::spareThreads(), hash, 4, {}, stop);
            // La première recherche donne le nom du moteur, version comprise.
            desk.search("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 1, 200);
            const auto name = desk.name();
            const auto moves = db.unjudgedMoves(id, name);
            const int total = int(moves.size());
            int done = 0;
            QString fen;
            QVariantList lines;
            for (auto verdict : moves) {
                if (stop->load())
                    break;
                const int side = verdict.fen.section(' ', 1, 1) == "w" ? 1 : -1;
                if (verdict.fen != fen)
                    lines = desk.search(fen = verdict.fen, 20, 700);
                if (lines.isEmpty())
                    continue;
                const auto firstMove = [](const QVariant &line) { return line.toMap()["uci"].toString().section(' ', 0, 0); };
                auto own = std::find_if(lines.cbegin(), lines.cend(), [&](const auto &line) { return firstMove(line) == verdict.uci; });
                QVariantList alone;
                if (own == lines.cend()) {
                    alone = desk.search(fen, 20, 500, {verdict.uci});
                    if (alone.isEmpty())
                        continue;
                    own = alone.cbegin();
                }
                verdict.engine = name;
                verdict.score = side * own->toMap()["score"].toDouble();
                verdict.best = std::max(verdict.score, side * lines.first().toMap()["score"].toDouble());
                const auto board = t64::checkedBoard(fen.toStdString());
                verdict.bestSan = QString::fromStdString(chess::uci::moveToSan(board, chess::uci::uciToMove(board, firstMove(lines.first()).toStdString())));
                db.keepVerdict(id, verdict);
                tell([done = ++done, total](QVariantMap &state) { state["done"] = done, state["total"] = total; });
            }
        } catch (const std::exception &e) {
            if (!stop->load())
                problem = QString::fromUtf8(e.what());
        }
        QMetaObject::invokeMethod(this, [this, id, problem, stop] {
            if (stop != stopJudging_) // un autre examen a pris la suite
                return;
            repertoireExam_["judging"] = false;
            repertoireExam_["outdated"] = 0;
            if (repertoireExam_.value("repertoire").toLongLong() == id)
                examineRepertoire(id);
            if (!problem.isEmpty())
                repertoireExam_["error"] = problem;
            emit repertoireExamChanged();
            if (nightLine_ == id)
                nightLineJudged(problem.isEmpty() && !stop->load());
        }, Qt::QueuedConnection);
    });
}

// — La nuit : les répertoires l'un après l'autre, une fois les parties finies —

void Controller::judgeAtNight(const QString &night) {
    if (nightLine_ || !settings_.value("nightRepertoires").toBool() || repertoireExam_.value("judging").toBool() ||
        settings_.value("nightRepertoiresDate").toString() == night)
        return;
    for (const auto &job : analysisQueue_.jobs())
        if (const auto status = job.toMap()["status"].toString(); status == "queued" || status == "running")
            return;
    if (nightLines_.isEmpty()) {
        for (const auto &one : db_->repertoires())
            if (!one.toMap()["chess960"].toBool())
                nightLines_ << one.toMap()["id"].toLongLong();
        if (nightLines_.isEmpty())
            return;
        settings_.setValue("nightDoubts", 0);
    }
    nightLine_ = nightLines_.takeFirst();
    judgeRepertoire(nightLine_);
    if (!repertoireExam_.value("judging").toBool()) { // pas de moteur
        nightLines_.clear();
        nightLine_ = 0;
    } else {
        nightDate_ = night;
    }
}

// Au matin, ou sur batterie : le répertoire en cours reprendra où il en est.
void Controller::holdNightLines() {
    if (!nightLine_)
        return;
    nightLines_.prepend(std::exchange(nightLine_, 0));
    stopJudging();
}

void Controller::nightLineJudged(bool finished) {
    const auto id = std::exchange(nightLine_, 0);
    if (!finished) // arrêté à la main ou moteur en panne : pas d'acharnement cette nuit
        nightLines_.clear();
    readSheet(21, [id](t64::Database &db) { return db.repertoireExam(id)["counts"].toMap(); }, [this](const QVariantMap &counts) {
        settings_.setValue("nightDoubts", settings_.value("nightDoubts").toInt() + counts["refuted"].toInt() + counts["changed"].toInt());
        emit preferencesChanged();
        if (nightLines_.isEmpty())
            settings_.setValue("nightRepertoiresDate", nightDate_);
        else
            watchNight();
    });
}

// Le moteur vient de donner son nom : s'il a changé de version, les avis gardés ont vieilli.
void Controller::noticeEngine() {
    const auto name = engine_.name();
    if (name.isEmpty() || name == settings_.value("verdictEngine").toString())
        return;
    try {
        const int outdated = db_->outdatedVerdicts(name);
        settings_.setValue("verdictEngine", name);
        if (!outdated)
            return;
        repertoireExam_["outdated"] = outdated;
        emit repertoireExamChanged();
        emit message(counted(tr("%1 est nouveau : %2 coup(s) de vos répertoires sont à rejuger (Mes répertoires → Examiner).").arg(name).arg(outdated)));
    } catch (const std::exception &e) {
        qWarning("noticeEngine : %s", e.what());
    }
}

QVariantList Controller::likelyPositions(qint64 repertoire, bool anyone) const {
    try {
        QVariantList out;
        for (const auto &value : db_->likelyPositions(repertoire, anyone ? QStringList() : opponent_.value("names").toStringList())) {
            auto row = value.toMap();
            const auto sans = row["sans"].toStringList();
            row["line"] = t64::numberedLine(row["root"].toString(), sans, frenchNotation(), int(sans.size()));
            QStringList named;
            const auto board = t64::checkedBoard(row["fen"].toString().toStdString());
            for (const auto &uci : row["answers"].toStringList())
                named << t64::displaySan(chess::uci::moveToSan(board, chess::uci::uciToMove(board, uci.toStdString())), frenchNotation());
            row["named"] = named;
            out << row;
        }
        return out;
    } catch (const std::exception &e) {
        qWarning("likelyPositions : %s", e.what());
        return {};
    }
}

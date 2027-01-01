// SPDX-License-Identifier: AGPL-3.0-or-later
#include "accuracy.h"
#include "controller.h"
#include "opening_names.h"
#include "diagram_reader.h"
#include "explanation.h"
#include "gif.h"
#include "video.h"
#include "move_notation.h"
#include "structure.h"
#include "require.h"
#include <QClipboard>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTextDocument>
#include <QUrl>
#include <QtConcurrent>
#include <algorithm>
#include <array>
#include <cmath>
using t64::require;

namespace {
QString qs(const std::string &v) {
    return QString::fromStdString(v);
}
QString clockText(qint64 ms) {
    ms = std::max<qint64>(0, ms);
    return QString("%1:%2").arg(ms / 60000).arg((ms / 1000) % 60, 2, 10, QChar('0'));
}
QString position(const t64::Game &g, int node) {
    QStringList moves;
    for (int n = node; n > 0; n = g.nodes[n].parent)
        moves.prepend(qs(g.nodes[n].uci));
    return "position fen " + qs(g.nodes[0].fen) + (moves.empty() ? "" : " moves " + moves.join(' '));
}
} // namespace
Controller::Snapshot Controller::snapshot() const {
    size_t bytes = sizeof(game_);
    for (const auto &n : game_.nodes)
        bytes += sizeof(n) + n.fen.size() + n.san.size() + n.uci.size() + n.comment.size() +
                 4 * (n.children.size() + n.nags.size());
    return {game_, node_, gameId_, dirty_, bytes};
}
void Controller::restore(const Snapshot &v) {
    game_ = v.game;
    node_ = v.node;
    gameId_ = v.id;
    dirty_ = v.dirty;
    selected_ = -1;
    commentNode_ = -1;
    clockResult_.clear();
    forgetEngineLines();
    emit engineChanged();
    refresh();
    autosave_.start();
}
void Controller::remember() {
    commentNode_ = -1;
    cancelReview();
    if (trainingActive())
        return;
    auto v = snapshot();
    // Bound history memory per study, including large imports.
    if (v.bytes > 16 * 1024 * 1024) {
        undo_.clear();
        redo_.clear();
        return;
    }
    undo_.push_back(std::move(v));
    redo_.clear();
    size_t bytes = 0;
    for (const auto &u : undo_)
        bytes += u.bytes;
    while (undo_.size() > 64 || bytes > 16 * 1024 * 1024) {
        bytes -= undo_.front().bytes;
        undo_.pop_front();
    }
}
void Controller::undo() {
    if (trainingActive() || undo_.empty() || clockRunning_)
        return;
    stopPlaying();
    cancelReview();
    clearReview();
    auto id = gameId_;
    redo_.push_back(snapshot());
    auto v = std::move(undo_.back());
    undo_.pop_back();
    v.id = id;
    v.dirty = true;
    restore(v);
}
void Controller::redo() {
    if (trainingActive() || redo_.empty() || clockRunning_)
        return;
    stopPlaying();
    cancelReview();
    clearReview();
    auto id = gameId_;
    undo_.push_back(snapshot());
    auto v = std::move(redo_.back());
    redo_.pop_back();
    v.id = id;
    v.dirty = true;
    restore(v);
}
void Controller::storeTab(bool history) {
    if (studies_.empty())
        studies_.emplace_back();
    auto &v = studies_[activeTab_];
    v.position = snapshot();
    v.review = review_;
    if (history) {
        v.undo = undo_;
        v.redo = redo_;
    }
}
QVariantList Controller::tabs() const {
    QVariantList list;
    for (int i = 0; i < int(studies_.size()); ++i) {
        const auto &g = i == activeTab_ ? game_ : studies_[i].position.game;
        auto tag = [&](const char *key) {
            auto it = g.tags.find(key);
            return playerLabel(it == g.tags.end() ? std::string() : it->second, key == std::string("White"));
        };
        // La position de chaque onglet : le second échiquier montre ainsi une autre étude
        // ouverte à côté de celle qu'on travaille.
        // Pas pour l'onglet actif : sa position change à chaque coup, et la liste des
        // onglets, refaite à chaque fois, recréait leurs boutons (l'échiquier actif a
        // déjà la sienne).
        QVariantMap tab{{"title", tag("White") + " — " + tag("Black")},
                        {"active", i == activeTab_},
                        {"dirty", i == activeTab_ ? dirty_ : studies_[i].position.dirty}};
        if (i != activeTab_) {
            const int node = studies_[i].position.node;
            const auto &current = g.nodes[size_t(std::clamp(node, 0, int(g.nodes.size()) - 1))];
            tab["fen"] = qs(current.fen);
            tab["lastUci"] = qs(current.uci);
            tab["move"] = current.san.empty() ? QString() : qs(current.san);
        }
        list << tab;
    }
    return list;
}
void Controller::switchTab(int index) {
    if (index < 0 || index >= int(studies_.size()) || index == activeTab_)
        return;
    try {
        if (trainingActive())
            finishTraining();
        cancelReview();
        stopPlaying();
        storeTab();
        activeTab_ = index;
        undo_ = studies_[index].undo;
        redo_ = studies_[index].redo;
        review_ = studies_[index].review;
        restore(studies_[index].position);
        writeSession();
        emit reviewChanged();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::closeTab(int index) {
    if (index < 0 || index >= int(studies_.size()))
        return;
    try {
        require(!busy_, "Attendez la fin du traitement avant de fermer une étude.");
        if (studies_[size_t(index)].shared)
            stopTogether();
        if (trainingActive())
            finishTraining();
        storeTab();
        auto &v = studies_[index].position;
        if (v.dirty) {
            v.id = db_->save(v.game, v.id);
            v.dirty = false;
        }
        if (studies_.size() == 1) {
            cancelReview();
            stopPlaying();
            game_ = t64::Game();
            node_ = 0;
            gameId_ = 0;
            dirty_ = false;
            undo_.clear();
            redo_.clear();
            review_.clear();
            reviewQuality_.clear();
            storeTab();
            refresh();
            writeSession();
            refreshLibrary();
            emit reviewChanged();
            return;
        }
        cancelReview();
        stopPlaying();
        studies_.erase(studies_.begin() + index);
        if (index < activeTab_)
            --activeTab_;
        else if (index == activeTab_)
            activeTab_ = std::min(index, int(studies_.size()) - 1);
        undo_ = studies_[activeTab_].undo;
        redo_ = studies_[activeTab_].redo;
        review_ = studies_[activeTab_].review;
        restore(studies_[activeTab_].position);
        writeSession();
        refreshLibrary();
        emit reviewChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::duplicateStudy() {
    try {
        auto copy = game_;
        copy.tags["Event"] += " — copie";
        replaceGame(std::move(copy));
        dirty_ = true;
        refresh();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::initFeatures() {
    taskPoll_.setInterval(250);
    connect(&taskPoll_, &QTimer::timeout, this, &Controller::busyChanged);
    studies_.push_back({snapshot(), {}, {}, {}});
    QFile f(sessionPath_);
    if (f.open(QIODevice::ReadOnly) && f.size() <= 64 * 1024 * 1024) {
        try {
            QJsonParseError error;
            const auto document = QJsonDocument::fromJson(f.readAll(), &error);
            // The constructor already preserved malformed JSON; do not create a second recovery copy.
            const auto json = error.error == QJsonParseError::NoError && document.isObject()
                                  ? document.object()
                                  : QJsonObject();
            auto tabs = json["tabs"].toArray();
            if (json.contains("tabs")) {
                require(json["tabs"].isArray() && !tabs.empty() && tabs.size() <= 16,
                     "Liste des onglets de session invalide.");
                std::vector<Study> recovered;
                for (auto v : tabs) {
                    auto tab = v.toObject();
                    auto games = t64::parsePgn(tab["pgn"].toString().toStdString());
                    require(games.size() == 1, "Onglet de session invalide.");
                    int node = 0;
                    require(tab["path"].isArray(), "Chemin de session invalide.");
                    for (auto m : tab["path"].toArray()) {
                        const auto &children = games[0].nodes[node].children;
                        const auto found = std::find_if(children.begin(), children.end(), [&](int child) {
                            return m.isString() && games[0].nodes[child].uci == m.toString().toStdString();
                        });
                        require(found != children.end(), "Position absente de l’étude enregistrée.");
                        node = *found;
                    }
                    qint64 id =
                        json["library"].toString() == db_->path() ? tab["id"].toVariant().toLongLong() : 0;
                    recovered.push_back(
                        {{std::move(games[0]), node, id, tab["dirty"].toBool(), 0}, {}, {}, {}});
                }
                studies_ = std::move(recovered);
                activeTab_ = std::clamp(json["activeTab"].toInt(), 0, int(studies_.size()) - 1);
                const auto &v = studies_[activeTab_].position;
                game_ = v.game;
                node_ = v.node;
                gameId_ = v.id;
                dirty_ = v.dirty;
            }
        } catch (const std::exception &) {
            // Preserve the full original before falling back to the legacy active study.
            f.close();
            const auto preserved =
                sessionPath_ + ".unreadable-tabs-" + QString::number(QDateTime::currentMSecsSinceEpoch());
            require(QFile::copy(sessionPath_, preserved),
                 "Impossible de préserver les onglets de session illisibles.");
            QTimer::singleShot(0, this, [this, preserved] {
                emit message(tr("Certains onglets n’ont pas été restaurés. Session originale conservée : ") +
                                 preserved,
                             true);
            });
        }
    }
    connect(&reviewer_, &t64::Uci::completed, this, &Controller::finishReviewPosition);
    connect(&gauge_, &t64::Uci::completed, this, [this](const QString &, const QVariantList &lines) {
        if (speedLeft_.isEmpty())
            return;
        auto rows = speed_["rows"].toList();
        rows << QVariantMap{{"threads", speedLeft_.takeFirst()},
                            {"nps", lines.isEmpty() ? QVariant(0) : lines.first().toMap()["nps"]}};
        speed_["rows"] = rows;
        emit engineSpeedChanged();
        QTimer::singleShot(0, this, [this] {
            if (speed_["running"].toBool())
                nextMeasure();
        });
    });
    connect(&gauge_, &t64::Uci::failed, this, [this](const QString &error) {
        if (!speed_["running"].toBool())
            return;
        speedLeft_.clear();
        speed_["running"] = false;
        speed_["error"] = uiText(error);
        emit engineSpeedChanged();
    });
    connect(&reviewer_, &t64::Uci::failed, this, [this](const QString &error) {
        if (reviewing_) {
            reviewing_ = false;
            reviewError_ = error;
            settleOpinion(false);
            emit reviewChanged();
            emit message(error, true);
        }
    });
    connect(&engine_, &t64::Uci::failed, this, [this](const QString &error) {
        playing_ = false;
        analysis_ = false;
        clockRunning_ = false;
        localGame_ = false;
        clock_.stop();
        refresh();
        emit message(error, true);
    });
    clock_.setInterval(100);
    connect(&clock_, &QTimer::timeout, this, &Controller::tickClock);
}
QString Controller::readDiagramImage(const QString &url) {
    const auto path = checkedPath(url);
    if (path.isEmpty())
        return {};
    QString why;
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto fen = t64::readDiagram(reader.read(), &why);
    if (fen.isEmpty())
        emit message(why, true);
    return fen;
}
QString Controller::pasteDiagramImage() {
    const auto image = QGuiApplication::clipboard()->image();
    if (image.isNull()) {
        emit message(tr("Le presse-papiers ne contient pas d’image."), true);
        return {};
    }
    QString why;
    const auto fen = t64::readDiagram(image, &why);
    if (fen.isEmpty())
        emit message(why, true);
    return fen;
}
void Controller::setPosition(const QString &fen, bool frc) {
    try {
        replaceGame(t64::Game(fen.trimmed().toStdString(), frc));
        dirty_ = true;
        writeSession();
        refresh();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::newChess960(int number) {
    setPosition(qs(t64::chess960Fen(std::clamp(number, 0, 959))), true);
}
QVariantList Controller::annotations() const {
    return annotationsAt(node_);
}
QVariantList Controller::annotationsAt(int node) const {
    QVariantList out;
    QString comment = qs(game_.nodes[size_t(node)].comment);
    auto matches = QRegularExpression("\\[%c(al|sl)\\s+([^\\]]+)\\]").globalMatch(comment);
    while (matches.hasNext()) {
        auto match = matches.next();
        bool arrow = match.captured(1) == "al";
        for (const auto &token : match.captured(2).split(',')) {
            QString x = token.trimmed();
            if (!QRegularExpression(arrow ? "^[GRBY][a-h][1-8][a-h][1-8]$" : "^[GRBY][a-h][1-8]$")
                     .match(x)
                     .hasMatch())
                continue;
            out << QVariantMap{
                {"from", x.mid(1, 2)}, {"to", arrow ? x.mid(3, 2) : x.mid(1, 2)}, {"color", x.left(1)}};
        }
    }
    return out;
}
// Le texte posé sur une case : « [%txt e4:avant-poste] » dans le commentaire du coup, une
// directive par case, que les autres logiciels ignorent.
QVariantList Controller::squareTexts() const {
    static const QRegularExpression directive("\\[%txt\\s+([a-h][1-8]):([^\\]]*)\\]");
    QVariantList out;
    for (auto it = directive.globalMatch(qs(game_.nodes[size_t(node_)].comment)); it.hasNext();) {
        const auto match = it.next();
        out << QVariantMap{{"square", match.captured(1)}, {"text", match.captured(2)}};
    }
    return out;
}
void Controller::setSquareText(const QString &square, const QString &text) {
    if (trainingActive() || !QRegularExpression("^[a-h][1-8]$").match(square).hasMatch())
        return;
    auto comment = qs(game_.nodes[size_t(node_)].comment);
    comment.remove(QRegularExpression("\\s*\\[%txt\\s+" + square + ":[^\\]]*\\]"));
    // Les accolades et crochets fermeraient le commentaire ou la directive.
    auto kept = text.simplified().left(24);
    kept.replace('[', '(').replace(']', ')').replace('{', '(').replace('}', ')');
    if (!kept.isEmpty())
        comment += QString(" [%txt %1:%2]").arg(square, kept);
    const auto written = comment.trimmed().toStdString();
    if (written == game_.nodes[size_t(node_)].comment)
        return;
    remember();
    game_.nodes[size_t(node_)].comment = written;
    refresh(true);
}
void Controller::toggleAnnotation(const QString &from, const QString &to, const QString &color) {
    if (trainingActive() || !QRegularExpression("^[a-h][1-8]$").match(from).hasMatch() ||
        !QRegularExpression("^[a-h][1-8]$").match(to).hasMatch() ||
        !QStringList{"G", "R", "B", "Y"}.contains(color))
        return;
    auto list = annotations();
    bool removed = false;
    for (int i = 0; i < list.size(); ++i) {
        auto a = list[i].toMap();
        if (a["from"] == from && a["to"] == to) {
            list.removeAt(i);
            if (a["color"] == color)
                removed = true;
            break;
        }
    }
    if (!removed)
        list << QVariantMap{{"from", from}, {"to", to}, {"color", color}};
    remember();
    QString comment = qs(game_.nodes[node_].comment);
    comment.remove(QRegularExpression("\\[%c(?:al|sl)\\s+[^\\]]+\\]"));
    comment = comment.trimmed();
    QStringList arrows, circles;
    for (const auto &v : list) {
        auto a = v.toMap();
        if (a["from"] == a["to"])
            circles << a["color"].toString() + a["from"].toString();
        else
            arrows << a["color"].toString() + a["from"].toString() + a["to"].toString();
    }
    if (!arrows.empty())
        comment += " [%cal " + arrows.join(',') + "]";
    if (!circles.empty())
        comment += " [%csl " + circles.join(',') + "]";
    game_.nodes[node_].comment = comment.trimmed().toStdString();
    refresh(true);
}
void Controller::clearAnnotations() {
    if (trainingActive())
        return;
    remember();
    QString text = qs(game_.nodes[node_].comment);
    text.remove(QRegularExpression("\\[%(?:cal|csl|txt)\\s+[^\\]]+\\]"));
    game_.nodes[node_].comment = text.trimmed().toStdString();
    refresh(true);
}
void Controller::mergeGame(qint64 id) {
    try {
        require(!trainingActive(), "Terminez l’entraînement.");
        auto copy = game_;
        copy.merge(db_->load(id));
        remember();
        game_ = std::move(copy);
        review_.clear();
        reviewQuality_.clear();
        refresh(true);
        emit reviewChanged();
        emit message(tr("Variantes et commentaires fusionnés dans l’étude courante."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::inspectPlayer(const QString &name) {
    try {
        playerProfile_ = db_->player(name);
        playerProfile_["repertoire"] = db_->playerRepertoire(name);
        // Domaines de jeu, quand ses parties sont passées au moteur.
        playerProfile_["skills"] = db_->skillProfile({name});
        playerProfile_["review"] = db_->reviewSummary({name});
        emit libraryChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::rebuildIndexes() {
    if (busy_)
        return;
    const auto path = db_->path();
    busy_ = true;
    cancelTask_->store(false);
    taskProgress_->store(0);
    taskPoll_.start();
    emit busyChanged();
    const auto canceled = cancelTask_;
    const auto progress = taskProgress_;
    importer_.setFuture(QtConcurrent::run([path, canceled, progress] {
        ImportResult r;
        r.operation = "reindex";
        try {
            t64::Database db(path);
            r.count = db.rebuildIndexes([&](int n) {
                progress->store(n);
                return !canceled->load();
            });
        } catch (const std::exception &e) {
            r.error = QString::fromUtf8(e.what());
        }
        return r;
    }));
}
// Les deux traitements longs de la bibliothèque passent par le même fil que l'import.
void Controller::runLibraryTask(const QString &operation,
                                std::function<void(t64::Database &, ImportResult &)> work) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        busy_ = true;
        libraryTask_ = operation;
        cancelTask_->store(false);
        taskProgress_->store(0);
        taskPoll_.start();
        emit busyChanged();
        importer_.setFuture(QtConcurrent::run([path = db_->path(), operation, work = std::move(work)] {
            ImportResult r;
            r.operation = operation;
            try {
                t64::Database db(path);
                work(db, r);
            } catch (const std::exception &e) {
                r.error = QString::fromUtf8(e.what());
            }
            return r;
        }));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::mergeBases(const QString &title, const QVariantList &sources, bool unique) {
    QList<qint64> ids;
    for (const auto &value : sources)
        ids << value.toLongLong();
    runLibraryTask("combine", [title, ids, unique, canceled = cancelTask_](t64::Database &db, ImportResult &r) {
        r.job = db.mergeSources(title, ids, unique, [&] { return !canceled->load(); });
        r.job["title"] = title.trimmed();
    });
}
void Controller::mergeDuplicates() {
    try {
        checkpoint();
    } catch (const std::exception &e) {
        return fail(e);
    }
    runLibraryTask("merge", [canceled = cancelTask_, progress = taskProgress_](t64::Database &db, ImportResult &r) {
        const auto merged = db.mergeDuplicates([&](int n) {
            progress->store(n);
            return !canceled->load();
        });
        r.count = merged["removed"].toInt();
        r.duplicates = merged["groups"].toInt();
    });
}
// L'original n'est jamais modifié : il part dans les sauvegardes, la copie réparée prend
// sa place une fois relue (même échange que la restauration d'une sauvegarde).
void Controller::repairDatabase() {
    try {
        // Une lecture de répertoire en cours est annulée par l'échange final (adoptLibrary).
        require(!busy_ && !trainingActive() && !backupWorker_.isRunning() &&
                 !analysisQueue_.state()["running"].toBool(),
             "Attendez la fin des traitements en cours avant de réparer.");
        checkpoint();
        writeSession();
        const auto path = db_->path();
        const QString safety = dataPath_ + "/backups/before-repair-" +
                               QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmsszzz");
        require(QDir().mkpath(safety), "Dossier de sauvegarde inaccessible.");
        const auto staged = path + ".repair.tmp";
        for (const char *suffix : {"", "-wal", "-shm"})
            QFile::remove(staged + suffix);
        busy_ = true;
        cancelTask_->store(false);
        taskProgress_->store(0);
        taskPoll_.start();
        emit busyChanged();
        importer_.setFuture(
            QtConcurrent::run([path, staged, safety, canceled = cancelTask_, progress = taskProgress_] {
                ImportResult r;
                r.operation = "repair";
                r.detail = staged;
                try {
                    for (const char *suffix : {"", "-wal"})
                        if (QFileInfo::exists(path + suffix))
                            t64::copyFile(path + suffix, safety + "/library.sqlite" + suffix, canceled.get());
                    const auto done = t64::Database::salvage(path, staged, [&](int n) {
                        progress->store(n);
                        return !canceled->load();
                    });
                    r.count = done["games"].toInt();
                    r.duplicates = done["lost"].toInt();
                    if (done["integrity"] != "ok")
                        r.error = QObject::tr("La copie réparée reste endommagée : rien n’a été changé.");
                } catch (const std::exception &e) {
                    r.error = QString::fromUtf8(e.what());
                }
                return r;
            }));
    } catch (const std::exception &e) {
        fail(e);
    }
}
bool Controller::replaceLibrary(const QString &staged) {
    const auto target = db_->path(), aside = target + ".avant.tmp";
    static const char *const parts[] = {"", "-wal", "-shm"};
    const auto move = [](const QString &from, const QString &to) {
        for (const char *suffix : parts) {
            QFile::remove(to + suffix);
            if (QFileInfo::exists(from + suffix) && !QFile::rename(from + suffix, to + suffix))
                return false;
        }
        return true;
    };
    // Plus aucune lecture en cours : Windows refuse de déplacer un fichier ouvert.
    for (const auto &stop : {cancelSearch_, cancelPreparation_, cancelPositionGames_, cancelReport_, cancelRepertoireRead_})
        if (stop)
            stop->store(true);
    backupStop_->store(true);
    searchWorker_.waitForFinished();
    preparationWorker_.waitForFinished();
    positionGamesWorker_.waitForFinished();
    reportWorker_.waitForFinished();
    repertoireReader_.waitForFinished();
    basePlayers_.waitForFinished();
    endgameWorker_.waitForFinished();
    statisticsWorker_.waitForFinished();
    classifier_.waitForFinished();
    terrainStop_->store(true);
    statsWorker_.waitForFinished();
    styleWorker_.waitForFinished();
    mistakeWorker_.waitForFinished();
    backupWorker_.waitForFinished();
    backupStop_->store(false);
    analysisQueue_.shutdown();
    db_.reset();
    bool replaced = move(target, aside) && move(staged, target);
    if (replaced)
        adoptLibrary(target);
    // L'ancienne ne s'efface qu'une fois la nouvelle ouverte.
    if (!db_) {
        replaced = false;
        if (QFileInfo::exists(aside))
            move(aside, target);
        adoptLibrary(target);
    }
    for (const char *suffix : parts)
        QFile::remove((replaced ? aside : staged) + suffix);
    if (!replaced)
        emit message(tr("Remplacement impossible : la bibliothèque d’avant est conservée."), true);
    return replaced;
}
void Controller::compareLibrary(const QString &url) {
    try {
        runLibraryTask("library", [path = localPath(url)](t64::Database &db, ImportResult &r) {
            const auto diff = db.compareWith(path);
            QStringList names;
            for (const auto &row : diff["players"].toList())
                names << QString("%1 (%2)").arg(row.toMap()["name"].toString()).arg(row.toMap()["games"].toInt());
            r.detail =
                counted(tr("%1 : %2 partie(s), dont %3 déjà dans votre bibliothèque. %4 partie(s) seulement ici, "
                   "%5 que là-bas.")
                    .arg(QFileInfo(path).fileName())
                    .arg(diff["theirs"].toLongLong())
                    .arg(diff["common"].toLongLong())
                    .arg(diff["onlyMine"].toLongLong())
                    .arg(diff["onlyTheirs"].toLongLong())) +
                (names.isEmpty()
                     ? QString()
                     : "\n" + tr("Les plus présents parmi celles qui manquent ici : %1.").arg(names.join(", ")));
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::findDuplicates() {
    runLibraryTask("library", [](t64::Database &db, ImportResult &r) {
        QStringList text;
        for (const auto &d : db.duplicates()) {
            const auto v = d.toMap();
            text << v["white"].toString() + " — " + v["black"].toString() + " : identifiants " +
                        v["ids"].toString();
        }
        r.detail = text.empty() ? tr("Aucun doublon de ligne principale.") : text.join('\n');
    });
}
void Controller::nextDueCard() {
    for (const auto &v : cards_) {
        auto card = v.toMap();
        if (card["due"].toString() <= QDate::currentDate().toString(Qt::ISODate)) {
            startCard(card["id"].toLongLong());
            return;
        }
    }
    emit message(tr("Toutes les cartes dues ont été révisées."));
}
void Controller::saveEngineProfile(const QString &name) {
    if (name.trimmed().isEmpty())
        return;
    auto list = settings_.value("engineProfiles").toList();
    QVariantMap p{{"name", name.trimmed().left(80)}};
    for (const auto &k : QStringList{"enginePath", "threads", "hash", "multiPV", "skill", "playElo",
                                     "moveTime", "analysisDepth", "syzygyPath", "uciOptions"})
        p[k] = preferences()[k];
    for (int i = 0; i < list.size(); ++i)
        if (list[i].toMap()["name"] == p["name"]) {
            list.removeAt(i);
            break;
        }
    if (list.size() >= 100) {
        emit message(tr("100 profils maximum."), true);
        return;
    }
    list << p;
    settings_.setValue("engineProfiles", list);
    emit preferencesChanged();
}
void Controller::compareEngines(const QVariantList &indices) {
    try {
        require(!trainingActive() && !busy_, "Terminez l’entraînement ou le traitement en cours.");
        const auto available = settings_.value("engineProfiles").toList();
        QVariantList profiles;
        QSet<int> seen;
        for (const auto &value : indices) {
            const int index = value.toInt();
            require(index >= 0 && index < available.size(), "Profil moteur introuvable.");
            if (!seen.contains(index)) {
                profiles << available[index];
                seen.insert(index);
            }
        }
        cancelReview();
        stopPlaying();
        comparison_.start(profiles, qs(game_.nodes[node_].fen), positionCommand(), game_.chess960);
    } catch (const std::exception &e) {
        fail(e);
    }
}
QStringList Controller::bookOpenings(int count, int plies) {
    // Weighted random walks through the book give varied, still theoretical, openings.
    QStringList lines;
    auto *random = QRandomGenerator::global();
    for (int attempt = 0; attempt < count * 4 && lines.size() < count; ++attempt) {
        chess::Board board;
        QStringList line;
        for (int ply = 0; ply < plies; ++ply) {
            const auto moves = book_.moves(board);
            int total = 0;
            for (const auto &entry : moves)
                total += entry.weight;
            if (total == 0)
                break;
            int pick = random->bounded(total);
            for (const auto &entry : moves)
                if ((pick -= entry.weight) < 0) {
                    line << qs(chess::uci::moveToUci(entry.move));
                    board.makeMove(entry.move);
                    break;
                }
        }
        if (line.size() >= 2 && !lines.contains(line.join(' ')))
            lines << line.join(' ');
    }
    return lines;
}
void Controller::startTournament(const QVariantList &indices, int gamesPerPairing, int moveTime, int maxPlies,
                                 bool bookOpenings, int sprtElo) {
    try {
        require(!trainingActive() && !busy(), "Terminez l’entraînement ou le traitement en cours.");
        require(!tournament_.running(), "Un tournoi est déjà en cours.");
        const auto available = settings_.value("engineProfiles").toList();
        QVariantList profiles;
        QSet<int> seen;
        for (const auto &value : indices) {
            const int index = value.toInt();
            require(index >= 0 && index < available.size(), "Profil moteur introuvable.");
            if (!seen.contains(index)) {
                profiles << available[index];
                seen.insert(index);
            }
        }
        t64::Tournament::Settings options{gamesPerPairing, moveTime, maxPlies, {}, sprtElo};
        require(!sprtElo || profiles.size() == 2, "Le test SPRT compare exactement deux moteurs.");
        if (bookOpenings) {
            require(book_.isOpen(), "Indiquez d’abord un livre d’ouvertures dans Paramètres.");
            const int pairs = int(profiles.size() * (profiles.size() - 1) / 2);
            options.openings = this->bookOpenings(sprtElo ? 200 : std::max(1, pairs * std::max(1, gamesPerPairing / 2)), 8);
            require(!options.openings.isEmpty(), "Le livre ne contient pas la position initiale.");
        }
        comparison_.stop();
        stopPlaying();
        const auto stamp = QDateTime::currentDateTime();
        QDir().mkpath(dataPath_ + "/tournaments");
        tournamentFile_ = dataPath_ + "/tournaments/tournoi-" + stamp.toString("yyyyMMdd-HHmmss") + ".pgn";
        tournamentTitle_ = "Tournoi de moteurs — " + stamp.toString("dd/MM/yyyy HH:mm");
        QFile::remove(tournamentFile_);
        tournament_.start(profiles, options);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::addComparisonLine(int engine, int variation) {
    try {
        require(!trainingActive(), "Terminez l’entraînement.");
        const auto rows = comparison_.rows();
        require(engine >= 0 && engine < rows.size(), "Moteur indisponible.");
        const auto lines = rows[engine].toMap()["lines"].toList();
        require(variation >= 0 && variation < lines.size(), "Variante indisponible.");
        const auto line = lines[variation].toMap();
        require(line["fen"].toString() == qs(game_.nodes[node_].fen), "L’analyse concerne une autre position.");
        auto candidate = game_;
        int n = node_;
        for (const auto &move : line["uci"].toString().split(' ', Qt::SkipEmptyParts))
            n = candidate.play(n, move.toStdString());
        remember();
        game_ = std::move(candidate);
        refresh(true);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::loadEngineProfile(int index) {
    auto list = settings_.value("engineProfiles").toList();
    if (index < 0 || index >= list.size())
        return;
    auto p = list[index].toMap();
    for (auto it = p.begin(); it != p.end(); ++it)
        if (it.key() != "name" && it.key() != "uciOptions")
            setPreference(it.key(), it.value());
    settings_.setValue("uciOptions", p.value("uciOptions", QVariantMap()));
    emit preferencesChanged();
    startEngine();
}
void Controller::removeEngineProfile(int index) {
    auto list = settings_.value("engineProfiles").toList();
    if (index < 0 || index >= list.size())
        return;
    list.removeAt(index);
    settings_.setValue("engineProfiles", list);
    emit preferencesChanged();
}
QVariantMap Controller::reviewState() const {
    const int n = int(reviewNodes_.size());
    // La profondeur réellement atteinte, en moyenne : c'est elle qui dit ce que vaut le
    // bilan, bien plus que la consigne.
    int searched = 0, depths = 0;
    for (const auto &value : reviewScores_)
        if (const int depth = value.toMap()["depth"].toInt(); depth > 0) {
            depths += depth;
            ++searched;
        }
    const QVariant reachedDepth = searched ? QVariant(qRound(10.0 * depths / searched) / 10.) : QVariant();
    return {{"running", reviewing_},
            {"done", reviewDone_},
            {"total", reviewTwoPasses_ && n > 1 ? 2 * n : n},
            {"pass", reviewPass_ + 1},
            {"passes", reviewTwoPasses_ ? 2 : 1},
            {"error", reviewError_},
            {"milliseconds", reviewMilliseconds_},
            {"depth", reviewDepth_},
            {"reachedDepth", reachedDepth}};
}
void Controller::analyseGame(int milliseconds, bool twoPasses, int depth) {
    if (trainingActive())
        return;
    cancelReview();
    stopPlaying();
    review_.clear();
    reviewQuality_.clear();
    reviewError_.clear();
    if (opinionKey_.isEmpty()) {
        firstOpinion_.reset();
        opinion_.clear();
        reviewGame_ = game_;
    }
    ++reviewEpoch_;
    reviewNodes_ = reviewGame_.mainline();
    reviewScores_ = QVariantList(int(reviewNodes_.size()));
    reviewIndex_ = 0;
    reviewPass_ = 0;
    reviewDone_ = 0;
    reviewTwoPasses_ = twoPasses;
    reviewMilliseconds_ = std::clamp(milliseconds, 100, 60000);
    reviewDepth_ = std::clamp(depth, 0, 60);
    reviewing_ = true;
    const auto setup = engineSetup(opinionKey_.isEmpty() ? settings_.value("reviewEngine").toString() : opinionKey_);
    const auto path = setup["enginePath"].toString();
    // Lc0 et Maia comptent leur profondeur autrement : ils n'atteignent jamais 22, et chaque
    // position irait au bout du plafond. Celui des bilans en file leur suffit.
    if (reviewDepth_ > 0 && QFileInfo(path).fileName().contains("lc0", Qt::CaseInsensitive))
        reviewMilliseconds_ = std::min(reviewMilliseconds_, reviewTimeCeiling(reviewDepth_));
    auto options = setup["uciOptions"].toMap();
    options["UCI_LimitStrength"] = false;
    reviewer_.start(path, setup["threads"].toInt(), setup["hash"].toInt(), 1, 20, setup["syzygyPath"].toString(), options);
    if (reviewing_)
        requestReviewPosition();
    emit reviewChanged();
}
void Controller::cancelReview() {
    if (!reviewing_)
        return;
    reviewing_ = false;
    ++reviewEpoch_;
    reviewer_.stop();
    reviewError_ = firstOpinion_ ? "Second avis interrompu." : "Analyse interrompue ; résultats partiels conservés.";
    settleOpinion(false);
    emit reviewChanged();
}
t64::Effort Controller::reviewEffort(int index) const {
    const auto score = [&](int at) -> std::optional<double> {
        const auto row = reviewScores_.value(at).toMap();
        if (row.isEmpty())
            return {};
        return row["scoreType"] == "cp" ? row["cp"].toDouble() : row["score"].toDouble() * 100;
    };
    return t64::searchEffort(score(index - 1), score(index), score(index + 1));
}
void Controller::requestReviewPosition() {
    if (!reviewing_)
        return;
    const int n = int(reviewNodes_.size());
    if (reviewPass_ == 0 && reviewIndex_ >= n && reviewTwoPasses_ && n > 1) {
        // Second pass, from the end: positions near the end are now in the engine's hash,
        // so every earlier position is searched with what was learnt about its future.
        reviewPass_ = 1;
        reviewIndex_ = n - 1;
        emit reviewChanged();
    }
    if ((reviewPass_ == 0 && reviewIndex_ >= n) || (reviewPass_ == 1 && reviewIndex_ < 0)) {
        reviewing_ = false;
        reviewer_.shutdown();
        settleOpinion(true);
        emit reviewChanged();
        emit message(reviewTwoPasses_ ? tr("Bilan terminé (début → fin, puis fin → début).")
                                      : tr("Analyse de la ligne principale terminée."));
        return;
    }
    const int node = reviewNodes_[reviewIndex_];
    auto board = reviewGame_.boardAt(node);
    auto end = t64::gameResult(board);
    if (end.first == chess::GameResultReason::CHECKMATE || end.first == chess::GameResultReason::STALEMATE ||
        end.first == chess::GameResultReason::INSUFFICIENT_MATERIAL) {
        double score = end.first == chess::GameResultReason::CHECKMATE
                           ? (board.sideToMove() == chess::Color::WHITE ? -100. : 100.)
                           : 0.;
        const auto fen = qs(reviewGame_.nodes[node].fen);
        const int epoch = reviewEpoch_;
        QTimer::singleShot(0, this, [this, fen, epoch, score] {
            if (epoch != reviewEpoch_)
                return;
            finishReviewPosition(fen, {QVariantMap{{"score", score},
                                                   {"scoreType", score == 0 ? "cp" : "mate"},
                                                   {"cp", score == 0 ? QVariant(0) : QVariant()},
                                                   {"mate", score == 0 ? QVariant() : QVariant(0)},
                                                   {"eval", score == 0  ? "0.00"
                                                            : score > 0 ? "+M0"
                                                                        : "−M0"},
                                                   {"depth", 0},
                                                   {"uci", ""},
                                                   {"bound", false}}});
        });
        return;
    }
    // The first of two passes is a quick sketch (a third of the budget); the second is the full search,
    // qui passe plus de temps là où l'esquisse a vu l'évaluation bouger, et moins là où rien ne change.
    const auto effort = reviewPass_ == 1 && settings_.value("smartReview", true).toBool() ? reviewEffort(reviewIndex_)
                                                                                          : t64::Effort::Normal;
    const int budget = reviewTwoPasses_ && reviewPass_ == 0 ? std::max(100, reviewMilliseconds_ / 3)
                       : effort == t64::Effort::Critical    ? std::min(60000, reviewMilliseconds_ * 2)
                       : effort == t64::Effort::Quiet && !reviewDepth_ ? std::max(100, reviewMilliseconds_ / 2)
                                                            : reviewMilliseconds_;
    if (reviewDepth_ > 0) {
        // Une profondeur visée, comme l'analyse de Lichess : le premier passage esquisse
        // six demi-coups moins loin, le second va au bout, la table de hachage aidant, et
        // deux demi-coups plus loin dans les moments critiques. Jamais moins que demandé.
        const int target =
            reviewTwoPasses_ && reviewPass_ == 0 ? std::max(8, reviewDepth_ - 6)
                                                 : reviewDepth_ + (effort == t64::Effort::Critical ? 2 : 0);
        reviewer_.analyseToDepth(qs(reviewGame_.nodes[node].fen), position(reviewGame_, node), target, budget,
                                 reviewGame_.chess960);
    } else
        reviewer_.analyse(qs(reviewGame_.nodes[node].fen), position(reviewGame_, node), true, budget, 24,
                          reviewGame_.chess960);
}
void Controller::rebuildReview() {
    // One row per move whose position before and after are both evaluated.
    review_.clear();
    reviewQuality_.clear();
    // Évaluations de la ligne principale, remises dans la forme que le module de calcul
    // attend. Les séquences de mat n'y entrent pas : une évaluation en nombre de coups
    // avant mat ne se convertit pas en chances de gain.
    std::vector<t64::NodeScore> scores(reviewScores_.size());
    for (int i = 0; i < reviewScores_.size(); ++i) {
        const auto entry = reviewScores_[i].toMap();
        if (entry.isEmpty() || entry["scoreType"] != "cp")
            continue;
        scores[i] = {true, entry["cp"].toDouble()};
    }
    // La perte du coup d'avant, celui de l'adversaire : une faute qui ne la punit pas
    // est une occasion manquée, comme dans le bilan de Lichess.
    double opponentLoss = 0;
    for (int i = 1; i < int(reviewNodes_.size()); ++i) {
        const auto previous = reviewScores_[i - 1].toMap(), score = reviewScores_[i].toMap();
        if (previous.isEmpty() || score.isEmpty()) {
            opponentLoss = 0;
            continue;
        }
        const int node = reviewNodes_[i], parent = reviewNodes_[i - 1];
        const bool white = reviewGame_.boardAt(parent).sideToMove() == chess::Color::WHITE;
        const bool lossKnown = previous["scoreType"] == "cp" && score["scoreType"] == "cp";
        const double loss =
            lossKnown ? std::max(0., (previous["cp"].toDouble() - score["cp"].toDouble()) * (white ? 1 : -1))
                      : 0.;
        QString label = !lossKnown    ? "Séquence de mat"
                        : loss >= 250 ? "Gaffe"
                        : loss >= 100 ? "Erreur"
                        : loss >= 50  ? "Imprécision"
                                      : "Correct";
        // Le point coloré de l'analyse, à la manière de ChessBase. Les seuils vivent
        // dans accuracy.cpp, avec la précision : une seule table pour les deux.
        const bool playedBest = !previous["uci"].toString().isEmpty() &&
                                previous["uci"].toString() == qs(reviewGame_.nodes[node].uci);
        const char *quality = t64::moveQuality(loss, lossKnown, playedBest);
        // Un sacrifice : le coup offre au moins deux points, et l'évaluation ne baisse pas.
        int offered = 0;
        if (lossKnown && loss >= 100 && opponentLoss >= 100)
            label = "Occasion manquée";
        opponentLoss = lossKnown ? loss : 0;
        if (lossKnown && loss < 50) {
            const auto before = reviewGame_.boardAt(parent);
            offered =
                t64::offeredMaterial(before, chess::uci::uciToMove(before, reviewGame_.nodes[node].uci));
            if (offered >= 2)
                label = "Sacrifice";
        }
        reviewQuality_[QString::number(node)] = QString::fromLatin1(quality);
        QVariant mark;
        if (lossKnown) {
            // Les évaluations sont comptées du point de vue des Blancs : on les retourne
            // pour celui qui joue, car ce sont ses chances de gain qui le notent.
            const double sign = white ? 1 : -1;
            mark = qRound(10 * t64::moveAccuracy(t64::winPercent(previous["cp"].toDouble() * sign),
                                                 t64::winPercent(score["cp"].toDouble() * sign))) /
                   10.;
        }
        review_ << QVariantMap{{"node", node},
                               {"parent", parent},
                               {"move", qs(reviewGame_.nodes[node].san)},
                               {"white", white},
                               {"score", score["score"]},
                               {"eval", score["eval"]},
                               {"loss", lossKnown ? QVariant(qRound(loss)) : QVariant()},
                               {"lossKnown", lossKnown},
                               {"scoreType", score["scoreType"]},
                               {"label", label},
                               {"sacrifice", offered >= 2 ? offered : 0},
                               {"quality", QString::fromLatin1(quality)},
                               {"accuracy", mark},
                               {"best", previous["uci"]},
                               {"played", qs(reviewGame_.nodes[node].uci)},
                               {"reply", score["uci"]},
                               {"variant960", reviewGame_.chess960},
                               {"beforeEval", previous["eval"]},
                               {"beforeDepth", previous["depth"]},
                               {"engine", reviewer_.name()},
                               {"milliseconds", reviewMilliseconds_},
                               {"pass", score["pass"]},
                               {"fen", qs(reviewGame_.nodes[parent].fen)},
                               {"depth", score["depth"]}};
    }
    const auto summary = t64::summarize(reviewGame_, reviewNodes_, scores);
    const char *keys[] = {"opening", "middlegame", "endgame", "all"};
    reviewAccuracy_.clear();
    for (int side = 0; side < 2; ++side) {
        // -1 se lit « pas mesurable » : une phase que la partie n'a pas atteinte, ou dont
        // aucun coup n'a reçu d'évaluation exacte des deux côtés.
        auto reading = [](double value) {
            return value < 0 ? QVariant() : QVariant(qRound(value * 10) / 10.);
        };
        QVariantMap side_;
        for (int part = 0; part < 3; ++part) {
            side_[keys[part]] = reading(summary.phase[side][part]);
            side_[QString(keys[part]) + "Moves"] = summary.moves[side][part];
        }
        side_["all"] = reading(summary.all[side]);
        side_["allMoves"] = summary.moves[side][3];
        side_["blunders"] = summary.blunders[side];
        side_["mistakes"] = summary.mistakes[side];
        side_["inaccuracies"] = summary.inaccuracies[side];
        reviewAccuracy_[side == 0 ? "white" : "black"] = side_;
    }
    // Le récit de la partie : où elle se décide. La sortie d'ouverture dit qui en sort
    // mieux, les moments clés les coups qui font basculer les chances, chacun avec le
    // coup que le moteur préférait. Le texte est écrit par l'interface, dans sa langue.
    QVariantList moments;
    for (const auto &moment : t64::keyMoments(reviewGame_, reviewNodes_, scores)) {
        const int node = reviewNodes_[size_t(moment.index)], parent = reviewNodes_[size_t(moment.index - 1)];
        const auto board = reviewGame_.boardAt(parent);
        const auto number = QString::number(board.fullMoveNumber()) + (moment.side == 0 ? ". " : "... ");
        QString best;
        const auto bestUci = reviewScores_[moment.index - 1].toMap()["uci"].toString();
        if (!bestUci.isEmpty()) {
            const auto move = chess::uci::uciToMove(board, bestUci.toStdString());
            if (move != chess::Move::NO_MOVE)
                best = number + t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation());
        }
        moments << QVariantMap{{"node", node},
                               {"side", moment.side == 0 ? "white" : "black"},
                               {"move", number + t64::displaySan(reviewGame_.nodes[size_t(node)].san, frenchNotation())},
                               {"best", best},
                               {"before", qRound(moment.before)},
                               {"after", qRound(moment.after)}};
    }
    const auto &opening = summary.skills[0].openingExit;
    reviewAccuracy_["story"] = QVariantMap{
        {"moments", moments},
        {"openingExit", opening < 0 ? QVariant() : QVariant(qRound(opening))},
        {"result", qs(reviewGame_.tags.count("Result") ? reviewGame_.tags.at("Result") : std::string("*"))},
        {"whiteWinning", summary.skills[0].winning},
        {"blackWinning", summary.skills[1].winning}};
}
void Controller::finishReviewPosition(const QString &fen, const QVariantList &lines) {
    if (!reviewing_ || reviewIndex_ < 0 || reviewIndex_ >= int(reviewNodes_.size()) ||
        fen != qs(reviewGame_.nodes[reviewNodes_[reviewIndex_]].fen))
        return;
    if (lines.empty() || lines.first().toMap()["bound"].toBool()) {
        // A second-pass miss keeps the first pass's figure instead of stopping the review.
        if (reviewPass_ == 1 && !reviewScores_[reviewIndex_].toMap().isEmpty()) {
            --reviewIndex_;
            ++reviewDone_;
        } else {
            reviewing_ = false;
            reviewError_ =
                "Le moteur n’a pas fourni une évaluation exacte ; relancez avec davantage de temps.";
            settleOpinion(false);
            emit reviewChanged();
            return;
        }
    } else {
        auto score = lines.first().toMap();
        score["pass"] = reviewPass_ + 1;
        reviewScores_[reviewIndex_] = score;
        rebuildReview();
        reviewPass_ == 0 ? ++reviewIndex_ : --reviewIndex_;
        ++reviewDone_;
    }
    emit reviewChanged();
    const int epoch = reviewEpoch_;
    QTimer::singleShot(0, this, [this, epoch] {
        if (epoch == reviewEpoch_)
            requestReviewPosition();
    });
}
QVariantMap Controller::explainReview(int index, bool alternative) const {
    try {
        require(index >= 0 && index < review_.size(), "Sélectionnez un coup analysé.");
        const auto row = review_[index].toMap();
        require(!row["played"].toString().isEmpty(), "Relancez le bilan pour obtenir les suites.");
        QStringList line =
            (alternative ? row["best"].toString() : row["played"].toString() + " " + row["reply"].toString())
                .split(' ', Qt::SkipEmptyParts);
        require(!line.empty(), "Aucune suite moteur disponible pour cette position.");
        const bool truncated = line.size() > 128;
        line = line.mid(0, 128);
        std::vector<std::string> moves;
        for (const auto &move : line)
            moves.push_back(move.toStdString());
        const auto facts = t64::explainLine(
            t64::checkedBoard(row["fen"].toString().toStdString(), row["variant960"].toBool()), moves);
        const QStringList names{tr("pion"), tr("cavalier"), tr("fou"), tr("tour"), tr("dame"), tr("roi"), ""};
        const auto motifName = [](t64::TacticalKind kind) {
            switch (kind) {
            case t64::TacticalKind::Fork:
                return tr("Fourchette / attaque multiple");
            case t64::TacticalKind::AbsolutePin:
                return tr("Clouage au roi (déplacement limité à cet alignement)");
            case t64::TacticalKind::KingSkewer:
                return tr("Enfilade du roi");
            case t64::TacticalKind::DiscoveredCheck:
                return tr("Échec à la découverte");
            case t64::TacticalKind::DoubleCheck:
                return tr("Échec double");
            case t64::TacticalKind::Hanging:
                return tr("Pièce en prise");
            case t64::TacticalKind::DiscoveredAttack:
                return tr("Attaque à la découverte");
            case t64::TacticalKind::MateThreat:
                return tr("Menace de mat en un coup");
            case t64::TacticalKind::Overloaded:
                return tr("Surcharge (seul défenseur de plusieurs pièces attaquées)");
            case t64::TacticalKind::RelativePin:
                return tr("Clouage relatif (une pièce plus chère est derrière)");
            case t64::TacticalKind::Skewer:
                return tr("Enfilade");
            case t64::TacticalKind::TrappedPiece:
                return tr("Pièce enfermée");
            case t64::TacticalKind::PromotionThreat:
                return tr("Menace de promotion");
            case t64::TacticalKind::RemovedDefender:
                return tr("Défenseur éliminé");
            case t64::TacticalKind::Interference:
                return tr("Interception (la ligne du défenseur est coupée)");
            }
            return QString();
        };
        const auto mateName = [](t64::MatePattern pattern) {
            switch (pattern) {
            case t64::MatePattern::None:
                break;
            case t64::MatePattern::Smothered:
                return tr("mat à l’étouffée");
            case t64::MatePattern::Corner:
                return tr("mat du coin");
            case t64::MatePattern::BackRank:
                return tr("mat du couloir");
            case t64::MatePattern::Ladder:
                return tr("mat de l’échelle");
            case t64::MatePattern::BlindSwine:
                return tr("mat des deux tours sur la septième");
            case t64::MatePattern::Arabian:
                return tr("mat arabe");
            case t64::MatePattern::Hook:
                return tr("mat de l’hameçon");
            case t64::MatePattern::Anastasia:
                return tr("mat d’Anastasie");
            case t64::MatePattern::Vukovic:
                return tr("mat de Vuković");
            case t64::MatePattern::Opera:
                return tr("mat de l’opéra");
            case t64::MatePattern::Boden:
                return tr("mat de Boden");
            case t64::MatePattern::DoubleBishop:
                return tr("mat des deux fous");
            case t64::MatePattern::Greco:
                return tr("mat de Greco");
            case t64::MatePattern::Epaulette:
                return tr("mat des épaulettes");
            case t64::MatePattern::Dovetail:
                return tr("mat de Cozio");
            case t64::MatePattern::SwallowTail:
                return tr("mat du guéridon");
            case t64::MatePattern::Lolli:
                return tr("mat de Lolli");
            case t64::MatePattern::Damiano:
                return tr("mat de Damiano");
            case t64::MatePattern::Legal:
                return tr("mat de Légal");
            }
            return QString();
        };
        QVariantList steps;
        for (const auto &move : facts.moves) {
            QStringList events;
            if (move.castle)
                events << tr("Roque : déplacement du roi et de la tour.");
            if (move.captured != chess::PieceType::NONE)
                events << (move.enPassant ? tr("Capture en passant : %1 en %2.") : tr("Capture : %1 en %2."))
                              .arg(names[int(move.captured)], qs(move.captureSquare));
            if (move.promotion != chess::PieceType::NONE)
                events << tr("Promotion en %1.").arg(names[int(move.promotion)]);
            if (move.mate) {
                events << tr("Échec et mat : aucune réponse légale.");
                if (const auto name = mateName(move.pattern); !name.isEmpty())
                    events << tr("Figure connue : %1.").arg(name);
            }
            else if (move.check)
                events << tr("Échec au roi adverse.");
            else if (move.stalemate)
                events << tr("Pat : aucun coup légal, sans échec.");
            if (move.offered >= 2 && !move.mate)
                events << counted(tr("Offre %1 point(s) de matériel.").arg(move.offered));
            for (const auto &tactic : move.tactics) {
                QStringList attackers, targets;
                for (const auto &piece : tactic.attackers)
                    attackers << names[int(piece.type)] + " " + qs(piece.square);
                for (const auto &piece : tactic.targets)
                    targets << names[int(piece.type)] + " " + qs(piece.square);
                const auto label = motifName(tactic.kind);
                events << QString("%1 : %2 → %3.").arg(label, attackers.join(", "), targets.join(", "));
            }
            if (!move.tactics.empty())
                events << tr("Motifs observés ; aucun gain matériel forcé n’est démontré.");
            if (events.empty())
                events << tr("Le matériel ne change pas.");
            steps << QVariantMap{{"uci", qs(move.uci)},
                                 {"san", qs(move.san)},
                                 {"fen", qs(move.fen)},
                                 {"side", move.white ? tr("Blancs") : tr("Noirs")},
                                 {"facts", events.join(' ')},
                                 {"material", move.material},
                                 {"marks", qs(t64::tacticalAnnotations(move.tactics))},
                                 {"motifCount", int(move.tactics.size())}};
        }
        // Le « pourquoi » : les deux suites rejouées côte à côte, quelle que soit celle affichée.
        QString why;
        const auto bestLine = row["best"].toString().split(' ', Qt::SkipEmptyParts).mid(0, 128);
        const auto playedLine = (row["played"].toString() + " " + row["reply"].toString())
                                    .split(' ', Qt::SkipEmptyParts)
                                    .mid(0, 128);
        if (!bestLine.isEmpty() && !playedLine.isEmpty() && bestLine.first() == playedLine.first())
            why = tr("C’est le coup que le moteur proposait.");
        else if (!bestLine.isEmpty() && !playedLine.isEmpty()) {
            const auto replay = [&](const QStringList &ucis) {
                std::vector<std::string> list;
                for (const auto &uci : ucis)
                    list.push_back(uci.toStdString());
                return t64::explainLine(
                    t64::checkedBoard(row["fen"].toString().toStdString(), row["variant960"].toBool()), list);
            };
            const auto playedFacts = replay(playedLine);
            const auto verdict = t64::explainMistake(playedFacts, replay(bestLine));
            const auto &piece = names[int(verdict.piece)], square = qs(verdict.square),
                       proof = qs(verdict.proof);
            switch (verdict.reason) {
            case t64::MistakeReason::AllowsMate:
                why = tr("Ce coup permet un mat en %1 : %2.").arg(verdict.mateIn).arg(proof);
                break;
            case t64::MistakeReason::MissesMate:
                why = tr("Il y avait un mat en %1 : %2.").arg(verdict.mateIn).arg(proof);
                break;
            case t64::MistakeReason::LosesMaterial:
                why = proof.isEmpty() ? tr("Ce coup perd du matériel dans la suite calculée.")
                      : verdict.leftHanging
                          ? tr("Ce coup laisse en prise : %1 en %2, que prend %3.").arg(piece, square, proof)
                          : tr("Ce coup perd du matériel : %1 en %2, sur %3.").arg(piece, square, proof);
                break;
            case t64::MistakeReason::MissesMaterial:
                why = verdict.piece == chess::PieceType::NONE
                          ? tr("Il y avait mieux : %1 gagnait du matériel.").arg(proof)
                          : tr("Il y avait mieux : %1 gagnait du matériel (%2 en %3).")
                                .arg(proof, piece, square);
                break;
            case t64::MistakeReason::Positional:
                why = tr("Aucune différence de matériel entre les deux suites calculées : l’écart est "
                         "positionnel.");
                break;
            }
            if (verdict.cause) {
                const auto &cause = *verdict.cause;
                const auto named = [&](const t64::TacticalPiece &unit) {
                    return names[int(unit.type)] + " " + qs(unit.square);
                };
                if (cause.kind == t64::TacticalKind::Overloaded) {
                    QStringList guarded;
                    for (const auto &target : cause.targets)
                        guarded << named(target);
                    why += " " + tr("Pièce surchargée : %1 défendait seul(e) %2 et ne pouvait pas tout garder.")
                                     .arg(named(cause.attackers.front()), guarded.join(tr(" et ")));
                } else
                    why += " " + tr("Pièce clouée : %1 semblait défendre %2, mais ne peut pas quitter la ligne de %3 "
                                    "sans exposer son roi.")
                                     .arg(named(cause.targets.front()), square, named(cause.attackers.front()));
            }
            if (verdict.material > 0)
                why +=
                    " " + counted(tr("Écart entre les deux suites : %1 point(s) de matériel.").arg(verdict.material));
            QStringList motifs;
            for (const auto kind : verdict.motifs)
                motifs << motifName(kind);
            if (!motifs.isEmpty())
                why += " " + tr("Motifs dans la suite : %1.").arg(motifs.join(", "));
            // Une réfutation qui n'enchaîne que des échecs et des prises ne laisse pas le choix :
            // c'est une suite forcée, et c'est pour cela qu'elle se calcule.
            {
                QStringList forcing;
                for (size_t i = 1; i < playedFacts.moves.size(); ++i) {
                    const auto &move = playedFacts.moves[i];
                    if (!move.check && move.captured == chess::PieceType::NONE)
                        break;
                    forcing << qs(move.san);
                }
                if (forcing.size() >= 3)
                    why += " " + tr("La réfutation est une suite forcée de %1 coups, échecs et prises : %2.")
                                     .arg(forcing.size())
                                     .arg(forcing.join(' '));
            }
            // Ce que le coup change à la structure : des faits de géométrie, donnés à côté
            // du verdict et non à sa place.
            {
                const auto before =
                    t64::checkedBoard(row["fen"].toString().toStdString(), row["variant960"].toBool());
                auto after = before;
                after.makeMove(chess::uci::uciToMove(before, playedLine.first().toStdString()));
                QStringList changes;
                for (const auto &change : t64::structureChanges(before, after)) {
                    const auto where = qs(change.where);
                    switch (change.kind) {
                    case t64::StructureKind::IsolatedPawn:
                        changes << tr("isole le pion %1").arg(where);
                        break;
                    case t64::StructureKind::DoubledPawns:
                        changes << tr("double les pions sur la colonne %1").arg(where);
                        break;
                    case t64::StructureKind::PassedPawn:
                        changes << tr("crée un pion passé en %1").arg(where);
                        break;
                    case t64::StructureKind::EnemyPassedPawn:
                        changes << tr("laisse un pion passé adverse en %1").arg(where);
                        break;
                    case t64::StructureKind::WeakenedShield:
                        changes << tr("retire un pion de devant le roi");
                        break;
                    case t64::StructureKind::OpenFileNearKing:
                        changes << tr("ouvre la colonne %1 près du roi").arg(where);
                        break;
                    case t64::StructureKind::OpenedFile:
                        changes << tr("ouvre la colonne %1 aux tours").arg(where);
                        break;
                    case t64::StructureKind::WeakSquare:
                        changes << tr("laisse la case %1 sans défense de pion").arg(where);
                        break;
                    case t64::StructureKind::BackwardPawn:
                        changes << tr("rend le pion %1 arriéré").arg(where);
                        break;
                    case t64::StructureKind::MorePawnIslands:
                        changes << tr("divise ses pions en %1 îlots").arg(where);
                        break;
                    }
                }
                if (!changes.isEmpty())
                    why += " " + tr("Sur l’échiquier, ce coup %1.").arg(changes.join(", "));
            }
            why += " " + tr("Établi en rejouant les deux suites du moteur ; un calcul plus long peut dire "
                            "autre chose.");
        }
        return {{"available", true},
                {"why", why},
                {"steps", steps},
                {"uci", line.join(' ')},
                {"fen", row["fen"]},
                {"variant960", row["variant960"]},
                {"move", row["move"]},
                {"label", row["label"]},
                {"beforeEval", row["beforeEval"]},
                {"afterEval", row["eval"]},
                {"lossKnown", row["lossKnown"]},
                {"loss", row["loss"]},
                {"engine", row["engine"]},
                {"milliseconds", row["milliseconds"]},
                {"depth", row[alternative ? "beforeDepth" : "depth"]},
                {"initialMaterial", facts.initialMaterial},
                {"finalMaterial", facts.moves.back().material},
                {"truncated", truncated}};
    } catch (const std::exception &e) {
        return {{"available", false}, {"error", QString::fromUtf8(e.what())}};
    }
}
bool Controller::openReviewLine(int index, bool alternative) {
    try {
        require(!trainingActive() && !reviewing_, "Terminez l’exercice ou le bilan avant d’ouvrir une copie.");
        const auto details = explainReview(index, alternative);
        require(details["available"].toBool(), details["error"].toString());
        t64::Game copy(details["fen"].toString().toStdString(), details["variant960"].toBool());
        copy.tags["Event"] = alternative ? "Proposition moteur avant le coup" : "Coup joué et réponse moteur";
        copy.tags["Annotator"] = details["engine"].toString().toStdString();
        copy.nodes[0].comment = QString("Suite calculée par %1, %2 ms par position, profondeur %3. "
                                        "Départ depuis un diagramme ; historique antérieur non reproduit.")
                                    .arg(details["engine"].toString())
                                    .arg(details["milliseconds"].toInt())
                                    .arg(details["depth"].toInt())
                                    .toStdString();
        int node = 0;
        for (const auto &value : details["steps"].toList()) {
            const auto step = value.toMap();
            node = copy.play(node, step["uci"].toString().toStdString());
            copy.nodes[node].comment =
                (step["facts"].toString() + " " + step["marks"].toString()).trimmed().toStdString();
        }
        replaceGame(std::move(copy));
        return true;
    } catch (const std::exception &e) {
        fail(e);
        return false;
    }
}
void Controller::annotateReview() {
    if (reviewing_ || review_.empty() || trainingActive())
        return;
    remember();
    for (const auto &v : review_) {
        auto row = v.toMap();
        int node = row["node"].toInt();
        if (node < 0 || node >= int(game_.nodes.size()))
            continue;
        QString comment = qs(game_.nodes[node].comment);
        comment.remove(QRegularExpression("\\[%eval\\s+[^\\]]+\\]"));
        QString eval = row["eval"].toString();
        eval.replace("−M", "#-");
        eval.replace("+M", "#");
        comment += " [%eval " + eval + "]";
        game_.nodes[node].comment = comment.trimmed().toStdString();
        int nag = row["loss"].toInt() >= 250     ? 4
                  : row["loss"].toInt() >= 100   ? 2
                  : row["loss"].toInt() >= 50    ? 6
                  : row["sacrifice"].toInt() > 0 ? 1 // un sacrifice qui tient : !
                                                 : 0;
        if (nag && game_.nodes[node].nags.empty())
            game_.nodes[node].nags.push_back(nag);
    }
    refresh(true);
    emit message(tr("Évaluations et erreurs ajoutées aux annotations PGN."));
}
void Controller::createMistakeCards() {
    try {
        require(!busy_, "Traitement en cours.");
        require(!game_.chess960, "Les cartes de tactique sont limitées aux échecs classiques.");
        int count = 0;
        for (const auto &v : review_) {
            auto row = v.toMap();
            if (row["loss"].toInt() < 100 || row["best"].toString().isEmpty())
                continue;
            QStringList line = row["best"].toString().split(' ', Qt::SkipEmptyParts);
            while (line.size() > 5)
                line.removeLast();
            db_->addCard("Après " + row["move"].toString() + " : trouver mieux", row["fen"].toString(),
                         line.join(' '));
            ++count;
        }
        refreshLibrary();
        emit message(counted(tr("%1 carte(s) créée(s) depuis les erreurs analysées.").arg(count)));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::startTimedGame(int minutes, int increment, int opponent, bool humanWhite, const QString &mode,
                                int periodMoves, int periodMinutes) {
    startLocalGame(minutes, increment, opponent, humanWhite);
    if (!clockRunning_)
        return;
    clockMode_ = QStringList{"bronstein", "delay"}.contains(mode) ? mode : QStringLiteral("fischer");
    periodMoves_ = periodMinutes > 0 ? std::clamp(periodMoves, 0, 100) : 0;
    periodMs_ = periodMoves_ ? std::clamp(periodMinutes, 1, 180) * 60000LL : 0;
    lastClock_ = {minutes, increment, periodMoves_, periodMoves_ ? periodMinutes : 0, clockMode_};
    // Notation PGN : « 40/5400:1800 » pour une période, « d » ou « b » signalent le délai.
    const auto seconds = std::to_string(std::clamp(minutes, 1, 180) * 60);
    const auto bonus = std::to_string(std::clamp(increment, 0, 120));
    const std::string base = clockMode_ == "delay"       ? seconds + "d" + bonus
                             : clockMode_ == "bronstein" ? seconds + "b" + bonus
                                                         : seconds + "+" + bonus;
    game_.tags["TimeControl"] =
        periodMoves_ ? std::to_string(periodMoves_) + "/" + base + ":" + std::to_string(periodMs_ / 1000) : base;
    refresh(true);
}

void Controller::playFromHere(bool humanWhite) {
    try {
        require(!trainingActive(), "Terminez d’abord l’exercice en cours.");
        QStringList path;
        for (int n = node_; n > 0; n = game_.nodes[n].parent)
            path.prepend(qs(game_.nodes[n].uci));
        const auto origin = QString("%1 – %2").arg(qs(game_.tags["White"]), qs(game_.tags["Black"]));
        t64::Game copy(game_.nodes[0].fen, game_.chess960);
        int at = 0;
        for (const auto &uci : path)
            at = copy.play(at, uci.toStdString());
        copy.tags["Event"] = tr("Reprise de %1").arg(origin).toStdString();
        copy.tags["White"] = (humanWhite ? tr("Vous") : tr("Moteur")).toStdString();
        copy.tags["Black"] = (humanWhite ? tr("Moteur") : tr("Vous")).toStdString();
        replaceGame(std::move(copy));
        node_ = at;
        playComputer(humanWhite);
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::startLocalGame(int minutes, int increment, int opponent, bool humanWhite, bool spar) {
    if (trainingActive())
        return;
    clockMode_ = "fischer";
    periodMoves_ = 0;
    periodMs_ = moveUsedMs_ = 0;
    stopPlaying();
    sparring_ = spar && opponent != 0;
    leagueGame_ = std::exchange(nextLeague_, {});
    rulePraise_ = 0;
    ruleHeld_ = -1;
    remember();
    clearReview();
    game_.tags["Result"] = "*";
    clockResult_.clear();
    minutes = std::clamp(minutes, 1, 180);
    increment = std::clamp(increment, 0, 120);
    whiteMs_ = blackMs_ = minutes * 60000;
    incrementMs_ = increment * 1000;
    localGame_ = opponent == 0;
    playing_ = !localGame_;
    humanWhite_ = humanWhite;
    flipped_ = !humanWhite;
    analysis_ = false;
    clockRunning_ = true;
    clockElapsed_.start();
    clock_.start();
    game_.tags["TimeControl"] = std::to_string(minutes * 60) + "+" + std::to_string(increment);
    lastClock_ = {minutes, increment, 0, 0, clockMode_};
    if (playing_)
        startEngine();
    refresh(true);
}
void Controller::tickClock() {
    if (!clockRunning_)
        return;
    const auto elapsed = clockElapsed_.restart();
    const bool white = game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
    auto &remaining = white ? whiteMs_ : blackMs_;
    // En délai simple, les premières secondes de chaque coup ne sont pas décomptées.
    const qint64 free = clockMode_ == "delay" ? incrementMs_ : 0;
    const qint64 charged = std::max<qint64>(0, moveUsedMs_ + elapsed - free) - std::max<qint64>(0, moveUsedMs_ - free);
    moveUsedMs_ += elapsed;
    remaining = std::max<qint64>(0, remaining - charged);
    if (!remaining) {
        endedGame(playing_);
        clockRunning_ = false;
        playing_ = false;
        localGame_ = false;
        clock_.stop();
        engine_.stop();
        auto board = game_.boardAt(node_);
        bool opponentHasPiece = false;
        for (int i = 0; i < 64; ++i) {
            auto piece = board.at(chess::Square(i));
            if (piece != chess::Piece::NONE && piece.color() != board.sideToMove() &&
                piece.type() != chess::PieceType::KING)
                opponentHasPiece = true;
        }
        game_.tags["Result"] = opponentHasPiece ? (white ? "0-1" : "1-0") : "1/2-1/2";
        // Sans matériel pour mater, le temps écoulé ne fait pas perdre : la partie est nulle.
        clockResult_ = !opponentHasPiece ? tr("Nulle : temps écoulé, sans matériel pour mater")
                       : white           ? tr("Les Blancs perdent au temps")
                                         : tr("Les Noirs perdent au temps");
        refresh(true);
    }
    state_["whiteClock"] = clockText(whiteMs_);
    state_["blackClock"] = clockText(blackMs_);
    state_["clockRunning"] = clockRunning_;
    publish();
}
void Controller::afterClockMove(bool white) {
    if (!clockRunning_)
        return;
    auto &remaining = white ? whiteMs_ : blackMs_;
    if (clockMode_ == "fischer")
        remaining += incrementMs_;
    else if (clockMode_ == "bronstein")
        remaining += std::min<qint64>(incrementMs_, moveUsedMs_);
    if (periodMoves_) {
        // Le coup qui vient d'être joué est le n-ième de ce camp : à chaque multiple de la
        // période, le temps de la suivante s'ajoute.
        int plies = 0;
        for (int n = node_; n > 0; n = game_.nodes[n].parent)
            ++plies;
        const bool whiteStarted = game_.boardAt(0).sideToMove() == chess::Color::WHITE;
        const int own = white == whiteStarted ? (plies + 1) / 2 : plies / 2;
        if (own > 0 && own % periodMoves_ == 0)
            remaining += periodMs_;
    }
    moveUsedMs_ = 0;
    clockElapsed_.restart();
}
void Controller::resignGame() {
    if (!playing_ && !localGame_)
        return;
    const bool engine = playing_;
    remember();
    bool white = playing_ || nearbyPlaying_ ? humanWhite_ : game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
    stopPlaying();
    game_.tags["Result"] = white ? "0-1" : "1-0";
    clockResult_ = tr("Abandon");
    endedGame(engine);
    refresh(true);
}
void Controller::claimDraw() {
    if (!playing_ && !localGame_)
        return;
    auto b = game_.boardAt(node_);
    auto e = t64::gameResult(b);
    if (e.second == chess::GameResult::NONE) {
        emit message(tr("Aucune nulle réclamable dans cette position."));
        return;
    }
    const bool engine = playing_;
    remember();
    stopPlaying();
    game_.tags["Result"] = "1/2-1/2";
    clockResult_ = tr("Partie nulle");
    endedGame(engine);
    refresh(true);
}
void Controller::detectOpening() {
    // Dataset is generated from the CC0 Lichess opening catalogue, loaded lazily.
    static QMap<QString, QPair<QString, QString>> names;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        QFile f(":/assets/openings/positions.tsv");
        if (f.open(QIODevice::ReadOnly)) {
            while (!f.atEnd()) {
                auto fields = QString::fromUtf8(f.readLine()).trimmed().split('\t');
                if (fields.size() >= 3)
                    names.insert(fields[0], {fields[1], fields[2]});
            }
        }
    }
    state_["opening"] = "";
    state_["openingEco"] = "";
    state_["openingName"] = "";
    if (game_.chess960)
        return;
    for (int n = node_;; n = game_.nodes[n].parent) {
        auto it = names.constFind(qs(t64::positionKey(game_.nodes[n].fen)));
        if (it != names.cend()) {
            state_["opening"] = it->first + " · " + t64::openingName(it->second, translator_->language());
            state_["openingEco"] = it->first;
            state_["openingName"] = it->second;
            break;
        }
        if (!n)
            break;
    }
}
void Controller::exportPlayerPdf(const QString &url) {
    try {
        require(!playerProfile_.value("name").toString().isEmpty(), "Choisissez d’abord un joueur.");
        const auto &p = playerProfile_;
        db_->validateOutputPath(localPath(url));
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setTitle(tr("Dossier : %1").arg(p["name"].toString()));
            QTextDocument doc;
            doc.setDefaultFont(QFont("DejaVu Sans", 10));
            const auto e = [](const QVariant &v) { return v.toString().toHtmlEscaped(); };
            QString html = "<h1>" + e(p["name"]) + "</h1><p>" +
                           counted(tr("%1 partie(s) · Elo récent : %2 · score %3 %")
                               .arg(p["games"].toInt())
                               .arg(e(p["elo"]))
                               .arg(qRound(p["score"].toDouble()))) +
                           "</p>";
            const auto rep = p["repertoire"].toMap();
            const auto table = [&](const QString &title, const QVariantList &rows) {
                if (rows.isEmpty())
                    return;
                html += "<h2>" + title.toHtmlEscaped() +
                        "</h2><table cellpadding='3' border='1' cellspacing='0'><tr><th>" + tr("Ligne") +
                        "</th><th>" + tr("Parties") + "</th><th>" + tr("Score") + "</th></tr>";
                for (const auto &v : rows) {
                    const auto r = v.toMap();
                    html += "<tr><td>" + e(r["line"]) + "</td><td align='right'>" + e(r["games"]) +
                            "</td><td align='right'>" + e(r["score"]) + " %</td></tr>";
                }
                html += "</table>";
            };
            table(tr("Lignes régulières avec les Blancs"), rep["white"].toList());
            table(tr("Lignes régulières avec les Noirs"), rep["black"].toList());
            const auto years = rep["years"].toList();
            if (!years.isEmpty()) {
                html += "<h2>" + tr("Évolution de ses choix").toHtmlEscaped() +
                        "</h2><table cellpadding='3' border='1' cellspacing='0'><tr><th>" + tr("Année") +
                        "</th><th>" + tr("Blancs") + "</th><th>" + tr("Noirs") + "</th></tr>";
                for (const auto &v : years) {
                    const auto y = v.toMap();
                    const auto cell = [&](const QVariantMap &m) {
                        return m.isEmpty()
                                   ? QString("—")
                                   : e(m["move"]) +
                                         QString(" (%1/%2)").arg(m["games"].toInt()).arg(m["total"].toInt());
                    };
                    html += "<tr><td>" + e(y["year"]) + "</td><td>" + cell(y["white"].toMap()) + "</td><td>" +
                            cell(y["black"].toMap()) + "</td></tr>";
                }
                html += "</table>";
            }
            const auto recent = p["recent"].toList();
            if (!recent.isEmpty()) {
                html += "<h2>" + tr("Parties récentes").toHtmlEscaped() + "</h2><ul>";
                for (int i = 0; i < std::min(20, int(recent.size())); ++i) {
                    const auto g = recent[i].toMap();
                    html += "<li>" + e(g["date"]) + " · " + e(g["white"]) + " – " + e(g["black"]) + " · " +
                            e(g["result"]) +
                            (g["eco"].toString().isEmpty() ? QString() : " · " + e(g["eco"])) + "</li>";
                }
                html += "</ul>";
            }
            html += "<p style='color:#666'>" +
                    tr("Dossier établi par Trait64 depuis votre bibliothèque locale.").toHtmlEscaped() +
                    "</p>";
            doc.setHtml(html);
            doc.setPageSize(writer.pageLayout().paintRectPixels(writer.resolution()).size());
            doc.print(&writer);
        }
        require(file.commit(), file.errorString());
        emit message(tr("Dossier PDF enregistré."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Le rapport d'une étude, à composer : en-têtes, commentaires, variantes, et des
// diagrammes nulle part, à la position affichée, aux coups marqués [#] ou de plus tous
// les dix coups.
namespace {
// Un diagramme en tableau HTML, pour les PDF : QTextDocument ne dessine ni SVG ni grille CSS.
QString boardTable(const chess::Board &board, bool flipped, int cell) {
    const QString glyphs = "♙♘♗♖♕♔♟♞♝♜♛♚";
    QString html = "<table cellspacing='0' cellpadding='0' style='margin:6px 0'>";
    for (int row = 7; row >= 0; --row) {
        html += "<tr>";
        for (int col = 0; col < 8; ++col) {
            const int square = flipped ? (7 - row) * 8 + 7 - col : row * 8 + col;
            const auto p = board.at(chess::Square(square));
            const QString piece = p == chess::Piece::NONE
                                      ? " "
                                      : QString(glyphs[int(p.type()) + (p.color() == chess::Color::WHITE ? 0 : 6)]);
            html += QString("<td width='%1' height='%1' align='center' bgcolor='%2' "
                            "style='font-size:%3pt;color:#111'>%4</td>")
                        .arg(cell)
                        .arg((row + col) % 2 ? "#eee4d0" : "#9ca88e")
                        .arg(cell * 2 / 3)
                        .arg(piece);
        }
        html += "</tr>";
    }
    return html + "</table>";
}
} // namespace

void Controller::exportStudyPdf(const QString &url, const QVariantMap &options) {
    try {
        db_->validateOutputPath(localPath(url));
        const bool headers = options.value("headers", true).toBool();
        const bool comments = options.value("comments", true).toBool();
        const bool variations = options.value("variations", true).toBool();
        const auto diagrams = options.value("diagrams", "current").toString();
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setTitle(state_["title"].toString());
            QTextDocument doc;
            doc.setDefaultFont(QFont("DejaVu Sans", 10));
            const auto boardHtml = [&](int node, int cell) { return boardTable(game_.boardAt(node), flipped_, cell); };
            QString html = "<h1>" + state_["title"].toString().toHtmlEscaped() + "</h1>";
            if (headers) {
                html += "<table cellpadding='2'>";
                for (const auto &[tag, label] : {std::pair{"White", tr("Blancs")},
                                                 {"Black", tr("Noirs")},
                                                 {"Event", tr("Tournoi")},
                                                 {"Date", tr("Date")},
                                                 {"Result", tr("Résultat")}}) {
                    const auto it = game_.tags.find(tag);
                    if (it != game_.tags.end() && !it->second.empty() &&
                        it->second.find('?') == std::string::npos)
                        html += "<tr><td><b>" + label.toHtmlEscaped() + "</b></td><td>" +
                                qs(it->second).toHtmlEscaped() + "</td></tr>";
                }
                html += "</table><p>" + state_["opening"].toString().toHtmlEscaped() + "</p>";
            }
            if (diagrams == "current")
                html += boardHtml(node_, 35) + "<p>" + qs(game_.nodes[node_].fen).toHtmlEscaped() + "</p>";
            // La notation coule en paragraphes : la ligne principale d'un bloc, chaque
            // variante en retrait, un diagramme coupant le paragraphe là où il tombe.
            QString paragraph;
            int depth = 0;
            const auto flush = [&] {
                if (!paragraph.isEmpty())
                    html += "<p style='margin-left:" + QString::number(std::min(8, depth) * 14) + "px'>" +
                            paragraph + "</p>";
                paragraph.clear();
            };
            for (const auto &v : notation()) {
                const auto n = v.toMap();
                const int id = n["id"].toInt(), level = n["depth"].toInt();
                if (level > 0 && !variations)
                    continue;
                if (level != depth)
                    flush();
                depth = level;
                if (id > 0)
                    paragraph +=
                        (level ? "" : "<b>") + n["text"].toString().toHtmlEscaped() + (level ? " " : "</b> ");
                if (comments && !n["comment"].toString().isEmpty())
                    paragraph +=
                        "<i>" + n["comment"].toString().toHtmlEscaped().replace("\n", "<br>") + "</i> ";
                const bool marked = id > 0 && (t64::hasDiagram(game_.nodes[id]) ||
                                               game_.nodes[id].comment.find("[#]") != std::string::npos);
                const bool tenth =
                    diagrams == "every" && level == 0 && id > 0 &&
                    t64::checkedBoard(game_.nodes[id].fen, game_.chess960).fullMoveNumber() % 10 == 0 &&
                    game_.boardAt(id).sideToMove() == chess::Color::WHITE;
                if ((diagrams == "marked" || diagrams == "every") && (marked || tenth)) {
                    flush();
                    html += boardHtml(id, 26);
                }
            }
            flush();
            doc.setHtml(html);
            doc.print(&writer);
        }
        require(file.commit(), file.errorString());
        emit message(tr("Étude exportée en PDF."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Le rapport d'analyse : précision par phase, courbe d'évaluation, moments clés en
// diagrammes avec le coup préféré du moteur, puis toutes les fautes de la partie.
void Controller::exportReviewPdf(const QString &url) {
    try {
        require(!review_.isEmpty(), tr("Analysez d’abord la partie (Revue de partie)."));
        db_->validateOutputPath(localPath(url));
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        {
            QPdfWriter writer(&file);
            writer.setResolution(96);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setTitle(state_["title"].toString());
            QTextDocument doc;
            doc.setDefaultFont(QFont("DejaVu Sans", 10));
            const auto e = [](const QVariant &v) { return v.toString().toHtmlEscaped(); };
            const auto tag = [&](const char *name) {
                const auto it = game_.tags.find(name);
                return it == game_.tags.end() ? QString() : qs(it->second).toHtmlEscaped();
            };
            QString html = "<h1>" + e(state_["title"]) + "</h1><p>" + tag("Event") + " " + tag("Date") + " — " +
                           tag("Result") + "<br>" + e(state_["opening"]) + "</p>";
            // La précision, par camp et par phase.
            html += "<h2>" + tr("Précision").toHtmlEscaped() + "</h2><table cellpadding='4' border='0'><tr><th></th>";
            const QStringList phases{"opening", "middlegame", "endgame", "all"};
            for (const auto &label : {tr("Ouverture"), tr("Milieu de partie"), tr("Finale"), tr("Partie")})
                html += "<th>" + label.toHtmlEscaped() + "</th>";
            html += "<th>" + tr("Gaffes").toHtmlEscaped() + "</th><th>" + tr("Erreurs").toHtmlEscaped() + "</th><th>" +
                    tr("Imprécisions").toHtmlEscaped() + "</th></tr>";
            for (const auto &[side, name] : {std::pair{"white", tr("Blancs")}, {"black", tr("Noirs")}}) {
                const auto s = reviewAccuracy_[side].toMap();
                html += "<tr><td><b>" + name.toHtmlEscaped() + "</b></td>";
                for (const auto &phase : phases)
                    html += "<td align='center'>" + (s[phase].isNull() ? QString("–") : s[phase].toString() + " %") + "</td>";
                html += "<td align='center'>" + e(s["blunders"]) + "</td><td align='center'>" + e(s["mistakes"]) +
                        "</td><td align='center'>" + e(s["inaccuracies"]) + "</td></tr>";
            }
            html += "</table>";
            // La courbe d'évaluation, dessinée en image (±5 pions, les Blancs en haut).
            QImage graph(1400, 360, QImage::Format_RGB32);
            graph.fill(QColor("#f6f4ef"));
            {
                QPainter painter(&graph);
                painter.setRenderHint(QPainter::Antialiasing);
                const int count = int(review_.size());
                const auto y = [&](double score) { return 180 - std::clamp(score, -5.0, 5.0) * 34; };
                QPainterPath path;
                path.moveTo(0, 180);
                for (int i = 0; i < count; ++i)
                    path.lineTo(1400.0 * (i + 1) / count, y(review_[i].toMap()["score"].toDouble()));
                path.lineTo(1400, 180);
                painter.fillPath(path, QColor("#e9e4d8"));
                painter.setPen(QPen(QColor("#9a958a"), 1));
                painter.drawLine(0, 180, 1400, 180);
                painter.setPen(QPen(QColor("#2b3a35"), 3));
                painter.drawPath(path);
                for (int i = 0; i < count; ++i) {
                    const auto quality = review_[i].toMap()["quality"].toString();
                    const QColor color = quality == "blunder" ? QColor("#c0392b") : quality == "mistake" ? QColor("#e67e22") : QColor();
                    if (color.isValid()) {
                        painter.setBrush(color);
                        painter.setPen(Qt::NoPen);
                        painter.drawEllipse(QPointF(1400.0 * (i + 1) / count, y(review_[i].toMap()["score"].toDouble())), 7, 7);
                    }
                }
            }
            doc.addResource(QTextDocument::ImageResource, QUrl("t64://graph"), graph);
            html += "<h2>" + tr("Évaluation").toHtmlEscaped() + "</h2><img src='t64://graph' width='600' height='154'>";
            // Les moments clés, chacun avec la position et le coup préféré du moteur.
            const auto story = reviewAccuracy_["story"].toMap();
            const auto moments = story["moments"].toList();
            if (!moments.isEmpty()) {
                html += "<h2>" + tr("Moments clés").toHtmlEscaped() + "</h2>";
                for (const auto &value : moments) {
                    const auto m = value.toMap();
                    const int node = m["node"].toInt();
                    QString fen;
                    for (const auto &row : review_)
                        if (row.toMap()["node"].toInt() == node)
                            fen = row.toMap()["fen"].toString();
                    if (!fen.isEmpty())
                        html += boardTable(t64::checkedBoard(fen.toStdString(), game_.chess960), m["side"] == "black", 26);
                    html += "<p><b>" + e(m["move"]) + "</b> — " +
                            tr("les chances de gain passent de %1 % à %2 %.").arg(m["before"].toInt()).arg(m["after"].toInt()).toHtmlEscaped();
                    if (!m["best"].toString().isEmpty())
                        html += " " + tr("Le moteur préférait %1.").arg(m["best"].toString()).toHtmlEscaped();
                    html += "</p>";
                }
            }
            // Toutes les fautes, dans l'ordre de la partie.
            QString faults;
            for (const auto &value : review_) {
                const auto r = value.toMap();
                const auto quality = r["quality"].toString();
                if (quality != "blunder" && quality != "mistake" && quality != "inaccuracy")
                    continue;
                const auto board = t64::checkedBoard(r["fen"].toString().toStdString(), game_.chess960);
                const auto number = QString::number(board.fullMoveNumber()) + (r["white"].toBool() ? ". " : "... ");
                QString best;
                if (const auto uci = r["best"].toString(); !uci.isEmpty()) {
                    const auto move = chess::uci::uciToMove(board, uci.toStdString());
                    if (move != chess::Move::NO_MOVE)
                        best = t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation());
                }
                const auto kind = quality == "blunder" ? tr("gaffe") : quality == "mistake" ? tr("erreur") : tr("imprécision");
                faults += "<tr><td>" + number.toHtmlEscaped() + e(r["move"]) + "</td><td>" + kind.toHtmlEscaped() +
                          "</td><td>" + e(r["eval"]) + "</td><td>" + best.toHtmlEscaped() + "</td></tr>";
            }
            if (!faults.isEmpty())
                html += "<h2>" + tr("Fautes").toHtmlEscaped() + "</h2><table cellpadding='3'><tr><th align='left'>" +
                        tr("Coup").toHtmlEscaped() + "</th><th align='left'>" + tr("Nature").toHtmlEscaped() +
                        "</th><th align='left'>" + tr("Évaluation").toHtmlEscaped() + "</th><th align='left'>" +
                        tr("Meilleur coup").toHtmlEscaped() + "</th></tr>" + faults + "</table>";
            html += "<p style='color:#777'>" + tr("Analyse : %1.").arg(review_.first().toMap()["engine"].toString()).toHtmlEscaped() + "</p>";
            doc.setHtml(html);
            doc.print(&writer);
        }
        require(file.commit(), file.errorString());
        emit message(tr("Rapport d’analyse exporté en PDF."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
QVariantMap Controller::variationTree() const {
    QVariantList nodes, edges;
    std::vector<int> column(game_.nodes.size(), 0), row(game_.nodes.size(), 0);
    // Parcours en profondeur : le premier enfant prolonge la ligne de son parent, chaque
    // autre ouvre une ligne sous les précédentes.
    int rows = 0;
    std::vector<int> stack{0};
    while (!stack.empty() && nodes.size() < 4000) {
        const int id = stack.back();
        stack.pop_back();
        // Une variante prend sa ligne quand on l'atteint : les lignes suivent l'ordre du parcours.
        if (row[size_t(id)] < 0)
            row[size_t(id)] = ++rows;
        const auto &node = game_.nodes[size_t(id)];
        if (id > 0) {
            const auto fields = QString::fromStdString(game_.nodes[size_t(node.parent)].fen).split(' ');
            const auto number = fields.value(5, "1") + (fields.value(1) == "w" ? "." : "…");
            nodes << QVariantMap{{"id", id}, {"x", column[size_t(id)]}, {"y", row[size_t(id)]},
                                 {"text", number + t64::displaySan(node.san, frenchNotation())},
                                 {"current", id == node_}};
            if (node.parent > 0)
                edges.append(QVariant(QVariantList{column[size_t(node.parent)], row[size_t(node.parent)], column[size_t(id)], row[size_t(id)]}));
        }
        // Empilés à l'envers : le premier enfant, qui prolonge la ligne, sort en premier.
        for (size_t i = node.children.size(); i-- > 0;) {
            const int child = node.children[i];
            column[size_t(child)] = column[size_t(id)] + 1;
            row[size_t(child)] = i == 0 ? row[size_t(id)] : -1;
            stack.push_back(child);
        }
    }
    int width = 0, height = 0;
    for (const auto &value : nodes) {
        width = std::max(width, value.toMap()["x"].toInt());
        height = std::max(height, value.toMap()["y"].toInt());
    }
    return {{"nodes", nodes}, {"edges", edges}, {"columns", width + 1}, {"rows", height + 1}, {"current", node_}};
}
void Controller::identifyOpening() {
    if (trainingActive())
        return;
    const auto eco = state_["openingEco"].toString(), name = state_["openingName"].toString();
    if (eco.isEmpty()) {
        emit message(tr("Aucune ouverture nommée trouvée sur ce chemin."));
        return;
    }
    remember();
    game_.tags["ECO"] = eco.toStdString();
    game_.tags["Opening"] = name.toStdString();
    refresh(true);
    emit message(tr("Ouverture ajoutée aux informations de la partie."));
}
QByteArray Controller::diagramSvg() const {
    // Same geometry, colours, pieces and annotations as the PNG export, as scalable vectors.
    const auto pref = preferences();
    const int margin = 32, cell = 96, size = 8 * cell + 2 * margin;
    auto esc = [](QString text) {
        return text.replace('&', "&amp;").replace('<', "&lt;").replace('"', "&quot;");
    };
    QString svg =
        QString(
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%1\" height=\"%1\" viewBox=\"0 0 %1 %1\">\n"
            "<rect width=\"%1\" height=\"%1\" fill=\"%2\"/>\n")
            .arg(size)
            .arg(esc(pref["background"].toString()));
    const auto board = game_.boardAt(node_);
    const auto style = pref["pieceStyle"].toString();
    int pieceIndex = 0;
    for (int row = 0; row < 8; ++row)
        for (int col = 0; col < 8; ++col) {
            const int sq = flipped_ ? row * 8 + 7 - col : (7 - row) * 8 + col;
            const int x = margin + col * cell, y = margin + row * cell;
            svg += QString("<rect x=\"%1\" y=\"%2\" width=\"%3\" height=\"%3\" fill=\"%4\"/>\n")
                       .arg(x)
                       .arg(y)
                       .arg(cell)
                       .arg(esc(pref[(row + col) % 2 ? "boardDark" : "boardLight"].toString()));
            const auto piece = board.at(chess::Square(sq));
            if (piece == chess::Piece::NONE)
                continue;
            const bool white = piece.color() == chess::Color::WHITE;
            if (style == "unicode") {
                svg += QString(
                           "<text x=\"%1\" y=\"%2\" font-family=\"DejaVu Sans\" font-size=\"66\" fill=\"%3\" "
                           "stroke=\"#26372e\" stroke-width=\"1.5\">%4</text>\n")
                           .arg(x + 10)
                           .arg(y + cell - 18)
                           .arg(white ? "#fffaf0" : "#23302e")
                           .arg(QString("♟♞♝♜♛♚")[int(piece.type())]);
                continue;
            }
            const auto code = (white ? QString("w") : QString("b")) + QString("PNBRQK")[int(piece.type())];
            QFile file(style == "custom" ? pref["customPiecePath"].toString() + "/" + code + ".svg"
                                         : ":/assets/pieces/" + style + "/" + code + ".svg");
            require(file.open(QIODevice::ReadOnly), "Pièce illisible pendant l’export.");
            QString piece_svg = QString::fromUtf8(file.readAll());
            piece_svg.remove(QRegularExpression("<\\?xml[^>]*\\?>|<!DOCTYPE[^>]*>"));
            const auto root = QRegularExpression("<svg\\b[^>]*>").match(piece_svg);
            const auto end = piece_svg.lastIndexOf("</svg>");
            require(root.hasMatch() && end > root.capturedEnd(0), "Pièce SVG invalide.");
            const auto tag = root.captured(0);
            // A group, not a nested <svg>: SVG Tiny renderers (Qt, many printers) ignore nesting.
            double box[4] = {0, 0, 45, 45};
            const auto view = QRegularExpression("viewBox=\"([^\"]+)\"").match(tag);
            if (view.hasMatch()) {
                const auto parts = view.captured(1).split(QRegularExpression("[\\s,]+"), Qt::SkipEmptyParts);
                for (int k = 0; k < 4 && k < parts.size(); ++k)
                    box[k] = parts[k].toDouble();
            } else {
                for (const auto &[name, slot] : {std::pair{"width", 2}, std::pair{"height", 3}}) {
                    const auto m = QRegularExpression(QString("\\b%1=\"([0-9.]+)").arg(name)).match(tag);
                    if (m.hasMatch())
                        box[slot] = m.captured(1).toDouble();
                }
            }
            const double scale = (cell - 8) / std::max(1.0, std::max(box[2], box[3]));
            piece_svg = QString("<g transform=\"translate(%1 %2) scale(%3) translate(%4 %5)\">")
                            .arg(x + 4)
                            .arg(y + 4)
                            .arg(scale)
                            .arg(-box[0])
                            .arg(-box[1]) +
                        piece_svg.mid(root.capturedEnd(0), end - root.capturedEnd(0)) + "</g>";
            // Dégradés, masques et classes de style : des noms propres à chaque pièce, sinon la
            // dernière dessinée donnerait ses couleurs aux autres.
            const auto prefix = QString("p%1-").arg(pieceIndex++);
            static const QRegularExpression sheet("<style[^>]*>.*?</style>", QRegularExpression::DotMatchesEverythingOption),
                selector("\\.([A-Za-z_][\\w-]*)(?=[^{}]*\\{)"), classes("\\bclass=\"([^\"]+)\"");
            if (const auto css = sheet.match(piece_svg); css.hasMatch()) {
                auto rules = css.captured();
                rules.replace(selector, "." + prefix + "\\1");
                piece_svg.replace(css.capturedStart(), css.capturedLength(), rules);
                QList<QRegularExpressionMatch> named;
                for (auto all = classes.globalMatch(piece_svg); all.hasNext();)
                    named.prepend(all.next());
                for (const auto &found : std::as_const(named))
                    piece_svg.replace(found.capturedStart(), found.capturedLength(),
                                      "class=\"" + prefix + found.captured(1).simplified().replace(' ', " " + prefix) + "\"");
            }
            piece_svg.replace(QRegularExpression("\\bid=\"([^\"]+)\""), "id=\"" + prefix + "\\1\"");
            piece_svg.replace(QRegularExpression("url\\(#([^)]+)\\)"), "url(#" + prefix + "\\1)");
            piece_svg.replace(QRegularExpression("href=\"#([^\"]+)\""), "href=\"#" + prefix + "\\1\"");
            svg += piece_svg.trimmed() + "\n";
        }
    auto center = [&](const QString &square) {
        const int n = (square[1].unicode() - '1') * 8 + square[0].unicode() - 'a';
        const int row = flipped_ ? n / 8 : 7 - n / 8, col = flipped_ ? 7 - n % 8 : n % 8;
        return QPointF(margin + (col + .5) * cell, margin + (row + .5) * cell);
    };
    const QMap<QString, QString> colours{
        {"G", "#599c46"}, {"R", "#d75050"}, {"B", "#4289cc"}, {"Y", "#dcac35"}};
    for (const auto &v : annotations()) {
        const auto a = v.toMap();
        const auto colour = colours.value(a["color"].toString(), "#599c46");
        const auto from = center(a["from"].toString()), to = center(a["to"].toString());
        if (from == to) {
            svg += QString(
                       "<circle cx=\"%1\" cy=\"%2\" r=\"38\" fill=\"none\" stroke=\"%3\" stroke-width=\"10\" "
                       "stroke-opacity=\".8\"/>\n")
                       .arg(from.x())
                       .arg(from.y())
                       .arg(colour);
            continue;
        }
        const double angle = std::atan2(to.y() - from.y(), to.x() - from.x());
        const QPointF base = to - QPointF(18 * std::cos(angle), 18 * std::sin(angle));
        const QPointF left = to - QPointF(30 * std::cos(angle - .5), 30 * std::sin(angle - .5));
        const QPointF right = to - QPointF(30 * std::cos(angle + .5), 30 * std::sin(angle + .5));
        svg +=
            QString(
                "<g fill=\"%1\" stroke=\"%1\" opacity=\".8\"><line x1=\"%2\" y1=\"%3\" x2=\"%4\" y2=\"%5\" "
                "stroke-width=\"10\" stroke-linecap=\"round\"/><polygon stroke=\"none\" points=\"%6,%7 %8,%9 "
                "%10,%11\"/></g>\n")
                .arg(colour)
                .arg(from.x())
                .arg(from.y())
                .arg(base.x())
                .arg(base.y())
                .arg(to.x())
                .arg(to.y())
                .arg(left.x())
                .arg(left.y())
                .arg(right.x())
                .arg(right.y());
    }
    if (pref["coordinates"].toBool())
        for (int i = 0; i < 8; ++i) {
            svg += QString("<text x=\"%1\" y=\"%2\" font-family=\"DejaVu Sans\" font-size=\"17\" fill=\"%3\" "
                           "text-anchor=\"middle\">%4</text>\n")
                       .arg(margin + i * cell + cell / 2)
                       .arg(size - margin / 2 + 6)
                       .arg(esc(pref["foreground"].toString()))
                       .arg(QChar('a' + (flipped_ ? 7 - i : i)));
            svg += QString("<text x=\"%1\" y=\"%2\" font-family=\"DejaVu Sans\" font-size=\"17\" fill=\"%3\" "
                           "text-anchor=\"middle\">%4</text>\n")
                       .arg(margin / 2)
                       .arg(margin + i * cell + cell / 2 + 6)
                       .arg(esc(pref["foreground"].toString()))
                       .arg(flipped_ ? i + 1 : 8 - i);
        }
    return (svg + "</svg>\n").toUtf8();
}
namespace {
// L'échiquier dessiné avec l'apparence choisie : pièces, flèches, dernier coup, coordonnées.
// pieces garde les pièces déjà lues, pour qu'une animation ne relise pas les SVG ; `hidden`
// est une case à laisser vide, celle d'une pièce en plein mouvement.
QImage paintDiagram(const QVariantMap &pref, const chess::Board &board, bool flipped, const QVariantList &arrows,
                    int cell, const QString &lastMove, QHash<QString, QImage> &pieces, int hidden = -1) {
    const int margin = pref["coordinates"].toBool() ? cell / 3 : cell / 8, size = 8 * cell + 2 * margin;
    QImage diagram(size, size, QImage::Format_ARGB32_Premultiplied);
    diagram.fill(QColor(pref["background"].toString()));
    QPainter painter(&diagram);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto squareAt = [&](int sq) {
        const int row = flipped ? sq / 8 : 7 - sq / 8, col = flipped ? 7 - sq % 8 : sq % 8;
        return QRect(margin + col * cell, margin + row * cell, cell, cell);
    };
    const auto index = [](QStringView name) { return (name[1].unicode() - '1') * 8 + name[0].unicode() - 'a'; };
    for (int sq = 0; sq < 64; ++sq) {
        const QRect box = squareAt(sq);
        painter.fillRect(box, QColor(pref[(sq / 8 + sq % 8) % 2 ? "boardLight" : "boardDark"].toString()));
    }
    if (lastMove.size() >= 4)
        for (const int sq : {index(QStringView(lastMove).mid(0, 2)), index(QStringView(lastMove).mid(2, 2))})
            painter.fillRect(squareAt(sq), QColor(255, 214, 64, 90));
    const auto style = pref["pieceStyle"].toString();
    for (int sq = 0; sq < 64; ++sq) {
        const auto piece = board.at(chess::Square(sq));
        if (piece == chess::Piece::NONE || sq == hidden)
            continue;
        const QRect box = squareAt(sq);
        const bool white = piece.color() == chess::Color::WHITE;
        const QString code = (white ? QString("w") : QString("b")) + QString("PNBRQK")[int(piece.type())];
        if (style == "unicode") {
            QPainterPath outline;
            outline.addText(box.left() + cell * .1, box.bottom() - cell * .19, QFont("DejaVu Sans", cell * 5 / 8),
                            QString("♟♞♝♜♛♚")[int(piece.type())]);
            painter.setPen(QPen(QColor("#26372e"), cell / 64.));
            painter.setBrush(white ? QColor("#fffaf0") : QColor("#23302e"));
            painter.drawPath(outline);
            continue;
        }
        auto &image = pieces[code];
        if (image.isNull()) {
            QImageReader reader(style == "custom" ? pref["customPiecePath"].toString() + "/" + code + ".svg"
                                                  : ":/assets/pieces/" + style + "/" + code + ".svg");
            reader.setScaledSize(QSize(cell * 11 / 12, cell * 11 / 12));
            image = reader.read();
            require(!image.isNull(), "Pièce illisible pendant l’export.");
        }
        painter.drawImage(box.adjusted(cell / 24, cell / 24, -cell / 24, -cell / 24), image);
    }
    static const QHash<QString, QColor> colors{
        {"G", QColor(89, 156, 70, 205)}, {"R", QColor(215, 80, 80, 205)},
        {"B", QColor(66, 137, 204, 205)}, {"Y", QColor(220, 172, 53, 205)}};
    for (const auto &v : arrows) {
        const auto a = v.toMap();
        const QColor color = colors.value(a["color"].toString());
        const QPointF from = QRectF(squareAt(index(a["from"].toString()))).center();
        const QPointF to = QRectF(squareAt(index(a["to"].toString()))).center();
        painter.setPen(QPen(color, cell / 9.6, Qt::SolidLine, Qt::RoundCap));
        painter.setBrush(Qt::NoBrush);
        if (from == to) {
            painter.drawEllipse(from, cell * .4, cell * .4);
            continue;
        }
        const double angle = std::atan2(to.y() - from.y(), to.x() - from.x()), head = cell * .31;
        painter.drawLine(from, to - QPointF(cell * .19 * std::cos(angle), cell * .19 * std::sin(angle)));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(QPolygonF{to, to - QPointF(head * std::cos(angle - .5), head * std::sin(angle - .5)),
                                      to - QPointF(head * std::cos(angle + .5), head * std::sin(angle + .5))});
    }
    if (pref["coordinates"].toBool()) {
        painter.setFont(QFont("DejaVu Sans", std::max(7, cell * 13 / 96)));
        painter.setPen(QColor(pref["foreground"].toString()));
        for (int i = 0; i < 8; ++i) {
            painter.drawText(QRect(margin + i * cell, size - margin, cell, margin), Qt::AlignCenter,
                             QString(QChar('a' + (flipped ? 7 - i : i))));
            painter.drawText(QRect(0, margin + i * cell, margin, cell), Qt::AlignCenter,
                             QString::number(flipped ? i + 1 : 8 - i));
        }
    }
    return diagram;
}
} // namespace

void Controller::exportDiagram(const QString &url) {
    try {
        db_->validateOutputPath(localPath(url));
        if (localPath(url).endsWith(".svg", Qt::CaseInsensitive)) {
            QSaveFile file(localPath(url));
            require(file.open(QIODevice::WriteOnly), file.errorString());
            const auto bytes = diagramSvg();
            require(file.write(bytes) == bytes.size() && file.commit(), file.errorString());
            emit message(tr("Diagramme SVG exporté avec votre apparence et vos flèches."));
            return;
        }
        QHash<QString, QImage> pieces;
        const auto diagram = paintDiagram(preferences(), game_.boardAt(node_), flipped_, annotations(), 96,
                                          QString(), pieces);
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        require(diagram.save(&file, "PNG"), "Écriture PNG impossible.");
        require(file.commit(), file.errorString());
        emit message(tr("Diagramme PNG exporté avec votre apparence et vos flèches."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

// La ligne affichée, du début jusqu'à son dernier coup : la variante en cours si on s'y
// trouve, sinon la partie.
std::vector<int> Controller::shownLine() const {
    std::vector<int> line;
    for (int n = node_; n >= 0; n = game_.nodes[size_t(n)].parent)
        line.push_back(n);
    std::reverse(line.begin(), line.end());
    for (int n = node_; !game_.nodes[size_t(n)].children.empty();)
        line.push_back(n = game_.nodes[size_t(n)].children.front());
    require(line.size() > 1, "Il n’y a aucun coup à animer.");
    require(line.size() <= 1500, "Partie trop longue pour une animation.");
    return line;
}

namespace {
struct VideoScene {
    chess::Board board;
    QVariantList arrows;
    QString uci, caption, score;
    double white = -1; // chances des Blancs, sur 1 ; −1 sans évaluation
};
struct VideoPlayer {
    QString name, elo;
};
// Une partie en vidéo verticale, 1080 × 1920 : les joueurs de part et d'autre de
// l'échiquier, les pièces qui glissent, le coup en grand dessous.
std::string paintVideo(const QVariantMap &pref, bool flipped, const std::vector<VideoScene> &scenes,
                       const std::array<VideoPlayer, 2> &players, const QString &title, const QString &result,
                       int pause, const std::atomic_bool &canceled, std::atomic<int> &progress) {
    constexpr int width = 1080, height = 1920, fps = 30, slide = 6, cell = 120;
    const QColor ink(pref["foreground"].toString()), accent(pref["accentColor"].toString());
    QColor soft = ink;
    soft.setAlpha(170);
    QImage page(width, height, QImage::Format_RGB32);
    page.fill(QColor(pref["background"].toString()));
    QPainter painter(&page);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto text = [&](const QRect &box, int flags, const QString &words, int size, bool bold, const QColor &color) {
        QFont font(QStringLiteral("DejaVu Sans"));
        font.setPixelSize(size);
        font.setBold(bold);
        painter.setFont(font);
        painter.setPen(color);
        painter.drawText(box, flags, QFontMetrics(font).elidedText(words, Qt::ElideRight, box.width()));
    };
    QHash<QString, QImage> pieces;
    QImage board = paintDiagram(pref, scenes.front().board, flipped, scenes.front().arrows, cell, {}, pieces);
    const int left = (width - board.width()) / 2, top = 440, bottom = top + board.height();
    text({60, 110, width - 120, 60}, Qt::AlignCenter, title, 38, false, soft);
    for (const bool upper : {true, false}) {
        const auto &player = players[upper == flipped ? 0 : 1];
        const int y = upper ? top - 110 : bottom + 30;
        painter.setPen(QPen(soft, 3));
        painter.setBrush(upper == flipped ? QColor("#fffaf0") : QColor("#23302e"));
        painter.drawEllipse(QRect(left + 14, y + 22, 36, 36));
        text({left + 72, y, 760, 80}, Qt::AlignVCenter, player.name, 50, true, ink);
        text({left, y, board.width() - 14, 80}, Qt::AlignVCenter | Qt::AlignRight, player.elo, 42, false, soft);
    }
    t64::VideoWriter video(width, height, fps);
    const auto show = [&](const QImage &diagram) { painter.drawImage(left, top, diagram); };
    const auto push = [&] { video.addFrame(reinterpret_cast<const std::uint32_t *>(page.constBits())); };
    const int margin = pref["coordinates"].toBool() ? cell / 3 : cell / 8;
    const auto corner = [&](int sq) {
        return QPointF(left + margin + (flipped ? 7 - sq % 8 : sq % 8) * cell,
                       top + margin + (flipped ? sq / 8 : 7 - sq / 8) * cell);
    };
    show(board);
    push();
    video.hold(fps - 1);
    for (size_t i = 1; i < scenes.size(); ++i) {
        if (canceled.load())
            throw std::runtime_error("Export annulé.");
        const auto &scene = scenes[i], &before = scenes[i - 1];
        const auto move = chess::uci::uciToMove(before.board, scene.uci.toStdString());
        const auto piece = before.board.at(move.from());
        const auto code = (piece.color() == chess::Color::WHITE ? QString("w") : QString("b")) + QString("PNBRQK")[int(piece.type())];
        if (const auto image = pieces.value(code); !image.isNull()) {
            const auto still = paintDiagram(pref, before.board, flipped, {}, cell, before.uci, pieces, move.from().index());
            // Un roque s'écrit « le roi prend sa tour » : il s'arrête deux cases plus loin.
            int target = move.to().index();
            if (move.typeOf() == chess::Move::CASTLING)
                target = (target & ~7) + (move.to() > move.from() ? 6 : 2);
            const QPointF from = corner(move.from().index()), to = corner(target), inset(cell / 24, cell / 24);
            for (int step = 1; step < slide; ++step) {
                const double t = double(step) / slide, eased = t * t * (3 - 2 * t);
                show(still);
                painter.drawImage(from + (to - from) * eased + inset, image);
                push();
            }
        }
        show(paintDiagram(pref, scene.board, flipped, scene.arrows, cell, scene.uci, pieces));
        const QRect band(0, bottom + 130, width, height - bottom - 130);
        painter.fillRect(band, QColor(pref["background"].toString()));
        const bool last = i + 1 == scenes.size();
        text({60, band.top() + 20, width - 120, 110}, Qt::AlignCenter, scene.caption + (last && !result.isEmpty() ? "   " + result : QString()), 78, true, accent);
        if (scene.white >= 0) {
            const QRect bar(left + margin, band.top() + 160, board.width() - 2 * margin, 26);
            painter.setPen(Qt::NoPen);
            painter.fillRect(bar, QColor("#23302e"));
            painter.fillRect(QRect(bar.left(), bar.top(), int(bar.width() * scene.white), bar.height()), QColor("#fffaf0"));
            text({60, bar.bottom() + 10, width - 120, 50}, Qt::AlignCenter, scene.score, 34, false, soft);
        }
        push();
        video.hold(last ? 3 * fps : std::max(0, pause * fps / 100 - slide));
        progress.store(int(i));
    }
    return video.finish();
}
} // namespace

void Controller::exportVideo(const QString &url, int pause) {
    try {
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        const auto tag = [this](const char *name) {
            const auto found = game_.tags.find(name);
            const auto value = found == game_.tags.end() ? QString() : qs(found->second);
            return value == "?" || value.startsWith("????") ? QString() : value;
        };
        std::vector<VideoScene> scenes;
        static const QRegularExpression eval("\\[%eval\\s+(#)?(-?[0-9.]+)");
        for (const int n : shownLine()) {
            const auto &node = game_.nodes[size_t(n)];
            VideoScene scene{game_.boardAt(n), annotationsAt(n), qs(node.uci), {}, {}};
            if (n) {
                const auto &before = game_.boardAt(node.parent);
                scene.caption = QString::number(before.fullMoveNumber()) +
                                (before.sideToMove() == chess::Color::WHITE ? ". " : "… ") + moveText(node.san);
            }
            if (const auto found = eval.match(qs(node.comment)); found.hasMatch()) {
                const double value = found.captured(2).toDouble();
                const bool mate = found.hasCaptured(1) && !found.captured(1).isEmpty();
                scene.white = mate ? (value > 0 ? 1 : 0) : t64::winPercent(value * 100) / 100;
                scene.score = mate ? "#" + found.captured(2) : (value > 0 ? "+" : "") + QString::number(value, 'f', 1);
            }
            scenes.push_back(std::move(scene));
        }
        const std::array<VideoPlayer, 2> players{VideoPlayer{tag("White").isEmpty() ? tr("Blancs") : tag("White"), tag("WhiteElo")},
                                                 VideoPlayer{tag("Black").isEmpty() ? tr("Noirs") : tag("Black"), tag("BlackElo")}};
        QStringList title;
        for (const auto &part : {tag("Event"), tag("Date").left(4)})
            if (!part.isEmpty())
                title << part;
        const auto result = tag("Result") == "*" ? QString() : tag("Result").replace("1/2-1/2", "½-½");
        runLibraryTask("library", [path, pref = preferences(), flipped = flipped_, scenes = std::move(scenes), players,
                                   title = title.join(" · "), result, pause = std::clamp(pause, 30, 500),
                                   canceled = cancelTask_, progress = taskProgress_](t64::Database &, ImportResult &r) {
            const auto bytes = paintVideo(pref, flipped, scenes, players, title, result, pause, *canceled, *progress);
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(bytes.data(), qint64(bytes.size())) != qint64(bytes.size()) ||
                !file.commit())
                throw std::runtime_error(file.errorString().toStdString());
            r.detail = tr("Vidéo exportée : %1 coups, %2 Mo.")
                           .arg(scenes.size() - 1)
                           .arg(double(bytes.size()) / 1048576, 0, 'f', 1);
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::exportGif(const QString &url, int delay) {
    try {
        db_->validateOutputPath(localPath(url));
        const auto line = shownLine();
        const auto pref = preferences();
        QHash<QString, QImage> pieces;
        const auto frame = [&](int n) {
            return paintDiagram(pref, game_.boardAt(n), flipped_, annotationsAt(n), 56,
                                qs(game_.nodes[size_t(n)].uci), pieces)
                .convertToFormat(QImage::Format_RGB32);
        };
        // Une palette commune, tirée des positions de départ et d’arrivée côte à côte.
        const QImage sample = frame(line.front());
        QImage wide(sample.width() * 2, sample.height(), QImage::Format_RGB32);
        {
            QPainter painter(&wide);
            painter.drawImage(0, 0, sample);
            painter.drawImage(sample.width(), 0, frame(line.back()));
        }
        auto table = wide.convertToFormat(QImage::Format_Indexed8, Qt::ThresholdDither).colorTable();
        std::vector<std::uint32_t> palette;
        for (const auto c : std::as_const(table))
            palette.push_back(c & 0xffffff);
        t64::GifWriter gif(sample.width(), sample.height(), palette);
        delay = std::clamp(delay, 20, 500);
        for (size_t i = 0; i < line.size(); ++i) {
            const QImage indexed = frame(line[i]).convertToFormat(QImage::Format_Indexed8, table, Qt::ThresholdDither);
            std::vector<std::uint8_t> pixels(size_t(indexed.width()) * size_t(indexed.height()));
            for (int y = 0; y < indexed.height(); ++y)
                std::copy_n(indexed.constScanLine(y), indexed.width(), pixels.begin() + y * indexed.width());
            // La première et la dernière position restent affichées plus longtemps.
            gif.addFrame(pixels, i == 0 || i + 1 == line.size() ? std::max(delay, 100) * 2 : delay);
        }
        const auto bytes = gif.finish();
        QSaveFile file(localPath(url));
        require(file.open(QIODevice::WriteOnly), file.errorString());
        require(file.write(bytes.data(), qint64(bytes.size())) == qint64(bytes.size()) && file.commit(),
             file.errorString());
        emit message(tr("Animation GIF exportée : %1 coups, %2 Ko.")
                         .arg(line.size() - 1)
                         .arg((bytes.size() + 1023) / 1024));
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::setEngineOption(const QString &name, const QVariant &value) {
    try {
        const QStringList managed{"Threads", "Hash", "MultiPV", "Skill Level", "UCI_Chess960", "SyzygyPath"};
        require(!managed.contains(name), "Utilisez les réglages principaux pour cette option.");
        for (const auto &row : engineOptions()) {
            const auto option = row.toMap();
            if (option["name"] != name)
                continue;
            const auto clean = t64::Uci::optionValue(option, value);
            auto values = settings_.value("uciOptions").toMap();
            values[name] = clean == "<empty>" ? QString() : clean;
            settings_.setValue("uciOptions", values);
            emit preferencesChanged();
            return;
        }
        require(false, "Démarrez ce moteur pour lire ses options UCI.");
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::pressEngineOption(const QString &name) {
    if (!engine_.pressOption(name))
        emit message(tr("Arrêtez l’analyse avant cette commande UCI."), true);
}

QVariantList Controller::squaresForFen(const QString &fen, const QString &lastUci) const {
    // Les mêmes cases que l'échiquier principal, mais pour une position quelconque et
    // sans toucher à l'étude ouverte : c'est ce qui permet un aperçu dans la
    // bibliothèque sans quitter l'onglet ni perdre ce qu'on analysait.
    // Une position sans roi (diagramme d'étude, texte abîmé) se dessine, mais chess::Board
    // chercherait ses rois hors de l'échiquier : les pièces se lisent donc dans la FEN.
    const auto placement = fen.section(' ', 0, 0);
    std::array<QChar, 64> pieces{};
    int rank = 7, file = 0;
    for (const auto c : placement) {
        if (c == '/')
            --rank, file = 0;
        else if (c >= '1' && c <= '8')
            file += c.digitValue();
        else if (rank >= 0 && file < 8 && QStringView(u"PNBRQKpnbrqk").contains(c))
            pieces[size_t(rank * 8 + file++)] = c;
    }
    int threatened = -1;
    if (placement.count('K') == 1 && placement.count('k') == 1) {
        const chess::Board board(fen.toStdString());
        if (board.inCheck())
            threatened = board.kingSq(board.sideToMove()).index();
    }
    QVariantList cells;
    auto squareName = [](int i) { return QString(QChar('a' + i % 8)) + QChar('1' + i / 8); };
    for (int i = 0; i < 64; ++i) {
        const auto piece = pieces[size_t(i)];
        const bool occupied = !piece.isNull(), white = piece.isUpper();
        static const QStringList glyphs = {"♟", "♞", "♝", "♜", "♛", "♚"};
        cells << QVariantMap{
            {"square", squareName(i)},
            {"piece", occupied ? glyphs[QStringView(u"PNBRQK").indexOf(piece.toUpper())] : QString()},
            {"code", occupied ? QString(white ? "w" : "b") + piece.toUpper() : QString()},
            {"white", occupied && white},
            {"occupied", occupied},
            {"legal", false},
            {"last",
             lastUci.size() >= 4 && (lastUci.left(2) == squareName(i) || lastUci.mid(2, 2) == squareName(i))},
            {"check", i == threatened}};
    }
    return cells;
}

QVariantList Controller::gameLine(qint64 id) const {
    // La ligne principale d'une partie, position par position. L'aperçu la fait défiler
    // sans charger la partie : ouvrir pour regarder ferait perdre l'étude en cours.
    QVariantList line;
    try {
        const auto game = db_->load(id);
        line << QVariantMap{
            {"san", QString()}, {"uci", QString()}, {"fen", QString::fromStdString(game.nodes[0].fen)}};
        int node = 0;
        while (!game.nodes[node].children.empty() && line.size() < 600) {
            node = game.nodes[node].children.front();
            const auto &step = game.nodes[node];
            line << QVariantMap{{"san", QString::fromStdString(step.san)},
                                {"uci", QString::fromStdString(step.uci)},
                                {"fen", QString::fromStdString(step.fen)}};
        }
    } catch (const std::exception &) {
        return {};
    }
    return line;
}

int Controller::gameIndex() const {
    for (int i = 0; i < games_.size(); ++i)
        if (games_[i].toMap()["id"].toLongLong() == gameId_)
            return i;
    return -1;
}

void Controller::stepGame(int delta) {
    // Parcourir une base ou un recueil depuis l'analyse : la partie voisine
    // remplace celle de l'onglet courant au lieu d'en ouvrir un de plus. La liste
    // parcourue est celle de la bibliothèque, filtres et tri compris.
    try {
        require(!trainingActive(), "Terminez l’entraînement avant de changer de partie.");
        require(!busy_, "Attendez la fin du traitement avant de changer de partie.");
        require(!games_.isEmpty(), "La bibliothèque ne contient aucune partie à parcourir.");
        const int at = gameIndex();
        // Partie absente de la liste (nouvelle, ou filtrée) : on entre par le bout
        // qui correspond au sens demandé.
        const int next = at < 0 ? (delta > 0 ? 0 : games_.size() - 1) : at + delta;
        require(next >= 0, "C’est la première partie de la liste.");
        require(next < games_.size(), "C’est la dernière partie de la liste.");
        const qint64 id = games_[next].toMap()["id"].toLongLong();
        if (id == gameId_)
            return;
        checkpoint();
        cancelReview();
        stopPlaying();
        adoptGame(db_->load(id), id);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::mergeShownGames() {
    try {
        require(games_.size() > 1, "Affichez au moins deux parties à fusionner.");
        std::vector<t64::Game> games;
        games.reserve(games_.size());
        for (const auto &row : games_)
            games.push_back(db_->load(row.toMap()["id"].toLongLong()));
        int skipped = 0;
        auto merged = t64::mergeGames(games, &skipped);
        merged.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
        replaceGame(std::move(merged));
        dirty_ = true;
        refresh();
        writeSession();
        emit message(
            counted(tr("%1 partie(s) fusionnée(s) en une étude.").arg(int(games.size()) - skipped)) +
            (skipped ? " " + counted(tr("%1 partie(s) partant d’une autre position laissée(s) de côté.").arg(skipped))
                     : QString()));
    } catch (const std::exception &e) {
        fail(e);
    }
}
QVariantMap Controller::reviewMarks(int node) const {
    if (node <= 0 || node >= int(game_.nodes.size()))
        return {};
    const auto &here = game_.nodes[node];
    for (const auto &value : review_) {
        const auto row = value.toMap();
        if (row["node"].toInt() != node)
            continue;
        // Le bilan peut porter sur une autre partie que celle affichée : on vérifie le coup
        // et la position d'avant, pas seulement le numéro du nœud.
        if (row["played"].toString() != qs(here.uci) ||
            row["fen"].toString() != qs(game_.nodes[here.parent].fen))
            return {};
        const auto label = row["label"].toString();
        if (!QStringList{"Imprécision", "Erreur", "Gaffe", "Occasion manquée"}.contains(label))
            return {};
        QVariantList marks;
        const auto arrow = [&](const QString &uci, const char *color) {
            if (uci.size() >= 4)
                marks << QVariantMap{{"from", uci.left(2)}, {"to", uci.mid(2, 2)}, {"color", color}};
        };
        // « best » et « reply » portent toute la suite du moteur : seul le premier coup compte ici.
        const auto played = row["played"].toString(), best = row["best"].toString().section(' ', 0, 0),
                   reply = row["reply"].toString().section(' ', 0, 0);
        arrow(played, "#d75050");
        if (best != played)
            arrow(best, "#3f9a5a");
        arrow(reply, "#e08a2b");
        // Les coups en notation lisible, rejoués depuis la position d'avant.
        const auto san = [&](int from, const QString &uci) -> QString {
            try {
                auto copy = game_;
                return qs(copy.nodes[copy.play(from, uci.toStdString())].san);
            } catch (...) {
                return uci;
            }
        };
        QStringList parts{tr("%1 : %2").arg(tr(label.toUtf8().constData()), qs(here.san))};
        if (best.size() >= 4 && best != played)
            parts << tr("meilleur : %1").arg(san(here.parent, best));
        if (reply.size() >= 4)
            parts << tr("réfutation : %1").arg(san(node, reply));
        return {{"marks", marks}, {"note", parts.join(" · ")}};
    }
    return {};
}

void Controller::startEndgame(const QString &key, const QString &fen, bool white, const QString &goal,
                              int maxMoves, int elo) {
    setPosition(fen, false);
    // Avant de lancer le moteur : c'est la finale, et non le réglage des parties, qui dit sa force.
    endgame_ = {{"key", key}, {"goal", goal}, {"maxMoves", std::max(0, maxMoves)}, {"elo", elo}};
    playComputer(white);
    if (!playing_)
        endgame_.clear();
}

QVariantMap Controller::endgameResults() const {
    return settings_.value("endgameResults").toMap();
}

// Les mini-jeux s'arrêtent à la première promotion, ou quand un camp n'a plus de pions : celui
// qui devait promouvoir a perdu, celui qui devait l'empêcher a gagné.
void Controller::checkMiniGame(const chess::Board &board) {
    const auto goal = endgame_.value("goal").toString();
    if (!playing_ || (goal != "promote" && goal != "stop"))
        return;
    const auto human = humanWhite_ ? chess::Color::WHITE : chess::Color::BLACK;
    const bool promotion = node_ > 0 && game_.nodes[node_].uci.size() == 5;
    const bool stopped = !board.pieces(chess::PieceType::PAWN, goal == "stop" ? ~human : human);
    if (!promotion && !stopped)
        return;
    finishEndgame(promotion ? board.sideToMove() != human : goal == "stop", false);
    playing_ = false;
    engine_.stop();
}

// La finale s'arrête au mat, à la nulle, ou dès que la limite de coups est dépassée : le
// score retient les essais, les réussites et le mat le plus rapide.
void Controller::finishEndgame(bool won, bool drawn) {
    const auto key = endgame_.value("key").toString();
    const bool wantWin = endgame_.value("goal") == "win";
    const int limit = endgame_.value("maxMoves").toInt();
    int plies = 0;
    for (int n = node_; n > 0; n = game_.nodes[n].parent)
        ++plies;
    const int moves = (plies + 1) / 2;
    const bool mini = endgame_.value("goal") == "promote" || endgame_.value("goal") == "stop";
    const bool resist = endgame_.value("goal") == "resist";
    const bool success = wantWin                        ? won && (limit == 0 || moves <= limit)
                         : mini                         ? won
                         : endgame_.value("goal") == "hold" || resist ? won || drawn
                                                        : drawn;
    endgame_.clear();
    auto all = settings_.value("endgameResults").toMap();
    auto entry = all[key].toMap();
    entry["tries"] = entry["tries"].toInt() + 1;
    if (success) {
        entry["wins"] = entry["wins"].toInt() + 1;
        if (wantWin && (entry["best"].toInt() == 0 || moves < entry["best"].toInt()))
            entry["best"] = moves;
    }
    // Une défense se mesure à ce qu'elle dure : le record est le plus long.
    const bool longest = resist && moves > entry["best"].toInt();
    if (longest)
        entry["best"] = moves;
    all[key] = entry;
    settings_.setValue("endgameResults", all);
    if (key.startsWith("course:"))
        emit lessonsChanged();
    QTimer::singleShot(0, this, [this, success, wantWin, won, moves, limit, mini, resist, longest] {
        if (resist) {
            emit message(counted(success ? tr("Position perdue sauvée en %1 coup(s) !").arg(moves)
                                         : tr("Vous avez résisté %1 coup(s).").arg(moves)) +
                         (longest ? " " + tr("C’est votre record.") : QString()));
            return;
        }
        emit message(mini ? (success ? counted(tr("Mini-jeu gagné en %1 coup(s).").arg(moves)) : tr("Mini-jeu perdu : réessayez."))
                     : success ? (wantWin ? counted(tr("Finale réussie : mat en %1 coup(s).").arg(moves))
                                        : tr("Finale réussie : la nulle est tenue."))
                     : wantWin && won ? tr("Mat en %1 coups : il fallait y arriver en %2 au plus.").arg(moves).arg(limit)
                                      : tr("Finale manquée : réessayez."),
                     !success);
    });
}

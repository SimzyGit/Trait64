// SPDX-License-Identifier: AGPL-3.0-or-later
#include "board_photo.h"
#include "controller.h"
#include "helpers.h"
#include <QClipboard>
#include "accuracy.h"
#include "diagram_reader.h"
#include "move_notation.h"
#include "opening_names.h"
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QImageReader>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QtConcurrent>
#include <algorithm>
#include <array>
using t64::require;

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
        auto rows = speed_.value("rows").toList();
        rows << QVariantMap{{"threads", speedLeft_.takeFirst()},
                            {"nps", lines.isEmpty() ? QVariant(0) : lines.first().toMap()["nps"]}};
        speed_["rows"] = rows;
        emit engineSpeedChanged();
        QTimer::singleShot(0, this, [this] {
            if (speed_.value("running").toBool())
                nextMeasure();
        });
    });
    connect(&gauge_, &t64::Uci::failed, this, [this](const QString &error) {
        if (!speed_.value("running").toBool())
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
QVariantMap Controller::readBoardPhoto(const QString &url, const QVariantList &corners, int turns) {
    const auto path = checkedPath(url);
    if (path.isEmpty())
        return {};
    QImageReader reader(path);
    reader.setAutoTransform(true);
    // Un téléphone livre douze mégapixels : mille six cents pixels de large suffisent.
    if (const auto size = reader.size(); size.width() > 1600 || size.height() > 1600)
        reader.setScaledSize(size.scaled(1600, 1600, Qt::KeepAspectRatio));
    QPolygonF points;
    for (const auto &corner : corners)
        points << corner.toPointF();
    const auto board = t64::straightBoard(reader.read(), points);
    if (board.isNull()) {
        emit message(tr("Placez les quatre coins dans l’ordre, sur les coins de l’échiquier."), true);
        return {};
    }
    const auto tones = t64::squareTones(board);
    std::vector<std::string> fens;
    fens.reserve(game_.nodes.size());
    for (const auto &node : game_.nodes)
        fens.push_back(node.fen);
    if (const auto match = t64::matchPhoto(tones, fens); match.candidate >= 0 && fens.size() > 1)
        return {{"node", match.candidate}, {"fen", QString::fromStdString(fens[size_t(match.candidate)])}};
    return {{"node", -1}, {"fen", t64::guessedOccupancy(tones, turns)}};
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
int Controller::treePlies() const {
    return db_->indexPlies();
}
void Controller::setTreePlies(int plies) {
    if (plies == db_->indexPlies())
        return;
    runLibraryTask("library", [plies, canceled = cancelTask_, progress = taskProgress_](t64::Database &db, ImportResult &r) {
        r.count = db.rebuildIndexes([&](int n) {
            progress->store(n);
            return !canceled->load();
        }, plies);
        r.detail = tr("L’arbre va maintenant jusqu’au coup %1.").arg(plies / 2);
        r.job["plies"] = plies;
    });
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
        openingPositions(); // lue à la première écriture, pour que les parties entrent déjà classées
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
    usbWorker_.waitForFinished();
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
                                 bool bookOpenings, int sprtElo, const QVariantMap &more) {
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
        t64::Tournament::Settings options{gamesPerPairing, moveTime, maxPlies, more["lines"].toStringList().mid(0, 500), sprtElo};
        const auto format = more["format"].toString();
        options.format = format == "gauntlet" ? t64::Tournament::Gauntlet : format == "swiss" ? t64::Tournament::Swiss : t64::Tournament::RoundRobin;
        options.rounds = more["rounds"].toInt();
        require(!sprtElo || profiles.size() == 2, "Le test SPRT compare exactement deux moteurs.");
        if (bookOpenings && options.openings.isEmpty()) {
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
QVariantMap Controller::readOpeningLines(const QString &text) const {
    QStringList lines, bad;
    for (const auto &written : text.split('\n')) {
        const auto line = written.simplified();
        if (line.isEmpty())
            continue;
        try {
            static const QRegularExpression numbers("\\b\\d+\\s*\\.+|[,;]");
            chess::Board board;
            QStringList moves;
            for (const auto &word : QString(line).replace(numbers, " ").split(' ', Qt::SkipEmptyParts)) {
                const auto found = t64::typedMatches(board, word, frenchNotation());
                require(found.size() == 1, "Coup illisible.");
                moves << found.first();
                board.makeMove(chess::uci::uciToMove(board, found.first().toStdString()));
            }
            require(!moves.isEmpty() && moves.size() <= 60, "Ligne vide ou trop longue.");
            lines << moves.join(' ');
        } catch (const std::exception &) {
            bad << line;
        }
    }
    return {{"lines", lines}, {"bad", bad}};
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
// Le nom de cette position dans le catalogue CC0 de Lichess, lu à la première demande.
std::pair<QString, QString> Controller::openingAt(const std::string &fen) {
    static const auto names = [] {
        QHash<QString, std::pair<QString, QString>> found;
        QFile f(":/assets/openings/positions.tsv");
        if (f.open(QIODevice::ReadOnly))
            while (!f.atEnd())
                if (const auto fields = QString::fromUtf8(f.readLine()).trimmed().split('\t'); fields.size() >= 3)
                    found.insert(fields[0], {fields[1], fields[2]});
        return found;
    }();
    return names.value(qs(t64::positionKey(fen)));
}
void Controller::detectOpening() {
    state_["opening"] = state_["openingEco"] = state_["openingName"] = "";
    if (game_.chess960)
        return;
    for (int n = node_;; n = game_.nodes[n].parent) {
        if (const auto [eco, name] = openingAt(game_.nodes[n].fen); !eco.isEmpty()) {
            state_["opening"] = eco + " · " + t64::openingName(name, translator_->language());
            state_["openingEco"] = eco;
            state_["openingName"] = name;
            break;
        }
        if (!n)
            break;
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
    const auto eco = state_.value("openingEco").toString(), name = state_.value("openingName").toString();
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

QString Controller::fenAt(int node) const {
    return node >= 0 && node < int(game_.nodes.size()) ? QString::fromStdString(game_.nodes[size_t(node)].fen) : QString();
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
    tablePlay_.clear();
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
        if (!entry.contains("first"))
            entry["first"] = QDate::currentDate().toString(Qt::ISODate);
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

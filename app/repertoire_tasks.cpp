// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "unpack.h"
#include <QDate>
#include <QImageReader>
#include <QRegularExpression>
#include <functional>

namespace {
// Les suffixes qu'une étude peut porter. Partagés par l'import d'un fichier et celui
// d'un dossier : le nom de l'étude se déduit du même suffixe qui l'a fait retenir.
const QStringList &readableStudySuffixes() {
    static const QStringList suffixes{".pgn", ".pgn.gz", ".pgn.zst", ".pgn.bz2", ".pgn.xz", ".pgn.zstd"};
    return suffixes;
}
// Un recueil accepte en plus les bases d'En Croissant, de SCID et de ChessBase. Un
// répertoire, non : neuf millions de parties fondues dans un arbre de préparation n'en
// sont pas un.
const QStringList &readableCollectionSuffixes() {
    static const QStringList suffixes = readableStudySuffixes() + QStringList{".db3", ".si4", ".si5", ".cbh", ".2cbh", ".cbv"};
    return suffixes;
}
// Les bases des autres logiciels : l'explorateur les montre pour dire pourquoi elles ne
// s'ouvrent pas, au lieu de les taire et de laisser croire au dossier vide. Les .sg et
// .sn d'une base SCID n'y figurent pas : c'est son index (.si4, .si5) qui la représente, comme le .cbh
// une base ChessBase.
const QStringList &foreignBaseSuffixes() {
    static const QStringList suffixes{".cbf", ".pdb"};
    return suffixes;
}
const QStringList &bookSuffixes() {
    static const QStringList suffixes{".pdf", ".epub", ".html", ".htm", ".xhtml", ".txt"};
    return suffixes;
}
bool endsWithAny(const QString &lowercaseName, const QStringList &suffixes) {
    return std::any_of(suffixes.cbegin(), suffixes.cend(),
                       [&lowercaseName](const QString &s) { return lowercaseName.endsWith(s); });
}
} // namespace
#include <QDirIterator>
#include <QSaveFile>
#include <QStandardPaths>
#include <QtConcurrent>

namespace {
void require(bool ok, const QString &error) {
    if (!ok)
        throw std::runtime_error(error.toStdString());
}
} // namespace

QVariantMap Controller::repertoireTask() const {
    auto result = repertoireTask_;
    result["positions"] = repertoireProgress_->load();
    return result;
}

void Controller::initRepertoires() {
    repertoiresEnabled_ = true;
    repertoirePoll_.setInterval(100);
    connect(&repertoirePoll_, &QTimer::timeout, this, &Controller::repertoireTaskChanged);
    connect(&repertoireReader_, &QFutureWatcher<RepertoireResult>::finished, this, [this] {
        repertoireReadActive_ = false;
        const auto result = repertoireReader_.result();
        if (result.generation == repertoireGeneration_ && !result.canceled) {
            if (result.error.isEmpty()) {
                plannedMoves_.clear();
                repertoires_ = result.overview["list"].toList();
                repertoireState_ = result.overview["detail"].toMap();
                selectedRepertoire_ = repertoireState_["id"].toLongLong();
            }
            repertoireState_["loading"] = false;
            repertoireState_["error"] = result.error;
            refreshRepertoires(false);
        }
        if (repertoireReadPending_ && repertoiresEnabled_)
            startRepertoireRead();
    });
    connect(&repertoireWriter_, &QFutureWatcher<RepertoireResult>::finished, this, [this] {
        const auto result = repertoireWriter_.result();
        repertoirePoll_.stop();
        busy_ = false;
        repertoireTask_["running"] = false;
        repertoireTask_["canceled"] = result.canceled;
        repertoireTask_["error"] = result.error;
        repertoireTask_["status"] = result.canceled ? "Traitement annulé. Aucun ajout partiel conservé."
                                    : result.error.isEmpty() ? result.message
                                                             : "Traitement interrompu.";
        emit busyChanged();
        emit repertoireTaskChanged();
        if (!result.error.isEmpty())
            emit message(result.error, true);
        else if (!result.canceled) {
            if (result.selected)
                selectedRepertoire_ = result.selected;
            if (!result.pgn.isEmpty()) {
                analysisQueue_.enqueue(result.pgn, result.config, true);
                emit showAnalysisQueue();
            } else
                emit message(result.message);
        }
        refreshRepertoires();
    });
}

void Controller::startRepertoireRead() {
    const auto path = db_->path();
    const auto id = selectedRepertoire_;
    const auto generation = repertoireGeneration_;
    const auto canceled = std::make_shared<std::atomic_bool>(false);
    cancelRepertoireRead_ = canceled;
    repertoireReadActive_ = true;
    repertoireReadPending_ = false;
    repertoireReader_.setFuture(QtConcurrent::run([path, id, generation, canceled] {
        RepertoireResult result;
        result.generation = generation;
        try {
            if (!canceled->load()) {
                t64::Database db(path);
                result.overview = db.repertoireOverview(id, canceled);
            }
        } catch (const std::exception &e) {
            result.error = QString::fromUtf8(e.what());
        }
        result.canceled = canceled->load();
        return result;
    }));
}

void Controller::cancelRepertoireOverview() {
    ++repertoireGeneration_;
    if (cancelRepertoireRead_)
        cancelRepertoireRead_->store(true);
    repertoireReadPending_ = false;
    repertoireState_["loading"] = false;
    repertoireState_["gapsLoaded"] = false;
    repertoireState_["gaps"] = QVariantList();
    repertoireState_["weaknesses"] = QVariantList();
    repertoireState_["error"] = "Actualisation annulée. Utilisez Actualiser pour recalculer.";
    emit repertoiresChanged();
}

void Controller::reloadRepertoires() {
    refreshRepertoires();
}

void Controller::startRepertoireTask(
    const QString &operation,
    std::function<RepertoireResult(t64::Database &, const t64::RepertoireProgress &)> work) {
    require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
    const auto path = db_->path();
    const auto canceled = std::make_shared<std::atomic_bool>(false);
    const auto progress = std::make_shared<std::atomic<qint64>>(0);
    cancelTask_ = canceled;
    repertoireProgress_ = progress;
    repertoireTask_ = {{"running", true}, {"status", operation}, {"canceled", false}};
    busy_ = true;
    emit busyChanged();
    emit repertoireTaskChanged();
    repertoirePoll_.start();
    repertoireWriter_.setFuture(QtConcurrent::run([path, canceled, progress, work = std::move(work)] {
        RepertoireResult result;
        try {
            require(!canceled->load(), "Traitement du répertoire annulé.");
            t64::Database db(path);
            result = work(db, [canceled, progress](qint64 count) {
                progress->store(count);
                return !canceled->load();
            });
            // Once a transaction/file is committed, a late cancel must not report a rollback.
        } catch (const std::exception &e) {
            if (canceled->load())
                result.canceled = true;
            else
                result.error = QString::fromUtf8(e.what());
        }
        return result;
    }));
}

void Controller::createRepertoire(const QString &name, bool white) {
    try {
        const auto game = game_;
        const auto model = dirty_ ? 0 : gameId_;
        startRepertoireTask(tr("Création du répertoire…"),
                            [name, white, game, model](auto &db, const auto &progress) {
                                RepertoireResult result;
                                result.selected = db.createRepertoire(name, white, game, progress, model);
                                result.message = tr("Répertoire créé depuis l’étude et ses variantes.");
                                return result;
                            });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::addStudyToRepertoire(qint64 id) {
    try {
        const auto game = game_;
        const auto model = dirty_ ? 0 : gameId_;
        startRepertoireTask(tr("Fusion de l’étude…"), [id, game, model](auto &db, const auto &progress) {
            db.addToRepertoire(id, game, model, progress);
            RepertoireResult result;
            result.selected = id;
            result.message = tr("L’étude et ses variantes ont été fusionnées dans le répertoire.");
            return result;
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::importRepertoire(qint64 id, const QString &url, bool white) {
    try {
        const auto path = localPath(url);
        // Sans étude choisie, le fichier en crée une, nommée d'après lui : exiger d'en
        // avoir créé une au préalable n'apportait rien qu'une étape de plus.
        startRepertoireTask(tr("Import du répertoire…"), [id, path, white](auto &db, const auto &progress) {
            auto target = id;
            if (target <= 0) {
                auto name = QFileInfo(path).fileName();
                for (const auto &suffix : readableStudySuffixes())
                    if (name.endsWith(suffix, Qt::CaseInsensitive)) {
                        name.chop(suffix.size());
                        break;
                    }
                target = db.createRepertoire(name.isEmpty() ? QStringLiteral("Étude") : name, white,
                                             t64::Game{}, progress);
            }
            int count = 0;
            try {
                count =
                    db.importRepertoirePgn(target, t64::unpackIfCompressed(path, 16 * 1024 * 1024), progress);
            } catch (const std::exception &) {
                // L'étude naît avant la lecture : un fichier illisible laisserait
                // sinon une coquille vide derrière lui.
                if (target != id)
                    try {
                        db.deleteRepertoire(target);
                    } catch (const std::exception &) {
                    }
                throw;
            }
            RepertoireResult result;
            result.selected = target;
            result.message = tr("%1 partie(s) ajoutée(s), avec variantes et transpositions.").arg(count);
            return result;
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::importRepertoireFolder(const QString &url, bool white) {
    try {
        const auto root = localPath(url);
        startRepertoireTask(tr("Import du dossier d’études…"), [root, white](auto &db, const auto &progress) {
            // En Croissant et Pawn Appétit rangent chaque répertoire dans son propre PGN,
            // souvent répartis en sous-dossiers. On reprend l'arborescence telle quelle :
            // un répertoire par fichier, nommé d'après son chemin relatif.
            // On compare les suffixes soi-même : les filtres de QDirIterator ignorent la
            // casse sous Windows et la respectent ailleurs, si bien qu'un « .PGN » passait
            // d'un système à l'autre. Et on retient au passage les bases d'un autre
            // logiciel, pour pouvoir dire ce qu'il y a plutôt que « rien trouvé ».
            const auto &readable = readableStudySuffixes();
            static const QStringList foreignBases{".db3", ".sg4", ".sg5", ".cbh", ".cbv", ".scid", ".sqlite"};
            QStringList files;
            QSet<QString> foreign;
            int visited = 0;
            QDirIterator walk(root, QDir::Files, QDirIterator::Subdirectories);
            while (walk.hasNext() && files.size() < 500 && ++visited <= 20000) {
                const auto path = walk.next();
                const auto name = QFileInfo(path).fileName().toLower();
                const auto matches = [&name](const QStringList &suffixes) {
                    return std::any_of(suffixes.cbegin(), suffixes.cend(),
                                       [&name](const QString &s) { return name.endsWith(s); });
                };
                if (matches(readable))
                    files << path;
                else if (matches(foreignBases))
                    foreign.insert(QFileInfo(name).suffix());
            }
            if (files.isEmpty() && !foreign.isEmpty()) {
                auto kinds = QStringList(foreign.cbegin(), foreign.cend());
                kinds.sort();
                require(false, tr("Ce dossier ne contient que des bases %1, que Trait64 ne lit pas "
                                  "encore. Exportez-les en PGN depuis votre logiciel.")
                                   .arg(kinds.join(", ")));
            }
            require(!files.isEmpty(), "Aucun fichier de parties dans ce dossier, ni dans ses "
                                      "sous-dossiers (PGN, au besoin compressé).");
            files.sort();
            const QDir base(root);
            RepertoireResult result;
            int created = 0, games = 0;
            QStringList refused;
            for (const auto &file : files) {
                auto name = base.relativeFilePath(file);
                // On retire le suffixe reconnu en entier : ne couper que la dernière
                // extension laissait « Française.pgn » comme nom d'une étude compressée.
                for (const auto &suffix : readable)
                    if (name.endsWith(suffix, Qt::CaseInsensitive)) {
                        name.chop(suffix.size());
                        break;
                    }
                // Un fichier illisible ne doit pas emporter la migration entière : on le met
                // de côté et on le nomme à la fin. Le répertoire naît avant la lecture, donc
                // un échec laisserait une coquille vide derrière lui : on la retire.
                qint64 id = 0;
                try {
                    id = db.createRepertoire(name, white, t64::Game{}, progress);
                    // 16 Mio dépliés : la même limite que l'import d'un fichier seul.
                    games +=
                        db.importRepertoirePgn(id, t64::unpackIfCompressed(file, 16 * 1024 * 1024), progress);
                    result.selected = id;
                    ++created;
                } catch (const std::exception &) {
                    if (id)
                        try {
                            db.deleteRepertoire(id);
                        } catch (const std::exception &) {
                        }
                    refused << name;
                }
            }
            require(created > 0, "Aucun fichier de ce dossier n’a pu être lu comme répertoire.");
            result.message = tr("%1 répertoire(s) créé(s), %2 partie(s) lue(s).").arg(created).arg(games);
            if (!refused.isEmpty())
                result.message += tr(" Laissés de côté : %1.").arg(refused.join(", "));
            return result;
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::exportRepertoire(qint64 id, const QString &url) {
    try {
        const auto path = localPath(url);
        startRepertoireTask(tr("Export du répertoire…"), [id, path](auto &db, const auto &progress) {
            db.validateOutputPath(path);
            const auto game = db.exportRepertoire(id, progress);
            const auto bytes = QByteArray::fromStdString(game.pgn());
            require(progress(game.nodes.size()), "Export annulé.");
            QSaveFile output(path);
            require(output.open(QIODevice::WriteOnly), output.errorString());
            require(output.write(bytes) == bytes.size(), output.errorString());
            require(progress(game.nodes.size()), "Export annulé.");
            require(output.commit(), output.errorString());
            RepertoireResult result;
            result.message =
                "Répertoire exporté en PGN. Les transpositions sont signalées dans les commentaires.";
            return result;
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::analyseRepertoire(qint64 id, int milliseconds, int profile) {
    try {
        require(analysisQueue_.state()["ready"].toBool(), "La file d’analyses n’est pas encore disponible.");
        const auto config = analysisConfig(milliseconds, profile);
        startRepertoireTask(tr("Préparation de l’analyse du répertoire…"),
                            [id, config](auto &db, const auto &progress) {
                                const auto game = db.exportRepertoire(id, progress);
                                RepertoireResult result;
                                result.pgn = QString::fromStdString(game.pgn());
                                require(progress(game.nodes.size()), "Analyse annulée.");
                                result.config = config;
                                result.message = tr("Copie du répertoire transmise à la file d’analyses.");
                                return result;
                            });
    } catch (const std::exception &e) {
        fail(e);
    }
}

QString Controller::studyCollectionName(const QString &path) {
    auto name = QFileInfo(path).fileName();
    for (const auto &suffix : readableCollectionSuffixes())
        if (name.endsWith(suffix, Qt::CaseInsensitive)) {
            name.chop(suffix.size());
            break;
        }
    return name.isEmpty() ? QStringLiteral("Recueil") : name;
}
void Controller::importStudyCollection(const QString &url) {
    try {
        const auto path = localPath(url);
        require(QFileInfo(path).isFile(), "Fichier introuvable.");
        const auto name = studyCollectionName(path);
        // Deux fichiers du même nom dans deux dossiers sont deux recueils : sans le
        // dossier dans l'identifiant, le second se versait dans le premier.
        auto slug = "study:" + name.toLower();
        for (const auto &row : db_->sources()) {
            const auto other = row.toMap();
            if (other["slug"].toString() == slug && other["source"].toString() != path &&
                !other["source"].toString().isEmpty())
                slug += ":" + QFileInfo(path).dir().dirName().toLower();
        }
        // Un recueil est une base de la bibliothèque, marquée pour que l'onglet Études
        // la montre : les parties restent séparées, parcourables et analysables, au lieu
        // d'être fondues dans un seul arbre de positions comme un répertoire. Le chemin
        // du fichier est gardé : c'est lui que l'explorateur reconnaît.
        const QVariantMap source{{"id", slug}, {"title", name}, {"kind", "study"}, {"source", path}};
        if (path.endsWith(".pgn", Qt::CaseInsensitive) || path.endsWith(".db3", Qt::CaseInsensitive) ||
            path.endsWith(".si4", Qt::CaseInsensitive) || path.endsWith(".si5", Qt::CaseInsensitive) ||
            path.endsWith(".cbh", Qt::CaseInsensitive) || path.endsWith(".2cbh", Qt::CaseInsensitive) ||
            path.endsWith(".cbv", Qt::CaseInsensitive)) {
            importSourceFile(url, source);
            return;
        }
        // Compressé : on le déplie dans un fichier temporaire, que l'import lit comme un
        // PGN ordinaire. Le fichier d'origine n'est pas touché.
        const auto bytes = t64::unpackIfCompressed(path, 64 * 1024 * 1024);
        auto unpacked = std::make_shared<QTemporaryFile>(QDir::tempPath() + "/trait64-XXXXXX.pgn");
        require(unpacked->open(), unpacked->errorString());
        require(unpacked->write(bytes) == bytes.size(), unpacked->errorString());
        unpacked->flush();
        unpackedStudy_ = unpacked; // tenu le temps de l'import, que le lecteur fait à part
        importSourceFile(QUrl::fromLocalFile(unpacked->fileName()).toString(), source);
    } catch (const std::exception &e) {
        fail(e);
    }
}

QVariantList Controller::studyCollections() const {
    QVariantList recueils;
    // La liste tenue par refreshLibrary : l'onglet Études la lit plusieurs fois par affichage.
    for (const auto &row : sources_) {
        const auto source = row.toMap();
        // Les recueils de l'onglet Études et les PGN importés sous une étiquette : les uns
        // comme les autres se parcourent, se rangent et se suppriment ici.
        if (source["kind"].toString() == "study" || source["kind"].toString() == "import")
            recueils.append(source);
    }
    return recueils;
}
QVariantList Controller::studyGames(qint64 sourceId) const {
    try {
        // Les chapitres dans leur ordre : celui du fichier, puis celui qu'on a choisi. Le
        // plafond évite qu'un fichier de dix mille parties remplisse le panneau.
        return db_->sourceChapters(sourceId, 2000);
    } catch (const std::exception &) {
        return {};
    }
}

qint64 Controller::addStudyChapter(qint64 source, const QString &title, const QString &from,
                                   const QString &data) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        const auto name = title.simplified().left(200);
        std::vector<t64::Game> games;
        if (from == "current") {
            games.push_back(game_);
        } else if (from == "fen") {
            games.emplace_back(data.trimmed().toStdString());
        } else if (from == "pgn") {
            auto text = data.trimmed();
            // Un fichier glissé ou choisi plutôt que du texte collé.
            if (text.startsWith("file:")) {
                QFile file(localPath(text));
                require(file.size() < 64 * 1024 * 1024, "Fichier trop volumineux pour un ajout de chapitres.");
                require(file.open(QIODevice::ReadOnly), "Lecture du fichier impossible.");
                text = QString::fromUtf8(file.readAll());
            }
            games = t64::parsePgn(text.toStdString(), 500);
            require(!games.empty(), "Aucune partie lisible dans ce PGN.");
        } else {
            games.emplace_back();
        }
        // Un chapitre vierge ou une position n'a pas de joueurs : « Blancs — Noirs », les
        // noms par défaut d'une partie, se liraient comme son titre.
        if (from == "blank" || from == "fen" || from.isEmpty())
            for (auto &game : games) {
                game.tags["White"] = "?";
                game.tags["Black"] = "?";
            }
        qint64 first = 0;
        // Une partie déjà dans l'étude n'y entre pas deux fois : le compte dit ce qui change.
        QSet<qint64> added;
        for (size_t i = 0; i < games.size(); ++i) {
            auto &game = games[i];
            // Le titre donné nomme le chapitre ; plusieurs parties gardent le leur, numérotées
            // à défaut.
            if (!name.isEmpty())
                game.tags["Event"] = (games.size() == 1 ? name : name + " " + QString::number(i + 1)).toStdString();
            else if (game.tags["Event"].empty() || game.tags["Event"] == "?")
                game.tags["Event"] = tr("Chapitre").toStdString();
            const auto id = db_->addChapter(source, game);
            added.insert(id);
            if (!first)
                first = id;
        }
        syncStudyFile(source);
        refreshLibrary();
        emit message(tr("%n chapitre(s) ajouté(s).", nullptr, int(added.size())));
        return first;
    } catch (const std::exception &e) {
        fail(e);
    }
    return 0;
}

namespace {
// Le titre d'un chapitre : son nom (balise Event), précédé des joueurs quand ils sont connus.
QString chapterTitle(const QVariantMap &row) {
    const auto known = [](const QString &v) { return !v.isEmpty() && v != "?"; };
    const auto white = row["white"].toString(), black = row["black"].toString(), event = row["event"].toString();
    QString title = known(white) || known(black) ? white + " – " + black : QString();
    if (known(event))
        title = title.isEmpty() ? event : title + " · " + event;
    return title.isEmpty() ? QObject::tr("Chapitre") : title;
}
} // namespace

void Controller::updateStudyNav(bool force) {
    if (!force && gameId_ == navGame_)
        return;
    navGame_ = gameId_;
    QVariantMap nav;
    try {
        const auto source = db_->studyOf(gameId_, studyHint_);
        if (source > 0) {
            QVariantList chapters;
            int index = -1;
            for (const auto &value : db_->sourceChapters(source, 2000)) {
                const auto row = value.toMap();
                if (row["id"].toLongLong() == gameId_)
                    index = int(chapters.size());
                chapters << QVariantMap{{"id", row["id"]}, {"title", chapterTitle(row)}};
            }
            QString title;
            for (const auto &value : sources_)
                if (value.toMap()["id"].toLongLong() == source)
                    title = value.toMap()["title"].toString();
            // Une partie seule dans son recueil n'a pas de chapitre voisin : pas de barre.
            if (index >= 0 && chapters.size() > 1)
                nav = {{"source", source}, {"title", title}, {"chapters", chapters}, {"index", index}};
        }
    } catch (const std::exception &) {
    }
    if (nav != studyNav_) {
        studyNav_ = nav;
        emit studyNavChanged();
    }
}

void Controller::openStudyChapter(qint64 source, qint64 game) {
    studyHint_ = source;
    loadGame(game);
    updateStudyNav(true);
}

void Controller::gotoStudyChapter(qint64 game) {
    try {
        if (game <= 0 || game == gameId_)
            return;
        require(!trainingActive(), "Terminez l’entraînement avant de changer de chapitre.");
        require(!busy_, "Attendez la fin du traitement.");
        studyHint_ = studyNav_.value("source").toLongLong();
        // Déjà ouvert dans un autre onglet : on y va plutôt que de l'ouvrir deux fois.
        for (int i = 0; i < int(studies_.size()); ++i)
            if (i != activeTab_ && studies_[i].position.id == game) {
                loadGame(game);
                return;
            }
        // Comme sur Lichess, le chapitre quitté garde ce qu'on y a écrit.
        if (dirty_ && gameId_ > 0) {
            db_->save(game_, gameId_);
            dirty_ = false;
            syncStudyFile(studyHint_);
        }
        auto next = db_->load(game);
        checkpoint();
        cancelReview();
        stopPlaying();
        adoptGame(std::move(next), game);
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::stepStudyChapter(int delta) {
    const auto chapters = studyNav_.value("chapters").toList();
    const int next = studyNav_.value("index", -1).toInt() + delta;
    if (next >= 0 && next < chapters.size())
        gotoStudyChapter(chapters[next].toMap()["id"].toLongLong());
}

void Controller::syncStudyFile(qint64 source) {
    if (source <= 0)
        return;
    try {
        const auto path = db_->sourceFile(source);
        if (path.isEmpty() || !QFileInfo(QFileInfo(path).absolutePath()).isDir())
            return;
        QSaveFile out(path);
        require(out.open(QIODevice::WriteOnly), "Écriture du fichier de l’étude impossible.");
        db_->exportSource(out, source);
        require(out.commit(), "Écriture du fichier de l’étude impossible.");
    } catch (const std::exception &e) {
        fail(e);
    }
}

QString Controller::placeStudyInFolder(qint64 source, const QString &folder) {
    try {
        const auto parent = localPath(folder);
        require(QFileInfo(parent).isDir(), "Dossier introuvable.");
        QString title;
        for (const auto &value : db_->sources())
            if (value.toMap()["id"].toLongLong() == source)
                title = value.toMap()["title"].toString();
        require(!title.isEmpty(), "Étude introuvable.");
        // Un nom de fichier sûr, tiré du titre ; « (2) », « (3) »… si le nom est pris.
        auto base = title;
        base.replace(QRegularExpression(R"([/\\:*?"<>|\x00-\x1f])"), "-");
        base = base.simplified().left(120);
        if (base.isEmpty() || base == "." || base == "..")
            base = tr("Étude");
        auto path = parent + "/" + base + ".pgn";
        for (int n = 2; QFileInfo::exists(path); ++n)
            path = parent + "/" + base + QString(" (%1).pgn").arg(n);
        QSaveFile out(path);
        require(out.open(QIODevice::WriteOnly), "Création du fichier impossible : droits insuffisants ?");
        db_->exportSource(out, source);
        require(out.commit(), "Création du fichier impossible : droits insuffisants ?");
        db_->linkSourceFile(source, path);
        refreshLibrary();
        emit message(tr("Étude rangée dans l’explorateur : ") + QFileInfo(path).fileName());
        return path;
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}

QVariantList Controller::studyFolders() const {
    QVariantList rows;
    QString top;
    try {
        top = localPath(settings_.value("studyFolder").toString());
    } catch (const std::exception &) {
        return rows;
    }
    if (top.isEmpty() || !QFileInfo(top).isDir())
        return rows;
    const QDir root(top);
    rows << QVariantMap{{"path", top}, {"label", root.dirName()}};
    // Trois niveaux suffisent à un classement d'études ; au-delà, l'explorateur est là.
    QDirIterator it(top, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDirIterator::Subdirectories);
    QStringList found;
    // Un dossier d'études placé trop haut (le dossier personnel) ne doit pas tout parcourir.
    for (int seen = 0; it.hasNext() && found.size() < 300 && seen < 5000; ++seen) {
        const auto path = it.next();
        const auto relative = root.relativeFilePath(path);
        if (relative.count('/') < 3 && !relative.startsWith('.') && !relative.contains("/."))
            found << path;
    }
    found.sort(Qt::CaseInsensitive);
    for (const auto &path : std::as_const(found))
        rows << QVariantMap{{"path", path}, {"label", root.dirName() + " / " + root.relativeFilePath(path)}};
    return rows;
}

qint64 Controller::createStudyCollection(const QString &name, const QString &folder) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        const auto title = name.simplified().left(200);
        require(!title.isEmpty(), "Donnez un nom à l’étude.");
        const auto source = db_->createCollection(title);
        t64::Game first;
        first.tags["White"] = first.tags["Black"] = "?";
        first.tags["Event"] = tr("Chapitre 1").toStdString();
        first.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
        db_->addChapter(source, first);
        if (!folder.isEmpty())
            placeStudyInFolder(source, folder);
        else
            refreshLibrary();
        return source;
    } catch (const std::exception &e) {
        fail(e);
    }
    return 0;
}

void Controller::renameStudyChapter(qint64 game, const QString &title) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        const auto name = title.simplified().left(200);
        require(!name.isEmpty(), "Donnez un titre au chapitre.");
        // Le chapitre ouvert dans Analyse : son en-tête suit, sans perdre les coups en cours.
        // Seul l'en-tête enregistré change : des coups pas encore enregistrés le restent.
        auto stored = db_->load(game);
        stored.tags["Event"] = name.toStdString();
        db_->save(stored, game);
        syncStudyFile(db_->studyOf(game, studyHint_));
        if (game == gameId_) {
            game_.tags["Event"] = name.toStdString();
            refresh();
        }
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::moveStudyChapter(qint64 source, qint64 game, int delta) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        if (db_->moveChapter(source, game, delta)) {
            syncStudyFile(source);
            emit libraryChanged();
            updateStudyNav(true);
        }
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::removeStudyChapter(qint64 source, qint64 game) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        const bool trashed = db_->removeChapter(source, game);
        syncStudyFile(source);
        refreshLibrary();
        emit message(trashed ? tr("Chapitre retiré : la partie est dans la corbeille de la bibliothèque.")
                             : tr("Chapitre retiré de l’étude."));
    } catch (const std::exception &e) {
        fail(e);
    }
}

QVariantMap Controller::studyImages() const {
    QVariantMap images;
    for (auto it = studyImages_.cbegin(); it != studyImages_.cend(); ++it)
        images.insert(it.key(), QUrl::fromLocalFile(it.value()).toString());
    return images;
}

void Controller::loadStudyImages() {
    studyImages_.clear();
    const auto stored = settings_.value("studyImages").toMap();
    for (auto it = stored.cbegin(); it != stored.cend(); ++it) {
        const auto path = dataPath_ + "/study-images/" + QFileInfo(it.value().toString()).fileName();
        if (QFileInfo::exists(path))
            studyImages_.insert(it.key(), path);
    }
}

void Controller::setStudyImage(const QString &key, const QString &url) {
    try {
        static const QRegularExpression valid("^[cr][0-9]{1,18}$");
        require(valid.match(key).hasMatch(), "Étude inconnue.");
        const auto old = studyImages_.value(key);
        QString stored;
        if (!url.isEmpty()) {
            QImageReader reader(localPath(url));
            reader.setAutoTransform(true);
            require(reader.canRead(), "Image illisible : choisissez un PNG, un JPEG ou un WebP.");
            const auto size = reader.size();
            require(!size.isValid() || qint64(size.width()) * size.height() <= 80'000'000,
                    "Image trop grande.");
            // Réduite à la taille d'une vignette : l'original peut peser des mégaoctets et
            // serait relu à chaque affichage de la liste.
            if (size.isValid() && (size.width() > 640 || size.height() > 640))
                reader.setScaledSize(size.scaled(640, 640, Qt::KeepAspectRatio));
            const auto image = reader.read();
            require(!image.isNull(), "Image illisible : " + reader.errorString());
            QDir().mkpath(dataPath_ + "/study-images");
            const bool alpha = image.hasAlphaChannel();
            stored = dataPath_ + "/study-images/" + key + "-" +
                     QString::number(QDateTime::currentMSecsSinceEpoch()) + (alpha ? ".png" : ".jpg");
            require(image.save(stored, alpha ? "PNG" : "JPG", alpha ? -1 : 88), "Enregistrement de l’image impossible.");
            studyImages_.insert(key, stored);
        } else {
            studyImages_.remove(key);
        }
        if (!old.isEmpty() && old != stored)
            QFile::remove(old);
        QVariantMap names;
        for (auto it = studyImages_.cbegin(); it != studyImages_.cend(); ++it)
            names.insert(it.key(), QFileInfo(it.value()).fileName());
        settings_.setValue("studyImages", names);
        emit studyImagesChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

QVariantList Controller::searchStudyComments(const QString &text) const {
    const auto wanted = text.simplified();
    if (wanted.size() < 2)
        return {};
    try {
        auto rows =
            db_->search({}, {}, false, {}, false, {{"studies", true}, {"comment", wanted}, {"limit", 200}});
        // L'extrait : le premier commentaire qui contient le texte, coupé autour.
        static const QRegularExpression braces("\\{([^}]*)\\}");
        for (auto &row : rows) {
            auto map = row.toMap();
            const auto pgn = QString::fromStdString(db_->load(map["id"].toLongLong()).pgn());
            for (auto it = braces.globalMatch(pgn); it.hasNext();) {
                const auto comment = it.next().captured(1).simplified();
                const int at = comment.indexOf(wanted, 0, Qt::CaseInsensitive);
                if (at < 0)
                    continue;
                const int from = std::max(0, at - 60);
                map["excerpt"] = (from ? "…" : "") + comment.mid(from, wanted.size() + 120) +
                                 (from + wanted.size() + 120 < comment.size() ? "…" : "");
                break;
            }
            row = map;
        }
        return rows;
    } catch (const std::exception &) {
        return {};
    }
}
void Controller::openStudyLink(const QString &title) {
    const auto wanted = title.simplified();
    const auto same = [&](const QString &name) {
        return name.simplified().compare(wanted, Qt::CaseInsensitive) == 0;
    };
    qint64 found = 0;
    try {
        for (const auto &row :
             db_->search(wanted, {}, false, {}, false, {{"studies", true}, {"limit", 200}})) {
            const auto event = row.toMap()["event"].toString();
            if (same(event) || same(event.section('/', -1))) {
                found = row.toMap()["id"].toLongLong();
                break;
            }
        }
        if (!found)
            for (const auto &source : studyCollections())
                if (same(source.toMap()["title"].toString())) {
                    const auto games = studyGames(source.toMap()["id"].toLongLong());
                    if (!games.isEmpty())
                        found = games.first().toMap()["id"].toLongLong(); // le premier chapitre
                    break;
                }
    } catch (const std::exception &) {
    }
    if (found)
        loadGame(found);
    else
        emit message(tr("Aucune étude ni aucun chapitre ne s’appelle « %1 ».").arg(wanted), true);
}
QVariantMap Controller::browseStudies(const QString &path) const {
    // L'explorateur d'un seul dossier à la fois : la liste complète d'une arborescence
    // d'études se compte en milliers de fichiers, et personne ne la lit d'un bloc.
    QVariantMap view{{"path", QString()}, {"parent", QString()}, {"entries", QVariantList()}};
    QString wanted;
    try {
        wanted = localPath(path.isEmpty() ? settings_.value("studyFolder").toString() : path);
    } catch (const std::exception &) {
        return view;
    }
    const QFileInfo info(wanted);
    if (wanted.isEmpty() || !info.isDir() || !info.isReadable())
        return view;
    const QDir dir(info.absoluteFilePath());
    view["path"] = dir.absolutePath();
    if (!dir.isRoot())
        view["parent"] = QFileInfo(dir.absolutePath()).absolutePath();
    // Ce qui est déjà lu, repéré par le chemin : l'explorateur distingue le fichier
    // importé du fichier qui attend.
    QHash<QString, QVariantMap> known;
    for (const auto &row : db_->sources()) {
        const auto source = row.toMap();
        if (source["kind"].toString() == "study" && !source["source"].toString().isEmpty())
            known.insert(source["source"].toString(), source);
    }
    QVariantList entries;
    // Un dossier de téléchargements en compte des milliers : au-delà, la liste ne se lit
    // plus et sa construction fige la fenêtre. On s'arrête, et on le dit.
    constexpr int shown = 2000;
    // Les dossiers d'abord : c'est l'ordre de lecture d'un explorateur.
    for (const auto &child : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (entries.size() >= shown)
            break;
        entries << QVariantMap{
            {"name", child.fileName()}, {"path", child.absoluteFilePath()}, {"folder", true}};
    }
    for (const auto &child : dir.entryInfoList(QDir::Files, QDir::Name)) {
        if (entries.size() >= shown)
            break;
        const auto lowercase = child.fileName().toLower();
        const bool readable = endsWithAny(lowercase, readableCollectionSuffixes());
        if (!readable && !endsWithAny(lowercase, foreignBaseSuffixes()))
            continue;
        const auto collection = known.value(child.absoluteFilePath());
        entries << QVariantMap{{"name", child.fileName()},
                               {"path", child.absoluteFilePath()},
                               {"folder", false},
                               {"readable", readable},
                               {"size", child.size()},
                               {"sourceId", collection.value("id", 0)},
                               {"games", collection.value("games", 0)}};
    }
    view["entries"] = entries;
    view["truncated"] = entries.size() >= shown;
    return view;
}

qint64 Controller::openStudyFile(const QString &url) {
    try {
        const auto path = localPath(url);
        require(QFileInfo(path).isFile(), "Fichier introuvable.");
        require(endsWithAny(path.toLower(), readableCollectionSuffixes()),
                "Trait64 ne lit pas encore ce format : exportez le fichier en PGN depuis le "
                "logiciel qui l’a produit.");
        for (const auto &row : db_->sources()) {
            const auto source = row.toMap();
            // Déjà lu : on montre le recueil au lieu de relire le fichier et d'en
            // doubler les parties.
            if (source["kind"].toString() == "study" && source["source"].toString() == path)
                return source["id"].toLongLong();
        }
        importStudyCollection(QUrl::fromLocalFile(path).toString());
    } catch (const std::exception &e) {
        fail(e);
    }
    return 0;
}

void Controller::createStudyFolder(const QString &parent, const QString &name) {
    try {
        const auto path = localPath(parent);
        require(QFileInfo(path).isDir(), "Dossier introuvable.");
        const auto clean = name.trimmed();
        require(!clean.isEmpty(), "Donnez un nom au dossier.");
        // Un nom de dossier, pas un chemin : « ../ » irait écrire ailleurs.
        require(clean == QFileInfo(clean).fileName() && clean != "." && clean != "..",
                "Le nom ne peut pas contenir de chemin.");
        require(!QFileInfo::exists(path + "/" + clean), "Ce dossier existe déjà.");
        require(QDir(path).mkdir(clean), "Création impossible : droits insuffisants ?");
        emit message(tr("Dossier créé : ") + clean);
    } catch (const std::exception &e) {
        fail(e);
    }
}

namespace {
// Un nom de fichier ou de dossier, pas un chemin : « ../ » irait écrire ailleurs.
void requirePlainName(const QString &name) {
    if (name.isEmpty())
        throw std::runtime_error("Donnez un nom.");
    if (name != QFileInfo(name).fileName() || name == "." || name == ".." || name.contains('\\'))
        throw std::runtime_error("Le nom ne peut pas contenir de chemin.");
}
} // namespace

namespace {
// L'arbre à plat d'un dossier : une ligne par entrée visible, avec sa profondeur. La liste se
// déroule dossier par dossier — seuls ceux qu'on a ouverts sont lus — sauf pendant une
// recherche, qui descend partout et ne garde que ce qui correspond. `describe` complète la
// ligne d'un fichier, ou rend faux pour le taire.
QVariantList fileTree(const QString &top, const QStringList &expanded, const QString &search,
                      const std::function<bool(const QFileInfo &, QVariantMap &)> &describe) {
    QVariantList rows;
    if (top.isEmpty() || !QFileInfo(top).isDir())
        return rows;
    const QSet<QString> open(expanded.cbegin(), expanded.cend());
    const auto needle = search.trimmed().toLower();
    constexpr int shown = 3000;
    int visited = 0;
    // Rend vrai si le dossier contient de quoi s'afficher pendant une recherche.
    const std::function<bool(const QString &, int)> walk = [&](const QString &folder, int depth) {
        bool any = false;
        const QDir dir(folder);
        for (const auto &child : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
            if (rows.size() >= shown || ++visited > 20000 || depth > 24)
                break;
            const auto path = child.absoluteFilePath();
            const bool matches = !needle.isEmpty() && child.fileName().toLower().contains(needle);
            const bool unfolded = needle.isEmpty() ? open.contains(path) : true;
            const int at = rows.size();
            rows << QVariantMap{
                {"name", child.fileName()}, {"path", path},
                {"folder", true},           {"depth", depth},
                {"expanded", unfolded},     {"modified", child.lastModified().toString("yyyy-MM-dd HH:mm")}};
            // Un lien symbolique vers un dossier parent tournerait sans fin.
            const bool inside = unfolded && !child.isSymLink() ? walk(path, depth + 1) : false;
            if (!needle.isEmpty() && !matches && !inside)
                rows.resize(at); // rien dessous ne correspond : le dossier ne s'affiche pas
            else
                any = true;
        }
        for (const auto &child : dir.entryInfoList(QDir::Files, QDir::Name)) {
            if (rows.size() >= shown || ++visited > 20000)
                break;
            QVariantMap row{{"name", child.fileName()}, {"path", child.absoluteFilePath()},
                            {"folder", false},          {"depth", depth},
                            {"readable", true},         {"size", child.size()}};
            if (!describe(child, row) ||
                (!needle.isEmpty() && !child.fileName().toLower().contains(needle) &&
                 !row["title"].toString().toLower().contains(needle)))
                continue;
            row["modified"] = child.lastModified().toString("yyyy-MM-dd HH:mm");
            rows << row;
            any = true;
        }
        return any;
    };
    walk(QDir(top).absolutePath(), 0);
    return rows;
}
} // namespace

QVariantList Controller::studyTree(const QString &root, const QStringList &expanded,
                                   const QString &search) const {
    QString top;
    try {
        top = localPath(root.isEmpty() ? settings_.value("studyFolder").toString() : root);
    } catch (const std::exception &) {
        return {};
    }
    QHash<QString, QVariantMap> known;
    for (const auto &row : db_->sources()) {
        const auto source = row.toMap();
        if (source["kind"].toString() == "study" && !source["source"].toString().isEmpty())
            known.insert(source["source"].toString(), source);
    }
    return fileTree(top, expanded, search, [&known](const QFileInfo &file, QVariantMap &row) {
        const auto lowercase = file.fileName().toLower();
        const bool readable = endsWithAny(lowercase, readableCollectionSuffixes());
        if (!readable && !endsWithAny(lowercase, foreignBaseSuffixes()))
            return false;
        const auto collection = known.value(file.absoluteFilePath());
        row["readable"] = readable;
        row["sourceId"] = collection.value("id", 0);
        row["games"] = collection.value("games", 0);
        return true;
    });
}

// Les livres, par le même arbre : ceux qu'on a déjà ouverts disent leur titre et leur page.
QVariantList Controller::bookTree(const QString &root, const QStringList &expanded, const QString &search) const {
    QString top;
    try {
        top = localPath(root);
    } catch (const std::exception &) {
        return {};
    }
    QHash<QString, QVariantMap> known;
    for (const auto &row : reader_->recent())
        known.insert(row.toMap()["path"].toString(), row.toMap());
    return fileTree(top, expanded, search, [&known](const QFileInfo &file, QVariantMap &row) {
        if (!endsWithAny(file.fileName().toLower(), bookSuffixes()))
            return false;
        if (const auto seen = known.constFind(file.absoluteFilePath()); seen != known.cend()) {
            row["title"] = seen->value("title");
            row["page"] = seen->value("page").toInt() + 1;
            row["pages"] = seen->value("pages");
        }
        return true;
    });
}
// Où l'on range d'ordinaire ses livres : à proposer tant qu'aucun dossier n'est choisi.
QVariantList Controller::bookPlaces() const {
    QVariantList places;
    for (const auto where : {QStandardPaths::DocumentsLocation, QStandardPaths::DownloadLocation})
        if (const auto path = QStandardPaths::writableLocation(where); QFileInfo(path).isDir())
            places << QVariantMap{{"name", QStandardPaths::displayName(where)}, {"path", path}};
    return places;
}

QStringList Controller::studyExpanded(bool books) const {
    return settings_.value(books ? "bookExpanded" : "studyExpanded").toStringList();
}
void Controller::rememberStudyExpanded(const QStringList &folders, bool books) {
    // Les dossiers disparus n'ont pas à s'accumuler d'une session à l'autre.
    QStringList kept;
    for (const auto &folder : folders)
        if (kept.size() < 500 && QFileInfo(folder).isDir())
            kept << folder;
    settings_.setValue(books ? "bookExpanded" : "studyExpanded", kept);
}

QString Controller::createStudyFile(const QString &folder, const QString &name, const QString &pgn) {
    try {
        const auto parent = localPath(folder);
        require(QFileInfo(parent).isDir(), "Dossier introuvable.");
        auto clean = name.trimmed();
        requirePlainName(clean);
        if (!clean.endsWith(".pgn", Qt::CaseInsensitive))
            clean += ".pgn";
        const auto path = parent + "/" + clean;
        require(!QFileInfo::exists(path), "Un fichier de ce nom existe déjà.");
        // Un fichier vide n'est pas un PGN : sans texte collé, on y met une partie
        // vierge, que n'importe quel logiciel sait ouvrir.
        auto text = pgn.trimmed();
        if (text.isEmpty())
            text = QString("[Event \"%1\"]\n[Site \"?\"]\n[Date \"%2\"]\n[Round \"?\"]\n[White \"?\"]\n"
                           "[Black \"?\"]\n[Result \"*\"]\n\n*")
                       .arg(QFileInfo(clean).completeBaseName().replace('"', '\''),
                            QDate::currentDate().toString("yyyy.MM.dd"));
        QSaveFile file(path);
        const auto bytes = (text + "\n").toUtf8();
        require(file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.commit(),
                "Création impossible : droits insuffisants ?");
        emit message(tr("Fichier créé : ") + clean);
        return path;
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}

QString Controller::renameStudyEntry(const QString &entry, const QString &name) {
    try {
        const QFileInfo info(localPath(entry));
        require(info.exists(), "Fichier introuvable.");
        auto clean = name.trimmed();
        requirePlainName(clean);
        // L'extension dit le format : la perdre en renommant rendrait le fichier
        // illisible, alors on la remet si elle a sauté.
        if (info.isFile()) {
            const auto old = info.fileName().toLower();
            for (const auto &suffix : readableCollectionSuffixes() + foreignBaseSuffixes() + bookSuffixes())
                if (old.endsWith(suffix) && !clean.toLower().endsWith(suffix)) {
                    clean += suffix;
                    break;
                }
        }
        const auto target = info.absolutePath() + "/" + clean;
        if (target == info.absoluteFilePath())
            return target;
        require(!QFileInfo::exists(target), "Ce nom est déjà pris.");
        require(QFile::rename(info.absoluteFilePath(), target),
                "Renommage impossible : droits insuffisants ?");
        db_->moveSourcePath(info.absoluteFilePath(), target);
        reader_->moved(info.absoluteFilePath(), target);
        sources_ = db_->sources();
        emit sourcesChanged();
        return target;
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}

QString Controller::moveStudyEntry(const QString &entry, const QString &folder) {
    try {
        const QFileInfo info(localPath(entry));
        const QFileInfo into(localPath(folder));
        require(info.exists(), "Fichier introuvable.");
        require(into.isDir(), "Dossier introuvable.");
        const auto from = info.absoluteFilePath(), parent = into.absoluteFilePath();
        if (info.absolutePath() == parent)
            return from; // déjà là
        // Un dossier ne se range ni dans lui-même ni dans l'un des siens.
        require(parent != from && !parent.startsWith(from + "/"),
                "Un dossier ne peut pas être déplacé dans lui-même.");
        const auto target = parent + "/" + info.fileName();
        require(!QFileInfo::exists(target), "Le dossier d’arrivée contient déjà ce nom.");
        require(QFile::rename(from, target), "Déplacement impossible : droits insuffisants ?");
        db_->moveSourcePath(from, target);
        reader_->moved(from, target);
        sources_ = db_->sources();
        emit sourcesChanged();
        return target;
    } catch (const std::exception &e) {
        fail(e);
    }
    return {};
}

bool Controller::trashStudyEntry(const QString &entry) {
    try {
        const QFileInfo info(localPath(entry));
        require(info.exists(), "Fichier introuvable.");
        // La corbeille, jamais la suppression sèche : un dossier d'études représente des
        // années de travail, et un clic de trop doit rester rattrapable.
        require(QFile::moveToTrash(info.absoluteFilePath()),
                "La corbeille du système n’est pas disponible ici : rien n’a été supprimé.");
        emit message(tr("Mis à la corbeille : ") + info.fileName());
        sources_ = db_->sources();
        emit sourcesChanged();
        return true;
    } catch (const std::exception &e) {
        fail(e);
    }
    return false;
}

void Controller::importStudyFolder(const QString &url) {
    try {
        const auto root = localPath(url);
        require(QFileInfo(root).isDir(), "Dossier introuvable.");
        // Un recueil par fichier, comme pour les répertoires : c'est l'arborescence du
        // joueur, et elle veut dire quelque chose pour lui.
        pendingStudies_.clear();
        const auto &readable = readableCollectionSuffixes();
        int visited = 0;
        QDirIterator walk(root, QDir::Files, QDirIterator::Subdirectories);
        while (walk.hasNext() && pendingStudies_.size() < 200 && ++visited <= 20000) {
            const auto path = walk.next();
            const auto name = QFileInfo(path).fileName().toLower();
            if (std::any_of(readable.cbegin(), readable.cend(),
                            [&name](const QString &s) { return name.endsWith(s); }))
                pendingStudies_ << path;
        }
        require(!pendingStudies_.isEmpty(), "Aucun fichier de parties dans ce dossier, ni dans ses "
                                            "sous-dossiers (PGN, au besoin compressé).");
        pendingStudies_.sort();
        emit message(tr("%1 recueil(s) à lire…").arg(pendingStudies_.size()));
        nextPendingStudy();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::nextPendingStudy() {
    // Les imports se font l'un après l'autre : un seul peut tenir la base à la fois, et
    // c'est la fin du précédent qui appelle le suivant.
    if (pendingStudies_.isEmpty())
        return;
    const auto path = pendingStudies_.takeFirst();
    importStudyCollection(QUrl::fromLocalFile(path).toString());
}

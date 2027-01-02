// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qui entre et sort : fichiers, comptes, bases, sauvegardes.
#include "controller.h"
#include "helpers.h"
#include <QClipboard>
#include "annotations.h"
#include "archive.h"
#include "basewriter.h"
#include "bookfile.h"
#include "chessbase.h"
#include "croissant.h"
#include "html_export.h"
#include "scid.h"
#include "unpack.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
#include <QtConcurrent>
using t64::require;

QString Controller::checkedPath(const QString &input) {
    try {
        return localPath(input);
    } catch (const std::exception &e) {
        fail(e);
        return {};
    }
}
QString Controller::localPath(const QString &input) const {
    const QUrl url(input);
#ifdef Q_OS_ANDROID
    // Le sélecteur d'Android rend une adresse content://, que QFile sait lire et écrire.
    if (url.scheme() == "content")
        return input;
#endif
    // « C:/Etudes » a une lettre pour schéma d'URL : c'est un chemin Windows, pas une
    // adresse, et le refuser rendait l'explorateur inutilisable là-bas.
    require(url.isLocalFile() || url.scheme().isEmpty() || url.scheme().size() == 1,
            "Seuls les fichiers locaux sont acceptés.");
    return url.isLocalFile() ? url.toLocalFile() : input;
}
QString Controller::lichessGameId(const QString &text) {
    // « https://lichess.org/AbCd1234 », avec ou sans /white, /black, #coup ou les quatre
    // caractères de plus d'un lien de joueur. Rien d'autre n'est un lien de partie : les
    // pages du site (« /training », « /analysis ») ont elles aussi huit lettres parfois,
    // d'où la liste de celles qu'on écarte.
    static const QRegularExpression link(
        R"(^\s*(?:https?://)?(?:www\.)?lichess\.org/([A-Za-z0-9]{8})(?:[A-Za-z0-9]{4})?(?:/(?:white|black))?(?:[?#]\S*)?\s*$)");
    const auto match = link.match(text);
    static const QStringList pages{"training", "analysis", "practice", "streamer", "features", "patron"};
    return match.hasMatch() && !pages.contains(match.captured(1)) ? match.captured(1) : QString();
}
QStringList Controller::lichessStudy(const QString &text) {
    static const QRegularExpression link(
        R"(^\s*(?:https?://)?(?:www\.)?lichess\.org/study/([A-Za-z0-9]{8})(?:/([A-Za-z0-9]{8}))?(?:[?#]\S*)?\s*$)");
    const auto match = link.match(text);
    return match.hasMatch() ? QStringList{match.captured(1), match.captured(2)} : QStringList();
}
void Controller::importOnlineStudy(const QString &study, const QString &chapter) {
    try {
        require(!busy_ && !online_->busy(), "Un traitement est déjà en cours.");
        QDir().mkpath(dataPath_ + "/downloads");
        onlineSyncKey_.clear();
        onlineFile_ = dataPath_ + "/downloads/lichess-etude-" + study +
                      (chapter.isEmpty() ? "" : "-" + chapter) + ".pgn";
        online_->fetchStudy(study, chapter, onlineFile_);
        emit busyChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::importText(const QString &text) {
    // Un lien d'étude Lichess : tous ses chapitres, ou celui que le lien désigne.
    if (const auto study = lichessStudy(text); !study.isEmpty()) {
        importOnlineStudy(study[0], study[1]);
        return;
    }
    // Un lien de partie Lichess collé là où l'on attend un PGN : on va la chercher.
    if (const auto id = lichessGameId(text); !id.isEmpty()) {
        importOnlineGame(id);
        return;
    }
    importBytes(text.toUtf8());
}
// Ctrl+V hors d'un champ de texte : une FEN pose la position, une partie seule s'ouvre
// sur l'échiquier, le reste (liens, plusieurs parties) suit le chemin de l'import.
void Controller::pasteClipboard() {
    const auto text = QGuiApplication::clipboard()->text().trimmed();
    if (text.isEmpty()) {
        emit message(tr("Le presse-papiers ne contient ni partie ni position."), true);
        return;
    }
    openText(text);
}
// Le même chemin pour un texte partagé par une autre application, sur le téléphone.
void Controller::openText(const QString &text) {
    if (!text.contains('\n') && text.count('/') == 7 && !text.contains("://")) {
        setFen(text);
        return;
    }
    if (lichessStudy(text).isEmpty() && lichessGameId(text).isEmpty()) {
        std::vector<t64::Game> games;
        try {
            games = t64::parsePgn(text.toStdString(), 2);
        } catch (const std::exception &) {
            // Pas une partie lisible telle quelle : l'import dira pourquoi.
        }
        if (games.size() == 1) {
            try {
                if (trainingActive())
                    finishTraining();
                replaceGame(std::move(games.front()));
                dirty_ = true;
                writeSession();
                refresh();
            } catch (const std::exception &e) {
                fail(e);
            }
            return;
        }
    }
    importText(text);
}
void Controller::importOnline(const QString &site, const QString &user, int max) {
    importOnlineInto(site, user, max, false);
}
void Controller::importOnlineInto(const QString &site, const QString &user, int max, bool preparation,
                                  int months) {
    try {
        require(!busy_ && !online_->busy(), "Un traitement est déjà en cours.");
        require(t64::OnlineGames::validUser(user.trimmed()),
                "Pseudo invalide : lettres, chiffres, - et _ uniquement.");
        const auto name = user.trimmed().toLower();
        // Une préparation a sa propre base et sa propre date : suivre un adversaire ne doit
        // pas passer pour la synchronisation d'un de ses propres comptes.
        onlineSyncKey_ = (preparation ? "prepSync/" : "onlineSync/") + site + "/" + name;
        onlineSyncTime_ = QDateTime::currentMSecsSinceEpoch();
        QDir().mkpath(dataPath_ + "/downloads");
        onlineFile_ = dataPath_ + "/downloads/online-" + site + "-" + name + ".pgn";
        qint64 since = settings_.value(onlineSyncKey_, 0).toLongLong();
        // La date de la dernière synchronisation ne vaut que si ses parties sont encore là :
        // une base de compte supprimée se retéléchargeait sinon « déjà à jour », vide.
        if (since > 0) {
            bool present = false;
            for (const auto &row : db_->sources())
                present = present || (row.toMap()["slug"].toString() ==
                                          (preparation ? "prep:" : "") + site + ":" + name &&
                                      row.toMap()["games"].toLongLong() > 0);
            if (!present)
                since = 0;
        }
        if (since == 0 && months > 0)
            since = QDateTime::currentDateTimeUtc().addMonths(-months).toMSecsSinceEpoch();
        online_->setToken(site == "lichess" ? accountToken(user.trimmed()) : QString());
        online_->fetch(site, user.trimmed(), max, onlineFile_, since);
        emit busyChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::importOnlineGame(const QString &id) {
    try {
        require(!busy_ && !online_->busy(), "Un traitement est déjà en cours.");
        QDir().mkpath(dataPath_ + "/downloads");
        // Pas de clé de synchronisation : ce n'est pas un compte qu'on suit, c'est une
        // partie qu'on garde, et la rapatrier deux fois ne doit rien décaler.
        onlineSyncKey_.clear();
        onlineFile_ = dataPath_ + "/downloads/lichess-" + id + ".pgn";
        online_->fetchGame(id, onlineFile_);
        emit busyChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::cancelOnline() {
    online_->cancel();
}
void Controller::importFile(const QString &url) {
    importSourceFile(url, {});
}
void Controller::importBook(const QString &url) {
    if (busy_ || bookReader_.isRunning()) {
        emit message(tr("Un traitement est déjà en cours."), true);
        return;
    }
    const auto path = checkedPath(url);
    if (path.isEmpty())
        return;
    const auto folder = dataPath_ + "/books";
    // Le PGN reste dans le dossier de données : l'étude se reconstruit depuis lui.
    bookReader_.setFuture(QtConcurrent::run([path, folder]() -> QStringList {
        try {
            const auto title = QFileInfo(path).completeBaseName();
            const auto games = t64::gamesFromBook(t64::readBookFile(path), title.toStdString());
            if (games.empty())
                return {QString(), QStringLiteral("Aucun coup lisible dans ce livre : il faut une notation écrite "
                                                  "(« 12.Cf3 » ou « 12.Nf3 »), pas seulement des diagrammes.")};
            QDir().mkpath(folder);
            const auto target = folder + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".pgn";
            QSaveFile file(target);
            if (!file.open(QIODevice::WriteOnly))
                return {QString(), file.errorString()};
            for (const auto &game : games)
                file.write(QByteArray::fromStdString(game.pgn() + "\n\n"));
            if (!file.commit())
                return {QString(), file.errorString()};
            return {target, title, QString::number(games.size())};
        } catch (const std::exception &e) {
            return {QString(), QString::fromUtf8(e.what())};
        }
    }));
    emit message(tr("Lecture du livre…"));
}
void Controller::importLabeled(const QString &url, const QString &label, bool study) {
    const auto name = label.simplified().left(200);
    if (name.isEmpty() && !study) {
        importFile(url);
        return;
    }
    // Sans étiquette, une étude prend le nom de son fichier.
    const auto path = checkedPath(url);
    if (path.isEmpty())
        return;
    const auto title = name.isEmpty() ? QFileInfo(path).completeBaseName() : name;
    importSourceFile(url, {{"id", "import:" + title.toLower()},
                           {"title", title},
                           {"kind", "import"},
                           {"purpose", study ? "study" : "games"},
                           {"collection", title}});
}
void Controller::setStudyPurpose(qint64 source, bool study) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        db_->setSourcePurpose(source, study ? "study" : "games");
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::removeStudyCollection(qint64 source) {
    try {
        require(!busy_ && !trainingActive(), "Terminez le traitement ou l’entraînement.");
        const int trashed = db_->removeSource(source);
        if (studyImages_.contains("c" + QString::number(source)))
            setStudyImage("c" + QString::number(source), {});
        refreshLibrary();
        emit message(
            counted(tr("Recueil retiré : %n partie(s) mise(s) à la corbeille de la bibliothèque.", nullptr, trashed)));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::removeBase(qint64 source) {
    if (trainingActive()) {
        emit message(tr("Terminez le traitement ou l’entraînement."), true);
        return;
    }
    runLibraryTask("library", [source](t64::Database &db, ImportResult &r) {
        r.detail = counted(tr("Base supprimée : %n partie(s) mise(s) à la corbeille.", nullptr, db.removeSource(source)));
    });
}
void Controller::requestBasePlayers(qint64 source, const QString &filter) {
    basePlayersWanted_ = {{"source", source}, {"filter", filter}};
    if (!basePlayers_.isRunning())
        readBasePlayers();
}
// Une grande base compte ses joueurs en une seconde ou deux : pendant ce temps on continue de
// taper, et seule la dernière demande repart.
void Controller::readBasePlayers() {
    const auto wanted = std::exchange(basePlayersWanted_, {});
    basePlayers_.setFuture(QtConcurrent::run([path = db_->path(), wanted]() -> QVariantList {
        try {
            return t64::Database(path).sourcePlayers(wanted["source"].toLongLong(), wanted["filter"].toString());
        } catch (const std::exception &e) {
            qWarning("readBasePlayers : %s", e.what());
            return {};
        }
    }));
}
QStringList Controller::baseExclusions(qint64 source) const {
    try {
        return db_->excludedPlayers(source);
    } catch (const std::exception &e) {
        qWarning("baseExclusions : %s", e.what());
        return {}; // base occupée : l'écran se remplira au prochain passage
    }
}
void Controller::excludeBasePlayer(qint64 source, const QString &name) {
    if (trainingActive()) {
        emit message(tr("Terminez le traitement ou l’entraînement."), true);
        return;
    }
    runLibraryTask("library", [source, name](t64::Database &db, ImportResult &r) {
        r.detail = counted(tr("%1 : %n partie(s) retirée(s) de la base. Ses parties seront ignorées aux prochains "
                      "imports.", nullptr, db.excludePlayer(source, name))
                       .arg(name.simplified()));
    });
}
void Controller::includeBasePlayer(qint64 source, const QString &name) {
    try {
        db_->includePlayer(source, name);
        emit message(tr("%1 n’est plus écarté : ses parties reviendront au prochain import de la base.")
                         .arg(name.simplified()));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::importOnlineDownload(const QString &downloaded) {
    // Un autre traitement en cours (un import, un classement ECO) : on attend qu'il se
    // termine. Refusées sur le champ, les parties téléchargées étaient perdues et le
    // compte restait « en synchronisation » pour toujours.
    if (busy_) {
        QTimer::singleShot(1000, this, [this, downloaded] { importOnlineDownload(downloaded); });
        return;
    }
    const auto key = onlineSyncKey_.section('/', 1);
    const auto site = key.section('/', 0, 0), user = key.section('/', 1);
    const bool lichess = site == "lichess";
    const bool preparation = onlineSyncKey_.startsWith("prepSync/");
    importSourceFile(downloaded, {{"id", (preparation ? "prep:" : "") + site + ":" + user},
                                  {"title", preparation ? tr("Préparation : %1").arg(user)
                                                        : (lichess ? "Lichess — " : "Chess.com — ") + user},
                                  {"source", lichess ? "https://lichess.org/@/" + user
                                                     : "https://www.chess.com/member/" + user},
                                  {"online", true}});
    emit busyChanged();
}
void Controller::importSourceFile(const QString &url, const QVariantMap &source) {
    try {
        require(!busy_, "Un traitement est déjà en cours.");
        const auto path = localPath(url);
        importBefore_ = db_->importMark();
        // Une base d'En Croissant se relit en PGN, puis s'importe comme un PGN : elle
        // suit le même chemin, avec une étape de plus dans le fil de travail.
        const bool croissant = path.endsWith(".db3", Qt::CaseInsensitive);
        // Une base SCID aussi : trois fichiers, dont on peut avoir choisi n'importe lequel.
        const bool scidBase = !t64::scid::indexPath(path).isEmpty();
        if (scidBase) {
            require(t64::scid::isScidBase(path),
                    "Base SCID incomplète : il faut ses trois fichiers côte à côte (.si4, .sn4 et .sg4, ou "
                    ".si5, .sn5 et .sg5).");
        }
        // Une base ChessBase de même : le .cbh ou l'un de ses fichiers, le .2cbh de ChessBase 18,
        // ou une archive .cbv.
        const bool chessBase = !scidBase && !t64::chessbase::indexPath(path).isEmpty();
        if (chessBase) {
            require(t64::chessbase::isChessBase(path),
                    "Base ChessBase incomplète : il faut ses fichiers côte à côte (.cbh, .cbg, .cbp et .cbt, "
                    "ou .2cbh et .2cbg pour ChessBase 18), ou une archive .cbv lisible.");
        }
        if (croissant) {
            require(t64::croissant::isCroissantBase(path),
                    "Ce fichier .db3 n’est pas une base En Croissant au format SQLite.");
        }
        // Une archive .zip ou .7z (Lumbra's GigaBase, TWIC, base élite) : ses PGN sont
        // dépliés à la suite, puis importés.
        const bool packed = path.endsWith(".zip", Qt::CaseInsensitive) ||
                            path.endsWith(".7z", Qt::CaseInsensitive) || t64::isCompressedPgn(path);
        const bool foreign = croissant || scidBase || chessBase || packed;
        if (foreign || path.endsWith(".pgn", Qt::CaseInsensitive)) {
            require(QFileInfo(path).isFile(), "PGN introuvable.");
            const bool online = source.value("online").toBool();
            if (!foreign && !online && QFileInfo(path).size() >= largeImport()) {
                startLargeImport(path, source);
                return;
            }
            if (trainingActive())
                finishTraining();
            busy_ = true;
            cancelTask_->store(false);
            taskProgress_->store(0);
            taskPoll_.start();
            emit busyChanged();
            // Le PGN tiré d'une archive ou d'une autre base. Petit, il ne vit que le temps de
            // l'import ; grand, il reste jusqu'au bout, pour que l'import puisse reprendre.
            const auto folder = importFolder();
            QDir().mkpath(folder);
            const auto converted =
                folder + "/" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".pgn";
            auto origin = source;
            if (foreign && origin.isEmpty())
                origin = {{"id", "local:" + QString::fromLatin1(QCryptographicHash::hash(
                                                                    path.toUtf8(), QCryptographicHash::Sha256)
                                                                    .toHex())},
                          {"title", QFileInfo(path).fileName().section('.', 0, -2).remove(
                                        QRegularExpression("\\.pgn$", QRegularExpression::CaseInsensitiveOption))},
                          {"source", QUrl::fromLocalFile(path).toString()},
                          {"license", tr("Licence non renseignée (fichier local)")}};
            importer_.setFuture(QtConcurrent::run([databasePath = db_->path(), path, converted,
                                                   canceled = cancelTask_, progress = taskProgress_, origin,
                                                   online, scidBase, chessBase, packed, foreign] {
                ImportResult r;
                r.operation = origin.isEmpty() ? "import" : online ? "online" : "source";
                auto cleanup = qScopeGuard([&] { QFile::remove(converted); });
                try {
                    if (packed) {
                        if (const auto error = t64::extractPgnFromArchive(path, converted, canceled);
                            !error.isEmpty())
                            throw std::runtime_error(error.toStdString());
                    } else if (foreign) {
                        QFile out(converted);
                        if (!out.open(QIODevice::WriteOnly))
                            throw std::runtime_error(out.errorString().toStdString());
                        const auto report = [&](int done, int) { progress->store(done); };
                        if (scidBase)
                            t64::scid::exportPgn(path, out, report, canceled);
                        else if (chessBase)
                            t64::chessbase::exportPgn(path, out, report, canceled);
                        else
                            t64::croissant::exportPgn(path, out, report, canceled);
                        out.close();
                        if (canceled->load())
                            throw std::runtime_error("Import annulé.");
                        progress->store(0);
                    }
                    if (foreign && QFileInfo(converted).size() >= largeImport()) {
                        cleanup.dismiss();
                        r.operation = "extracted";
                        r.detail = converted;
                        r.job = origin;
                        return r;
                    }
                    t64::Database db(databasePath);
                    r.count = db.importPgnFile(
                        foreign ? converted : path,
                        [&](int n) {
                            progress->store(n);
                            return !canceled->load();
                        },
                        origin, &r.skipped);
                    r.duplicates = progress->load() - r.count;
                    r.job = origin;
                } catch (const std::exception &e) {
                    r.error = QString::fromUtf8(e.what());
                }
                return r;
            }));
            return;
        }
        if (path.endsWith(".t64d", Qt::CaseInsensitive)) {
            openHomework(url);
            return;
        }
        if (path.endsWith(".t64", Qt::CaseInsensitive)) {
            importBytes(t64::Archive::read(path));
            return;
        }
        QFile f(path);
        require(f.open(QIODevice::ReadOnly), f.errorString());
        require(f.size() <= 64 * 1024 * 1024, "PGN limité à 64 Mio par import.");
        if (path.endsWith(".epd", Qt::CaseInsensitive)) {
            auto games = t64::parseEpd(f.readAll().toStdString());
            int count = db_->importGames(games);
            refreshLibrary();
            emit message(counted(tr("%1 position(s) EPD importée(s).").arg(count)));
        } else if (path.endsWith(".fen", Qt::CaseInsensitive))
            setFen(QString::fromUtf8(f.readAll()));
        else
            importBytes(f.readAll());
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::importBytes(const QByteArray &bytes) {
    if (busy_) {
        emit message(tr("Un import est déjà en cours."), true);
        return;
    }
    if (trainingActive())
        finishTraining();
    const auto path = db_->path();
    cancelTask_->store(false);
    taskProgress_->store(0);
    busy_ = true;
    taskPoll_.start();
    emit busyChanged();
    const auto canceled = cancelTask_;
    const auto progress = taskProgress_;
    importer_.setFuture(QtConcurrent::run([path, bytes, canceled, progress] {
        ImportResult r;
        try {
            auto games = t64::parsePgn(bytes.toStdString());
            require(!games.empty(), "Aucune partie trouvée.");
            t64::Database db(path);
            r.count = db.importGames(games, [&](int n) {
                progress->store(n);
                return !canceled->load();
            });
            r.duplicates = int(games.size()) - r.count;
        } catch (const std::exception &e) {
            r.error = QString::fromUtf8(e.what());
        }
        return r;
    }));
}
void Controller::exportFile(const QString &url, bool all) {
    try {
        const auto path = localPath(url);
        db_->validateOutputPath(path);
        const bool page = path.endsWith(".html", Qt::CaseInsensitive);
        const bool archive = path.endsWith(".t64", Qt::CaseInsensitive);
        if (all && exportOtherBase(path, 0))
            return;
        if (const auto writer = all ? nullptr : t64::BaseWriter::create(path)) {
            writer->add(game_);
            writer->finish();
            emit message(tr("Export terminé : ") + QFileInfo(path).fileName());
            return;
        }
        if (all && !page && !path.endsWith(".epd", Qt::CaseInsensitive)) {
            runLibraryTask("library", [path, archive](t64::Database &db, ImportResult &r) {
                if (archive) {
                    t64::Archive::append(path, db.exportPgn());
                } else {
                    QSaveFile file(path);
                    require(file.open(QIODevice::WriteOnly), file.errorString());
                    db.exportPgn(file);
                    require(file.commit(), file.errorString());
                }
                r.detail = tr("Export terminé : ") + QFileInfo(path).fileName();
            });
            return;
        }
        // Une page HTML porte l'étude ouverte, jamais la bibliothèque : c'est un
        // document à lire, pas une base.
        const auto data = QByteArray::fromStdString(page ? studyPage(game_)
                                                    : path.endsWith(".epd", Qt::CaseInsensitive)
                                                        ? t64::exportEpd(game_, node_)
                                                        : game_.pgn());
        if (archive)
            t64::Archive::append(path, data);
        else
            atomicWrite(path, data);
        emit message(tr("Export terminé : ") + QFileInfo(path).fileName());
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::backup(const QString &url) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        checkpoint();
        runLibraryTask("library", [path = localPath(url), data = dataPath_, canceled = cancelTask_](t64::Database &db, ImportResult &r) {
            completeBackup(db, path, data, canceled.get());
            r.detail = tr("Sauvegarde complète créée, entraînements inclus.");
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::openBackup(const QString &url) {
    try {
        require(!busy_ && !trainingActive(),
                "Terminez le traitement ou l’entraînement avant de changer de bibliothèque.");
        checkpoint();
        const auto path = localPath(url);
        require(QFileInfo::exists(path), "Bibliothèque introuvable.");
        // Une grande base se relit en minutes, et une ancienne s'y met à niveau.
        runLibraryTask("open", [path, canceled = cancelTask_](t64::Database &, ImportResult &r) {
            r.detail = path;
            require(t64::Database(path).integrity(canceled, true) == "ok", "Cette bibliothèque est endommagée.");
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Les annotations de livres rangées dans la sauvegarde qu'on vient d'ouvrir ou de restaurer.
void Controller::takeAnnotations(bool replace) {
    try {
        if (t64::Annotations::unpack(db_->path(), dataPath_, replace) > 0)
            reader_->reloadAnnotations();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::adoptLibrary(const QString &path) {
    try {
        db_ = std::make_unique<t64::Database>(path);
        lastImport_ = {};
        emit importUndoable(0);
        ++repertoireGeneration_;
        if (cancelRepertoireRead_)
            cancelRepertoireRead_->store(true);
        repertoireReadPending_ = false;
        selectedRepertoire_ = 0;
        repertoires_.clear();
        repertoireState_.clear();
        repertoireTask_.clear();
        emit repertoireTaskChanged();
        analysisQueue_.setLibrary(db_->path());
        gameId_ = 0;
        dirty_ = true;
        for (auto &tab : studies_) {
            tab.position.id = 0;
            tab.position.dirty = true;
            for (auto &v : tab.undo)
                v.id = 0;
            for (auto &v : tab.redo)
                v.id = 0;
        }
        for (auto &v : undo_)
            v.id = 0;
        for (auto &v : redo_)
            v.id = 0;
        writeSession();
        advancedFilters_.clear();
        emit libraryOpened();
        refreshLibrary();
        refresh();
        emit message(tr("Bibliothèque ouverte : ") + QFileInfo(path).fileName());
        QTimer::singleShot(0, this, &Controller::arrangeLeftovers);
    } catch (const std::exception &e) {
        fail(e);
    }
}

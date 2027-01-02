// SPDX-License-Identifier: AGPL-3.0-or-later
// Le cœur : ce que l'interface voit de l'étude ouverte, son affichage, sa session et la bibliothèque.
#include "controller.h"
#include "helpers.h"
#include <QClipboard>
#include "hardware.h"
#include "tactics.h"
#include "accuracy.h"
#include "annotations.h"
#include "bookfile.h"
#include "chessbase.h"
#include "device.h"
#include "discovery.h"
#include "move_notation.h"
#include "qr.h"
#include "scheduling.h"
#include "scid.h"
#include "sounds.h"
#include "styles.h"
#include "themes.h"
#include <QDate>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QtConcurrent>
#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
using t64::require;

// Les réglages gardent les jetons Lichess et GitHub, le dossier de données la bibliothèque
// et les sauvegardes : lisibles par le seul propriétaire, pas par les autres comptes de la
// machine (le masque par défaut les laisse ouverts en lecture à tous).
void Controller::restrictPrivateFiles() {
    constexpr auto owner = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    settings_.sync();
    if (QFileInfo::exists(settings_.fileName()))
        QFile::setPermissions(settings_.fileName(), owner);
    if (QFileInfo(dataPath_).isDir())
        QFile::setPermissions(dataPath_, owner | QFileDevice::ExeOwner);
}
Controller::Controller(const QString &path, QObject *parent)
    : QObject(parent), dataPath_(path), sessionPath_(path + "/session.json"), engine_(this),
      comparison_(this) {
    // Avant toute connexion de l'interface : la carte est refaite avant d'être relue.
    connect(this, &Controller::preferencesChanged, this, &Controller::syncPreferences);
    connect(this, &Controller::preferencesChanged, this, &Controller::refreshPortraits);
    connect(this, &Controller::profilesChanged, this, &Controller::portraitsMoved);
    humanPool_.setMaxThreadCount(1);
    connect(this, &Controller::profilesChanged, this, [this] { ownLevelStale_ = true; });
    connect(this, &Controller::libraryChanged, this, [this] { ownLevelStale_ = true; });
    preferencesMap_ = new QQmlPropertyMap(this);
    stateObject_ = new QQmlPropertyMap(this);
    cells_ = new QQmlPropertyMap(this);
    translator_ = std::make_unique<t64::UiTranslator>();
    translator_->setLanguage(settings_.value("language", "auto").toString());
    restrictPrivateFiles();
    syncPreferences();
    adoptLoneCustomPieceSet();
    openBook();
    t64::recallTarget = std::clamp(settings_.value("recallTarget", 90).toInt(), 70, 97) / 100.;
    connect(&engine_, &t64::Uci::initialized, this, &Controller::noticeEngine);
    connect(&engine_, &t64::Uci::initialized, this, [this] {
        const int elo = playElo();
        if (!playing_ || elo <= 0 || humanStyle() || maiaStyle())
            return;
        if (engine_.appliedElo() > 0)
            emit message(tr("Force du moteur limitée à %1 Elo.").arg(engine_.appliedElo()));
        else
            emit message(tr("Ce moteur ne propose pas de réglage Elo : le niveau 0–20 est utilisé."));
    });
    connect(&tournament_, &t64::Tournament::gameFinished, this, [this](const QString &pgn) {
        QFile file(tournamentFile_);
        if (!file.open(QIODevice::Append) || file.write(pgn.toUtf8()) < 0)
            emit message(tr("Écriture impossible : ") + tournamentFile_, true);
    });
    connect(&tournament_, &t64::Tournament::finished, this, [this](int games) {
        if (games <= 0 || !QFileInfo::exists(tournamentFile_))
            return;
        // The PGN file stays in the data folder as a record of the tournament.
        importSourceFile(tournamentFile_,
                         {{"id", "tournament:" + QFileInfo(tournamentFile_).completeBaseName()},
                          {"title", tournamentTitle_}});
    });
    // Les derniers messages, pour le journal de diagnostic.
    connect(this, &Controller::message, this, [this](const QString &text, bool error) {
        recentMessages_.push_back(QDateTime::currentDateTime().toString(Qt::ISODate) +
                                  (error ? " [erreur] " : " ") + text);
        if (recentMessages_.size() > 100)
            recentMessages_.pop_front();
    });
    online_ = new t64::OnlineGames(this);
    lichessLogin_ = new t64::LichessLogin(this);
    connect(lichessLogin_, &t64::LichessLogin::failed, this, [this](const QString &text) {
        emit accountsChanged();
        emit message(text, true);
    });
    connect(
        lichessLogin_, &t64::LichessLogin::connected, this,
        [this](const QString &user, const QString &token) {
            auto list = settings_.value("onlineAccounts").toList();
            int index = -1;
            for (int i = 0; i < list.size(); ++i)
                if (list[i].toMap()["site"] == "lichess" &&
                    list[i].toMap()["user"].toString().compare(user, Qt::CaseInsensitive) == 0)
                    index = i;
            if (index < 0) {
                list << QVariantMap{{"site", "lichess"}, {"user", user}, {"games", 0}};
                index = int(list.size()) - 1;
            }
            auto account = list[index].toMap();
            // La lecture des puzzles a son propre jeton : elle ne retire pas le droit de jouer.
            const bool puzzles = lichessLogin_->scope() == "puzzle:read";
            account[puzzles ? "puzzleToken" : "token"] = token;
            if (!puzzles) {
                account["play"] = lichessLogin_->scope().contains("board:play");
                account["arenas"] = lichessLogin_->scope().contains("tournament:write");
            }
            list[index] = account;
            settings_.setValue("onlineAccounts", list);
            emit accountsChanged();
            if (puzzles) {
                fetchPuzzleHistory();
                return;
            }
            emit message(
                tr("Compte Lichess %1 connecté : livre Lichess accessible, parties téléchargées plus vite.")
                    .arg(user));
            syncOnlineAccount(index);
        });
    connect(&lichessPlay_, &t64::LichessPlay::started, this, &Controller::beginLichessGame);
    connect(&lichessPlay_, &t64::LichessPlay::moved, this, &Controller::soundOnline);
    endVoiceGame(); // une partie à la voix interrompue par une fermeture
    connect(online_, &t64::OnlineGames::failed, this, [this](const QString &text) {
        updatedStudy_.clear();
        emit busyChanged();
        emit message(text, true);
        followedChecked();
        if (syncingAccount_ >= 0)
            accountSynced(0);
    });
    // Un compte en file attend la fin du traitement en cours (l'import du compte
    // précédent, puis le classement ECO qui le suit) : il part dès que la voie est libre.
    // Sans cela, seul le premier compte d'un « Tout synchroniser » se téléchargeait.
    connect(this, &Controller::busyChanged, this, [this] {
        if (!busy() && syncingAccount_ < 0 && !syncQueue_.isEmpty())
            QTimer::singleShot(0, this, [this] {
                if (!busy() && syncingAccount_ < 0)
                    nextAccountSync();
            });
        else if (!busy() && !followQueue_.isEmpty())
            QTimer::singleShot(0, this, &Controller::nextFollowed);
    });
    connect(online_, &t64::OnlineGames::upToDate, this, [this] {
        settings_.setValue(onlineSyncKey_, onlineSyncTime_);
        emit busyChanged();
        // Suivre dix joueurs ne doit pas annoncer dix fois que rien n'a changé.
        if (checkingFollowed_ < 0)
            emit message(onlineSyncKey_.section('/', 2) + tr(" : déjà à jour."));
        followedChecked();
        accountSynced(0);
    });
    connect(online_, &t64::OnlineGames::finished, this, [this](const QString &downloaded, int) {
        // Sans clé de synchronisation, ce n'est pas le suivi d'un compte mais une partie
        // demandée à l'explorateur : elle entre dans la bibliothèque sans y créer de base.
        if (onlineSyncKey_.isEmpty()) {
            QFile file(downloaded);
            const auto pgn = file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
            file.close();
            QFile::remove(downloaded);
            if (const auto study = std::exchange(updatedStudy_, {}); !study.isEmpty())
                mergeLichessStudy(study, pgn);
            else
                importBytes(pgn);
            emit busyChanged();
            return;
        }
        importOnlineDownload(downloaded);
    });
    QDir().mkpath(path);
    db_ = std::make_unique<t64::Database>(path + "/library.sqlite");
    refreshPuzzleStats();
    if (settings_.value("sync/atStartup", false).toBool())
        QTimer::singleShot(3000, this, &Controller::syncNow);
    if (settings_.value("reference/atStartup", false).toBool())
        QTimer::singleShot(6000, this, &Controller::updateReference);
    if (settings_.value("syncAtStartup", false).toBool() &&
        !settings_.value("onlineAccounts").toList().isEmpty())
        QTimer::singleShot(2500, this, &Controller::syncAllAccounts);
    // Une fois par jour, tant que le logiciel est ouvert : les nouvelles parties arrivent seules.
    connect(&dailySync_, &QTimer::timeout, this, &Controller::syncIfStale);
    connect(&dailySync_, &QTimer::timeout, this, &Controller::checkFideRecords);
    QTimer::singleShot(60 * 1000, this, &Controller::checkFideRecords);
    QTimer::singleShot(10 * 1000, this, &Controller::readPairing);
    dailySync_.start(30 * 60 * 1000);
    QTimer::singleShot(5 * 60 * 1000, this, &Controller::syncIfStale);
    if (settings_.value("followAtStartup", true).toBool() &&
        !settings_.value("followed/players").toList().isEmpty())
        QTimer::singleShot(8000, this, &Controller::checkFollowed);
    flipped_ = settings_.value("flipped", false).toBool();
    loadStudyImages();
    // À chaque lancement tant qu'aucun moteur n'est réglé, ou que celui qui l'était a
    // disparu : la recherche n'avait lieu qu'une fois, et Stockfish installé après le
    // premier lancement restait introuvable.
    if (const auto current = settings_.value("enginePath").toString();
        current.isEmpty() || !QFileInfo(current).isExecutable()) {
        const auto found = detectEngines(false);
        settings_.setValue("enginePath", found.isEmpty() ? QString() : found.first());
        syncPreferences();
    }
    connect(&endgameWorker_, &QFutureWatcherBase::finished, this, [this] {
        const auto [code, answer] = endgameWorker_.result();
        endgames_[code] = answer;
        if (endgameCode_ < 0)
            return;
        readEndgame(endgameCode_);
        if (state_.contains("endgame"))
            publish();
    });
    linesRestart_.setSingleShot(true);
    linesRestart_.setInterval(250);
    connect(&linesRestart_, &QTimer::timeout, this, [this] {
        if (analysis_ && !playing_)
            startEngine();
    });
    autosave_.setSingleShot(true);
    autosave_.setInterval(600);
    connect(&autosave_, &QTimer::timeout, this, [this] {
        try {
            writeSession(true);
        } catch (const std::exception &e) {
            fail(e);
        }
    });
    // Dix mises à jour par seconde en analyse : les lignes sont modifiées sur place.
    connect(this, &Controller::engineChanged, this, [this] { engineLinesModel_->setRows(engineLines_); });
    connect(&sessionWriter_, &QFutureWatcher<QString>::finished, this, [this] {
        if (const auto error = sessionWriter_.result(); !error.isEmpty())
            emit message(tr("Session non enregistrée : %1").arg(error));
    });
    analysisTimer_.setSingleShot(true);
    // Assez pour ne pas relancer le moteur à chaque coup d'un défilement rapide, assez
    // peu pour qu'un coup suivant soit analysé aussitôt.
    analysisTimer_.setInterval(70);
    connect(&analysisTimer_, &QTimer::timeout, this, &Controller::requestEngine);
    connect(&classifier_, &QFutureWatcher<int>::finished, this, [this] {
        const int classified = classifier_.result();
        // Seulement la liste, pas tout le reste : `refreshLibrary` annule la préparation
        // en cours, et une tâche de fond n'a pas à interrompre ce que le joueur demande.
        if (classified > 0)
            requestLibrarySearch(false);
        if (!classifyAnnounces_)
            return;
        if (classified < 0)
            emit message(tr("Classement des ouvertures impossible."), true);
        else
            emit message(classified ? counted(tr("%1 partie(s) classée(s) par ouverture.").arg(classified))
                                    : tr("Toutes les parties portent déjà un code d’ouverture."));
    });
    connect(&engine_, &t64::Uci::optionsChanged, this, &Controller::engineChanged);
    connect(&engine_, &t64::Uci::status, this, [this](const QString &v) {
        engineStatus_ = v;
        emit engineChanged();
    });
    assistRefresh_.setSingleShot(true);
    assistRefresh_.setInterval(300);
    connect(&assistRefresh_, &QTimer::timeout, this, [this] {
        if (selected_ >= 0)
            refresh();
    });
    connect(&engine_, &t64::Uci::lines, this, &Controller::linesArrived);
    connect(&engine_, &t64::Uci::bestMove, this, [this](const QString &move, const QString &fen) {
        // Un adversaire « humain » a déjà choisi parmi les suites. Sur une machine chargée, le
        // moteur peut n'en avoir envoyé aucune : son coup est joué tel quel, la partie continue.
        if (fen != personaFen_)
            playEngineMove(move, fen);
    });
    connect(&engine_, &t64::Uci::completed, this, [this](const QString &fen, const QVariantList &lines) {
        if (humanStyle() && fen != personaFen_)
            chooseHumanMove(fen, lines);
    });
    connect(&bookReader_, &QFutureWatcher<QStringList>::finished, this, [this] {
        const auto result = bookReader_.result();
        if (result.value(0).isEmpty()) {
            emit message(result.value(1), true);
            return;
        }
        emit message(counted(tr("%1 chapitre(s) lu(s) dans « %2 » : import en étude.").arg(result.value(2), result.value(1))));
        importLabeled(QUrl::fromLocalFile(result.value(0)).toString(), result.value(1), true);
    });
    connect(&basePlayers_, &QFutureWatcher<QVariantList>::finished, this, [this] {
        if (basePlayersWanted_.isEmpty())
            emit basePlayersReady(basePlayers_.result());
        else
            readBasePlayers();
    });
    connect(&importer_, &QFutureWatcher<ImportResult>::finished, this, &Controller::importFinished);
    QFile session(sessionPath_);
    if (session.open(QIODevice::ReadOnly)) {
        try {
            require(session.size() <= 64 * 1024 * 1024, "Session trop volumineuse.");
            QJsonParseError parseError;
            const auto document = QJsonDocument::fromJson(session.readAll(), &parseError);
            require(parseError.error == QJsonParseError::NoError && document.isObject(),
                    "Session JSON illisible.");
            auto json = document.object();
            auto games = t64::parsePgn(json["pgn"].toString().toStdString());
            require(json.contains("tabs") || (json["pgn"].isString() && games.size() == 1),
                    "Session sans étude restaurable.");
            if (!games.empty()) {
                game_ = std::move(games[0]);
                node_ = std::clamp(json["node"].toInt(), 0, int(game_.nodes.size()) - 1);
                gameId_ = json["library"].toString() == db_->path() ? json["id"].toVariant().toLongLong() : 0;
                dirty_ = json["dirty"].toBool();
            }
        } catch (const std::exception &) {
            session.close();
            const auto preserved =
                sessionPath_ + ".unreadable-" + QString::number(QDateTime::currentMSecsSinceEpoch());
            require(QFile::copy(sessionPath_, preserved),
                    "Impossible de préserver la session illisible ; ouverture interrompue.");
            QTimer::singleShot(0, this, [this, preserved] {
                emit message(tr("Session illisible conservée pour récupération : ") + preserved, true);
            });
        }
    }
    initFeatures();
    unleashEngineOnce();
    calmEngineOnce();
    t64::setWorkShare(engineThreads());
    connect(this, &Controller::preferencesChanged, this, [this] { t64::setWorkShare(engineThreads()); });
    // Pendant un bilan, l'analyse affichée se contente d'un fil : les deux ne s'additionnent pas.
    connect(this, &Controller::reviewChanged, this, [this] {
        if (const int cap = reviewing_ ? 1 : 0; cap != engine_.threadCap()) {
            engine_.setThreadCap(cap);
            if (analysis_ && !playing_)
                requestEngine();
        }
    });
    initReliability();
    initContent();
    initLibrarySearch();
    initPreparation();
    initRepertoires();
    initAnalyses();
    refreshLibrary();
    refresh();
}
void Controller::linesArrived(const QVariantList &lines) {
    // Une liste vide annonce une nouvelle recherche : on garde ce qui est affiché
    // (estompé s'il s'agit d'une autre position) jusqu'aux premières lignes.
    if (lines.isEmpty())
        return;
    const auto first = lines.first().toMap();
    const auto fen = first["fen"].toString();
    // Une recherche limitée à quelques coups ne dit rien du meilleur : elle se montre
    // sans se mêler aux analyses gardées.
    if (fen == searchMovesFen_ && !searchMoves_.isEmpty()) {
        engineLines_ = lines;
        emit engineChanged();
        return;
    }
    followDepth(fen, first);
    const auto cached = lineCache_.value(fen);
    const int depth = first["depth"].toInt();
    if (!cached.isEmpty() && cached.first().toMap()["depth"].toInt() > depth && cached.size() >= lines.size()) {
        // Le moteur repart de zéro sur une position déjà creusée : la ligne plus
        // profonde reste affichée tant qu'il ne l'a pas rattrapée.
        if (engineLines_ != cached) {
            engineLines_ = cached;
            emit engineChanged();
        }
        return;
    }
    engineLines_ = lines;
    if (!first["bound"].toBool() && !fen.isEmpty()) {
        if (!lineCache_.contains(fen)) {
            lineCacheOrder_ << fen;
            if (lineCacheOrder_.size() > 400)
                lineCache_.remove(lineCacheOrder_.takeFirst());
        }
        lineCache_[fen] = lines;
    }
    // Une liste vide annonce un changement de position, pas une position sans
    // évaluation : on garde la dernière reçue pour que la barre glisse vers la
    // suivante au lieu de clignoter par l'équilibre.
    if (!lines.isEmpty())
        heldEval_ = lines.first().toMap();
    emit engineChanged();
    // L'analyse assistée colore les cases d'après ces lignes : on redessine, au plus
    // trois fois par seconde, tant qu'une pièce est choisie.
    if (selected_ >= 0 && settings_.value("assistedAnalysis", false).toBool() &&
        !assistRefresh_.isActive())
        assistRefresh_.start();
}
// Un import vient de finir, réussi ou non : ce qu'il change à l'écran et ce qu'il déclenche.
void Controller::importFinished() {
    // A busyChanged receiver may immediately start another task and replace
    // this watcher's future. Capture the completed result before notifying it.
    const auto r = importer_.result();
    busy_ = false;
    libraryTask_.clear();
    resumableImport_ = false;
    verifying_ = false;
    taskPoll_.stop();
    {
        std::lock_guard guard(importView_->mutex);
        importView_->progress.arranging = false;
    }
    // Les recueils d'abord : un receveur de busyChanged (l'explorateur d'études) cherche
    // aussitôt celui que l'import vient de créer.
    try {
        if (auto fresh = db_->sources(); fresh != sources_) {
            sources_ = std::move(fresh);
            emit sourcesChanged();
        }
    } catch (const std::exception &) {
        // La liste des sources se relira au prochain rafraîchissement ; l'import, lui,
        // est terminé et doit le dire.
    }
    if (r.operation == "extracted" && r.error.isEmpty()) {
        startLargeImport(r.detail, r.job);
        return;
    }
    emit busyChanged();
    if (r.operation == "verify") {
        if (r.canceled)
            emit message(tr("Vérification interrompue."));
        else if (!r.error.isEmpty())
            emit message(r.error, true);
        else
            emit message(tr("Vérification SQLite : ") + r.detail, r.detail != tr("ok"));
        return;
    }
    if (r.operation == "open") {
        if (r.error.isEmpty()) {
            adoptLibrary(r.detail);
            takeAnnotations(false);
        }
        else
            emit message(r.error, true);
        return;
    }
    if (r.operation == "repair" || r.operation == "restore") {
        if (!r.error.isEmpty()) {
            for (const char *suffix : {"", "-wal", "-shm"})
                QFile::remove(r.detail + suffix);
            emit message(r.error, true);
            return;
        }
        if (!replaceLibrary(r.detail))
            return;
        if (r.operation == "restore") {
            takeAnnotations(true);
            emit message(tr("Sauvegarde restaurée. La bibliothèque remplacée est gardée dans la liste des sauvegardes."));
            return;
        }
        emit message(counted(tr("Bibliothèque réparée : %1 partie(s) récupérée(s), %2 ligne(s) illisible(s). "
                        "L’original est gardé dans les sauvegardes.")
                         .arg(r.count)
                         .arg(r.duplicates)),
                     r.duplicates > 0);
        return;
    }
    if (r.operation == "puzzles") {
        // La base complète, une fois versée, n'a plus à occuper ses trois cents mégaoctets.
        if (r.error.isEmpty() && content_)
            content_->remove("lichess-puzzles");
        puzzleOpenings_.clear();
        refreshPuzzleStats();
        publish();
        emit message(
            r.error.isEmpty()
                ? counted(tr("%1 puzzle(s) ajouté(s), %2 déjà présent(s).").arg(r.count).arg(r.duplicates))
                : r.error,
            !r.error.isEmpty());
        return;
    }
    if (r.operation == "online") {
        QFile::remove(onlineFile_);
        if (r.error.isEmpty() && !r.canceled && !onlineSyncKey_.isEmpty())
            settings_.setValue(onlineSyncKey_, onlineSyncTime_);
        if (syncingAccount_ >= 0)
            QTimer::singleShot(0, this,
                               [this, added = r.error.isEmpty() ? r.count : 0] { accountSynced(added); });
        followedChecked();
    }
    finishDownloadedBase(r);
    if (r.operation == "source" && content_)
        content_->reportImport(r.error.isEmpty()
                                   ? counted(tr("Base importée : %1 nouvelle(s) partie(s), %2 déjà présente(s).")
                                                 .arg(r.count)
                                                 .arg(r.duplicates))
                                   : r.error);
    // Taille du lot que le bouton de bilan proposera. Un import raté ou une
    // reconstruction d'index n'ajoutent rien de neuf à passer en revue.
    const bool maintenance =
        r.operation == "reindex" || r.operation == "merge" || r.operation == "combine" ||
        r.operation == "library" || r.operation == "arrange";
    if (!maintenance)
        rememberImport(r.error.isEmpty() && (r.operation != "resumable" || r.job["status"] == "completed") ? r.count : 0);
    if (!maintenance)
        importedGames_ = r.error.isEmpty() ? std::max(0, r.count) : 0;
    // Les parties qui viennent d'entrer n'ont pour la plupart aucune balise ECO :
    // sans ce classement, la recherche par ouverture les ignorerait en silence. Avant
    // le rafraîchissement, sans quoi la liste montrerait encore l'état d'avant.
    if (r.error.isEmpty() && r.count > 0 && !maintenance) {
        updateStatistics();
        classifyQuietly(false);
        refreshFollowed();
        watchPreparation(r.count);
    }
    if (r.operation == "arrange" && r.error.isEmpty()) {
        classifyQuietly(false);
        // Interrompu par une écriture, l'index des fiches se retente un peu plus tard.
        if (!cancelTask_->load())
            QTimer::singleShot(30000, this, &Controller::arrangeLeftovers);
    }
    refreshLibrary();
    // Un dossier de recueils s'importe fichier par fichier : c'est la fin de l'un
    // qui lance le suivant, la base n'en supportant qu'un à la fois.
    nextPendingStudy();
    refresh();
    if (!r.error.isEmpty())
        emit message(r.error, true);
    else if (r.operation == "library") {
        if (r.job.contains("plies"))
            db_->readIndexDepth();
        emit message(r.detail);
    }
    else if (r.operation == "reindex")
        emit message(counted(tr("Index reconstruits pour %1 partie(s).").arg(r.count)));
    else if (r.operation == "combine") {
        const int same = r.job["duplicates"].toInt();
        emit message(counted(tr("Base « %1 » créée : %2 partie(s). Les bases d’origine sont intactes.")
                         .arg(r.job["title"].toString())
                         .arg(r.job["games"].toLongLong())) +
                     (same ? " " + counted(tr("%1 exemplaire(s) en double laissé(s) de côté.").arg(same)) : QString()));
        emit basesMerged(r.job["id"].toLongLong());
    } else if (r.operation == "merge")
        emit message(r.count ? counted(tr("%1 doublon(s) fusionné(s) dans %2 partie(s), annotations comprises ; "
                                  "ils sont dans la corbeille.")
                                   .arg(r.count)
                                   .arg(r.duplicates))
                             : tr("Aucun doublon à fusionner."));
    else if (r.operation == "resumable")
        emit message(counted(tr("Import %1 : %2 partie(s) validée(s), dont %3 nouvelle(s).")
                                 .arg(r.job["status"] == "completed" ? tr("terminé") : tr("en pause"))
                                 .arg(r.job["processed"].toLongLong())
                                 .arg(r.job["added"].toLongLong())) +
                     skippedNote(r.skipped) +
                     (r.job["status"] == "completed"
                            ? QString()
                            : " " + tr("Reprenez-le depuis « Imports PGN reprenables ».")));
    else
        emit message(
            counted(tr("%1 partie(s) importée(s), %2 doublon(s) ignoré(s).").arg(r.count).arg(r.duplicates)) +
            skippedNote(r.skipped));
}
Controller::~Controller() {
    // La séance d'abord : la suite peut attendre un calcul long, que main() finira par couper.
    backupStop_->store(true);
    closing_->store(true);
    ++humanRun_;
    humanPool_.waitForDone();
    try {
        if (trainingActive())
            finishTraining();
        writeSession();
        settings_.sync();
    } catch (...) {
        // Rien ne doit empêcher la fenêtre de se refermer.
    }
    // Engines emit failed() if they do not quit in time while shutting down: by then some
    // members this controller's handlers use are already destroyed, so stop listening first.
    disconnect(&engine_, nullptr, this, nullptr);
    disconnect(&tournament_, nullptr, this, nullptr);
    disconnect(online_, nullptr, this, nullptr);
    tournament_.stop();
    online_->cancel();
    repertoiresEnabled_ = repertoireReadPending_ = false;
    disconnect(&repertoireReader_, nullptr, this, nullptr);
    disconnect(&repertoireWriter_, nullptr, this, nullptr);
    if (cancelRepertoireRead_)
        cancelRepertoireRead_->store(true);
    cancelTask_->store(true);
    stopJudging_->store(true);
    judging_.waitForFinished();
    repertoireReader_.waitForFinished();
    repertoireWriter_.waitForFinished();
    analysisQueue_.shutdown();
    searchEnabled_ = false;
    disconnect(&searchWorker_, nullptr, this, nullptr);
    if (cancelSearch_)
        cancelSearch_->store(true);
    searchWorker_.waitForFinished();
    preparationPending_ = false;
    disconnect(&preparationWorker_, nullptr, this, nullptr);
    if (cancelPreparation_)
        cancelPreparation_->store(true);
    preparationWorker_.waitForFinished();
    // Les deux tâches ajoutées en dernier : sans cette attente, une réponse arrivant
    // pendant la destruction toucherait des membres déjà détruits.
    disconnect(&basePlayers_, nullptr, this, nullptr);
    basePlayers_.waitForFinished();
    disconnect(&classifier_, nullptr, this, nullptr);
    classifier_.waitForFinished();
    disconnect(&endgameWorker_, nullptr, this, nullptr);
    endgameWorker_.waitForFinished();
    disconnect(&statisticsWorker_, nullptr, this, nullptr);
    statisticsWorker_.waitForFinished();
    disconnect(&syncWorker_, nullptr, this, nullptr);
    syncWorker_.waitForFinished();
    disconnect(&positionGamesWorker_, nullptr, this, nullptr);
    if (cancelPositionGames_)
        cancelPositionGames_->store(true);
    positionGamesWorker_.waitForFinished();
    disconnect(&reportWorker_, nullptr, this, nullptr);
    if (cancelReport_)
        cancelReport_->store(true);
    reportWorker_.waitForFinished();
    terrainStop_->store(true);
    disconnect(&statsWorker_, nullptr, this, nullptr);
    statsWorker_.waitForFinished();
    disconnect(&styleWorker_, nullptr, this, nullptr);
    styleWorker_.waitForFinished();
    mistakeWorker_.waitForFinished();
    comparison_.stop();
    backupWorker_.waitForFinished();
    usbWorker_.waitForFinished();
    reviewer_.shutdown();
    gauge_.shutdown();
    scoutEngine_.shutdown();
    cancelTask_->store(true);
    importer_.waitForFinished();
}
void Controller::fail(const std::exception &e) {
    emit message(QString::fromUtf8(e.what()), true);
}
void Controller::refreshLibrary() {
    endgames_.clear();
    cancelPreparation();
    try {
        stats_ = db_->stats();
        cards_ = db_->cards();
        refreshRepertoires();
        players_ = db_->players();
        const auto jobs = db_->importJobs();
        if (jobs != importJobs_) {
            importJobs_ = jobs;
            emit importsChanged();
        }
        const auto sources = db_->sources(), history = db_->importHistory();
        if (sources != sources_ || history != importHistory_) {
            sources_ = sources;
            importHistory_ = history;
            emit sourcesChanged();
        }
        emit libraryChanged();
        updateStudyNav(true);
        requestLibrarySearch();
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Les pièces qui manquent à un camp par rapport à la position de départ, de la dame au
// pion, en figurines. Une promotion peut fausser le compte d'une pièce ; l'écart de
// matériel, lui, est exact.
static QString taken(const std::string &fen, bool white) {
    const std::string kinds = white ? "QRBNP" : "qrbnp";
    const int initial[]{1, 2, 2, 2, 8};
    static const QString glyphs[]{"♛", "♜", "♝", "♞", "♟"};
    const auto placement = fen.substr(0, fen.find(' '));
    QString result;
    for (size_t i = 0; i < kinds.size(); ++i)
        result += glyphs[i].repeated(
            std::max(0, initial[i] - int(std::count(placement.begin(), placement.end(), kinds[i]))));
    return result;
}
static int materialLead(const std::string &fen) {
    const auto placement = fen.substr(0, fen.find(' '));
    int lead = 0;
    for (const char piece : placement)
        if (const auto at = std::string_view("PNBRQpnbrq").find(piece); at != std::string_view::npos)
            lead += (at < 5 ? 1 : -1) * std::array{1, 3, 3, 5, 9}[at % 5];
    return lead;
}
// Ce qu'a donné ce matériel dans la bibliothèque. Des milliers de parties à relire dans une
// grande base : à côté, pour que le coup joué s'affiche tout de suite.
void Controller::readEndgame(qint64 code) {
    endgameCode_ = code;
    if (const auto known = endgames_.constFind(code); known != endgames_.cend()) {
        state_["endgame"] = *known;
        return;
    }
    if (endgameWorker_.isRunning())
        return; // la réponse en cours relancera la bonne question
    endgameWorker_.setFuture(QtConcurrent::run([path = db_->path(), code] {
        try {
            return std::pair(code, t64::Database(path).materialResults(code));
        } catch (const std::exception &) {
            return std::pair(code, QVariantMap());
        }
    }));
}
void Controller::refresh(bool content) {
    endgameCode_ = -1;
    if (gameId_ != navGame_)
        updateStudyNav();
    const QString previousFen = state_.value("fen").toString();
    if (content) {
        dirty_ = true;
        if (!trainingActive())
            autosave_.start();
    }
    if (witness_ && !analysis_)
        askWitness(); // l'analyse est finie, d'où qu'on l'ait arrêtée : le témoin se tait aussi
    forgetNearbyAnswers();
    const auto board = game_.boardAt(node_);
    const auto &current = game_.nodes[node_];
    auto end = t64::gameResult(board);
    QString status = board.sideToMove() == chess::Color::WHITE ? "Trait aux Blancs" : "Trait aux Noirs";
    if (board.inCheck())
        status += " · Échec";
    checkMiniGame(board);
    if (end.second != chess::GameResult::NONE) {
        const bool final = end.first == chess::GameResultReason::CHECKMATE ||
                           end.first == chess::GameResultReason::STALEMATE ||
                           end.first == chess::GameResultReason::INSUFFICIENT_MATERIAL;
        if (final) {
            const bool played = playing_ || localGame_;
            if (played)
                endedGame(playing_);
            if (played && settings_.value("reviewAfterGame", true).toBool())
                QTimer::singleShot(0, this, [this] { analyseGame(); });
            if (played)
                game_.tags["Result"] = end.first == chess::GameResultReason::CHECKMATE
                                           ? (board.sideToMove() == chess::Color::WHITE ? "0-1" : "1-0")
                                           : "1/2-1/2";
            if (playing_ && !endgame_.isEmpty())
                finishEndgame(end.first == chess::GameResultReason::CHECKMATE &&
                                  (board.sideToMove() == chess::Color::WHITE) != humanWhite_,
                              end.first != chess::GameResultReason::CHECKMATE);
            playing_ = false;
            localGame_ = false;
            clockRunning_ = false;
            clock_.stop();
            engine_.stop();
        }
        switch (end.first) {
        case chess::GameResultReason::CHECKMATE:
            status =
                "Échec et mat · " + QString(board.sideToMove() == chess::Color::WHITE ? "les Noirs gagnent"
                                                                                      : "les Blancs gagnent");
            break;
        case chess::GameResultReason::STALEMATE:
            status = "Nulle · Pat";
            break;
        case chess::GameResultReason::INSUFFICIENT_MATERIAL:
            status = "Nulle · Matériel insuffisant";
            break;
        case chess::GameResultReason::FIFTY_MOVE_RULE:
            if (playing_ && !endgame_.isEmpty())
                finishEndgame(false, true);
            status = "Nulle réclamable · Règle des 50 coups";
            break;
        case chess::GameResultReason::THREEFOLD_REPETITION:
            if (playing_ && !endgame_.isEmpty())
                finishEndgame(false, true);
            status = "Nulle réclamable · Triple répétition";
            break;
        default:
            break;
        }
    }
    if (armageddon_ && !playing_ && !localGame_ && game_.tags["Result"] == "1/2-1/2")
        clockResult_ = tr("Nulle : les Noirs remportent l’Armageddon");
    QVariantMap tags;
    for (const auto &[k, v] : game_.tags)
        tags[qs(k)] = qs(v);
    state_ = {
        {"fen", qs(current.fen)},
        {"node", node_},
        {"selected", selected_},
        {"premove", premoveFrom_ < 0 ? QVariantList() : QVariantList{premoveFrom_, premoveTo_}},
        {"flipped", flipped_},
        {"status", status},
        {"comment", t64::withoutMarkers(qs(current.comment))},
        {"title", playerLabel(game_.tags["White"], true) + " — " + playerLabel(game_.tags["Black"], false)},
        {"whiteName", playerLabel(game_.tags["White"], true)},
        {"blackName", playerLabel(game_.tags["Black"], false)},
        {"tags", tags},
        {"dirty", dirty_},
        {"savedId", gameId_},
        // Où l'on en est dans la liste de la bibliothèque : l'analyse s'en sert
        // pour passer à la partie suivante sans revenir à l'onglet.
        {"gameIndex", gameIndex()},
        {"gameCount", games_.size()},
        {"analysis", analysis_},
        {"threat", threatActive()},
        {"takenByWhite", taken(current.fen, false)},
        {"takenByBlack", taken(current.fen, true)},
        {"materialLead", materialLead(current.fen)},
        {"playing", playing_ || localGame_},
        {"ruleElo", playRule().isEmpty() ? 0 : playElo()},
        {"engineGame", playing_},
        {"takeBacksLeft", takeBacksLeft()},
        {"teamTurn", teamName()},
        {"clockRunning", clockRunning_},
        {"whiteClock", QString("%1:%2").arg(whiteMs_ / 60000).arg((whiteMs_ / 1000) % 60, 2, 10, QChar('0'))},
        {"blackClock", QString("%1:%2").arg(blackMs_ / 60000).arg((blackMs_ / 1000) % 60, 2, 10, QChar('0'))},
        {"clockResult", clockResult_},
        {"chess960", game_.chess960},
        {"arrows", annotations()},
        {"squareTexts", squareTexts()},
        {"activeTab", activeTab_},
        {"canUndo", !undo_.empty() && !trainingActive() && !clockRunning_},
        {"canRedo", !redo_.empty() && !trainingActive() && !clockRunning_},
        {"training", trainingActive()},
        {"guessing", guessing_},
        {"guessFound", guessFound_},
        {"guessAsked", guessAsked_},
        {"lessonIndex", lesson_.isEmpty() ? 0 : lessonIndex_ + 1},
        {"lessonCount", int(lesson_.size())},
        {"lessonFound", lessonFound_ + guessFound_},
        {"lessonAsked", lessonAsked_ + guessAsked_},
        {"questions", questions_},
        {"diagram", t64::hasDiagram(current)},
        {"moveTitle", t64::splitComment(current.comment).title},
        {"question", QString::fromStdString(current.comment).contains("[%tqu")},
        // La question posée à l'élève : l'énoncé, les indices déjà donnés et les points
        // encore à prendre.
        {"coach", [&] {
             if (!questions_ || trainingComplete_ || !question_)
                 return QVariantMap();
             QStringList hints;
             for (int i = 0; i < std::min<int>(hintsUsed_, int(question_->hints.size())); ++i)
                 hints << QString::fromStdString(question_->hints[size_t(i)]);
             int best = 0;
             for (const auto &answer : question_->answers)
                 best = std::max(best, answer.points);
             return QVariantMap{{"text", QString::fromStdString(question_->text)},
                                {"hints", hints},
                                {"points", std::max(0, best - questionTries_ - hintsUsed_)},
                                {"tries", 3 - questionTries_}};
         }()},
        {"trainingComplete", trainingComplete_},
        {"trainingFailed", trainingFailed_},
        {"mistake", trainingMistake_},
        {"repertoireTraining", repertoireExercise_.value("repertoire", 0)},
        {"repertoireShuffled", shuffledTraining_ && !repertoireExercise_.isEmpty()},
        {"repertoireDue", repertoireState_.value("due", 0)},
        {"trainingProgress", QString::number(solutionIndex_) + " / " +
                                 QString::number(repertoireExercise_.isEmpty() ? solution_.size() : 1)},
        {"canBack", node_ > 0},
        {"keepable", canKeepPrinted()},
        {"canForward", !current.children.empty()},
        // Une bifurcation, comme sur Lichess : les coups possibles après la position, et
        // celui que → jouera (↑ et ↓ en changent).
        {"fork", [&] {
             QVariantList moves;
             if (current.children.size() > 1)
                 for (int child : current.children)
                     moves << QVariantMap{{"id", child},
                                          {"uci", qs(game_.nodes[child].uci)},
                                          {"san", t64::displaySan(game_.nodes[child].san, frenchNotation())}};
             return moves;
         }()},
        {"forkChoice", forkChoice_},
        {"nag", current.nags.empty() || current.nags[0] == t64::diagramNag ? 0 : current.nags[0]},
        {"nags", [&] {
             QVariantList list;
             for (int nag : current.nags)
                 if (nag != t64::diagramNag)
                     list << nag;
             return list;
         }()},
        {"whiteTurn", board.sideToMove() == chess::Color::WHITE}};
    // Relations d'attaque de la pièce choisie, comme dans ChessBase : une flèche rouge
    // depuis chaque pièce adverse qui l'attaque, une verte depuis chaque pièce qui la
    // défend.
    if (selected_ >= 0 && settings_.value("showAttacks", false).toBool()) {
        const chess::Square square(selected_);
        const auto own = board.at(square).color();
        QVariantList relations;
        for (const auto side : {own, ~own}) {
            auto from = chess::attacks::attackers(board, side, square);
            while (from)
                relations << QVariantMap{
                    {"from", squareName(from.pop())}, {"to", squareName(selected_)}, {"defend", side == own}};
        }
        state_["relations"] = relations;
    }
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    QSet<int> targets;
    // Analyse assistée, comme dans ChessBase : chaque case où la pièce choisie peut aller
    // dit ce que vaut le coup. Le moteur d'abord (meilleur coup, ou à moins d'un
    // demi-pion de lui), puis le matériel : un coup qui l'offre, échanges joués, est rouge.
    QHash<int, QString> assist;
    const bool assisted = selected_ >= 0 && settings_.value("assistedAnalysis", false).toBool();
    QHash<QString, double> engineScores;
    double bestScore = -1e9;
    if (assisted) {
        const double side = board.sideToMove() == chess::Color::WHITE ? 1 : -1;
        for (const auto &line : engineLines_) {
            const auto map = line.toMap();
            if (map["fen"].toString() != qs(current.fen) || map["bound"].toBool())
                continue;
            const auto first = map["uci"].toString().section(' ', 0, 0);
            const double score = map["score"].toDouble() * side;
            engineScores[first] = score;
            bestScore = std::max(bestScore, score);
        }
    }
    if (selected_ >= 0)
        for (auto m : legal) {
            auto u = qs(chess::uci::moveToUci(m, game_.chess960));
            if (u.left(2) != squareName(selected_))
                continue;
            const int to = squareIndex(u.mid(2, 2));
            targets.insert(to);
            if (!assisted)
                continue;
            if (const auto found = engineScores.find(u); found != engineScores.end())
                assist[to] = bestScore - *found < .05 ? "best" : bestScore - *found <= .5 ? "good" : "bad";
            else if (t64::offeredMaterial(board, m) >= 1)
                assist[to] = "bad";
        }
    squares_.clear();
    // Pièces en prise des deux camps, si on les montre.
    QSet<int> hanging;
    if (settings_.value("showHanging", false).toBool())
        for (const auto side : {chess::Color::WHITE, chess::Color::BLACK})
            for (const auto square : t64::hangingPieces(board, side))
                hanging.insert(square.index());
    for (int i = 0; i < 64; ++i) {
        const auto p = board.at(chess::Square(i));
        const bool occupied = p != chess::Piece::NONE;
        static const QStringList glyphs = {"♟", "♞", "♝", "♜", "♛", "♚"};
        const QString glyph = occupied ? glyphs[int(p.type())] : QString();
        squares_ << QVariantMap{
            {"square", squareName(i)},
            {"piece", glyph},
            {"code", occupied ? (p.color() == chess::Color::WHITE ? QString("w") : QString("b")) +
                                    QString("PNBRQK")[int(p.type())]
                              : QString()},
            {"white", occupied && p.color() == chess::Color::WHITE},
            {"occupied", occupied},
            {"legal", targets.contains(i)},
            {"last", current.uci.size() >= 4 && (qs(current.uci).left(2) == squareName(i) ||
                                                 qs(current.uci).mid(2, 2) == squareName(i))},
            {"check", board.inCheck() && i == board.kingSq(board.sideToMove()).index()},
            {"hanging", hanging.contains(i)},
            {"assist", assist.value(i)}};
    }
    try {
        const auto scope = settings_.value("treeScope").toString();
        const auto names = scope.isEmpty() || scope == "all" ? QStringList() : ownNames();
        t64::Database::TreeFilter own{names, scope == "white" ? 1 : scope == "black" ? -1 : 0};
        openings_ = names.isEmpty() ? db_->explorer(qs(current.fen)) : db_->filteredTree(qs(current.fen), own);
        // Les coups de l'arbre dans la notation choisie, comme la notation : « Cf3 » en français.
        for (auto &value : openings_) {
            auto row = value.toMap();
            row["san"] = t64::displaySan(row["san"].toString().toStdString(), frenchNotation());
            value = row;
        }
        // En finale, ce qu'est devenu ce même matériel dans la bibliothèque. Au-delà de six
        // pièces hors pions et rois, ce n'est plus une finale et la requête serait vaine.
        const auto placement = current.fen.substr(0, current.fen.find(' '));
        const auto pieces = std::count_if(placement.begin(), placement.end(),
                                          [](char c) { return std::strchr("NBRQnbrq", c) && c; });
        if (pieces <= 6)
            readEndgame(t64::Database::materialCode(current.fen));
        // Les clés stratégiques de la position, que la recherche avancée sait retrouver.
        QStringList themes;
        const auto found = t64::positionThemes(board);
        for (int i = 0; i < t64::themeCount; ++i)
            if (found >> i & 1)
                themes << QString::fromUtf8(t64::themeKey(i).data(), qsizetype(t64::themeKey(i).size()));
        state_["themes"] = themes;
    } catch (const std::exception &e) {
        fail(e);
    }
    bookMoves_.clear();
    if (book_.isOpen()) {
        const auto moves = book_.moves(board);
        double total = 0;
        for (const auto &entry : moves)
            total += entry.weight;
        for (const auto &entry : moves)
            bookMoves_ << QVariantMap{
                {"uci", qs(chess::uci::moveToUci(entry.move, game_.chess960))},
                {"san", t64::displaySan(chess::uci::moveToSan(board, entry.move), frenchNotation())},
                {"weight", entry.weight},
                {"percent", total > 0 ? qRound(100 * entry.weight / total) : 0}};
    }
    detectOpening();
    try {
        refreshRepertoires(false);
    } catch (const std::exception &e) {
        fail(e);
    }
    refreshNotation();
    refreshPortraits();
    publish();
    if (positionFilter_ && previousFen != qs(current.fen))
        requestLibrarySearch();
    if ((analysis_ || playing_) && !trainingActive() && previousFen != qs(current.fen)) {
        // Une position déjà analysée montre ses lignes tout de suite, sans attendre le
        // moteur ; la recherche part un instant plus tard.
        if (analysis_ && !playing_ && !threatActive())
            if (const auto cached = lineCache_.value(qs(current.fen)); !cached.isEmpty()) {
                engineFen_ = qs(current.fen);
                engineLines_ = cached;
                emit engineChanged();
            }
        analysisTimer_.start();
    }
    if (!trainingActive())
        comparison_.setPosition(qs(current.fen), positionCommand(), game_.chess960);
    watchPlay();
    teamTurn();
    if (!togetherCode_.isEmpty())
        QMetaObject::invokeMethod(this, &Controller::followTogether, Qt::QueuedConnection);
}
void Controller::publish() {
    // Prévenir un écran peut le faire changer de coup : tout est alors déjà annoncé, en plus
    // récent, et « state_ » n'est plus la table qu'on lisait.
    const auto turn = ++published_;
    // Les 64 pièces d'un bloc, pour l'animation des pièces qui glissent : la lire case
    // par case coûtait soixante-quatre recherches à chaque coup.
    QStringList pieces;
    pieces.reserve(squares_.size());
    for (const auto &square : std::as_const(squares_))
        pieces << square.toMap().value("code").toString();
    state_["pieces"] = pieces;
    // Une case par clé : après un coup, seules les deux ou trois cases touchées
    // préviennent l'échiquier, les soixante autres ne sont pas réévaluées.
    for (int i = 0; i < squares_.size(); ++i) {
        const auto key = QStringLiteral("s%1").arg(i);
        if (cells_->value(key) == squares_[i])
            continue;
        cells_->insert(key, squares_[i]);
        if (turn != published_)
            return;
    }
    const auto now = state_;
    for (auto it = now.cbegin(); it != now.cend(); ++it) {
        if (stateObject_->value(it.key()) == it.value())
            continue;
        stateObject_->insert(it.key(), it.value());
        if (turn != published_)
            return;
    }
    // Ce qui ne vaut plus pour cette position (flèches d'attaque, bilan d'une finale) s'efface.
    for (const auto &key : stateObject_->keys())
        if (!now.contains(key) && stateObject_->value(key).isValid()) {
            stateObject_->insert(key, QVariant());
            if (turn != published_)
                return;
        }
    // Un coup en avant s'entend, qu'il soit joué, reçu du moteur ou parcouru ; un saut,
    // un retour ou une partie qu'on ouvre restent silencieux.
    if (node_ != heardNode_) {
        const bool forward =
            node_ > 0 && node_ < int(game_.nodes.size()) && game_.nodes[node_].parent == heardNode_;
        heardNode_ = node_;
        if (forward && settings_.value("sounds", true).toBool())
            t64::playSound(t64::soundFor(game_.nodes[node_].san),
                           settings_.value("soundTheme", "bois").toString(),
                           settings_.value("soundVolume", 80).toInt());
        if (forward && settings_.value("haptics", true).toBool())
            t64::device::vibrate(game_.nodes[node_].san.find_first_of("x+#") != std::string::npos);
        if (forward && settings_.value("announceMoves").toBool())
            announceMove(game_.nodes[node_].san);
    }
    // Les listes : comparées avant d'être annoncées. La plupart des coups ne changent ni
    // les onglets ni les puzzles, et un modèle annoncé reconstruit tout ce qui l'affiche.
    const auto announce = [](auto &shown, const auto &now, auto signal) {
        if (shown == now)
            return;
        shown = now;
        signal();
    };
    announce(shownSquares_, squares_, [this] { emit squaresChanged(); });
    announce(shownOpenings_, openings_, [this] {
        openingsModel_->setRows(openings_);
        emit openingsChanged();
    });
    announce(shownBook_, bookMoves_, [this] { emit bookMovesChanged(); });
    announce(shownTabs_, tabs(), [this] { emit tabsChanged(); });
    announce(shownPuzzles_, puzzles(), [this] { emit puzzlesChanged(); });
    watchChild();
    emit changed();
}
void Controller::openBook() {
    const auto path = settings_.value("bookPath").toString();
    if (path.isEmpty())
        book_ = {};
    else if (!book_.open(path.toStdU16String())) { // sous Windows, un chemin étroit perdrait les accents
        book_ = {};
        emit message(tr("Livre d'ouvertures illisible : ") + path, true);
    }
}
QVariantList Controller::typedMoves(const QString &text) const {
    const auto board = game_.boardAt(node_);
    QVariantList found;
    for (const auto &uci : t64::typedMatches(board, text, frenchNotation())) {
        const auto move = chess::uci::uciToMove(board, uci.toStdString());
        found << QVariantMap{{"uci", uci},
                             {"san", t64::displaySan(chess::uci::moveToSan(board, move), frenchNotation())}};
    }
    return found;
}

bool Controller::playTyped(const QString &text) {
    const auto found = t64::typedMatches(game_.boardAt(node_), text, frenchNotation());
    if (found.size() != 1)
        return false;
    move(found.first());
    return true;
}

QString Controller::moveText(const std::string &san) const { return t64::displaySan(san, frenchNotation()); }

int Controller::frenchNotation() const {
    if (settings_.value("figurines", false).toBool())
        return t64::Figurines;
    // Les lettres françaises (C, F, T, D, R) en français seulement ; l'espagnol a les
    // siennes, mais les lettres anglaises du PGN restent les plus lues.
    return t64::UiTranslator::resolve(settings_.value("language", "auto").toString()) == "fr"
               ? t64::FrenchLetters
               : t64::EnglishLetters;
}
// Le coup courant n'entre pas dans ces listes : l'affichage le compare lui-même au nœud
// actif. Parcourir une partie ne change donc rien ici, et la notation n'est redessinée
// que lorsqu'un coup, un commentaire ou une annotation a réellement bougé.
// La liste plate des coups (export PDF) : calculée à la demande. Rebâtie à chaque pas,
// elle coûtait autant que l'affichage de toute la notation.
QVariantList Controller::notation() const {
    QVariantList notation_;
    notation_ << QVariantMap{{"id", 0},
                             {"text", "Position initiale"},
                             {"depth", 0},
                             {"comment", qs(game_.nodes[0].comment)},
                             {"active", node_ == 0}};
    std::function<void(int, int)> visit = [&](int n, int depth) {
        if (depth > 128)
            return;
        while (n > 0 && notation_.size() < 10000) {
            const auto &v = game_.nodes[n];
            const auto turn = t64::fenTurn(game_.nodes[v.parent].fen);
            QString label = QString::number(turn.number) + (turn.white ? ". " : "… ") + qs(v.san);
            label = t64::withNags(label, v.nags);
            notation_ << QVariantMap{{"id", n},
                                     {"text", label},
                                     {"depth", depth},
                                     {"comment", qs(v.comment)},
                                     {"active", n == node_}};
            const auto &siblings = game_.nodes[v.parent].children;
            if (siblings[0] == n)
                for (size_t k = 1; k < siblings.size(); ++k)
                    visit(siblings[k], depth + 1);
            n = v.children.empty() ? -1 : v.children[0];
        }
    };
    if (!game_.nodes[0].children.empty())
        visit(game_.nodes[0].children[0], 0);
    return notation_;
}
// Deux chemins vers la même position : chaque coup renvoie au premier autre qui y mène. Une
// répétition n'en est pas une : les deux coups seraient sur la même ligne.
void Controller::findTranspositions() {
    const auto &nodes = game_.nodes;
    std::unordered_map<std::uint64_t, std::vector<int>> places;
    std::vector<int> enter(nodes.size(), -1), leave(nodes.size(), -1), stack{0};
    int time = 0;
    while (!stack.empty()) {
        const int n = stack.back();
        if (enter[size_t(n)] >= 0) {
            leave[size_t(n)] = time;
            stack.pop_back();
            continue;
        }
        enter[size_t(n)] = time++;
        if (n > 0)
            places[nodes[size_t(n)].hash].push_back(n);
        const auto &children = nodes[size_t(n)].children;
        stack.insert(stack.end(), children.rbegin(), children.rend());
    }
    const auto above = [&](int a, int b) {
        return enter[size_t(a)] <= enter[size_t(b)] && leave[size_t(b)] <= leave[size_t(a)];
    };
    QVariantMap found;
    for (const auto &[hash, same] : places)
        if (same.size() > 1)
            for (const int n : same)
                for (const int other : same)
                    if (!above(n, other) && !above(other, n)) {
                        const auto &before = nodes[size_t(nodes[size_t(other)].parent)].fen;
                        const auto number = QString::fromStdString(before.substr(before.rfind(' ') + 1));
                        const bool white = before.find(" w ") != std::string::npos;
                        found[QString::number(n)] =
                            QVariantMap{{"to", other}, {"text", number + (white ? ". " : "… ") + moveText(nodes[size_t(other)].san)}};
                        break;
                    }
    transpositions_ = std::move(found);
}
void Controller::refreshNotation() {
    // La notation ne dépend que du contenu de la partie, pas du coup affiché : une
    // empreinte des coups, commentaires et symboles évite de la rebâtir à chaque pas.
    size_t signature = std::hash<int>{}(frenchNotation()) ^ (game_.nodes.size() << 1);
    for (const auto &node : game_.nodes) {
        signature = signature * 1099511628211ull ^ std::hash<std::string>{}(node.uci);
        signature = signature * 1099511628211ull ^ std::hash<std::string>{}(node.comment);
        signature = signature * 1099511628211ull ^ size_t(node.parent + 1);
        for (int nag : node.nags)
            signature = signature * 31 + size_t(nag);
        // L'arbre lui-même : un coup supprimé est seulement détaché de son parent, une
        // variante promue change l'ordre des enfants.
        for (int child : node.children)
            signature = signature * 1099511628211ull ^ size_t(child + 7);
        signature = signature * 1099511628211ull ^ size_t(0x5bd1e995);
    }
    if (signature == notationSignature_ && !moveRows_.isEmpty())
        return;
    notationSignature_ = signature;
    findTranspositions();
    auto rows = t64::moveRows(game_, -1, frenchNotation());
    auto flow = t64::moveFlow(game_, -1, frenchNotation());
    if (rows == moveRows_ && flow == moveFlow_)
        return;
    moveRows_ = std::move(rows);
    moveFlow_ = std::move(flow);
    moveRowsModel_->setRows(moveRows_);
    moveFlowModel_->setRows(moveFlow_);
    emit notationChanged();
}
void Controller::writeSession(bool background) {
    if (trainingActive())
        return;
    storeTab(false);
    QJsonArray tabs;
    for (const auto &study : studies_) {
        const auto &v = study.position;
        QJsonArray path;
        QStringList moves;
        for (int n = v.node; n > 0; n = v.game.nodes[n].parent)
            moves.prepend(qs(v.game.nodes[n].uci));
        for (const auto &m : moves)
            path.append(m);
        tabs.append(QJsonObject{
            {"pgn", qs(v.game.pgn())}, {"path", path}, {"id", QString::number(v.id)}, {"dirty", v.dirty}});
    }
    QJsonObject json{{"library", db_->path()}, {"tabs", tabs}, {"activeTab", activeTab_}};
    auto bytes = QJsonDocument(json).toJson(QJsonDocument::Compact);
    require(bytes.size() <= 64 * 1024 * 1024,
            "Session trop volumineuse : enregistrez et fermez quelques onglets.");
    // Une écriture à la fois, dans l'ordre : la précédente se termine avant la suivante.
    sessionWriter_.waitForFinished();
    if (!background) {
        atomicWrite(sessionPath_, bytes);
        return;
    }
    sessionWriter_.setFuture(QtConcurrent::run([path = sessionPath_, bytes] {
        try {
            atomicWrite(path, bytes);
            return QString();
        } catch (const std::exception &e) {
            return QString::fromUtf8(e.what());
        }
    }));
}
void Controller::checkpoint() {
    if (trainingActive())
        finishTraining();
    if (dirty_) {
        require(!busy_, "Attendez la fin du traitement ou interrompez-le avant de changer d’étude.");
        gameId_ = db_->save(game_, gameId_);
        dirty_ = false;
        refreshLibrary();
    }
    writeSession();
}
void Controller::replaceGame(t64::Game game, qint64 id) {
    if (id)
        for (int i = 0; i < int(studies_.size()); ++i)
            if ((i == activeTab_ ? gameId_ : studies_[i].position.id) == id) {
                switchTab(i);
                emit showAnalysis();
                return;
            }
    require(studies_.size() < 16, "16 études ouvertes : fermez un onglet avant d’en ouvrir un autre.");
    checkpoint();
    cancelReview();
    stopPlaying();
    storeTab();
    studies_.emplace_back();
    activeTab_ = int(studies_.size()) - 1;
    adoptGame(std::move(game), id);
}
// La partie prend la place de celle de l’onglet courant : tout ce qui
// appartenait à la précédente — analyse, variantes essayées, horloge — s’en va
// avec elle.
void Controller::adoptGame(t64::Game game, qint64 id) {
    undo_.clear();
    redo_.clear();
    review_.clear();
    reviewQuality_.clear();
    commentNode_ = -1;
    clockResult_.clear();
    armageddon_ = false;
    emit reviewChanged();
    game_ = std::move(game);
    gameId_ = id;
    node_ = 0;
    selected_ = -1;
    dirty_ = false;
    if (id > 0)
        orientForOwnGame();
    forgetEngineLines();
    emit engineChanged();
    refresh();
    writeSession();
    emit showAnalysis();
}
// Une de vos parties s'ouvre de votre côté de l'échiquier, comme dans Scid vs. PC : vos
// noms sont ceux des profils et des comptes en ligne. Une partie où l'on ne vous trouve
// pas, ou des deux côtés, garde l'orientation choisie.
void Controller::orientForOwnGame() {
    if (!settings_.value("autoFlip", true).toBool())
        return;
    // Un chapitre d'étude dit de quel côté le regarder (balise Orientation de Lichess).
    if (const auto it = game_.tags.find("Orientation"); it != game_.tags.end()) {
        const auto side = QString::fromStdString(it->second).trimmed().toLower();
        if (side == "white" || side == "black") {
            if (flipped_ != (side == "black")) {
                flipped_ = side == "black";
                settings_.setValue("flipped", flipped_);
            }
            return;
        }
    }
    QStringList names;
    for (const auto &value : profiles()) {
        const auto profile = value.toMap();
        names << profile["name"].toString();
        for (const auto &account : profile["accounts"].toList())
            names << account.toMap()["user"].toString();
    }
    for (const auto &value : settings_.value("onlineAccounts").toList())
        names << value.toMap()["user"].toString();
    names.removeAll(QString());
    const auto plays = [&](const char *side) {
        const auto it = game_.tags.find(side);
        return it != game_.tags.end() &&
               names.contains(QString::fromStdString(it->second).trimmed(), Qt::CaseInsensitive);
    };
    const bool white = plays("White"), black = plays("Black");
    if (white == black || flipped_ == black)
        return;
    flipped_ = black;
    settings_.setValue("flipped", flipped_);
}
void Controller::newGame() {
    try {
        replaceGame(t64::Game());
        game_.tags["Date"] = QDate::currentDate().toString("yyyy.MM.dd").toStdString();
        refresh();
        writeSession();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::loadGame(qint64 id) {
    try {
        replaceGame(db_->load(id), id);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::loadGameAt(qint64 id, const QString &fen) {
    loadGame(id);
    if (gameId_ != id)
        return;
    const auto wanted = t64::positionKey(fen.toStdString());
    for (int node : game_.mainline())
        if (t64::positionKey(game_.nodes[node].fen) == wanted) {
            navigate(node);
            return;
        }
}
void Controller::saveGame(bool copy) {
    try {
        require(!trainingActive(), "Terminez l’entraînement avant de sauvegarder.");
        require(!busy_, "Attendez la fin du traitement avant d’enregistrer.");
        gameId_ = db_->save(game_, copy ? 0 : gameId_);
        dirty_ = false;
        linkClubResult();
        if (!copy)
            syncStudyFile(db_->studyOf(gameId_, studyHint_));
        writeSession();
        refreshLibrary();
        refresh();
        emit message(tr("Partie enregistrée dans la bibliothèque."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::setFen(const QString &fen) {
    try {
        replaceGame(t64::Game(fen.trimmed().toStdString()));
        dirty_ = true;
        writeSession();
        refresh();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::search(const QString &query, const QString &result, bool favorite, bool position,
                        bool trash) {
    query_ = query;
    resultFilter_ = result;
    favoritesOnly_ = favorite;
    positionFilter_ = position;
    trashFilter_ = trash;
    requestLibrarySearch();
}
void Controller::favorite(qint64 id, bool value) {
    try {
        require(!busy_, "Traitement en cours.");
        db_->favorite(id, value);
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::setMedals(qint64 id, int medals) {
    try {
        require(!busy_, "Traitement en cours.");
        db_->setMedals(id, medals);
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::trash(qint64 id, bool value) {
    try {
        require(!busy_, "Traitement en cours.");
        db_->trash(id, value);
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::setCollection(qint64 id, const QString &c) {
    try {
        require(!busy_, "Traitement en cours.");
        db_->collection(id, c);
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::classifyQuietly(bool announce) {
    // Mesuré : deux secondes sur cent mille parties sans code. Sur le fil de l'interface,
    // c'était la fenêtre figée après chaque import d'une grande base.
    if (classifier_.isRunning())
        return;
    const auto path = db_->path();
    const auto table = openingPositions();
    if (table.isEmpty()) {
        if (announce)
            emit message(tr("Table des ouvertures illisible."), true);
        return;
    }
    classifyAnnounces_ = announce;
    classifier_.setFuture(QtConcurrent::run([path, table] {
        try {
            t64::Database db(path);
            return db.classifyOpenings(table);
        } catch (const std::exception &) {
            // Un classement manqué ne doit pas faire échouer l'import qui vient de réussir.
            return -1;
        }
    }));
}
QVariantMap Controller::openingPositions() const {
    // La table des ouvertures est une ressource de l'application : la base ne peut pas la
    // lire elle-même, on la lui passe. Clé = empreinte Zobrist de la position, celle-là
    // même qu'elle indexe. Lue une fois, elle resservira au rapport d'ouverture.
    static QVariantMap table;
    if (!table.isEmpty())
        return table;
    QFile file(":/assets/openings/positions.tsv");
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return table;
    while (!file.atEnd()) {
        const auto columns = QString::fromUtf8(file.readLine()).trimmed().split('\t');
        if (columns.size() < 2 || columns[0].isEmpty())
            continue;
        table[QString::number(qint64(t64::positionHash(columns[0].toStdString())))] = columns[1];
    }
    t64::Database::useOpeningCodes(table);
    return table;
}
void Controller::classifyLibraryOpenings() {
    try {
        require(!busy_ && !classifier_.isRunning(), "Traitement en cours.");
        classifyQuietly(true);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::groupLibraryByOpening() {
    try {
        require(!busy_, "Traitement en cours.");
        // On range par famille — « Défense sicilienne » — et non par chacune de ses
        // dizaines de variantes : une collection par variante ne range rien.
        QMap<QString, QMap<QString, int>> tally;
        for (const auto *volume : {"a", "b", "c", "d", "e"}) {
            QFile file(":/assets/openings/" + QString(volume) + ".tsv");
            if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;
            file.readLine(); // en-tête
            while (!file.atEnd()) {
                const auto columns = QString::fromUtf8(file.readLine()).trimmed().split('\t');
                if (columns.size() < 2 || columns[0].size() != 3)
                    continue;
                const auto family = columns[1].section(':', 0, 0).trimmed();
                if (!family.isEmpty())
                    ++tally[columns[0]][family];
            }
        }
        QVariantMap labels;
        for (auto code = tally.cbegin(); code != tally.cend(); ++code) {
            // Un code couvre parfois plusieurs familles : on retient celle qu'il désigne
            // le plus souvent, pour que l'étiquette dise ce qu'on rencontre d'ordinaire.
            QString best;
            int most = 0;
            for (auto family = code.value().cbegin(); family != code.value().cend(); ++family)
                if (family.value() > most) {
                    most = family.value();
                    best = family.key();
                }
            // La collection porte le seul nom de famille : le code ECO a déjà sa colonne,
            // et le répéter ici ferait une collection par code au lieu d'une par ouverture.
            labels[code.key()] = best;
        }
        require(!labels.isEmpty(), "Table des ouvertures illisible.");
        QSet<QString> families;
        for (const auto &label : labels)
            families.insert(label.toString());
        runLibraryTask("library", [labels, families = families.size()](t64::Database &db, ImportResult &r) {
            r.detail = counted(tr("%1 partie(s) rangée(s) en %2 ouverture(s).").arg(db.groupByOpening(labels)).arg(families));
        });
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::copyText(const QString &what) {
    QGuiApplication::clipboard()->setText(what == "fen" ? qs(game_.nodes[node_].fen) : qs(game_.pgn()));
    emit message(what.toUpper() + tr(" copié."));
}
void Controller::openDataFolder() {
    QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(db_->path()).absolutePath()));
}
bool Controller::smokeTest(QString *error) {
    try {
        node_ = game_.play(0, "e2e4");
        node_ = game_.play(node_, "e7e5");
        game_.play(1, "c7c5");
        refresh(true);
        gameId_ = db_->save(game_);
        auto loaded = db_->load(gameId_);
        require(loaded.nodes.size() == 4, "Smoke: save/load mismatch");
        // Un profil d'exemple : sans lui la page Profils n'a aucune carte à peindre,
        // et sa fiche — portrait, titre, drapeau — échappait à la traversée.
        addProfile("Sïmzy");
        setFideDetails(0, "1503014", "Exemple, Profil", 2100, 0, 1950, "gm", "fra");
        refreshLibrary();
        return true;
    } catch (const std::exception &e) {
        *error = QString::fromUtf8(e.what());
        return false;
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
#include "controller.h"
#include "annotations.h"
#include "basewriter.h"
#include "device.h"
#include "unpack.h"
#include "accuracy.h"
#include "bookfile.h"
#include "archive.h"
#include "chessbase.h"
#include "croissant.h"
#include "discovery.h"
#include "hardware.h"
#include "html_export.h"
#include "move_notation.h"
#include "qr.h"
#include "scheduling.h"
#include "scid.h"
#include "sounds.h"
#include "styles.h"
#include "tactics.h"
#include "themes.h"
#include "require.h"
#include <QBuffer>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDate>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QScopeGuard>
#include <QUrl>
#include <QUuid>
#include <QtConcurrent>
#include <algorithm>
#include <array>
#include <cstring>
#include <functional>
#include <thread>
using t64::require;

namespace {
QString s(const std::string &v) {
    return QString::fromStdString(v);
}
QString squareName(int index) {
    return QString(QChar('a' + index % 8)) + QChar('1' + index / 8);
}
int squareIndex(const QString &sq) {
    return sq.size() == 2 && sq[0] >= 'a' && sq[0] <= 'h' && sq[1] >= '1' && sq[1] <= '8'
               ? (sq[1].unicode() - '1') * 8 + sq[0].unicode() - 'a'
               : -1;
}
void atomicWrite(const QString &path, const QByteArray &bytes) {
    QSaveFile f(path);
    require(f.open(QIODevice::WriteOnly), f.errorString());
    require(f.write(bytes) == bytes.size(), f.errorString());
    require(f.commit(), f.errorString());
}
} // namespace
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
            account["token"] = token;
            account["play"] = lichessLogin_->scope().contains("board:play");
            account["arenas"] = lichessLogin_->scope().contains("tournament:write");
            list[index] = account;
            settings_.setValue("onlineAccounts", list);
            emit accountsChanged();
            emit message(
                tr("Compte Lichess %1 connecté : livre Lichess accessible, parties téléchargées plus vite.")
                    .arg(user));
            syncOnlineAccount(index);
        });
    connect(&lichessPlay_, &t64::LichessPlay::started, this, &Controller::beginLichessGame);
    connect(&lichessPlay_, &t64::LichessPlay::moved, this, [this](const QString &san) {
        if (settings_.value("sounds", true).toBool())
            t64::playSound(t64::soundFor(san.toStdString()), settings_.value("soundTheme", "bois").toString(),
                           settings_.value("soundVolume", 80).toInt());
    });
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
                                   ? tr("Base importée : %1 nouvelles parties, %2 déjà présentes.")
                                         .arg(r.count)
                                         .arg(r.duplicates)
                                   : r.error);
    // Taille du lot que le bouton de bilan proposera. Un import raté ou une
    // reconstruction d'index n'ajoutent rien de neuf à passer en revue.
    const bool maintenance =
        r.operation == "reindex" || r.operation == "merge" || r.operation == "combine" ||
        r.operation == "library" || r.operation == "arrange";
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
    else if (r.operation == "library")
        emit message(r.detail);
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
        emit message(tr("Import %1 : %2 parties validées, dont %3 nouvelles.")
                         .arg(r.job["status"] == "completed" ? tr("terminé") : tr("en pause"))
                         .arg(r.job["processed"].toLongLong())
                         .arg(r.job["added"].toLongLong()) +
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
    const QString previousFen = state_["fen"].toString();
    if (content) {
        dirty_ = true;
        if (!trainingActive())
            autosave_.start();
    }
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
    QVariantMap tags;
    for (const auto &[k, v] : game_.tags)
        tags[s(k)] = s(v);
    state_ = {
        {"fen", s(current.fen)},
        {"node", node_},
        {"selected", selected_},
        {"premove", premoveFrom_ < 0 ? QVariantList() : QVariantList{premoveFrom_, premoveTo_}},
        {"flipped", flipped_},
        {"status", status},
        {"comment", t64::withoutMarkers(s(current.comment))},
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
                                          {"uci", s(game_.nodes[child].uci)},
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
            if (map["fen"].toString() != s(current.fen) || map["bound"].toBool())
                continue;
            const auto first = map["uci"].toString().section(' ', 0, 0);
            const double score = map["score"].toDouble() * side;
            engineScores[first] = score;
            bestScore = std::max(bestScore, score);
        }
    }
    if (selected_ >= 0)
        for (auto m : legal) {
            auto u = s(chess::uci::moveToUci(m, game_.chess960));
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
            {"last", current.uci.size() >= 4 && (s(current.uci).left(2) == squareName(i) ||
                                                 s(current.uci).mid(2, 2) == squareName(i))},
            {"check", board.inCheck() && i == board.kingSq(board.sideToMove()).index()},
            {"hanging", hanging.contains(i)},
            {"assist", assist.value(i)}};
    }
    try {
        const auto scope = settings_.value("treeScope").toString();
        const auto names = scope.isEmpty() || scope == "all" ? QStringList() : ownNames();
        t64::Database::TreeFilter own{names, scope == "white" ? 1 : scope == "black" ? -1 : 0};
        openings_ = names.isEmpty() ? db_->explorer(s(current.fen)) : db_->filteredTree(s(current.fen), own);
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
                {"uci", s(chess::uci::moveToUci(entry.move, game_.chess960))},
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
    if (positionFilter_ && previousFen != s(current.fen))
        requestLibrarySearch();
    if ((analysis_ || playing_) && !trainingActive() && previousFen != s(current.fen)) {
        // Une position déjà analysée montre ses lignes tout de suite, sans attendre le
        // moteur ; la recherche part un instant plus tard.
        if (analysis_ && !playing_ && !threatActive())
            if (const auto cached = lineCache_.value(s(current.fen)); !cached.isEmpty()) {
                engineFen_ = s(current.fen);
                engineLines_ = cached;
                emit engineChanged();
            }
        analysisTimer_.start();
    }
    if (!trainingActive())
        comparison_.setPosition(s(current.fen), positionCommand(), game_.chess960);
    watchPlay();
    if (!togetherCode_.isEmpty())
        QMetaObject::invokeMethod(this, &Controller::followTogether, Qt::QueuedConnection);
}
void Controller::publish() {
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
        if (cells_->value(key) != squares_[i])
            cells_->insert(key, squares_[i]);
    }
    for (auto it = state_.cbegin(); it != state_.cend(); ++it)
        if (stateObject_->value(it.key()) != it.value())
            stateObject_->insert(it.key(), it.value());
    // Ce qui ne vaut plus pour cette position (flèches d'attaque, bilan d'une finale) s'efface.
    for (const auto &key : stateObject_->keys())
        if (!state_.contains(key) && stateObject_->value(key).isValid())
            stateObject_->insert(key, QVariant());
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
                             {"comment", s(game_.nodes[0].comment)},
                             {"active", node_ == 0}};
    std::function<void(int, int)> visit = [&](int n, int depth) {
        if (depth > 128)
            return;
        while (n > 0 && notation_.size() < 10000) {
            const auto &v = game_.nodes[n];
            const auto turn = t64::fenTurn(game_.nodes[v.parent].fen);
            QString label = QString::number(turn.number) + (turn.white ? ". " : "… ") + s(v.san);
            label = t64::withNags(label, v.nags);
            notation_ << QVariantMap{{"id", n},
                                     {"text", label},
                                     {"depth", depth},
                                     {"comment", s(v.comment)},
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
            moves.prepend(s(v.game.nodes[n].uci));
        for (const auto &m : moves)
            path.append(m);
        tabs.append(QJsonObject{
            {"pgn", s(v.game.pgn())}, {"path", path}, {"id", QString::number(v.id)}, {"dirty", v.dirty}});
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
void Controller::clickSquare(const QString &sq) {
    int index = squareIndex(sq);
    if (index < 0)
        return;
    if (selected_ == index) {
        selected_ = -1;
        refresh();
        return;
    }
    if (premoving()) {
        const auto piece = game_.boardAt(node_).at(chess::Square(index));
        const bool own = piece != chess::Piece::NONE && (piece.color() == chess::Color::WHITE) == humanWhite_;
        if (!own && selected_ >= 0)
            setPremove(selected_, index);
        else {
            // Toucher une autre pièce la choisit ; toucher ailleurs annule le coup prévu.
            premoveFrom_ = premoveTo_ = -1;
            selected_ = own ? index : -1;
            refresh();
        }
        return;
    }
    if (selected_ >= 0) {
        const auto from = squareName(selected_);
        auto b = game_.boardAt(node_);
        auto p = b.at(chess::Square(index));
        if (p == chess::Piece::NONE || p.color() != b.sideToMove() ||
            (game_.chess960 && b.at(chess::Square(selected_)).type() == chess::PieceType::KING &&
             p.type() == chess::PieceType::ROOK)) {
            tryMove(from, sq);
            return;
        }
    }
    const auto b = game_.boardAt(node_);
    auto p = b.at(chess::Square(index));
    if (p != chess::Piece::NONE && p.color() == b.sideToMove())
        selected_ = index;
    else
        selected_ = -1;
    refresh();
}
void Controller::tryMove(const QString &from, const QString &to) {
    if (squareIndex(from) < 0 || squareIndex(to) < 0)
        return;
    if (premoving()) {
        setPremove(squareIndex(from), squareIndex(to));
        return;
    }
    auto b = game_.boardAt(node_);
    chess::Movelist list;
    chess::movegen::legalmoves(list, b);
    QStringList candidates;
    for (auto m : list) {
        auto u = s(chess::uci::moveToUci(m, game_.chess960));
        if (u.left(4) == from + to)
            candidates << u;
    }
    if (candidates.size() > 1) {
        emit promotionNeeded(from + to);
        return;
    }
    if (candidates.size() == 1)
        move(candidates[0]);
    else {
        selected_ = -1;
        refresh();
        emit message(tr("Ce coup n’est pas légal."));
    }
}
void Controller::move(const QString &uci) {
    try {
        if (playRepertoireAnswer(uci))
            return;
        if (playing_) {
            auto b = game_.boardAt(node_);
            require((b.sideToMove() == chess::Color::WHITE) == humanWhite_, "Le moteur réfléchit.");
            if (duoRefuses(uci)) {
                selected_ = -1;
                return refresh();
            }
        }
        require(nearbyAnswering_ || !nearbyWaits(), "Votre adversaire réfléchit.");
        if (questions_) {
            if (trainingComplete_ || solutionIndex_ >= solution_.size() || !question_)
                return;
            // Toute réponse à points de l'entraîneur est bonne ; chaque essai manqué et chaque
            // indice coûtent un point, et le troisième essai manqué donne la réponse.
            const auto &answers = question_->answers;
            const auto answer = std::find_if(answers.begin(), answers.end(), [&](const t64::TrainingAnswer &a) {
                return a.points > 0 && QString::fromStdString(a.uci) == uci;
            });
            int best = 0;
            for (const auto &each : answers)
                best = std::max(best, each.points);
            ++questionTries_;
            if (answer == answers.end() && questionTries_ < 3 && uci != "0000") {
                const auto why = questionMistake(uci);
                emit message(tr("Ce n’est pas ce coup.") + (why.isEmpty() ? "" : " " + why) + " " +
                             counted(tr("Encore %n essai(s).", nullptr, 3 - questionTries_)));
                refresh();
                return;
            }
            const int points =
                answer == answers.end() ? 0 : std::max(0, answer->points - (questionTries_ - 1) - hintsUsed_);
            guessFound_ += points;
            guessAsked_ += best;
            const auto mainSan = moveText(beforeTraining_.nodes[beforeTraining_.mainline()[solutionIndex_ + 1]].san);
            if (answer == answers.end()) {
                // Le commentateur peut préférer un autre coup que celui de la partie.
                const auto top = std::max_element(answers.begin(), answers.end(),
                                                  [](const auto &x, const auto &y) { return x.points < y.points; });
                const auto main = std::find_if(answers.begin(), answers.end(), [&](const t64::TrainingAnswer &a) {
                    return QString::fromStdString(a.uci) == solution_[solutionIndex_];
                });
                const auto board = game_.boardAt(node_);
                emit message(tr("Le coup à trouver était %1.")
                                 .arg(main->points < top->points
                                          ? moveText(chess::uci::moveToSan(board, chess::uci::uciToMove(board, top->uci)))
                                          : mainSan));
            }
            else if (QString::fromStdString(answer->uci) != solution_[solutionIndex_])
                emit message(tr("Bonne réponse.") +
                             (answer->feedback.empty() ? "" : " " + QString::fromStdString(answer->feedback)) + " " +
                             tr("L’étude continue par %1.").arg(mainSan));
            else if (!answer->feedback.empty())
                emit message(QString::fromStdString(answer->feedback));
            advanceQuestions();
            return;
        }
        if (guessing_) {
            if (trainingComplete_ || solutionIndex_ >= solution_.size())
                return;
            // Un seul essai : trouvé ou non, c'est le coup de la partie qui est joué, puis
            // la réponse adverse. On compare ce que l'on a cherché, pas ce que l'on a répété.
            const auto expected = solution_[solutionIndex_];
            const bool found = uci == expected;
            ++guessAsked_;
            guessFound_ += found;
            node_ = game_.play(node_, expected.toStdString());
            copyGuessComment(node_, solutionIndex_);
            const auto played = moveText(game_.nodes[node_].san);
            ++solutionIndex_;
            if (solutionIndex_ < solution_.size()) {
                node_ = game_.play(node_, solution_[solutionIndex_].toStdString());
                copyGuessComment(node_, solutionIndex_);
                ++solutionIndex_;
            }
            trainingComplete_ = solutionIndex_ >= solution_.size();
            selected_ = -1;
            refresh();
            if (trainingComplete_)
                emit message(
                    counted(tr("Partie terminée : %1 coup(s) trouvé(s) sur %2.").arg(guessFound_).arg(guessAsked_)));
            else if (!found)
                emit message(tr("Le coup de la partie était %1.").arg(played));
            return;
        }
        if (trainingActive()) {
            if (trainingComplete_)
                return;
            const bool mate = acceptPuzzleMate(uci);
            if (!mate && (solutionIndex_ >= solution_.size() || uci != solution_[solutionIndex_])) {
                trainingFailed_ = true;
                if (rushActive() && puzzleId_) {
                    selected_ = -1;
                    QString answer = solution_.value(solutionIndex_);
                    try {
                        auto copy = game_;
                        answer = moveText(copy.nodes[size_t(copy.play(node_, answer.toStdString()))].san);
                    } catch (...) {
                    }
                    emit message(tr("Raté : la solution était %1.").arg(answer));
                    rushMiss();
                    refresh();
                    return;
                }
                // Le parcours après une erreur : le coup tenté, ce qui le punit tout de suite
                // (un mat, sinon la meilleure prise), puis réessayer ou continuer.
                trainingMistake_.clear();
                try {
                    auto copy = game_;
                    const int tried = copy.play(node_, uci.toStdString());
                    int gain = 0;
                    bool mated = false;
                    const auto reply =
                        QString::fromStdString(t64::immediateRefutation(copy.boardAt(tried), &gain, &mated));
                    QVariantList marks{
                        QVariantMap{{"from", uci.left(2)}, {"to", uci.mid(2, 2)}, {"color", "#d75050"}}};
                    QString note;
                    if (!reply.isEmpty()) {
                        const auto answer = moveText(copy.nodes[copy.play(tried, reply.toStdString())].san);
                        marks << QVariantMap{
                            {"from", reply.left(2)}, {"to", reply.mid(2, 2)}, {"color", "#e08a2b"}};
                        note = mated ? tr("%1 ? %2 donne mat.").arg(moveText(copy.nodes[tried].san), answer)
                                     : counted(tr("%1 ? %2 gagne %3 point(s) de matériel.")
                                           .arg(moveText(copy.nodes[tried].san), answer)
                                           .arg(gain));
                    } else
                        note = tr("%1 n’est pas puni tout de suite, mais la solution est plus forte.")
                                   .arg(moveText(copy.nodes[tried].san));
                    trainingMistake_ = {{"move", uci}, {"reply", reply}, {"note", note}, {"marks", marks}};
                } catch (...) {
                    // L'explication est un plus : sans elle, la faute reste signalée.
                }
                refresh();
                emit message(puzzleId_ ? tr("Pas le bon coup. Essaie encore.")
                                       : tr("Ce n’est pas le coup du répertoire. Essaie encore."));
                return;
            }
            trainingMistake_.clear();
            node_ = game_.play(node_, uci.toStdString());
            ++solutionIndex_;
            if (solutionIndex_ < solution_.size()) {
                node_ = game_.play(node_, solution_[solutionIndex_].toStdString());
                ++solutionIndex_;
            }
            if (solutionIndex_ >= solution_.size() && puzzleId_) {
                trainingComplete_ = true;
                finishPuzzle();
            } else if (solutionIndex_ >= solution_.size()) {
                trainingComplete_ = true;
                db_->review(cardId_, !trainingFailed_);
                refreshLibrary();
                emit message(trainingFailed_ ? tr("Ligne terminée. Nouvelle révision demain.")
                                             : tr("Bien joué ! La prochaine révision est programmée."));
            }
            selected_ = -1;
            refresh();
            return;
        }
        if (clockRunning_) {
            tickClock();
            if (!clockRunning_)
                return;
        }
        const bool white = game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
        auto candidate = game_;
        const int target = candidate.play(node_, uci.toStdString());
        remember();
        game_ = std::move(candidate);
        node_ = target;
        clearReview();
        afterClockMove(white);
        selected_ = -1;
        refresh(true);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::navigate(int node) {
    if (trainingActive())
        return;
    if (node < 0 || node >= int(game_.nodes.size()))
        return;
    for (int n = node; n > 0; n = game_.nodes[n].parent) {
        int p = game_.nodes[n].parent;
        if (p < 0 || std::find(game_.nodes[p].children.begin(), game_.nodes[p].children.end(), n) ==
                         game_.nodes[p].children.end())
            return;
    }
    commentNode_ = -1;
    playing_ = false;
    localGame_ = false;
    clockRunning_ = false;
    clock_.stop();
    engine_.stop();
    node_ = node;
    selected_ = -1;
    forkChoice_ = 0;
    // Les lignes de la position quittée restent, estompées, jusqu'aux nouvelles : les
    // effacer laissait le panneau vide à chaque coup.
    refresh();
    autosave_.start();
}
void Controller::step(int direction) {
    if (direction == -2)
        navigate(0);
    else if (direction == -1 && node_ > 0)
        navigate(game_.nodes[node_].parent);
    else if (direction == 1 && !game_.nodes[node_].children.empty()) {
        const auto &children = game_.nodes[node_].children;
        navigate(children[std::clamp(forkChoice_, 0, int(children.size()) - 1)]);
    }
    else if (direction == 2) {
        int n = node_;
        while (!game_.nodes[n].children.empty())
            n = game_.nodes[n].children[0];
        navigate(n);
    }
}
// Haut et bas passent d'une variante à sa voisine : les coups qui répondent à la même
// position, dans l'ordre où la notation les montre.
void Controller::stepVariation(int delta) {
    if (trainingActive())
        return;
    // À une bifurcation, ↑ et ↓ choisissent le coup que → jouera, sans quitter la position.
    if (const auto &children = game_.nodes[node_].children; children.size() > 1) {
        const int count = int(children.size());
        forkChoice_ = ((forkChoice_ + delta) % count + count) % count;
        refresh();
        return;
    }
    if (node_ <= 0)
        return;
    const auto &siblings = game_.nodes[game_.nodes[node_].parent].children;
    const auto here = std::find(siblings.begin(), siblings.end(), node_) - siblings.begin();
    const auto next = here + delta;
    if (next >= 0 && next < std::ssize(siblings))
        navigate(siblings[next]);
}
void Controller::flip() {
    flipped_ = !flipped_;
    settings_.setValue("flipped", flipped_);
    refresh();
}
void Controller::setComment(const QString &comment) {
    if (trainingActive())
        return;
    // Les marques cachées à l'éditeur (titre, question) restent en tête du commentaire.
    const auto markers = t64::commentMarkers(s(game_.nodes[node_].comment));
    const auto full = markers.isEmpty() ? comment : markers + ' ' + comment;
    if (game_.nodes[node_].comment == full.toStdString())
        return;
    if (commentNode_ != node_ || !commentEdit_.isValid() || commentEdit_.elapsed() > 1200) {
        remember();
        commentNode_ = node_;
    }
    commentEdit_.restart();
    game_.nodes[node_].comment = full.left(100000).trimmed().toStdString();
    refresh(true);
}
void Controller::setNag(int nag) {
    if (trainingActive())
        return;
    remember();
    // Un symbole par famille : celui du coup (1 à 7) et celui de la position (10 à 19)
    // remplacent leur précédent ; les autres (initiative, attaque, nouveauté…) se posent
    // et s'ôtent un à un. 0 efface tout, sauf un diagramme posé après le coup.
    auto &nags = game_.nodes[node_].nags;
    const auto family = [](int n) { return n >= 1 && n <= 7 ? 1 : n >= 10 && n <= 19 ? 2 : 3; };
    const bool diagram = t64::hasDiagram(game_.nodes[node_]);
    std::erase(nags, t64::diagramNag);
    if (nag <= 0 || nag > 255 || nag == t64::diagramNag)
        nags.clear();
    else if (std::find(nags.begin(), nags.end(), nag) != nags.end())
        std::erase(nags, nag);
    else {
        if (family(nag) != 3)
            std::erase_if(nags, [&](int n) { return family(n) == family(nag); });
        nags.push_back(nag);
        // Le coup d'abord, puis la position, puis le reste : l'ordre où on les lit.
        std::stable_sort(nags.begin(), nags.end(), [&](int a, int b) { return family(a) < family(b); });
    }
    if (diagram)
        nags.push_back(t64::diagramNag);
    refresh(true);
}
void Controller::setTags(const QVariantMap &tags) {
    if (trainingActive())
        return;
    if (tags.contains("Result") &&
        !QStringList{"*", "1-0", "0-1", "1/2-1/2"}.contains(tags["Result"].toString())) {
        emit message(tr("Résultat invalide : utilisez *, 1-0, 0-1 ou 1/2-1/2."), true);
        return;
    }
    remember();
    for (const auto &key : QStringList{"White", "Black", "Event", "Site", "Date", "Round", "Result", "ECO",
                                       "WhiteElo", "BlackElo", "Annotator"})
        if (tags.contains(key))
            game_.tags[key.toStdString()] = tags[key].toString().left(1000).toStdString();
    refresh(true);
}
void Controller::promote() {
    try {
        if (trainingActive())
            return;
        remember();
        game_.promote(node_);
        clearReview();
        refresh(true);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::deleteVariation() {
    try {
        if (trainingActive())
            return;
        require(node_ > 0, "La position initiale ne peut pas être supprimée.");
        remember();
        clearReview();
        int parent = game_.nodes[node_].parent;
        game_.removeVariation(node_);
        node_ = parent;
        refresh(true);
        emit message(tr("Coup supprimé avec sa suite. Ctrl+Z pour annuler."));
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
    QGuiApplication::clipboard()->setText(what == "fen" ? s(game_.nodes[node_].fen) : s(game_.pgn()));
    emit message(what.toUpper() + tr(" copié."));
}
QStringList Controller::detectEngines(bool everywhere) const {
#ifdef Q_OS_ANDROID
    // Android n'exécute que les fichiers du dossier des bibliothèques de l'APK : Stockfish
    // y est livré sous le nom libstockfish.so, et ce dossier change à chaque mise à jour.
    if (const auto bundled = QCoreApplication::applicationDirPath() + "/libstockfish.so"; QFileInfo(bundled).isExecutable())
        return {bundled};
#endif
    // Les moteurs installés depuis le catalogue vivent dans le dossier des données.
    return t64::findEngines(
        t64::engineSearchFolders(QDir::homePath(), qEnvironmentVariable("PATH"), {dataPath_ + "/content"}, everywhere));
}
QString Controller::useDetectedEngine() {
    const auto found = detectEngines();
    foundEngines_ = found;
    if (found.isEmpty()) {
        emit message(tr("Aucun moteur trouvé sur cette machine. Installez Stockfish, ou indiquez son "
                        "emplacement avec « Parcourir »."),
                     true);
        return {};
    }
    setPreference("enginePath", found.first());
    emit message(tr("Moteur trouvé : ") + found.first());
    return found.first();
}
void Controller::startEngine() {
    if (maiaStyle()) {
        // Maia joue sans moteur : celui de l'analyse n'a plus rien à chercher.
        engine_.stop();
        requestEngine();
        return;
    }
    // L'adversaire peut être un autre moteur que celui de l'analyse.
    const auto setup = engineSetup(playing_ && endgame_.isEmpty() ? settings_.value("playEngine").toString() : QString());
    auto options = setup["uciOptions"].toMap();
    // Une finale se joue contre un moteur sans retenue, un mini-jeu à la force choisie.
    const bool exercise = playing_ && !endgame_.isEmpty();
    const int exerciseElo = endgame_.value("elo").toInt();
    const bool human = humanStyle();
    if (!playing_ || human || exercise)
        options["UCI_LimitStrength"] = false;
    // Les probabilités gain / nulle / perte, quand le moteur sait les donner (Stockfish,
    // Lc0) : elles s'affichent à côté de l'évaluation. Un moteur qui ne connaît pas
    // l'option ne la reçoit pas.
    if (!options.contains("UCI_ShowWDL"))
        options["UCI_ShowWDL"] = true;
    lineCache_.clear();
    lineCacheOrder_.clear();
    // L'adversaire « humain » joue à pleine force sur quatre suites, puis choisit lui-même.
    engine_.setLimitElo(exercise ? exerciseElo : playing_ && !human ? playElo() : 0);
    engine_.start(setup["enginePath"].toString(), setup["threads"].toInt(), setup["hash"].toInt(),
                  human ? (QStringList{"attacker", "trapper", "defender"}.contains(playRule()) ? 8 : 4) : settings_.value("multiPV", 3).toInt(),
                  playing_ && !human && !exercise ? settings_.value("skill", 12).toInt() : 20,
                  setup["syzygyPath"].toString(), options);
    if (analysis_ || playing_)
        requestEngine();
}
void Controller::setEngineLines(int count) {
    const int lines = std::clamp(count, 1, t64::Uci::maxLines);
    if (settings_.value("multiPV", 3).toInt() == lines)
        return;
    setPreference("multiPV", lines);
    if (analysis_ && !playing_)
        linesRestart_.start();
}
int Controller::engineThreads() const {
    // Plus de fils que de cœurs ralentit le moteur : on borne à ce que la machine a.
    const int cores = std::max(1, int(std::thread::hardware_concurrency()));
    return std::clamp(settings_.value("threads", t64::recommendedThreads()).toInt(), 1, cores);
}
int Controller::engineHashMb() const {
    // Une table plus grande que la mémoire fait échanger la machine. Mémoire inconnue
    // (0) : on fait confiance au réglage.
    const auto memory = t64::installedMemoryMb();
    const int wanted = settings_.value("hash", t64::recommendedHashMb()).toInt();
    return memory > 0 ? int(std::min<long long>(wanted, memory * 3 / 4)) : wanted;
}
QString Controller::positionCommand() const {
    QStringList moves;
    for (int n = node_; n > 0; n = game_.nodes[n].parent)
        moves.prepend(s(game_.nodes[n].uci));
    return "position fen " + s(game_.nodes[0].fen) +
           (moves.empty() ? QString() : " moves " + moves.join(' '));
}
void Controller::forgetEngineLines() {
    engineLines_.clear();
    heldEval_.clear();
}
void Controller::requestEngine() {
    if (trainingActive() || lichessPlay_.playing() || (away_ && !playing_))
        return;
    engine_.setSearchMoves(playing_ || threatActive() ? QStringList() : searchMoves());
    if (playing_) {
        auto b = game_.boardAt(node_);
        maiaTurn();
        if ((b.sideToMove() == chess::Color::WHITE) != humanWhite_ && (!maiaGame_.kind.isEmpty() || !playPersonaMove())) {
            if (maiaStyle()) {
                playMaiaMove();
                return;
            }
            // L'adversaire « humain » calcule moins loin à bas niveau : il voit les menaces
            // immédiates, pas les combinaisons profondes.
            const int elo = playElo();
            const int depth = humanStyle() && elo > 0 && elo < 2600 ? std::clamp(elo / 150, 4, 17)
                                                                     : settings_.value("analysisDepth", 0).toInt();
            engine_.analyse(s(game_.nodes[node_].fen), positionCommand(), true, playMoveTime(), depth,
                            game_.chess960);
        }
    } else if (analysis_) {
        // La menace : la même position, le trait rendu à l'adversaire. Ce que le moteur
        // y trouve est ce qui arriverait si l'on passait son tour.
        auto fen = s(game_.nodes[node_].fen);
        auto command = positionCommand();
        if (threatActive()) {
            auto fields = fen.split(' ');
            fields[1] = fields[1] == "w" ? "b" : "w";
            fields[3] = "-";
            fen = fields.join(' ');
            command = "position fen " + fen;
        }
        engineFen_ = fen;
        if (const auto cached = lineCache_.value(fen); !cached.isEmpty() && searchMoves().isEmpty())
            engineLines_ = cached;
        requestCloud(fen);
        emit engineChanged();
        engine_.analyse(fen, command, false, 800, settings_.value("analysisDepth", 0).toInt(),
                        game_.chess960);
    }
}
// À force limitée, le moteur joue à un rythme humain : de la moitié à une fois et demie
// le temps réglé, au lieu d'un coup toutes les secondes pile.
int Controller::playMoveTime() const {
    const int base = settings_.value("moveTime", 1000).toInt();
    if (playElo() <= 0)
        return base;
    return std::max(100, int(base * (0.5 + QRandomGenerator::global()->generateDouble())));
}
void Controller::playEngineMove(const QString &move, const QString &fen) {
    if (!playing_ || fen != s(game_.nodes[node_].fen))
        return;
    // Jamais à la place du joueur : un résultat d'analyse arrivé en retard peut porter
    // sur la même position que la partie, mais au trait du joueur.
    if ((game_.boardAt(node_).sideToMove() == chess::Color::WHITE) == humanWhite_)
        return;
    try {
        if (clockRunning_) {
            tickClock();
            if (!clockRunning_)
                return;
        }
        const bool white = game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
        auto candidate = game_;
        const int target = candidate.play(node_, move.toStdString());
        remember();
        game_ = std::move(candidate);
        node_ = target;
        clearReview();
        afterClockMove(white);
        refresh(true);
        playPremove();
    } catch (const std::exception &e) {
        stopPlaying();
        fail(e);
        refresh();
    }
}
QString Controller::playerLabel(const std::string &name, bool white) const {
    if (name.empty() || name == "?" || name == "Blancs" || name == "Noirs")
        return white ? tr("Blancs") : tr("Noirs");
    return s(name);
}
bool Controller::humanStyle() const {
    if (sparring_)
        return playing_ && !maiaStyle();
    return playing_ && endgame_.isEmpty() &&
           (leagueGame_.elo || !playRule().isEmpty() || settings_.value("playStyle", "engine").toString() == "human");
}
int Controller::playElo() const {
    if (sparring_)
        return sparElo_;
    if (leagueGame_.elo)
        return leagueGame_.elo;
    const int elo = settings_.value("playElo", 0).toInt();
    return playRule().isEmpty() ? elo : ruleElo(elo);
}
// La règle de l'adversaire : « tiring » se fatigue, « generous » se laisse impressionner ;
// « attacker », « trapper » et « defender » ont un style (styles.h).
QString Controller::playRule() const {
    return playing_ && !sparring_ && !leagueGame_.elo && endgame_.isEmpty() ? settings_.value("playRule").toString() : QString();
}
int Controller::ruleElo(int base) const {
    base = base > 0 ? base : 2800;
    int lost = 70 * rulePraise_;
    if (playRule() == "tiring") {
        int plies = 0;
        for (int n = node_; n > 0; n = game_.nodes[n].parent)
            ++plies;
        lost = 50 * (plies / 2);
    }
    return std::max(400, base - lost);
}
// Le coup du moteur « humain » : une des suites trouvées, tirée selon les chances qu'elle
// perd face à la meilleure et le niveau réglé. Un débutant laisse passer bien plus.
void Controller::chooseHumanMove(const QString &fen, const QVariantList &lines) {
    if (!playing_ || fen != s(game_.nodes[node_].fen) || lines.isEmpty())
        return;
    const bool white = game_.boardAt(node_).sideToMove() == chess::Color::WHITE;
    auto win = [white](const QVariantMap &line) {
        const double forWhite = line["scoreType"] == "mate" ? (line["winner"].toInt() > 0 ? 100 : 0)
                                                            : t64::winPercent(line["cp"].toDouble());
        return white ? forWhite : 100 - forWhite;
    };
    std::vector<double> losses;
    QStringList moves;
    const double best = win(lines.first().toMap());
    for (const auto &value : lines) {
        const auto line = value.toMap();
        const auto first = line["uci"].toString().section(' ', 0, 0);
        if (first.isEmpty())
            continue;
        moves << first;
        losses.push_back(best - win(line));
    }
    if (moves.isEmpty())
        return;
    const auto style = playRule() == "attacker"   ? t64::PlayStyle::Attacker
                       : playRule() == "trapper"  ? t64::PlayStyle::Trapper
                       : playRule() == "defender" ? t64::PlayStyle::Defender
                                                  : t64::PlayStyle::None;
    if (playRule() == "generous" && ruleHeld_ >= 0) {
        // Ce que le dernier coup du joueur a laissé filer. Une bévue rend confiance au moteur.
        const double gift = best - ruleHeld_;
        rulePraise_ = gift <= 2 ? rulePraise_ + 1 : gift > 10 ? std::max(0, rulePraise_ - 2) : rulePraise_;
    }
    int elo = playElo();
    elo = elo > 0 ? elo : 2900;
    // Pendule presque vide : on se trompe plus, comme tout le monde.
    const auto left = white ? whiteMs_ : blackMs_;
    if (clockRunning_ && left < 15000)
        elo -= 300;
    // Le caractère départage les coups proches : ce qui perd vraiment reste écarté.
    if (style != t64::PlayStyle::None) {
        const auto board = game_.boardAt(node_);
        for (size_t i = 0; i < losses.size(); ++i)
            if (losses[i] < 15)
                losses[i] -= t64::styleBonus(board, chess::uci::uciToMove(board, moves[qsizetype(i)].toStdString()), style);
        const double least = *std::ranges::min_element(losses);
        for (auto &loss : losses)
            loss -= least;
    }
    const int chosen = t64::humanChoice(losses, elo, QRandomGenerator::global()->generateDouble());
    ruleHeld_ = best - losses[size_t(chosen)];
    playEngineMove(moves[chosen], fen);
}
// Tant que la partie suit les siennes, le joueur imité joue ses propres coups, tirés selon
// leur fréquence dans ses parties de la bibliothèque.
void Controller::playBookReply(const QString &uci) {
    const auto fen = s(game_.nodes[node_].fen);
    // Le temps que ce coup « réfléchisse », le moteur pourrait finir une recherche sur la
    // même position et jouer le sien à la place : la position lui est réservée.
    personaFen_ = fen;
    QTimer::singleShot(std::min(playMoveTime(), 1500), this, [this, uci, fen] {
        if (personaFen_ == fen)
            personaFen_.clear();
        playEngineMove(uci, fen);
    });
}
bool Controller::playPersonaMove() {
    if (leagueGame_.elo)
        return false; // un rival de ligue joue ses propres ouvertures
    if (const auto uci = repertoireReply(); !uci.isEmpty()) {
        playBookReply(uci);
        return true;
    }
    const auto persona = sparring_ ? QString() : settings_.value("playPersona").toString().trimmed();
    if ((persona.isEmpty() && !sparring_) || game_.nodes[0].fen != chess::constants::STARTPOS)
        return false;
    if (sparring_) {
        personaNames_ = sparNames_;
        personaFor_.clear();
    } else if (persona != personaFor_) {
        personaFor_ = persona;
        personaNames_.clear();
    }
    QStringList path;
    for (int n = node_; n > 0; n = game_.nodes[n].parent)
        path.prepend(s(game_.nodes[n].uci));
    QVariantList moves;
    try {
        if (personaNames_.isEmpty())
            personaNames_ = db_->playerSpellings(persona);
        moves = db_->opponentTree(personaNames_, !humanWhite_, path)["moves"].toList();
    } catch (const std::exception &e) {
        qWarning("playPersonaMove : %s", e.what());
        return false;
    }
    if (moves.isEmpty())
        return false;
    std::vector<double> weights;
    for (const auto &m : moves)
        weights.push_back(m.toMap()["games"].toDouble());
    playBookReply(moves[t64::weightedChoice(weights, QRandomGenerator::global()->generateDouble())]
                      .toMap()["uci"].toString());
    return true;
}
void Controller::requestCloud(const QString &fen) {
    cloudTimer_.stop();
    if (!settings_.value("cloudEval", false).toBool() || threatActive() || game_.chess960)
        return;
    if (cloudCache_.contains(fen)) {
        cloudEval_ = cloudCache_.value(fen);
        return;
    }
    if (!cloud_) {
        cloud_ = new t64::OpeningExplorer(this);
        cloudTimer_.setSingleShot(true);
        cloudTimer_.setInterval(400);
        connect(&cloudTimer_, &QTimer::timeout, this, [this] { cloud_->query("cloud", cloudFen_); });
        connect(cloud_, &t64::OpeningExplorer::ready, this, [this](const QVariantMap &report) {
            QVariantMap found{{"fen", cloudFen_}};
            const auto moves = report["moves"].toList();
            if (!moves.isEmpty()) {
                const auto best = moves.front().toMap();
                found.insert({{"depth", report["depth"]}, {"eval", best["eval"]}, {"line", best["line"]},
                              {"uci", best["uci"]}});
            }
            if (cloudCache_.size() >= 500)
                cloudCache_.clear();
            cloudCache_.insert(cloudFen_, found);
            cloudEval_ = found;
            emit engineChanged();
        });
        // Hors ligne ou limité : rien à montrer, et l'on ne redemande pas cette position.
        connect(cloud_, &t64::OpeningExplorer::failed, this,
                [this](const QString &) { cloudCache_.insert(cloudFen_, {{"fen", cloudFen_}}); });
    }
    cloud_->cancel();
    cloudFen_ = fen;
    cloudTimer_.start();
}
void Controller::toggleThreat() {
    if (trainingActive() || playing_ || localGame_)
        return;
    if (threatActive())
        threatNode_ = -1;
    else {
        if (game_.boardAt(node_).inCheck()) {
            emit message(tr("Le camp au trait est en échec : il n’y a pas de menace à montrer."));
            return;
        }
        if (!analysis_)
            toggleAnalysis();
        if (!analysis_)
            return;
        threatNode_ = node_;
    }
    forgetEngineLines();
    requestEngine();
    refresh();
}
void Controller::toggleAnalysis() {
    if (trainingActive() || lichessPlay_.playing())
        return;
    comparison_.stop();
    cancelReview();
    clockRunning_ = false;
    localGame_ = false;
    clock_.stop();
    playing_ = false;
    analysis_ = !analysis_;
    if (analysis_) {
        // Restart to restore full strength after a reduced-skill playing session.
        startEngine();
        requestEngine();
    } else {
        engine_.stop();
        forgetEngineLines();
    }
    refresh();
}
void Controller::addEngineLine(int index) {
    try {
        require(index >= 0 && index < engineLines_.size(), "Ligne indisponible.");
        require(!threatActive(), "Une menace n’est pas une suite jouable : c’est à vous de jouer.");
        auto line = engineLines_[index].toMap();
        require(line["fen"].toString() == s(game_.nodes[node_].fen),
                "Cette analyse correspond à une autre position.");
        require(!trainingActive(), "Terminez l’entraînement.");
        remember();
        int n = node_;
        for (const auto &m : line["uci"].toString().split(' ', Qt::SkipEmptyParts))
            n = game_.play(n, m.toStdString());
        refresh(true);
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::playComputer(bool humanWhite, bool spar) {
    if (trainingActive())
        return;
    sparring_ = spar;
    leagueGame_ = std::exchange(nextLeague_, {});
    maiaGame_ = std::exchange(nextMaia_, {});
    maiaGame_.start = node_;
    duoFen_.clear();
    duoPiece_.clear();
    rulePraise_ = 0;
    ruleHeld_ = -1;
    comparison_.stop();
    cancelReview();
    clockRunning_ = false;
    localGame_ = false;
    clock_.stop();
    humanWhite_ = humanWhite;
    playing_ = true;
    analysis_ = false;
    flipped_ = !humanWhite;
    lastClock_ = {};
    premoveFrom_ = premoveTo_ = -1;
    drawOfferedAt_ = -100;
    nearbyPlaying_ = false;
    startEngine();
    refresh();
}
void Controller::stopPlaying() {
    premoveFrom_ = premoveTo_ = -1;
    drawOfferedAt_ = -100;
    comparison_.stop();
    clockRunning_ = false;
    localGame_ = false;
    clock_.stop();
    playing_ = false;
    sparring_ = false;
    endgame_.clear();
    maiaGame_ = {};
    personaFen_.clear();
    analysis_ = false;
    analysisTimer_.stop();
    engine_.stop();
    forgetEngineLines();
    refresh();
}
// Reprendre : contre le moteur, on revient au dernier trait du joueur (son coup et la réponse
// du moteur) ; à deux, d'un seul coup. La suite reprise est effacée, Ctrl+Z la rend.
void Controller::takeBack() {
    if (!(playing_ || localGame_) || node_ <= 0)
        return;
    int target = game_.nodes[node_].parent;
    if (playing_)
        while (target > 0 && (game_.boardAt(target).sideToMove() == chess::Color::WHITE) != humanWhite_)
            target = game_.nodes[target].parent;
    if (playing_ && (game_.boardAt(target).sideToMove() == chess::Color::WHITE) != humanWhite_)
        return;
    if (clockRunning_) {
        tickClock();
        if (!clockRunning_)
            return;
    }
    engine_.stop();
    premoveFrom_ = premoveTo_ = -1;
    remember();
    int first = node_;
    while (game_.nodes[first].parent != target)
        first = game_.nodes[first].parent;
    game_.removeVariation(first);
    node_ = target;
    game_.tags["Result"] = "*";
    clearReview();
    refresh(true);
}
void Controller::createCard(const QString &title) {
    try {
        require(!busy_, "Traitement en cours.");
        require(!game_.chess960, "Les cartes de lignes concernent pour le moment les échecs classiques.");
        QStringList moves;
        int n = node_;
        while (!game_.nodes[n].children.empty() && moves.size() < 40) {
            n = game_.nodes[n].children[0];
            moves << s(game_.nodes[n].uci);
        }
        require(!moves.empty(), "Placez-vous avant le premier coup à apprendre dans une ligne existante.");
        db_->addCard(title.isEmpty() ? "Ma position" : title, s(game_.nodes[node_].fen), moves.join(' '));
        refreshLibrary();
        emit message(tr("Carte ajoutée à l’entraînement."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::startCard(qint64 id) {
    try {
        require(!busy_, "Attendez la fin de l’import avant une révision.");
        if (trainingActive())
            finishTraining();
        checkpoint();
        QVariantMap card;
        for (const auto &c : cards_)
            if (c.toMap()["id"].toLongLong() == id) {
                card = c.toMap();
                break;
            }
        require(!card.empty(), "Carte introuvable.");
        beforeTraining_ = game_;
        beforeNode_ = node_;
        beforeId_ = gameId_;
        beforeDirty_ = dirty_;
        beforeFlipped_ = flipped_;
        cancelReview();
        stopPlaying();
        cardId_ = id;
        solution_ = card["moves"].toString().split(' ', Qt::SkipEmptyParts);
        solutionIndex_ = 0;
        trainingComplete_ = trainingFailed_ = false;
        trainingMistake_.clear();
        game_ = t64::Game(card["fen"].toString().toStdString());
        node_ = 0;
        selected_ = -1;
        flipped_ = game_.boardAt(0).sideToMove() == chess::Color::BLACK;
        game_.tags["White"] = card["title"].toString().toStdString();
        game_.tags["Black"] = "Entraînement";
        forgetEngineLines();
        emit engineChanged();
        refresh();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::copyGuessComment(int node, int ply) {
    const auto line = beforeTraining_.mainline();
    if (ply + 1 < int(line.size())) {
        game_.nodes[node].comment = beforeTraining_.nodes[line[ply + 1]].comment;
        game_.nodes[node].nags = beforeTraining_.nodes[line[ply + 1]].nags;
    }
}
void Controller::startStudyLesson(qint64 source) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        QList<qint64> chapters;
        for (const auto &row : db_->sourceChapters(source))
            chapters << row.toMap()["id"].toLongLong();
        require(!chapters.isEmpty(), "Cette étude n’a pas encore de chapitre.");
        if (trainingActive())
            finishTraining();
        lesson_ = chapters;
        lessonIndex_ = -1;
        lessonFound_ = lessonAsked_ = 0;
        nextLessonChapter();
    } catch (const std::exception &e) {
        lesson_.clear();
        fail(e);
    }
}
void Controller::nextLessonChapter() {
    if (lesson_.isEmpty())
        return;
    try {
        if (guessing_) {
            lessonFound_ += guessFound_;
            lessonAsked_ += guessAsked_;
            guessFound_ = guessAsked_ = 0;
        }
        const bool first = lessonIndex_ < 0;
        while (++lessonIndex_ < lesson_.size()) {
            auto chapter = db_->load(lesson_[lessonIndex_]);
            const auto orientation = QString::fromStdString(chapter.tags["Orientation"]).toLower();
            const bool whiteStarts = chapter.boardAt(0).sideToMove() == chess::Color::WHITE;
            const bool white = orientation == "white" ? true : orientation == "black" ? false : whiteStarts;
            // Rien à trouver de ce côté : le chapitre est sauté plutôt que d'arrêter la leçon.
            if (int(chapter.mainline().size()) - 1 < (white == whiteStarts ? 1 : 2))
                continue;
            lessonAdvancing_ = true;
            // Le premier chapitre ouvre un onglet ; les suivants le remplacent, pour que la
            // leçon n'en ouvre pas un par chapitre.
            if (first)
                replaceGame(std::move(chapter), lesson_[lessonIndex_]);
            else {
                if (trainingActive())
                    finishTraining();
                adoptGame(std::move(chapter), lesson_[lessonIndex_]);
            }
            startGuessing(white);
            lessonAdvancing_ = false;
            return;
        }
        // La leçon est finie : le bilan de tous ses chapitres.
        const int found = lessonFound_, asked = lessonAsked_;
        lessonAdvancing_ = true;
        finishTraining();
        lessonAdvancing_ = false;
        lesson_.clear();
        refresh();
        emit message(counted(tr("Leçon terminée : %1 coup(s) trouvé(s) sur %2.").arg(found).arg(asked)));
    } catch (const std::exception &e) {
        lessonAdvancing_ = false;
        lesson_.clear();
        fail(e);
    }
}
void Controller::startGuessing(bool white) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        if (trainingActive())
            finishTraining();
        QStringList line;
        for (int n = 0; !game_.nodes[n].children.empty();) {
            n = game_.nodes[n].children.front();
            line << s(game_.nodes[n].uci);
        }
        const bool whiteStarts = game_.boardAt(0).sideToMove() == chess::Color::WHITE;
        // Le camp choisi doit avoir au moins un coup à chercher.
        require(line.size() >= (white == whiteStarts ? 1 : 2),
                "Cette étude n’a pas de coups à deviner pour ce camp.");
        checkpoint();
        beforeTraining_ = game_;
        beforeNode_ = node_;
        beforeId_ = gameId_;
        beforeDirty_ = dirty_;
        beforeFlipped_ = flipped_;
        cancelReview();
        stopPlaying();
        const auto tags = game_.tags;
        game_ = t64::Game(game_.nodes[0].fen, game_.chess960);
        game_.tags = tags;
        node_ = 0;
        selected_ = -1;
        solution_ = line;
        solutionIndex_ = 0;
        guessing_ = true;
        guessFound_ = guessAsked_ = 0;
        trainingComplete_ = trainingFailed_ = false;
        trainingMistake_.clear();
        flipped_ = !white;
        game_.nodes[0].comment = beforeTraining_.nodes[0].comment;
        if (white != whiteStarts) {
            node_ = game_.play(node_, solution_[0].toStdString());
            copyGuessComment(node_, 0);
            solutionIndex_ = 1;
        }
        forgetEngineLines();
        emit engineChanged();
        refresh();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Un code QR en image PNG plutôt qu'en SVG : le SVG demande le greffon d'images de Qt Svg,
// absent de certaines installations, et le code restait alors blanc.
QString Controller::qrImage(const QString &text) {
    const auto grid = t64::qrModules(text.toStdString());
    if (grid.empty())
        return {};
    constexpr int scale = 8;
    const int side = int(grid.size());
    QImage image(side * scale, side * scale, QImage::Format_Grayscale8);
    for (int y = 0; y < side * scale; ++y) {
        auto *line = image.scanLine(y);
        for (int x = 0; x < side * scale; ++x)
            line[x] = grid[size_t(y / scale)][size_t(x / scale)] ? 0 : 255;
    }
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return "data:image/png;base64," + png.toBase64();
}
QVariantMap Controller::positionQr() const {
    const auto url = s(t64::lichessAnalysisUrl(game_.nodes[node_].fen, game_.chess960));
    return {{"url", url}, {"image", qrImage(url)}};
}
void Controller::setMoveTitle(const QString &title) {
    if (trainingActive() || node_ == 0)
        return;
    remember();
    static const QRegularExpression marker("\\s*\\[%title\\s+[^\\]]*\\]");
    auto comment = s(game_.nodes[node_].comment);
    comment.remove(marker);
    // Les crochets fermeraient la commande ou en ouvriraient une : ils deviennent des
    // parenthèses.
    const auto clean = QString(title).replace('[', '(').replace(']', ')').simplified().left(200);
    if (!clean.isEmpty())
        comment = "[%title " + clean + "] " + comment;
    game_.nodes[node_].comment = comment.trimmed().toStdString();
    refresh(true);
}
void Controller::toggleDiagram() {
    if (trainingActive() || node_ == 0)
        return;
    remember();
    auto &nags = game_.nodes[node_].nags;
    if (const auto found = std::find(nags.begin(), nags.end(), t64::diagramNag); found != nags.end())
        nags.erase(found);
    else
        nags.push_back(t64::diagramNag);
    refresh(true);
}
void Controller::toggleQuestion() {
    if (trainingActive() || node_ == 0)
        return;
    remember();
    static const QRegularExpression marker("\\s*\\[%tqu\\s+[^\\]]*\\]");
    auto comment = s(game_.nodes[node_].comment);
    if (comment.contains(marker))
        comment.remove(marker);
    else
        comment += " [%tqu 1]";
    game_.nodes[node_].comment = comment.trimmed().toStdString();
    refresh(true);
}
// Joue le coup à trouver, puis ceux qui suivent jusqu'à la prochaine question, chacun avec
// son commentaire : celui d'avant une question en est souvent l'énoncé.
void Controller::advanceQuestions() {
    const auto line = beforeTraining_.mainline();
    const auto playNext = [&] {
        node_ = game_.play(node_, solution_[solutionIndex_].toStdString());
        const auto &original = beforeTraining_.nodes[line[solutionIndex_ + 1]];
        static const QRegularExpression marker("\\s*\\[%tqu\\s+[^\\]]*\\]");
        game_.nodes[node_].comment = s(original.comment).remove(marker).trimmed().toStdString();
        game_.nodes[node_].nags = original.nags;
        ++solutionIndex_;
    };
    const auto isQuestion = [&](int index) {
        return s(beforeTraining_.nodes[line[index + 1]].comment).contains("[%tqu");
    };
    if (solutionIndex_ < solution_.size() && questionTries_ > 0)
        playNext(); // le coup qui vient d'être cherché
    questionTries_ = hintsUsed_ = 0;
    while (solutionIndex_ < solution_.size() && !isQuestion(solutionIndex_))
        playNext();
    trainingComplete_ = solutionIndex_ >= solution_.size();
    question_.reset();
    if (!trainingComplete_)
        question_ = t64::trainingQuestion(beforeTraining_.nodes[line[solutionIndex_ + 1]].comment,
                                          solution_[solutionIndex_].toStdString());
    if (!trainingComplete_)
        flipped_ = game_.boardAt(node_).sideToMove() == chess::Color::BLACK;
    selected_ = -1;
    refresh();
    if (trainingComplete_)
        keepLessonScore();
    if (trainingComplete_)
        emit message(counted(tr("Questions terminées : %1 point(s) sur %2 (%3 %).")
                         .arg(guessFound_)
                         .arg(guessAsked_)
                         .arg(guessAsked_ ? guessFound_ * 100 / guessAsked_ : 0)));
}
// La page HTML d'une étude, dans la langue de l'interface : elle part chez des élèves.
std::string Controller::studyPage(const t64::Game &game) const {
    const QHash<QString, QString> words{
        {"Étude", tr("Étude")}, {"Début", tr("Début")}, {"Coup précédent", tr("Coup précédent")},
        {"Coup suivant", tr("Coup suivant")}, {"Fin", tr("Fin")}, {"Retourner", tr("Retourner")},
        {"Indice", tr("Indice")}, {"Voir la réponse", tr("Voir la réponse")},
        {"Étude exportée de Trait64 — flèches ← → pour parcourir, clic sur un coup pour y aller ; à une "
         "question, cliquez la pièce puis sa case.",
         tr("Étude exportée de Trait64 — flèches ← → pour parcourir, clic sur un coup pour y aller ; à une "
            "question, cliquez la pièce puis sa case.")},
        {"Trouvez le meilleur coup.", tr("Trouvez le meilleur coup.")},
        {"Score : %1 / %2", tr("Score : %1 / %2")}, {"Bonne réponse.", tr("Bonne réponse.")},
        {"L’étude continue par %1.", tr("L’étude continue par %1.")},
        {"Réfutation : %1.", tr("Réfutation : %1.")}, {"Ce n’est pas ce coup.", tr("Ce n’est pas ce coup.")},
        {"Encore %1 essai(s).", counted(tr("Encore %1 essai(s)."))},
        {"Le coup à trouver était %1.", tr("Le coup à trouver était %1.")},
        {"La pièce à jouer est en %1.", tr("La pièce à jouer est en %1.")},
        {"Réponse : %1.", tr("Réponse : %1.")},
        {"Position finale sur Lichess", tr("Position finale sur Lichess")}, {"ouvrir", tr("ouvrir")}};
    const auto language = t64::UiTranslator::resolve(settings_.value("language", "auto").toString());
    return t64::studyHtml(
        game, [&](const std::string &text) { return words.value(s(text), s(text)).toStdString(); },
        language.toStdString(), [&](const std::string &san) { return moveText(san).toStdString(); });
}

QString Controller::questionMistake(const QString &uci) const {
    if (!question_)
        return {};
    // L'explication de l'entraîneur d'abord, sinon le commentaire de la variante de l'étude
    // qui commence par ce coup ; puis la réponse que donne cette variante.
    QString why;
    for (const auto &answer : question_->answers)
        if (answer.points == 0 && QString::fromStdString(answer.uci) == uci && !answer.feedback.empty())
            why = QString::fromStdString(answer.feedback).simplified();
    const auto &parent = beforeTraining_.nodes[beforeTraining_.mainline()[solutionIndex_]];
    for (int child : parent.children) {
        const auto &node = beforeTraining_.nodes[child];
        if (s(node.uci) != uci)
            continue;
        if (why.isEmpty())
            why = t64::withoutMarkers(s(node.comment)).simplified();
        static const QRegularExpression closed("[.!?…]$");
        if (!why.isEmpty() && !why.contains(closed))
            why += '.';
        if (!node.children.empty())
            why += (why.isEmpty() ? "" : " ") +
                   tr("Réfutation : %1.").arg(moveText(beforeTraining_.nodes[node.children.front()].san));
        break;
    }
    return why;
}
void Controller::questionHint() {
    if (!questions_ || trainingComplete_ || !question_ || solutionIndex_ >= solution_.size())
        return;
    if (hintsUsed_ < int(question_->hints.size())) {
        ++hintsUsed_;
        refresh();
        return;
    }
    // Plus d'indice écrit : la case de la pièce à jouer.
    if (hintsUsed_ == int(question_->hints.size())) {
        ++hintsUsed_;
        refresh();
    }
    emit message(tr("La pièce à jouer est en %1.").arg(solution_[solutionIndex_].left(2)));
}
QVariantMap Controller::questionEditor() const {
    if (node_ == 0 || trainingActive())
        return {};
    const auto &node = game_.nodes[node_];
    const auto question = t64::trainingQuestion(node.comment, node.uci);
    QVariantMap out{{"marked", question.has_value()}, {"move", s(node.san)}};
    const t64::TrainingAnswer *own = nullptr;
    if (question)
        for (const auto &answer : question->answers)
            if (answer.uci == node.uci)
                own = &answer;
    out["text"] = question ? QString::fromStdString(question->text) : QString();
    out["hint1"] = question && !question->hints.empty() ? QString::fromStdString(question->hints[0]) : QString();
    out["hint2"] = question && question->hints.size() > 1 ? QString::fromStdString(question->hints[1]) : QString();
    out["points"] = own ? own->points : 3;
    out["feedback"] = own ? QString::fromStdString(own->feedback) : QString();
    // Les autres coups de la position : ceux que l'entraîneur a écrits en variante.
    QVariantList others;
    for (int child : game_.nodes[node.parent].children) {
        if (child == node_)
            continue;
        const auto &other = game_.nodes[child];
        QVariantMap row{{"uci", s(other.uci)}, {"san", s(other.san)}, {"accepted", false}, {"points", 3},
                        {"feedback", QString()}};
        if (question)
            for (const auto &answer : question->answers)
                if (answer.uci == other.uci)
                    row = QVariantMap{{"uci", s(other.uci)},
                                      {"san", s(other.san)},
                                      {"accepted", answer.points > 0},
                                      {"points", answer.points > 0 ? answer.points : 3},
                                      {"feedback", QString::fromStdString(answer.feedback)}};
        others << row;
    }
    out["others"] = others;
    return out;
}
void Controller::setQuestion(const QVariantMap &edited) {
    if (trainingActive() || node_ == 0)
        return;
    remember();
    auto &node = game_.nodes[node_];
    std::optional<t64::TrainingQuestion> question;
    if (edited.value("marked").toBool()) {
        question.emplace();
        question->text = edited.value("text").toString().simplified().toStdString();
        for (const char *key : {"hint1", "hint2"})
            if (const auto hint = edited.value(key).toString().simplified(); !hint.isEmpty())
                question->hints.push_back(hint.toStdString());
        question->answers.push_back({node.uci, edited.value("feedback").toString().simplified().toStdString(),
                                     std::clamp(edited.value("points", 3).toInt(), 1, 99)});
        for (const auto &row : edited.value("others").toList()) {
            const auto other = row.toMap();
            const auto feedback = other.value("feedback").toString().simplified().toStdString();
            if (other.value("accepted").toBool())
                question->answers.push_back({other.value("uci").toString().toStdString(), feedback,
                                             std::clamp(other.value("points", 3).toInt(), 1, 99)});
            else if (!feedback.empty())
                question->answers.push_back({other.value("uci").toString().toStdString(), feedback, 0});
        }
    }
    node.comment = t64::withTrainingQuestion(node.comment, question, node.uci);
    refresh(true);
}
void Controller::startQuestions() {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        if (trainingActive())
            finishTraining();
        QStringList line;
        bool any = false;
        for (int n = 0; !game_.nodes[n].children.empty();) {
            n = game_.nodes[n].children.front();
            line << s(game_.nodes[n].uci);
            any = any || s(game_.nodes[n].comment).contains("[%tqu");
        }
        require(any, "Cette étude n’a pas de question d’entraînement : marquez d’abord un coup à trouver.");
        checkpoint();
        beforeTraining_ = game_;
        beforeNode_ = node_;
        beforeId_ = gameId_;
        beforeDirty_ = dirty_;
        beforeFlipped_ = flipped_;
        cancelReview();
        stopPlaying();
        const auto tags = game_.tags;
        game_ = t64::Game(game_.nodes[0].fen, game_.chess960);
        game_.tags = tags;
        game_.nodes[0].comment = beforeTraining_.nodes[0].comment;
        node_ = 0;
        solution_ = line;
        solutionIndex_ = 0;
        guessing_ = questions_ = true;
        guessFound_ = guessAsked_ = 0;
        questionTries_ = 0;
        trainingComplete_ = trainingFailed_ = false;
        trainingMistake_.clear();
        forgetEngineLines();
        emit engineChanged();
        advanceQuestions();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::revealCard() {
    if (!trainingActive() || trainingComplete_)
        return;
    if (guessing_) {
        // Montrer revient à ne pas avoir trouvé : le coup est compté manqué, puis joué.
        move("0000");
        return;
    }
    trainingFailed_ = true;
    if (!repertoireExercise_.isEmpty()) {
        revealRepertoireAnswer();
        return;
    }
    QStringList san;
    auto g = game_;
    int n = node_;
    for (int i = solutionIndex_; i < solution_.size(); ++i) {
        n = g.play(n, solution_[i].toStdString());
        san << s(g.nodes[n].san);
    }
    emit message(tr("Solution : ") + san.join(' '));
}
void Controller::revealRepertoireAnswer() {
    QStringList answers;
    for (const auto &answer : repertoireExercise_["answers"].toList())
        answers << answer.toMap()["san"].toString();
    emit message(tr("Réponses préparées : ") + answers.join(", "));
}
void Controller::retryTraining() {
    trainingMistake_.clear();
    refresh();
}
void Controller::continueTraining() {
    if (!trainingActive() || trainingComplete_ || guessing_ || !repertoireExercise_.isEmpty() ||
        solutionIndex_ >= solution_.size())
        return;
    trainingFailed_ = true;
    move(solution_[solutionIndex_]);
}
void Controller::finishTraining() {
    trainingMistake_.clear();
    studiedLesson_.clear();
    if (rushActive())
        endRush(tr("Course arrêtée."));
    if (sprint_["active"].toBool())
        endSprint(tr("Course arrêtée."));
    // Arrêter l'entraînement arrête la leçon ; passer au chapitre suivant, non.
    if (!lessonAdvancing_)
        lesson_.clear();
    if (!trainingActive())
        return;
    game_ = beforeTraining_;
    node_ = beforeNode_;
    gameId_ = beforeId_;
    dirty_ = beforeDirty_;
    flipped_ = beforeFlipped_;
    cardId_ = 0;
    guessing_ = questions_ = false;
    puzzleId_ = 0;
    puzzle_.clear();
    repertoireExercise_.clear();
    trainingComplete_ = false;
    selected_ = -1;
    refresh();
}
void Controller::deleteCard(qint64 id) {
    try {
        require(!busy_, "Traitement en cours.");
        if (cardId_ == id)
            finishTraining();
        db_->deleteCard(id);
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::loadExamples() {
    QFile f(":/assets/demo.pgn");
    if (f.open(QIODevice::ReadOnly))
        importBytes(f.readAll());
}
void Controller::verifyDatabase() {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        const auto path = db_->path();
        const auto canceled = cancelTask_;
        canceled->store(false);
        auto future = QtConcurrent::run([path, canceled] {
            ImportResult r;
            r.operation = "verify";
            try {
                t64::Database database(path);
                r.detail = database.integrity(canceled);
            } catch (const std::exception &e) {
                r.error = QString::fromUtf8(e.what());
            }
            r.canceled = canceled->load();
            return r;
        });
        busy_ = verifying_ = true;
        taskProgress_->store(0);
        taskPoll_.start();
        importer_.setFuture(future);
        emit busyChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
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

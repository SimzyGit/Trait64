// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "accuracy.h"
#include "maia.h"
#include "broadcasts.h"
#include "club_quiz.h"
#include "comparison.h"
#include "content.h"
#include "database.h"
#include "repertoirescan.h"
#include "explorer.h"
#include "crosstable.h"
#include "fide.h"
#include "fiderecord.h"
#include "gamepad.h"
#include "national.h"
#include "lichess_login.h"
#include "lichess_play.h"
#include "online.h"
#include "biography.h"
#include "portraits.h"
#include "ctg.h"
#include "rows_model.h"
#include "queue.h"
#include "syzygy_download.h"
#include "training.h"
#include "book_reader.h"
#include "tournament.h"
#include "uci.h"
#include "variant.h"
#include "ui_translator.h"
#include "updater.h"
#include "friend_game.h"
#include "voice_input.h"
#include <QTemporaryDir>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QQmlPropertyMap>
#include <QSettings>
#include <QThreadPool>
#include <QTimer>
#include <atomic>
#include <array>
#include <functional>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>

class QNetworkAccessManager;
class ElectronicBoard;
namespace t64 {
class Simul;
class DirectSync;
class VoiceCall;
class BroadcastPush;
class Bughouse;
class Deepening;
class Playouts;
}
#include <QJsonObject>
class QNetworkReply;
class QFileSystemWatcher;
class QTcpServer;
class QWindow;
class QTcpSocket;
class Controller : public QObject {
    Q_OBJECT
    Q_PROPERTY(t64::Content *content READ content CONSTANT)
    Q_PROPERTY(t64::VoiceInput *voice READ voice CONSTANT)
    Q_PROPERTY(t64::LichessPlay *lichessPlay READ lichessPlay CONSTANT)
    Q_PROPERTY(t64::BookReader *reader READ reader CONSTANT)
    Q_PROPERTY(QVariantList sources READ sources NOTIFY sourcesChanged)
    Q_PROPERTY(QVariantList importHistory READ importHistory NOTIFY sourcesChanged)
    Q_PROPERTY(QVariantList importJobs READ importJobs NOTIFY importsChanged)
    Q_PROPERTY(QVariantMap importProgress READ importProgress NOTIFY busyChanged)
    Q_PROPERTY(bool resumableImport READ resumableImport NOTIFY busyChanged)
    Q_PROPERTY(QVariantList repertoires READ repertoires NOTIFY repertoiresChanged)
    Q_PROPERTY(QVariantMap repertoireState READ repertoireState NOTIFY repertoiresChanged)
    Q_PROPERTY(QVariantMap repertoireTask READ repertoireTask NOTIFY repertoireTaskChanged)
    Q_PROPERTY(QVariantMap preparation READ preparation NOTIFY preparationChanged)
    Q_PROPERTY(bool librarySearching READ librarySearching NOTIFY searchChanged)
    Q_PROPERTY(QVariantMap repertoireScan READ repertoireScan NOTIFY repertoireScanChanged)
    Q_PROPERTY(QVariantList followed READ followed NOTIFY followedChanged)
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
    Q_PROPERTY(QVariantMap transpositions READ transpositions NOTIFY notationChanged)
    Q_PROPERTY(QVariantList clocks READ clocks NOTIFY clocksChanged)
    Q_PROPERTY(QVariantMap electronicBoard READ electronicBoard NOTIFY electronicBoardChanged)
    Q_PROPERTY(QVariantMap correspondence READ correspondence NOTIFY correspondenceChanged)
    Q_PROPERTY(QVariantList extensions READ extensions NOTIFY extensionsChanged)
    Q_PROPERTY(bool extensionRunning READ extensionRunning NOTIFY extensionsChanged)
    Q_PROPERTY(bool libraryHasNext READ libraryHasNext NOTIFY searchChanged)
    Q_PROPERTY(int libraryPage READ libraryPage NOTIFY searchChanged)
    Q_PROPERTY(QString librarySearchStatus READ librarySearchStatus NOTIFY searchChanged)
    Q_PROPERTY(t64::Updater *updater READ updater CONSTANT)
    Q_PROPERTY(t64::Comparison *comparison READ comparison CONSTANT)
    Q_PROPERTY(t64::Tournament *tournament READ tournament CONSTANT)
    Q_PROPERTY(t64::AnalysisQueue *analysisQueue READ analysisQueue CONSTANT)
    // L'état par clé : une liaison QML sur « state.fen » n'est réévaluée que si fen
    // change. Exposé d'un bloc, chaque coup — et chaque tic de pendule — faisait relire
    // toute la carte à des centaines de liaisons : trente millisecondes par coup.
    Q_PROPERTY(QQmlPropertyMap *state READ stateObject CONSTANT)
    Q_PROPERTY(QQmlPropertyMap *cells READ cells CONSTANT)
    Q_PROPERTY(QVariantList squares READ squares NOTIFY squaresChanged)
    Q_PROPERTY(QVariantList notation READ notation NOTIFY notationChanged)
    Q_PROPERTY(QVariantList moveRows READ moveRows NOTIFY notationChanged)
    Q_PROPERTY(QVariantList moveFlow READ moveFlow NOTIFY notationChanged)
    // Les mêmes lignes en modèles : la vue ne recrée que celles qui changent.
    Q_PROPERTY(QObject *moveRowsModel READ moveRowsModel CONSTANT)
    Q_PROPERTY(QObject *moveFlowModel READ moveFlowModel CONSTANT)
    Q_PROPERTY(QVariantList games READ games NOTIFY libraryChanged)
    // Nombre de parties ajoutées par la dernière synchronisation ou le dernier import :
    // c'est le lot que le bouton de bilan propose de passer en revue. 0 : rien à proposer.
    Q_PROPERTY(int importedGames READ importedGames NOTIFY libraryChanged)
    Q_PROPERTY(QVariantMap stats READ stats NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList openings READ openings NOTIFY openingsChanged)
    Q_PROPERTY(QObject *openingsModel READ openingsModel CONSTANT)
    Q_PROPERTY(QObject *engineLinesModel READ engineLinesModel CONSTANT)
    // Dossier de la position courante : coups joués, scores, tranches de force et
    // parties modèles. Construit en arrière-plan, comme la préparation.
    Q_PROPERTY(QVariantMap openingReport READ openingReport NOTIFY reportChanged)
    Q_PROPERTY(QVariantMap onlineReport READ onlineReport NOTIFY onlineReportChanged)
    // Le téléchargement des tables Syzygy : running, pack, done, total, received, error.
    Q_PROPERTY(QVariantMap syzygyDownload READ syzygyDownload NOTIFY syzygyDownloadChanged)
    Q_PROPERTY(QVariantList bookMoves READ bookMoves NOTIFY bookMovesChanged)
    Q_PROPERTY(QVariantMap puzzles READ puzzles NOTIFY puzzlesChanged)
    Q_PROPERTY(QVariantMap variantGame READ variantGame NOTIFY variantGameChanged)
    // Les tournois de club organisés dans Trait64 : voir app/club.cpp.
    Q_PROPERTY(QVariantList clubTournaments READ clubTournaments NOTIFY clubTournamentsChanged)
    Q_PROPERTY(QVariantList cards READ cards NOTIFY libraryChanged)
    Q_PROPERTY(QVariantList engineOptions READ engineOptions NOTIFY engineChanged)
    Q_PROPERTY(QVariantList engineLines READ engineLines NOTIFY engineChanged)
    // La position que le moteur analyse : une ligne d'une autre position s'affiche
    // estompée en attendant les nouvelles, au lieu de laisser le panneau vide.
    Q_PROPERTY(QString engineFen READ engineFen NOTIFY engineChanged)
    // L'évaluation du nuage de Lichess pour la position analysée : {fen, depth, eval, line}.
    Q_PROPERTY(QVariantMap cloudEval READ cloudEval NOTIFY engineChanged)
    // Ce que jouerait un humain (Maia-3) : coups et parts, issue probable, courbe par niveau.
    Q_PROPERTY(QVariantMap human READ human NOTIFY humanChanged)
    Q_PROPERTY(QVariantMap maiaGame READ maiaGame NOTIFY changed)
    // Les fautes du bilan vues par des joueurs de son niveau : {elo, rows[{node, found, same}]}.
    Q_PROPERTY(QVariantMap peers READ peers NOTIFY peersChanged)
    // La dernière évaluation reçue, gardée pendant que le moteur change de position : il
    // vide ses lignes à chaque nouvelle recherche, et la barre retombait à l'équilibre le
    // temps que la première évaluation du coup joué revienne.
    Q_PROPERTY(QVariantMap heldEvaluation READ heldEvaluation NOTIFY engineChanged)
    Q_PROPERTY(QString engineStatus READ engineStatus NOTIFY engineChanged)
    // Une carte de propriétés, comme « state » : chaque liaison QML ne dépend que de sa
    // clé. Avec une seule QVariantMap, un réglage changé réévaluait toute l'interface.
    Q_PROPERTY(QQmlPropertyMap *preferences READ preferencesObject CONSTANT)
    // Les dispositions de travail enregistrées : [{name, ratio, panel, boardOnly, tab}].
    Q_PROPERTY(QVariantList layouts READ layouts NOTIFY layoutsChanged)
    // {fen, games : [rangées de la bibliothèque], running} pour la position affichée.
    Q_PROPERTY(QVariantMap positionGames READ positionGames NOTIFY positionGamesChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool onlineFetching READ onlineFetching NOTIFY busyChanged)
    Q_PROPERTY(QVariantList onlineAccounts READ onlineAccounts NOTIFY accountsChanged)
    // Recherches enregistrées : [{name, text, result, favorite, position, trash, filters}].
    Q_PROPERTY(QVariantList savedSearches READ savedSearches NOTIFY savedSearchesChanged)
    // Profils de joueur : un utilisateur rassemble ses comptes en ligne et son profil
    // FIDE sous un seul nom. Chaque profil porte la liste des comptes qui lui sont liés.
    Q_PROPERTY(QVariantList profiles READ profiles NOTIFY profilesChanged)
    // Téléchargement d'une liste FIDE en cours : {busy, speed, index, count, received,
    // total, status}. Les listes pèsent quelques dizaines de mégaoctets chacune.
    Q_PROPERTY(QVariantMap fideSync READ fideSync NOTIFY fideSyncChanged)
    Q_PROPERTY(int taskProgress READ taskProgress NOTIFY busyChanged)
    Q_PROPERTY(QString taskStatus READ taskStatus NOTIFY busyChanged)
    Q_PROPERTY(QVariantList tabs READ tabs NOTIFY tabsChanged)
    Q_PROPERTY(QVariantList review READ review NOTIFY reviewChanged)
    // Le point coloré par coup, rangé par numéro de nœud : le carnet de coups a des
    // centaines de lignes, et chacune parcourant la liste du bilan, l'affichage
    // deviendrait quadratique.
    Q_PROPERTY(QVariantMap reviewQuality READ reviewQuality NOTIFY reviewChanged)
    Q_PROPERTY(QVariantMap reviewState READ reviewState NOTIFY reviewChanged)
    // Précision par camp et par phase, à la manière de Lichess. Chaque valeur vaut -1
    // quand elle n'est pas mesurable, faute de coups évalués des deux côtés.
    Q_PROPERTY(QVariantMap reviewAccuracy READ reviewAccuracy NOTIFY reviewChanged)
    Q_PROPERTY(QVariantList players READ players NOTIFY libraryChanged)
    Q_PROPERTY(QVariantMap playerProfile READ playerProfile NOTIFY libraryChanged)
  public:
    explicit Controller(const QString &dataPath, QObject *parent = nullptr);
    ~Controller() override;
    t64::Content *content() const { return content_.get(); }
    t64::VoiceInput *voice() const { return voice_.get(); }
    t64::BookReader *reader() const { return reader_.get(); }
    // --- reading.cpp : le livre lu à côté de l'échiquier ---
    Q_INVOKABLE void readBook(const QString &url);
    // Le dernier diagramme cliqué dont le livre donne la solution, à trouver soi-même.
    // Une adresse reçue d'un site ou d'un fichier : du web, et rien d'autre.
    Q_INVOKABLE static bool openLink(const QUrl &url);
    // Refait une mise en page dont une ligne vient de partir, avant que celle-ci ne soit détruite (ui/Rows.qml).
    Q_INVOKABLE static void settleLayout(QObject *layout);
    Q_INVOKABLE void solvePrinted();
    // Les coups lus dans le livre rejoignent, en variante, l'étude qu'on travaillait.
    Q_INVOKABLE void keepPrinted();
    bool canKeepPrinted() const;
    // --- screen_capture.cpp : l'échiquier affiché ailleurs sur l'écran ---
    // Répond par screenCaptured (l'image est prête à montrer) puis screenRead, FEN vide si
    // rien n'a été reconnu.
    Q_INVOKABLE void captureScreen(QWindow *window);
    Q_INVOKABLE void readCapture(double x, double y, double width = 0, double height = 0);
    Q_INVOKABLE void dropCapture();
    // Jouer à la voix : écoute ou se tait ; demande le téléchargement la première fois.
    Q_INVOKABLE void toggleVoiceInput();
    Q_INVOKABLE void installVoice();
    // Joue le coup que désigne une phrase entendue (« cavalier f3 »), s'il est unique.
    Q_INVOKABLE void playSpoken(const QString &text);
    QVariantList sources() const { return sources_; }
    QVariantList importHistory() const { return importHistory_; }
    QVariantList importJobs() const { return importJobs_; }
    QVariantMap importProgress() const;
    bool resumableImport() const { return busy_ && resumableImport_; }
    Q_INVOKABLE void importResumable(const QString &url);
    Q_INVOKABLE void resumeImport(qint64 id, const QString &replacement = {});
    Q_INVOKABLE void forgetImport(qint64 id);
    QVariantList repertoires() const { return repertoires_; }
    QVariantMap repertoireState() const { return repertoireState_; }
    QVariantMap repertoireTask() const;
    Q_INVOKABLE void cancelRepertoireOverview();
    Q_INVOKABLE void reloadRepertoires();
    Q_INVOKABLE void analyseRepertoire(qint64 id, int milliseconds = 500);
    Q_INVOKABLE void selectRepertoire(qint64 id);
    Q_INVOKABLE void createRepertoire(const QString &name, bool white);
    Q_INVOKABLE void renameRepertoire(qint64 id, const QString &name);
    Q_INVOKABLE void deleteRepertoire(qint64 id);
    Q_INVOKABLE void addStudyToRepertoire(qint64 id);
    // `id` à 0 : le fichier crée une étude nommée d'après lui, plutôt que d'exiger
    // d'en avoir choisi une au préalable.
    // Un recueil : les parties du fichier restent séparées et parcourables, au lieu
    // d'être fondues dans un arbre de positions comme un répertoire.
    Q_INVOKABLE void openExampleStudy(); // les parties de découverte, rangées comme une étude
    Q_INVOKABLE void importStudyCollection(const QString &url);
    Q_INVOKABLE void importStudyFolder(const QString &url);
    // Le recueil du fichier, importé au premier clic. 0 si l'import vient de commencer
    // ou si le fichier n'est pas lisible.
    Q_INVOKABLE qint64 openStudyFile(const QString &url);
    Q_INVOKABLE void createStudyFolder(const QString &parent, const QString &name);
    // L'arborescence du dossier d'études, à plat : une ligne par entrée visible, avec sa
    // profondeur. `expanded` liste les dossiers ouverts ; `search` filtre et ouvre tout.
    Q_INVOKABLE QVariantList studyTree(const QString &root, const QStringList &expanded,
                                       const QString &search = {}) const;
    Q_INVOKABLE QVariantList bookTree(const QString &root, const QStringList &expanded, const QString &search) const;
    Q_INVOKABLE QVariantList bookPlaces() const;
    Q_INVOKABLE QStringList studyExpanded(bool books = false) const;
    Q_INVOKABLE void rememberStudyExpanded(const QStringList &folders, bool books = false);
    // Chacune rend le nouveau chemin, vide en cas de refus.
    Q_INVOKABLE QString createStudyFile(const QString &folder, const QString &name, const QString &pgn = {});
    Q_INVOKABLE QString renameStudyEntry(const QString &entry, const QString &name);
    Q_INVOKABLE QString moveStudyEntry(const QString &entry, const QString &folder);
    // À la corbeille du système, d'où l'on peut encore le reprendre.
    Q_INVOKABLE bool trashStudyEntry(const QString &entry);
    void nextPendingStudy();
    static QString studyCollectionName(const QString &path);
    // Les recueils, et les parties de l'un d'eux. L'onglet Études les montre comme des
    // chapitres : un clic en ouvre une dans Analyse.
    Q_PROPERTY(QVariantList studyCollections READ studyCollections NOTIFY sourcesChanged)
    QVariantList studyCollections() const;
    Q_INVOKABLE QVariantList studyGames(qint64 sourceId) const;
    // Les chapitres d'une étude. `from` : « blank » (partie vierge), « current » (la partie
    // ouverte dans Analyse), « fen » (une position, `data`) ou « pgn » (du texte PGN ou un
    // fichier, `data` : chaque partie devient un chapitre). Rend le premier ajouté.
    Q_INVOKABLE qint64 addStudyChapter(qint64 source, const QString &title, const QString &from,
                                       const QString &data = {});
    // Le titre d'un chapitre est l'en-tête Event ; « Section / Titre » le range dans une section.
    // Une étude vide, avec un premier chapitre vierge ; rend l'identifiant du recueil.
    Q_INVOKABLE qint64 createStudyCollection(const QString &name, const QString &folder = {});
    // L'étude écrite dans un dossier de l'explorateur et liée à son fichier, tenu à jour.
    Q_INVOKABLE QString placeStudyInFolder(qint64 source, const QString &folder);
    // Les dossiers de l'explorateur d'études (racine comprise), pour y ranger une étude.
    Q_INVOKABLE QVariantList studyFolders() const;
    // Parcourir une étude depuis Analyse : les chapitres se succèdent dans le même onglet.
    Q_PROPERTY(QVariantMap studyNav READ studyNav NOTIFY studyNavChanged)
    QVariantMap studyNav() const { return studyNav_; }
    Q_INVOKABLE void openStudyChapter(qint64 source, qint64 game);
    Q_INVOKABLE void gotoStudyChapter(qint64 game);
    Q_INVOKABLE void stepStudyChapter(int delta);
    Q_INVOKABLE void renameStudyChapter(qint64 game, const QString &title);
    Q_INVOKABLE void moveStudyChapter(qint64 source, qint64 game, int delta);
    Q_INVOKABLE void removeStudyChapter(qint64 source, qint64 game);
    // L'image d'une étude, par clé (« c<id> » un recueil, « r<id> » un répertoire) : copiée
    // et réduite dans le dossier de données, vide pour revenir à la vignette par défaut.
    Q_PROPERTY(QVariantMap studyImages READ studyImages NOTIFY studyImagesChanged)
    QVariantMap studyImages() const;
    Q_INVOKABLE void setStudyImage(const QString &key, const QString &url);
    // Les chapitres de tous les recueils dont un commentaire contient `text` (au plus 200),
    // chacun avec l'extrait du commentaire trouvé.
    Q_INVOKABLE QVariantList searchStudyComments(const QString &text) const;
    // Suit un lien « [[Titre]] » d'un commentaire : le chapitre de ce titre (ou le premier
    // d'un recueil de ce nom) s'ouvre dans Analyse.
    Q_INVOKABLE void openStudyLink(const QString &title);
    // Un aperçu : les cases d'une position quelconque, et la ligne principale d'une
    // partie. Ni l'un ni l'autre ne touche à l'étude ouverte.
    Q_INVOKABLE QVariantList squaresForFen(const QString &fen, const QString &lastUci = {}) const;
    Q_INVOKABLE QVariantList gameLine(qint64 id) const;
    // delta = +1 ou -1 : la partie suivante ou précédente de la liste affichée par
    // la bibliothèque, chargée dans l’onglet courant.
    Q_INVOKABLE void stepGame(int delta);
    Q_INVOKABLE void importRepertoire(qint64 id, const QString &url, bool white = true);
    // Un dossier d'études, tel que l'exportent En Croissant et Pawn Appétit : un
    // répertoire par fichier PGN, sous-dossiers compris, nommés d'après leur chemin.
    Q_INVOKABLE void importRepertoireFolder(const QString &url, bool white = true);
    Q_INVOKABLE void exportRepertoire(qint64 id, const QString &url);
    Q_INVOKABLE void editRepertoireMove(qint64 id, const QString &fen, const QString &uci,
                                        const QString &note, bool principal);
    Q_INVOKABLE void removeRepertoireMove(qint64 id, const QString &fen, const QString &uci);
    Q_INVOKABLE void openRepertoirePosition(qint64 id, const QString &fen);
    Q_INVOKABLE QVariantMap compareRepertoires(qint64 first, qint64 second);
    // `shuffled` : des positions tirées au hasard, sans suivre l'ordre des lignes.
    Q_INVOKABLE void startRepertoireTraining(qint64 id, bool includeFuture = false, bool shuffled = false, const QString &under = {});
    // Sa ligne la moins sue, à lire puis à réciter ; `fromHere` : sous la position affichée.
    Q_INVOKABLE QVariantMap learnLine(qint64 repertoire, bool fromHere) const;
    Q_INVOKABLE void learnedMove(qint64 repertoire, const QString &fen, bool success);
    Q_INVOKABLE QVariantList hardMoves() const;
    // Le rappel visé de ce répertoire, en %, 0 pour suivre le réglage général.
    Q_INVOKABLE int repertoirePace(qint64 id) const;
    Q_INVOKABLE void setRepertoirePace(qint64 id, int target);
    // ---- Le parcours (course.cpp) ----
    Q_PROPERTY(QVariantList courses READ courses NOTIFY courseChanged)
    Q_PROPERTY(QVariantMap reviewPause READ reviewPause NOTIFY courseChanged)
    Q_PROPERTY(QVariantMap path READ path NOTIFY courseChanged)
    // {active, left (jours), until}.
    QVariantMap reviewPause() const;
    Q_INVOKABLE void pauseReviews(int days); // 0 : reprendre tout de suite
    Q_INVOKABLE void playModelGame();
    // Cinq paliers de positions gagnées à convertir : [{tier, won, tries, count, moves, elo}].
    Q_INVOKABLE QVariantList winningTiers() const;
    Q_INVOKABLE void playWinning(int tier);
    // [{name, steps : [{kind (game ou book), title, game ou path et page, done}]}].
    QVariantList courses() const;
    void keepCourses(const QVariantList &rows);
    Q_INVOKABLE void saveCourse(int index, const QString &name); // -1 en crée un, un nom vide l'efface
    Q_INVOKABLE void addCourseStep(int index, const QVariantMap &step);
    Q_INVOKABLE void changeCourseStep(int index, int step, const QString &change); // up, done, remove
    Q_INVOKABLE QString openCourseStep(int index, int step);
    Q_INVOKABLE QVariantMap courseCandidate(bool book) const;
    // Le parcours par niveau : {level, marks : {compétence : date}}.
    QVariantMap path() const;
    Q_INVOKABLE void setPathLevel(int level);
    Q_INVOKABLE void tickPath(const QString &skill);
    // Ce que font en moyenne les joueurs de ce classement (peers.h), et le sien, deviné : {elo, rapid, games}.
    Q_INVOKABLE QVariantMap peerMarks(bool rapid, int elo) const;
    Q_INVOKABLE QVariantMap reviewedLevel(int profileIndex) const;
    // Angles morts et pièges d'un répertoire, d'après la bibliothèque ou les parties Lichess
    // des classements donnés.
    Q_INVOKABLE void scanRepertoire(qint64 id, bool online, const QStringList &ratings = {});
    Q_INVOKABLE void cancelRepertoireScan();
    QVariantMap repertoireScan() const { return repertoireScan_; }
    // Le dernier Elo connu de votre premier profil, 0 s'il n'en a pas.
    Q_INVOKABLE int usualElo() const;
    // Ouvertures dont le nom ou le code contient tous les mots, les plus générales d'abord.
    Q_INVOKABLE QVariantList openingChoices(const QString &text) const;
    // Une nouvelle étude, placée au bout de la ligne ; faux si elle n'a pas pu s'ouvrir.
    Q_INVOKABLE bool openOpening(const QString &eco, const QString &name, const QString &moves);
    // Range des bases dans un dossier (« Tournois/2026 »), vide pour les en sortir.
    Q_INVOKABLE void setBaseFolder(const QVariantList &ids, const QString &folder);
    Q_INVOKABLE void compactLibrary();
    // Une archive .cbz de ChessBase, dont on a le mot de passe : archiveUnlocked() dit où la lire.
    Q_INVOKABLE void unlockArchive(const QString &url, const QString &password);
    QVariantList bookmarks() const;
    // Les positions atteintes par plusieurs chemins : {nœud: {to, text}}.
    QVariantMap transpositions() const { return transpositions_; }
    // Les cadences gardées : {minutes, increment, mode, periodMoves, periodMinutes}.
    QVariantList clocks() const;
    Q_INVOKABLE void saveClock(const QVariantMap &clock);
    Q_INVOKABLE void removeClock(int index);
    // Échiquiers électroniques (eboards.cpp).
    QVariantMap electronicBoard() const;
    ElectronicBoard &eboard();
    Q_INVOKABLE void searchElectronicBoards();
    Q_INVOKABLE void connectElectronicBoard(const QVariantMap &device, int kind);
    Q_INVOKABLE void disconnectElectronicBoard();
    // Parties par correspondance, service Xfcc (correspondence.cpp). Le mot de passe reste en
    // mémoire le temps de la session.
    QVariantMap correspondence() const;
    Q_INVOKABLE void fetchCorrespondence(const QString &server, const QString &user, const QString &password);
    Q_INVOKABLE void openCorrespondence(int id);
    Q_INVOKABLE QVariantMap correspondenceMove() const;
    Q_INVOKABLE void sendCorrespondence(const QString &note, bool offerDraw);
    // Extensions des utilisateurs (extensions.cpp).
    QVariantList extensions() const;
    bool extensionRunning() const { return extensionRunning_; }
    QString extensionsFolder() const;
    Q_INVOKABLE void openExtensionsFolder() const;
    Q_INVOKABLE void createExtension(const QString &name);
    Q_INVOKABLE void runExtension(const QString &id);
    Q_INVOKABLE void addBookmark(const QString &name = {});
    Q_INVOKABLE void removeBookmark(qint64 id);
    Q_INVOKABLE void openBookmark(qint64 id);
    QVariantList followed() const;
    // `site` vide : un joueur de la bibliothèque ; sinon « lichess » ou « chesscom ».
    Q_INVOKABLE void follow(const QString &name, const QString &site = {});
    Q_INVOKABLE void unfollow(int index);
    Q_INVOKABLE void followedSeen(int index);
    Q_INVOKABLE void checkFollowed();
    QVariantMap preparation() const { return preparation_; }
    Q_INVOKABLE void preparePosition(const QVariantMap &filters);
    Q_INVOKABLE void cancelPreparation();
    Q_INVOKABLE void playPreparedMove(const QString &uci);
    Q_INVOKABLE void exportPreparation(const QString &url);
    bool librarySearching() const { return librarySearching_; }
    bool libraryHasNext() const { return libraryHasNext_; }
    int libraryPage() const { return int(searchCursors_.size()) + 1; }
    QString librarySearchStatus() const { return librarySearchStatus_; }
    Q_INVOKABLE void cancelLibrarySearch();
    Q_INVOKABLE void nextLibraryPage();
    Q_INVOKABLE void previousLibraryPage();
    Q_INVOKABLE void exportSource(const QString &url, qint64 source);
    Q_INVOKABLE void searchLibrary(const QString &query, const QString &result, bool favorite, bool position,
                                   bool trash, const QVariantMap &filters);
    QVariantMap state() const { return state_; }
    QQmlPropertyMap *stateObject() const { return stateObject_; }
    QQmlPropertyMap *preferencesObject() const { return preferencesMap_; }
    QVariantList squares() const { return squares_; }
    QVariantList notation() const;
    QVariantList moveRows() const { return moveRows_; }
    QVariantList moveFlow() const { return moveFlow_; }
    QObject *moveRowsModel() const { return moveRowsModel_; }
    QObject *openingsModel() const { return openingsModel_; }
    QObject *engineLinesModel() const { return engineLinesModel_; }
    QObject *moveFlowModel() const { return moveFlowModel_; }
    QQmlPropertyMap *cells() const { return cells_; }
    QVariantList games() const { return games_; }
    int importedGames() const { return importedGames_; }
    QVariantMap stats() const { return stats_; }
    QVariantList openings() const { return openings_; }
    QVariantList bookMoves() const { return bookMoves_; }
    QVariantMap puzzles() const;
    // Puzzles: theme is a Lichess theme tag ("fork", "mateIn2"…), source "lichess", "mine" or "".
    Q_INVOKABLE void startPuzzle(const QString &theme = {}, const QString &source = {});
    Q_INVOKABLE void nextPuzzle();
    // Méthode Woodpecker : une série fixe refaite en cycles, de plus en plus vite.
    Q_INVOKABLE void startWoodpecker(int count, const QString &theme = {}, const QString &source = {});
    // La course aux puzzles : `seconds` de jeu (0 : survie), trois erreurs au plus, des
    // puzzles de plus en plus durs ; le score est le nombre de puzzles résolus.
    Q_INVOKABLE void startRush(int seconds);
    Q_INVOKABLE void stopRush();
    // Le duel : deux joueurs, la même suite de puzzles, chacun son tour sur le même écran.
    Q_INVOKABLE void startDuel(int seconds, const QString &first, const QString &second);
    Q_INVOKABLE void continueDuel();
    Q_INVOKABLE void startDailyPuzzle();
    // Le widget Android : la position du puzzle du jour, son Elo, la série et la date,
    // une ligne chacune. updateWidget l'écrit là où le widget la lit (sous Android) ;
    // takeWidgetRequest dit si l'on revient d'un toucher sur le widget.
    Q_INVOKABLE QString widgetSnapshot() const;
    Q_INVOKABLE void updateWidget() const;
    Q_INVOKABLE void updateReminder() const;
    Q_INVOKABLE bool takeWidgetRequest() const;
    // Les variantes contre Fairy-Stockfish ou à deux : « crazyhouse », « kingofthehill »,
    // « 3check », « atomic ». opponent : 0 à deux, 1 contre le moteur ; level : 1 à 8.
    QVariantMap variantGame() const;
    Q_INVOKABLE void startVariant(const QString &name, bool humanWhite, int opponent, int level);
    Q_INVOKABLE bool variantMove(const QString &uci);
    Q_INVOKABLE QVariantList variantTargets(int square) const; // cases d'arrivée ; -1 à -5 : parachutage P N B R Q
    Q_INVOKABLE void variantTakeBack();
    Q_INVOKABLE void stopVariant();
    Q_INVOKABLE QString variantPgn() const;
    Q_INVOKABLE void exportVariant(const QString &url);
    Q_INVOKABLE QString fairyPath() const; // vide si Fairy-Stockfish est introuvable
    // Visualisation : niveau 1 à 3 (2, 4 ou 6 demi-coups à suivre de tête).
    Q_INVOKABLE QVariantMap visualisationQuiz(int level);
    // Trouver le plan : trois idées pour une position calme, une seule est la bonne.
    Q_INVOKABLE QVariantMap planQuiz();
    // Une position à revoir quelques secondes puis à reconstituer : {fen, seconds}. Le niveau
    // (1 à 3) fixe le nombre de pièces.
    Q_INVOKABLE QVariantMap memoryQuiz(int level);
    // Qui défend quoi : {fen, kind : « undefended », « hanging » ou « guards », white, square,
    // answer : cases à désigner}.
    Q_INVOKABLE QVariantMap defenceQuiz();
    // Un problème de composition : {fen, stipulation (« #2 », « h#2 », « s#2 »…), moves, source}.
    Q_INVOKABLE QVariantMap compositionQuiz(int level);
    // Un coup du joueur, `left` coups blancs restants : {state, san, fen, reply, replyUci}, où
    // `state` est « going », « solved », « failed », « refuted » (une défense échappe) ou « illegal ».
    Q_INVOKABLE QVariantMap compositionMove(const QString &fen, const QString &uci, const QString &stipulation, int left) const;
    Q_INVOKABLE QString compositionSolution(const QString &fen, const QString &stipulation) const;
    // Les études artistiques, à jouer par startEndgame : [{key, name, fen, white, goal}].
    Q_INVOKABLE QVariantList compositionStudies() const;
    // Calcul progressif : toute la suite à trouver sans bouger les pièces, `own` coups à soi.
    Q_INVOKABLE QVariantMap ladderQuiz(int own);
    // Une série de positions de difficultés mêlées : [{fen, answer, san, rating, flipped}].
    Q_INVOKABLE QVariantList clockSeries();
    // Une partie à suivre pendant que les pièces s'effacent : {title, start, steps : [{san,
    // fen}], questions : {pli : {square, answer}}}.
    Q_INVOKABLE QVariantMap followQuiz();
    // Un puzzle dont on ne voit que la position d'avant, suivie de `2 × level` coups écrits :
    // {fen, moves, firstMove, whiteFirst, target, answer, line, flipped}.
    Q_INVOKABLE QVariantMap stepsQuiz(int level);
    // Le coup tapé est-il celui-là ? -1 s'il ne se lit pas, sinon 0 ou 1.
    Q_INVOKABLE int judgeTyped(const QString &fen, const QString &typed, const QString &uci) const;
    // Les positions gagnantes que le profil n'a pas gagnées ; répond par wastedWinsReady.
    Q_INVOKABLE void requestWastedWins(int profileIndex);
    Q_INVOKABLE void replayPosition(qint64 id, int ply, bool white);
    // Les familles d'ouvertures des puzzles Lichess ; le thème « opening:<famille> » les tire.
    Q_INVOKABLE QVariantList puzzleOpenings();
    Q_INVOKABLE void continueWoodpecker();
    Q_INVOKABLE void stopWoodpecker();
    Q_INVOKABLE void puzzleHint();
    // ---- Les séries : {kind, name, themes, source, tag, min, max, moves, missed, count, minutes}
    Q_INVOKABLE void startSeries(const QVariantMap &wish);
    Q_INVOKABLE void startExam();
    Q_INVOKABLE void startTwins(qint64 puzzle = 0); // 0 : la dernière erreur
    Q_INVOKABLE void skipPuzzle();
    Q_INVOKABLE void stopSeries();
    Q_INVOKABLE QVariantList savedSeries() const;
    Q_INVOKABLE void saveSeries(const QVariantMap &wish);
    Q_INVOKABLE void removeSeries(const QString &name);
    // La note et les étiquettes du puzzle affiché ; elles reviennent avec lui.
    Q_INVOKABLE void notePuzzle(const QString &note, const QString &tags);
    Q_INVOKABLE QVariantList puzzleTags() const;
    Q_INVOKABLE void recordExercise(const QString &kind, double score, int total, double seconds);
    Q_INVOKABLE QVariantList exerciseRecords() const;
    // Le défi du club : {uuid, title, puzzles, results: [{name, solved, seconds}]}.
    Q_PROPERTY(QVariantMap challenge READ challenge NOTIFY puzzlesChanged)
    QVariantMap challenge() const;
    Q_INVOKABLE void newChallenge(const QString &url, const QString &title, int count, int elo);
    Q_INVOKABLE void saveChallenge(const QString &url);
    Q_INVOKABLE void playChallenge(const QString &player);
    bool openChallenge(const QString &path);
    Q_INVOKABLE void importWoodpecker(const QString &url);
    // Les puzzles faits sur Lichess : autorise la lecture si besoin, puis reprend l'historique.
    Q_INVOKABLE void fetchPuzzleHistory();
    void keepPuzzleHistory(const QByteArray &lines); // NDJSON de Lichess ; public pour les tests
    Q_INVOKABLE QVariantMap hurriedQuiz();
    Q_INVOKABLE QVariantMap mateNetQuiz();
    Q_INVOKABLE QVariantList mateNet(const QString &fen, const QString &uci) const;
    // Le temps de travail : l'écran dit où l'on est, le reste se voit tout seul.
    Q_INVOKABLE void setWorkPlace(const QString &area);
    Q_INVOKABLE QVariantList workWeeks(int weeks) const;
    void giveStars(int count); // une à trois, en mode enfant
    // Lit un texte à voix haute, dans la langue de l'interface ; vide, il se tait.
    Q_INVOKABLE void say(const QString &text);
    Q_INVOKABLE void importPuzzles(const QString &url, int max, int minRating, int maxRating);
    Q_INVOKABLE void createMistakePuzzles();
    // Le lot de problèmes livré avec le logiciel, versé une fois dans la bibliothèque.
    Q_INVOKABLE void installPuzzlePack();
    // Les fautes des profils dans les bilans terminés deviennent des exercices ; avec
    // `review`, les dernières parties non relues passent d'abord en bilan.
    Q_INVOKABLE void practiseMistakes(bool review = false);
    void harvestMistakes(bool announce = false);
    // Des mats en un, deux ou trois coups tirés des fins de parties de la bibliothèque.
    Q_INVOKABLE void harvestLibraryMates();
    // Les coups qui gagnaient dans les dernières parties entrées, vérifiés par le moteur.
    Q_PROPERTY(QVariantMap scout READ scout NOTIFY scoutChanged)
    QVariantMap scout() const { return scout_; }
    Q_INVOKABLE void harvestRecentTactics(int games);
    Q_INVOKABLE void stopScout() { endScout(); }
    // Un puzzle à peu de pièces, à suivre à l'oreille : {fen, spoken, answer, line, flipped}.
    Q_INVOKABLE QVariantMap voiceQuiz(int level);
    Q_INVOKABLE void listenFor(const QString &fen); // vide : la voix rejoue sur l'échiquier
    // Les élèves, leurs devoirs, et ceux que l'on a reçus.
    Q_PROPERTY(QVariantList students READ students NOTIFY studentsChanged)
    Q_PROPERTY(QVariantList homeworkTodo READ homeworkTodo NOTIFY studentsChanged)
    QVariantList students() const;
    QVariantList homeworkTodo() const;
    Q_INVOKABLE QVariantList studentHomework(qint64 student) const;
    Q_INVOKABLE QString saveStudent(const QVariantMap &student); // vide, ou la raison du refus
    Q_INVOKABLE void removeStudent(qint64 id);
    Q_INVOKABLE void removeHomework(qint64 id);
    Q_INVOKABLE QVariantMap homeworkPosition() const;
    Q_INVOKABLE QVariantList homeworkPuzzles(const QString &theme, int count, int elo) const;
    Q_INVOKABLE QString giveHomework(qint64 student, const QString &title, const QString &due, const QVariantList &items,
                                     const QString &url);
    Q_INVOKABLE void openHomework(const QString &url);
    Q_INVOKABLE QVariantMap homeworkMove(const QString &fen, const QString &solution, int step, const QString &uci) const;
    Q_INVOKABLE QStringList homeworkTargets(const QString &fen, const QString &from) const;
    Q_INVOKABLE void answerHomework(const QString &uuid, int item, const QVariantMap &answer);
    Q_INVOKABLE void saveHomeworkAnswers(const QString &uuid, const QString &url);
    Q_INVOKABLE void dropHomework(const QString &uuid);
    // Le carnet de tournoi.
    Q_PROPERTY(QVariantList journal READ journal NOTIFY journalChanged)
    QVariantList journal() const;
    Q_INVOKABLE QVariantMap journalDraft() const;
    Q_INVOKABLE QString saveJournalEntry(const QVariantMap &entry);
    Q_INVOKABLE void removeJournalEntry(qint64 id);
    // Les équipes : {id, name, tolerance, players: [{name, elo}], matches: [{date, rival, white,
    // boards: [{name, elo, rival, rivalElo, result}]}]}.
    Q_PROPERTY(QVariantList clubSquads READ clubSquads NOTIFY clubSquadsChanged)
    QVariantList clubSquads() const;
    Q_INVOKABLE void saveClubTeam(const QVariantMap &team);
    Q_INVOKABLE void removeClubTeam(const QString &id);
    // Les états passés de l'étude ouverte.
    Q_INVOKABLE QVariantList gameVersions() const;
    Q_INVOKABLE void restoreVersion(qint64 version);
    // Les arènes de Lichess : {running, error, rows, joined}.
    Q_PROPERTY(QVariantMap arenas READ arenas NOTIFY arenasChanged)
    QVariantMap arenas() const { return arenas_; }
    Q_INVOKABLE void fetchArenas();
    Q_INVOKABLE void joinArena(const QString &id, bool join = true);
    QVariantList cards() const { return cards_; }
    QVariantList engineOptions() const {
        return settings_.value("enginePath").toString() == engine_.executable() ? engine_.options()
                                                                                : QVariantList();
    }
    Q_INVOKABLE void setEngineOption(const QString &name, const QVariant &value);
    Q_INVOKABLE void pressEngineOption(const QString &name);
    QVariantList engineLines() const { return engineLines_; }
    QString engineFen() const { return engineFen_; }
    QVariantMap cloudEval() const { return cloudEval_.value("fen") == engineFen_ ? cloudEval_ : QVariantMap(); }
    QVariantMap heldEvaluation() const { return heldEval_; }
    // Les lignes du moteur et la dernière évaluation gardée vont ensemble : les oublier
    // séparément laisserait la barre afficher une valeur d'une autre position.
    void forgetEngineLines();
    QString engineStatus() const { return engineStatus_; }
    QVariantMap preferences() const;
    static QString ecoName(const QString &eco);
    bool busy() const { return busy_ || (online_ && online_->busy()); }
    int taskProgress() const { return taskProgress_->load(); }
    QString taskStatus() const;
    Q_INVOKABLE void cancelTask() { cancelTask_->store(true); }
    t64::Updater *updater() const { return updater_.get(); }
    t64::Comparison *comparison() { return &comparison_; }
    t64::Tournament *tournament() { return &tournament_; }
    // Round-robin between saved engine profiles; finished games go to the library.
    Q_INVOKABLE void startTournament(const QVariantList &indices, int gamesPerPairing, int moveTime,
                                     int maxPlies, bool bookOpenings, int sprtElo = 0, const QVariantMap &more = {});
    // Les lignes écrites, une par ligne (« 1.e4 c5 2.Nf3 »), lues en coups UCI : {lines, bad}.
    Q_INVOKABLE QVariantMap readOpeningLines(const QString &text) const;
    t64::AnalysisQueue *analysisQueue() { return &analysisQueue_; }
    Q_INVOKABLE void enqueueAnalysis(bool variations = true, int milliseconds = 500);
    // Every game matching the current library filters (main lines), up to `maxGames`.
    Q_INVOKABLE void enqueueLibrary(int milliseconds = 500, int maxGames = 200);
    // L'analyse de nuit : les parties arrivées depuis la dernière fois (celles des profils
    // s'il y en a), mises dans la file à l'heure choisie. Renvoie le nombre de parties.
    Q_INVOKABLE int runNightAnalysis(bool scheduled = false);
    // Bilan du lot que la dernière synchronisation ou le dernier import vient d'ajouter.
    // Les parties déjà parcourues au moins aussi loin sont laissées de côté.
    Q_INVOKABLE void reviewImported(int depth);
    Q_INVOKABLE int reviewTimeCeiling(int depth) const;
    // Jumps to the first move of the study that no other library game played.
    Q_INVOKABLE void findNovelty();
    Q_INVOKABLE void compareEngines(const QVariantList &indices);
    Q_INVOKABLE void addComparisonLine(int engine, int variation);
    void startBackgroundServices();
    Q_INVOKABLE void automaticBackup(bool force = true);
    bool smokeTest(QString *error);
    QVariantList tabs() const;
    QVariantList review() const { return review_; }
    QVariantList profiles() const;
    Q_INVOKABLE void addProfile(const QString &name);
    Q_INVOKABLE void renameProfile(int index, const QString &name);
    Q_INVOKABLE void removeProfile(int index);
    // profileName vide détache le compte sans rien supprimer.
    Q_INVOKABLE void setAccountProfile(int accountIndex, const QString &profileName);
    // Ajoute un compte en ligne à un profil, autant qu'on veut : un compte déjà connu est
    // simplement rattaché, un nouveau est enregistré puis synchronisé.
    Q_INVOKABLE void addProfileAccount(int profileIndex, const QString &site, const QString &user);
    // Un classement à 0 se lit « pas classé dans cette cadence », ce qui est courant.
    // Range une copie réduite de l'image dans le dossier de données : le profil ne
    // dépend pas d'un fichier que l'on peut déplacer ou effacer. Une URL vide efface.
    Q_INVOKABLE void setProfilePhoto(int index, const QString &url);
    Q_INVOKABLE void setFideDetails(int index, const QString &fideId, const QString &fideName, int standard,
                                    int rapid, int blitz, const QString &title = {},
                                    const QString &federation = {});
    // Télécharge les listes publiées et reporte les classements sur le profil. `speeds`
    // ne contient que les cadences voulues : chacune est un téléchargement séparé.
    Q_INVOKABLE void fetchFideRatings(int index, const QStringList &speeds);
    Q_INVOKABLE void cancelFideRatings();
    QVariantMap fideSync() const { return fideSync_; }
    // Tableau de bord d'un profil : notes d'ensemble et par phase, fautes, tactique, et
    // l'évolution mois par mois. Un profil sans compte rattaché ne mesure rien.
    // Répond par skillsReady.
    Q_INVOKABLE void requestSkills(int profileIndex);
    // Le domaine où le premier profil cède le plus à ses adversaires (« defense », « endgame »…),
    // vide s'il n'y a pas de quoi le dire. La séance du jour s'en sert.
    Q_INVOKABLE QString weakestSkill() const;
    // Statistiques d'un profil, tous ses comptes réunis, plus ses classements FIDE.
    // `filter` : {days, side, cadence, ending, strength, account} ; un champ absent garde tout.
    // Répond par statsReady : vingt mille parties prennent une demi-seconde, hors du fil de l'interface.
    Q_INVOKABLE void requestStats(int profileIndex, const QVariantMap &filter = {});
    // Le style de jeu du profil, mesuré dans ses 300 dernières parties et comparé à un
    // échantillon de la bibliothèque : métriques et traits marquants (codes traduits par l'interface).
    Q_INVOKABLE void requestStyle(int profileIndex); // répond par styleReady
    // Le bilan par structure et par type de position (terrains.h), répondu par terrainsReady ;
    // un rang négatif désigne l'adversaire en préparation, avec {aim, avoid} face au profil 0.
    Q_INVOKABLE void requestTerrains(int profileIndex);
    Q_INVOKABLE QString terrainName(int index) const;
    // Ses finales, type par type : répond par endingsReady (voir Database::endingReport).
    Q_INVOKABLE void requestEndings(int profileIndex);
    // Son carnet de tournois à la pendule (t64::tournamentLog) : répond par tournamentsReady.
    Q_INVOKABLE void requestTournaments(int profileIndex);
    // La fiche de performances du même joueur (t64::performanceReport) : répond par performancesReady.
    Q_INVOKABLE void requestPerformances(int profileIndex, int speed = 0);
    // Ses tournois classés repris de sa fiche FIDE (t64::FideRecord), même sans partie
    // retransmise : {busy, profile, done, count}. Rien ne part sans cette demande.
    Q_PROPERTY(QVariantMap fideRecord READ fideRecord NOTIFY fideRecordChanged)
    QVariantMap fideRecord() const { return fideRecordState_; }
    Q_INVOKABLE void fetchFideRecord(int profileIndex);
    Q_INVOKABLE void cancelFideRecord();
    // Le classement national (FFE, USCF) : une recherche répond par nationalFound ; le joueur
    // choisi reste dans le profil, {federation, id, name, standard, rapid, blitz, updated}.
    Q_INVOKABLE void searchNational(const QString &federation, const QString &text);
    Q_INVOKABLE void setNational(int profileIndex, const QVariantMap &player); // vide : le retire
    // La fiche FIDE de l'adversaire en préparation, deux ans au plus :
    // {status (searching, reading, ready, error), name, done, count, error, events}.
    Q_PROPERTY(QVariantMap opponentRecord READ opponentRecord NOTIFY opponentRecordChanged)
    QVariantMap opponentRecord() const { return opponentRecord_; }
    Q_INVOKABLE void fetchOpponentRecord();
    Q_INVOKABLE QVariantMap opponentPerformances(int speed = 0) const;
    // Le calculateur Elo : `player` {elo, k (0 : d'après le règlement), newcomer, junior,
    // reached2400, federation}, `games` [{elo, title, federation, score (-1 : à jouer)}]. Rend
    // {k, change, rating, initial (le premier Elo d'un non classé), performance, low, high, average, expected, norms,
    // outcomes : [{score, change, rating, performance}] par score final possible, likely : le rang du plus probable}.
    // Le chemin vers un Elo : {points (-1 : hors d'atteinte), games (à ce rythme ; 0 : jamais), performance}.
    Q_INVOKABLE QVariantMap ratingGoal(int rating, int target, int opponent, int games, int k) const;
    Q_INVOKABLE QVariantMap ratingForecast(const QVariantMap &player, const QVariantList &games) const;
    // Les autres noms sous lesquels le joueur du profil a joué (parties OTB, FIDE) : ses
    // parties s'ajoutent à celles de ses comptes en ligne.
    Q_INVOKABLE void setProfileAliases(int index, const QStringList &aliases);
    // Objectifs de progression, gardés dans le profil : une mesure (games, score, accuracy,
    // blunders, zeitnot, puzzles) et une cible par semaine. Une cible nulle retire l'objectif.
    Q_INVOKABLE void setProfileGoal(int index, const QString &metric, double target);
    // Chaque profil qui a des objectifs, avec les huit dernières semaines de chacun.
    Q_INVOKABLE void requestGoals(); // répond par goalsReady
    Q_INVOKABLE QVariantList profileNameSuggestions(int index) const;
    // Une partie à la pendule recopiée d'une feuille (ou jouée sur l'échiquier, `fromBoard`),
    // rangée dans la base OTB d'un profil (profileIndex ≥ 0) ou dans la préparation de
    // l'adversaire en cours (profileIndex < 0). Rend l'erreur, vide si elle est enregistrée.
    Q_INVOKABLE QString addOtbGame(int profileIndex, const QVariantMap &info);
    // Le nom sous lequel ranger les parties à la pendule d'un profil : son nom FIDE, sinon son nom.
    Q_INVOKABLE QString profileOtbName(int profileIndex) const;
    // Un PGN de parties à la pendule rangé dans la même base que les parties saisies.
    Q_INVOKABLE void importOtbFile(int profileIndex, const QString &url);
    // Demande à Lichess et à Chess.com le pays des adversaires d'un profil (gardé ensuite).
    Q_INVOKABLE void identifyOpponentCountries(int profileIndex);
    Q_INVOKABLE QString countryName(const QString &code) const;
    // Les lignes jouées dans une ouverture : par le joueur d'un profil, ou par l'adversaire
    // en préparation (profileIndex < 0).
    Q_INVOKABLE QVariantList openingLines(int profileIndex, const QString &eco) const;
    // L'écart entre un répertoire et les parties du profil : où le joueur quitte sa
    // propre préparation. Il faut les deux au même endroit pour pouvoir le dire.
    Q_INVOKABLE QVariantMap repertoireGap(qint64 repertoireId, int profileIndex) const;
    // Où la partie affichée quitte vos répertoires : celui qu'elle suit le plus loin, le
    // coup qui en sort (de votre camp ou de l'adversaire) et les coups prévus. Vide si
    // aucun répertoire ne commence comme elle. {name, white, ply, move, mine, expected, inside}
    Q_INVOKABLE QVariantMap repertoireExit() const;
    // Un répertoire proposé : à chaque position, le coup qui marque le plus à ce niveau
    // (eloMin–eloMax) dans la bibliothèque parmi ceux que le moteur approuve, et les réponses
    // adverses courantes. options : {white, eloMin, eloMax, plies, minGames, here}
    Q_INVOKABLE void suggestRepertoire(const QVariantMap &options);
    // Les arbres de plusieurs groupes de joueurs à la position affichée, côte à côte :
    // sideTrees = {fen, running, columns: [{total, moves}]}, dans l'ordre demandé.
    // Une colonne : {mine} ou {names}, {white: true|false}, {eloMin, eloMax}
    QVariantMap sideTrees() const { return sideTrees_; }
    Q_INVOKABLE void compareTrees(const QVariantList &columns);
    // Une étude rédigée de la position affichée : ce qui se joue, ce que cela donne, où vont
    // les pièces, quelles parties revoir. Elle s'ouvre dans un nouvel onglet.
    Q_INVOKABLE void writeOpeningStudy();
    // Un moteur d'un autre ordinateur, joint par SSH, ajouté aux profils de moteurs.
    Q_INVOKABLE bool addRemoteEngine(const QString &host, const QString &command, int threads, int hash);
    // Les réponses qu'un humain de ce niveau jouerait et que le répertoire ne prévoit pas,
    // d'après Maia s'il est installé, sinon d'après les parties de la bibliothèque.
    QVariantMap humanGaps() const { return humanGaps_; }
    // L'examen d'un répertoire (Database::repertoireExam), et ce que le moteur y a jugé :
    // {repertoire, loading, judging, done, total, outdated, error, rows, counts, judged, moves, engine}.
    QVariantMap repertoireExam() const { return repertoireExam_; }
    // Organiser un répertoire ; `part` : « lines », « orders », « backup » ou « history »
    // (voir Database::repertoirePlan et ses voisines), les coups écrits dans la notation choisie.
    QVariantMap repertoirePlan() const { return repertoirePlan_; }
    Q_INVOKABLE void planRepertoire(qint64 id, const QString &part);
    Q_INVOKABLE int borrowMoves(qint64 into, qint64 from, const QString &fen);
    Q_INVOKABLE void addBackupMove(qint64 id, const QString &fen, const QString &uci);
    Q_INVOKABLE void completeRepertoire(); // le coup qui vient de sortir du répertoire y entre
    // {running, fen, elo, path, line, games, mine : vos résultats par couleur} : ce qu'ont joué les joueurs de cet Elo depuis la position.
    QVariantMap strongLine() const { return strongLine_; }
    Q_INVOKABLE void requestStrongLine(int elo);
    Q_INVOKABLE void addStrongLine();
    // Jusqu'à quatre livres à la position affichée : [{path, name, moves : [{uci, san, percent}]}].
    Q_INVOKABLE QVariantList bookRows();
    Q_INVOKABLE void addComparedBook(const QString &url);
    Q_INVOKABLE void removeComparedBook(const QString &path);
    // Database::crossStats, avec {running, rowKind, columnKind}.
    QVariantMap statsAnswer() const { return statsAnswer_; }
    Q_INVOKABLE void askStats(int profileIndex, const QString &rows, const QString &columns, const QVariantMap &filter);
    QVariantMap interesting() const { return interesting_; }
    Q_INVOKABLE void requestInteresting(bool mine);
    // Le coup que l'on voulait jouer : {running, fen, uci, san, best, eval, bestEval, loss, why, steps, bestSteps}.
    QVariantMap tried() const { return tried_; }
    Q_INVOKABLE void tryMove(const QString &uci);
    Q_INVOKABLE void forgetTried() { if (!tried_["running"].toBool()) { tried_.clear(); emit triedChanged(); } }
    // [{depth, uci, san, eval, score, changed}] : ce que le moteur a pensé de la position en creusant.
    Q_INVOKABLE QVariantList depthTrail() const;
    // Le second moteur qui suit l'analyse : {name, san, eval, depth, otherMove, differs}.
    QVariantMap witness() const;
    // {rows : [{key, first : [blancs, noirs], second}], squares, turns} ; deux FEN.
    Q_INVOKABLE QVariantMap comparePositions(const QString &first, const QString &second) const;
    // {plies, phases : [{phase, from, to}], marks : [{ply, node, kind, white, move, more}], reviewed}.
    Q_INVOKABLE QVariantMap gameTimeline() const;
    // Un commentaire automatique de Lichess, dans la langue du logiciel (comments.cpp).
    Q_INVOKABLE QString readableComment(const QString &comment) const;
    Q_INVOKABLE void examineRepertoire(qint64 id);
    // Le moteur juge chaque coup préparé qu'il n'a pas encore vu, sans bloquer le reste.
    Q_INVOKABLE void judgeRepertoire(qint64 id);
    Q_INVOKABLE void stopJudging();
    // Les dix positions à revoir avant d'affronter le joueur préparé.
    Q_INVOKABLE QVariantList likelyPositions(qint64 repertoire, bool anyone = false) const;
    Q_INVOKABLE void findHumanGaps(qint64 repertoireId, int elo);
    Q_INVOKABLE void buildRepertoireFromGames(int profileIndex, bool white, int plies = 12, int minGames = 3);
    // Passe en revue les parties synchronisées de ce profil qui n'ont pas encore de
    // bilan, afin d'alimenter son tableau de bord.
    Q_INVOKABLE void reviewProfile(int profileIndex, int depth, bool again = false);
    // Le même bilan pour n'importe quel joueur de la bibliothèque, sous son nom exact.
    Q_INVOKABLE void reviewPlayer(const QString &name, int depth);
    // Traduit un nom d'ouverture en codes ECO. Fonction pure, exposée pour que ses deux
    // règles — une famille en début de nom, un fragment de variante n'importe où —
    // soient vérifiables sans monter une recherche complète.
    Q_INVOKABLE QVariantMap openingFilters(const QVariantMap &filters) const;
    // Reporte sur un profil ce qu'une recherche a rapporté. `requested` nomme les
    // cadences effectivement cherchées : celles-là seules peuvent devenir douteuses.
    // Tout passe par les arguments, ce qui la rend vérifiable sans réseau.
    Q_INVOKABLE void applyFideRatings(int index, const QStringList &requested, const QVariantMap &player);
    QVariantMap reviewState() const;
    QVariantMap reviewAccuracy() const { return reviewAccuracy_; }
    QVariantMap reviewQuality() const { return reviewQuality_; }
    QVariantList players() const { return players_; }
    QVariantMap playerProfile() const { return playerProfile_; }
    QVariantList layouts() const { return settings_.value("layouts").toList(); }
    QVariantMap positionGames() const { return positionGames_; }
    // Relance la recherche pour la position affichée ; le panneau l'appelle quand il est
    // visible et que la position change. Une recherche déjà faite pour cette FEN ne repart pas.
    Q_INVOKABLE void requestPositionGames();
    // Une disposition du même nom est remplacée ; douze au plus.
    Q_INVOKABLE void saveLayout(const QVariantMap &layout);
    Q_INVOKABLE void removeLayout(int index);
    Q_INVOKABLE void saveInterfaceProfile(const QVariantMap &profile);
    Q_INVOKABLE void applyInterfaceProfile(const QString &name);
    Q_INVOKABLE void removeInterfaceProfile(const QString &name);
    Q_INVOKABLE void switchTab(int index);
    Q_INVOKABLE void closeTab(int index);
    Q_INVOKABLE void duplicateStudy();
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE QVariantList boardPresets() const;
    Q_INVOKABLE void applyBoardPreset(const QString &name);
    Q_INVOKABLE void resetAppearance();
    // Les couleurs dans un petit fichier, à donner ou à reprendre : fond, accent, contraste et cases.
    Q_INVOKABLE void exportTheme(const QString &url);
    Q_INVOKABLE void importTheme(const QString &url);
    Q_INVOKABLE void importPieceSet(const QString &folder);
    void adoptLoneCustomPieceSet();
    Q_INVOKABLE void useCustomPieceSet(int index);
    Q_INVOKABLE void removeCustomPieceSet(int index);
    Q_INVOKABLE void setPosition(const QString &fen, bool chess960);
    Q_INVOKABLE void newChess960(int number);
    // Un texte court sur une case de l'échiquier ; vide, il s'efface.
    Q_INVOKABLE void setSquareText(const QString &square, const QString &text);
    Q_INVOKABLE void toggleAnnotation(const QString &from, const QString &to, const QString &color = "G");
    Q_INVOKABLE void clearAnnotations();
    Q_INVOKABLE void mergeGame(qint64 id);
    // Two passes by default: a quick one from the first move to the last, then a full one from
    // the last move back to the first, the engine keeping its hash table between positions.
    // depth > 0 : la profondeur décide, milliseconds n'est plus qu'un plafond par position.
    Q_INVOKABLE void analyseGame(int milliseconds = 500, bool twoPasses = true, int depth = 0);
    Q_INVOKABLE void cancelReview();
    Q_INVOKABLE void annotateReview();
    Q_INVOKABLE QVariantMap explainReview(int index, bool alternative = false) const;
    Q_INVOKABLE bool openReviewLine(int index, bool alternative = false);
    Q_INVOKABLE void createMistakeCards();
    Q_INVOKABLE void exportStudyPdf(const QString &url, const QVariantMap &options = {});
    Q_INVOKABLE void exportReviewPdf(const QString &url); // rapport d'analyse de la partie revue
    // L'arbre des variantes à dessiner : chaque coup à sa colonne (le demi-coup) et à sa
    // ligne (la variante), avec les traits qui le relient à son parent.
    Q_INVOKABLE QVariantMap variationTree() const;
    Q_INVOKABLE void exportDiagram(const QString &url);
    Q_INVOKABLE void exportGif(const QString &url, int delay = 80);
    // La même ligne en vidéo verticale, pour un téléphone ou un réseau social ; `pause` est
    // la durée d'un coup, en centièmes de seconde.
    Q_INVOKABLE void exportVideo(const QString &url, int pause = 100);
    Q_INVOKABLE void exportPolyglot(const QString &url, int minGames);
    QByteArray diagramSvg() const;
    Q_INVOKABLE void identifyOpening();
    Q_INVOKABLE void inspectPlayer(const QString &name);
    // Le dossier du joueur affiché, en PDF : chiffres, lignes régulières, évolution de ses
    // choix et dernières parties, pour l'emporter en tournoi.
    Q_INVOKABLE void exportPlayerPdf(const QString &url);
    Q_INVOKABLE void rebuildIndexes();
    Q_INVOKABLE void findDuplicates();
    Q_INVOKABLE void mergeDuplicates();
    // Une nouvelle base réunit celles-ci, qui restent intactes ; `basesMerged` dit laquelle.
    Q_INVOKABLE void mergeBases(const QString &title, const QVariantList &sources, bool unique);
    Q_INVOKABLE void compareLibrary(const QString &url);
    Q_INVOKABLE void repairDatabase();
    // Les parties de la page affichée (au plus 200, celles d'une recherche) fondues en une
    // étude avec variantes, dans un nouvel onglet.
    Q_INVOKABLE void mergeShownGames();
    // Les repères du bilan sur la position d'après un coup fautif : coup joué (rouge),
    // meilleur coup (vert), réfutation du moteur (orange), et une phrase qui les nomme.
    // Vide si le coup n'est pas une faute ou si le bilan porte sur une autre partie.
    Q_INVOKABLE QVariantMap reviewMarks(int node) const;
    Q_INVOKABLE void nextDueCard();
    Q_INVOKABLE void saveEngineProfile(const QString &name);
    Q_INVOKABLE void loadEngineProfile(int index);
    Q_INVOKABLE void removeEngineProfile(int index);
    Q_INVOKABLE void startLocalGame(int minutes, int increment, int opponent, bool humanWhite, bool spar = false);
    // Les cadences au-delà de l'incrément : mode « fischer », « bronstein » ou « delay », et une
    // période ajoutée tous les `periodMoves` coups (40 coups → +30 min, par exemple).
    // Armageddon : les Blancs ont plus de temps, les Noirs gagnent si la partie est nulle.
    Q_INVOKABLE void startArmageddon(int whiteMinutes, int blackMinutes, int opponent, bool humanWhite);
    Q_INVOKABLE void startTimedGame(int minutes, int increment, int opponent, bool humanWhite, const QString &mode,
                                    int periodMoves, int periodMinutes);
    // Reprendre une partie à la position affichée, contre le moteur : la suite est laissée.
    Q_INVOKABLE void playFromHere(bool humanWhite);
    // S'entraîner contre le joueur préparé : ses ouvertures, puis Maia (ou le moteur
    // « humain ») à son niveau. Sans minutes, pas de pendule.
    // `path` : les premiers coups déjà joués, pour reprendre à un de ses scénarios.
    Q_INVOKABLE void sparOpponent(bool humanWhite, int minutes, int increment, const QStringList &path = {});
    // Ce que serait ce sparring : son classement et le moteur qui prendra le relais.
    Q_INVOKABLE QVariantMap sparPlan() const;
    Q_INVOKABLE void resignGame();
    // Propose la nulle à l'ordinateur, qui l'accepte selon la position et le moment.
    Q_INVOKABLE void offerDraw();
    // Retire évaluations, notes de coups et bilan de la partie ; Ctrl+Z les rend.
    Q_INVOKABLE void clearAnalysis();
    // Les noms proposés pendant la saisie d'un en-tête (« player », « event », « site »,
    // « annotator ») : loadNames les lit hors de l'interface, suggestNames répond aussitôt.
    Q_INVOKABLE void loadNames();
    Q_INVOKABLE QStringList suggestNames(const QString &field, const QString &typed) const;
    // L'exercice de coordonnées, case par case : {e4: {n, errors, ms}}.
    Q_INVOKABLE QVariantMap coordinateStats() const;
    Q_INVOKABLE void saveCoordinates(const QVariantMap &series);
    Q_INVOKABLE void claimDraw();
    Q_INVOKABLE void newGame();
    Q_INVOKABLE void loadGame(qint64 id);
    // Ouvre la partie dans un onglet, placée sur le coup où elle atteint `fen`.
    Q_INVOKABLE void loadGameAt(qint64 id, const QString &fen);
    Q_INVOKABLE void saveGame(bool copy = false);
    Q_INVOKABLE void setFen(const QString &fen);
    Q_INVOKABLE void pasteClipboard();
    Q_INVOKABLE void openText(const QString &text);
    // Un diagramme lu dans une image (fichier ou presse-papiers) : sa FEN, à vérifier dans
    // l'éditeur de position, ou une chaîne vide et un message.
    Q_INVOKABLE QString readDiagramImage(const QString &url);
    Q_INVOKABLE QString pasteDiagramImage();
    Q_INVOKABLE void importText(const QString &text);
    // Tournoi de club : création (un joueur par ligne, « Nom 1850 »), appariement de la
    // ronde suivante, résultats (1, 0,5, 0 ; −1 efface), classement, export PGN.
    QVariantList clubTournaments() const;
    Q_INVOKABLE QString createClubTournament(const QString &name, const QString &system, int rounds,
                                             const QString &players);
    Q_INVOKABLE QString pairClubRound(int index);
    Q_INVOKABLE void setClubResult(int index, int round, int board, double result, bool forfeit = false);
    // Un joueur absent à la prochaine ronde : « half » (demi-point demandé), « zero », « out »
    // (il quitte le tournoi), ou rien.
    Q_INVOKABLE void setClubAway(int index, int player, const QString &kind);
    // Le classement du club sur tous ses tournois : [{rank, name, rating, start, change, games, wins, draws, losses, events}].
    Q_INVOKABLE QVariantList clubRanking() const;
    Q_INVOKABLE void removeClubTournament(int index);
    Q_INVOKABLE QVariantList clubStandings(int index) const;
    Q_INVOKABLE QString clubPgn(int index) const;
    Q_INVOKABLE void exportClubTournament(int index, const QString &url);
    // Une partie de la ronde à saisir : l'échiquier repart de zéro avec les en-têtes du
    // tournoi (Event, Round « ronde.échiquier », joueurs, Elo) ; l'enregistrer reporte
    // son résultat dans les appariements.
    Q_INVOKABLE void playClubGame(int index, int round, int board);
    Q_INVOKABLE QString clubTrf(int index) const; // format FIDE TRF16, pour l'homologation
    Q_INVOKABLE void exportClubTrf(int index, const QString &url);
    // Le tournoi en site : un dossier de pages prêtes à déposer chez un hébergeur.
    Q_INVOKABLE void exportClubSite(int index, const QString &folderUrl);
    // Une simultanée, contre le moteur ou au club ; une erreur revient en texte.
    Q_PROPERTY(QObject *simul READ simul CONSTANT)
    QObject *simul();
    Q_INVOKABLE QString startSimul(const QStringList &names, int colour, bool engine, int elo);
    Q_INVOKABLE void saveSimul();
    // L'échiquier affiché, en page web locale pour OBS ; adresse vide quand c'est éteint.
    Q_PROPERTY(QString overlayUrl READ overlayUrl NOTIFY overlayChanged)
    QString overlayUrl() const;
    Q_INVOKABLE void setOverlay(bool on);
    // L'échiquier partagé sur le réseau local : regarder (« watch »), proposer un coup (« ask »)
    // ou jouer contre l'hôte (« play »), depuis le navigateur d'un autre appareil.
    QVariantMap nearby() const;
    Q_INVOKABLE void openNearby(const QString &mode);
    Q_INVOKABLE void closeNearby();
    Q_INVOKABLE void startNearbyDuel(int seconds, bool hostPlays = true);
    // Le quiz : la position affichée, dont le coup suivant est la réponse, ou un puzzle.
    Q_INVOKABLE void askQuiz(bool fromBoard, int seconds, int rating = 1500);
    Q_INVOKABLE void closeQuiz();
    Q_INVOKABLE void startNearbyGame(int minutes, int increment, bool hostWhite);
    // Des parties rapides du moteur contre lui-même depuis la position affichée.
    QVariantMap playouts() const { return playouts_; }
    Q_INVOKABLE void startPlayouts(int games = 60);
    Q_INVOKABLE void stopPlayouts();
    // Le blitz à quatre, deux échiquiers et Fairy-Stockfish aux sièges vides.
    Q_PROPERTY(QObject *bughouse READ bughouse CONSTANT)
    QObject *bughouse();
    Q_INVOKABLE QString startBughouse(const QVariantList &people, int level, int minutes);
    // Les adversaires (app/rivals.cpp) : {people, ladder, month}, chacun avec votre score.
    Q_PROPERTY(QVariantMap rivals READ rivals NOTIFY rivalsChanged)
    QVariantMap rivals() const;
    Q_INVOKABLE void playRival(const QString &key, bool humanWhite, int minutes, int increment);
    Q_INVOKABLE void imitatePlayer(const QString &name, bool humanWhite, int minutes, int increment);
    Q_INVOKABLE void resumeAgainstRival(); // la position affichée, contre Maia à la force de l'adversaire
    Q_INVOKABLE void startTeamGame(const QStringList &names, int elo, int minutes, int increment);
    Q_INVOKABLE void startVoiceGame(int elo, bool humanWhite, int minutes, int increment);
    // Après la partie, ce que chaque reprise a évité : [{move, loss}].
    Q_PROPERTY(QVariantList savedMoves READ savedMoves NOTIFY savedMovesChanged)
    const QVariantList &savedMoves() const { return savedMoves_; }
    // Une partie avec un ami, par invitation ; même visage que lichessPlay.
    Q_PROPERTY(QObject *friendGame READ friendGame CONSTANT)
    QObject *friendGame();
    Q_INVOKABLE void inviteFriend(int minutes, int increment, const QString &colour);
    Q_INVOKABLE void joinFriend(const QString &invitation);
    Q_INVOKABLE void setFriendName(const QString &name);
    Q_INVOKABLE void startVote(bool clubWhite, bool engine, int seconds);
    // Rejouer une partie simulée dans une nouvelle étude, ou les ranger toutes dans une base.
    Q_INVOKABLE void openPlayout(int index);
    Q_INVOKABLE void savePlayouts();
    // Les coups presque aussi bons qui laissent à l'adversaire le moins de bonnes réponses.
    QVariantMap practical() const { return practical_; }
    Q_INVOKABLE void findPractical();
    QVariantMap human() const { return human_; }
    Q_INVOKABLE void lookHuman();
    QVariantMap maiaGame() const;
    // Depuis la position affichée ; `copy` joue dans un nouvel onglet.
    Q_INVOKABLE void startMaia(const QString &kind, bool humanWhite, int elo, int moves, bool copy);
    Q_INVOKABLE void choosePiece(const QString &piece);
    QVariantMap peers() const { return peers_; }
    Q_INVOKABLE void lookMistakes();
    Q_INVOKABLE void askTuring(); // la réponse vient par turingReady
    // Le niveau regardé : celui choisi, sinon le sien.
    Q_INVOKABLE int humanLevel();
    static int levelFor(int rating);
    // L'analyse profonde de la position affichée : un arbre qui se construit seul, gardé
    // d'une séance à l'autre. {fen, running, studied, depth, eval, rows}
    QVariantMap deepAnalysis() const { return deep_; }
    Q_INVOKABLE void startDeepAnalysis(int lines, double seconds, int positions);
    Q_INVOKABLE void pauseDeepAnalysis();
    Q_INVOKABLE void clearDeepAnalysis();
    Q_INVOKABLE void insertDeepAnalysis();
    // Ne laisser au moteur que ces premiers coups (UCI), pour la position affichée ; vide : tous.
    QStringList searchMoves() const;
    Q_INVOKABLE void limitAnalysis(const QStringList &moves);
    Q_INVOKABLE QVariantList playableMoves() const; // {uci, san}, dans l'ordre alphabétique
    // La position après les `count` premiers coups d'une suite UCI : {fen, uci}.
    Q_INVOKABLE QVariantMap lineFen(const QString &fen, const QString &line, int count) const;
    // Ce que le moteur pense de chaque coup de l'arbre : {fen, moves : {uci : {eval, depth}}}.
    QVariantMap treeEvals() const { return treeEvals_; }
    Q_INVOKABLE void requestTreeEvals();
    // Deux joueurs face à face : leurs parties, leurs scores, leurs ouvertures communes.
    QVariantMap duel() const { return duel_; }
    Q_INVOKABLE void comparePlayers(const QString &first, const QString &second);
    // L'année d'un profil : parties, score, plus belle victoire, ouvertures, mois le plus joué.
    Q_INVOKABLE void requestYearReview(int profileIndex, int year); // répond par yearReviewReady
    // Deux tranches de ses parties côte à côte, chacune {from, to, place} (place : « board »,
    // « online » ou rien) ; répond par slicesReady avec {first, second}.
    Q_INVOKABLE void compareSlices(int profileIndex, const QVariantMap &first, const QVariantMap &second);
    // Le mois (« 2026-12 ») d'un profil dans un PDF : ses chiffres face au mois d'avant, ses
    // ouvertures, ses positions à rejouer et son dernier relevé FIDE.
    Q_INVOKABLE void exportMonthlyReport(int profileIndex, const QString &month, const QString &url);
    // La ligue fictive : {season, round, rounds, players, last, history}, vide sans ligue.
    Q_PROPERTY(QVariantMap league READ league NOTIFY leagueChanged)
    QVariantMap league() const;
    Q_INVOKABLE void startLeague(int elo);
    Q_INVOKABLE QVariantList leaguePairs() const;
    Q_INVOKABLE QVariantList leagueTable() const;
    Q_INVOKABLE void playLeagueRound(int minutes, int increment);
    Q_INVOKABLE void nextLeagueSeason();
    Q_INVOKABLE void leaveLeague();
    Q_SIGNAL void leagueChanged();
    Q_INVOKABLE QVariantMap intuitionQuiz() const;
    // La position d'un problème, le trait rendu à celui qui subit : que lui prépare-t-on ?
    Q_INVOKABLE QVariantMap threatQuiz() const;
    // Un coup de ses propres parties, à juger avant de voir la réponse.
    Q_INVOKABLE QVariantMap blunderQuiz();
    // Une copie de Trait64 pour une clé USB, avec ou sans les bases et réglages.
    Q_INVOKABLE bool canMakePortable() const;
    Q_INVOKABLE void makePortable(const QString &folderUrl, bool withData);
    // Une feuille de partie recopiée ou photographiée : {moves : [{written, san, text, uci, fen,
    // doubtful, guessed, others}], unread}. readSheet répond par sheetRead, avec Tesseract.
    Q_INVOKABLE QVariantMap decodeSheet(const QString &text) const;
    Q_INVOKABLE void openSheet(const QStringList &sans, const QVariantMap &tags);
    Q_INVOKABLE bool canReadSheets() const;
    Q_INVOKABLE void readSheet(const QString &url);
    Q_INVOKABLE void exportClubPdf(int index, int round, const QString &url); // appariements et classement à afficher
    Q_INVOKABLE QVariantList clubTeams(int index) const;              // classement par équipe
    Q_INVOKABLE QVariantList clubPlayerHistory(const QString &name) const; // la fiche d'un membre du club
    Q_INVOKABLE void importFile(const QString &url);
    // Un fichier ou un lien trait64:// donné au lancement ; vide, il ne se passe rien. Un lien
    // peut venir d'une page inconnue : il montre une position ou une partie, et n'écrit jamais.
    void openTarget(const QString &target);
    // Le nombre d'arguments à garder : un lien trait64:// vient d'une page web, et sous Windows
    // un guillemet glissé dedans ajouterait des options (Qt en a qui chargent des modules).
    static int trustedArguments(int count, char **values);
    static QString targetOf(const QStringList &arguments);
    // Les archives de Lumbra's GigaBase arrivées dans le dossier Téléchargements.
    Q_INVOKABLE QVariantList receivedArchives() const;
    // Un livre (EPUB, PDF, HTML ou texte) devient une étude : un chapitre par chapitre
    // du livre, ses suites de coups en arbre, ses phrases en commentaires.
    Q_INVOKABLE void importBook(const QString &url);
    // Un PGN importé sous une étiquette : elle devient la collection de ses parties et un
    // recueil de la bibliothèque. `study` : des études ou des cours, dont les noms
    // n'entrent pas dans l'onglet Joueurs.
    Q_INVOKABLE void importLabeled(const QString &url, const QString &label, bool study);
    // Un recueil compté comme études (true) ou comme parties jouées.
    // Étiquettes d'une base ou d'un recueil (kind « base ») ou d'un répertoire (« repertoire »),
    // séparées par des virgules dans `text`.
    Q_INVOKABLE void setTags(const QString &kind, qint64 id, const QString &text);
    // Toutes les étiquettes employées, pour les filtres et la saisie.
    Q_INVOKABLE QStringList allTags() const;
    Q_INVOKABLE void setStudyPurpose(qint64 source, bool study);
    // Retire un recueil : ses parties vont à la corbeille, le fichier reste sur le disque.
    Q_INVOKABLE void removeStudyCollection(qint64 source);
    // Supprime une base de la bibliothèque (un PGN importé, une base ChessBase ou SCID, un
    // compte en ligne, un téléchargement) : ses parties vont à la corbeille, sauf celles
    // qu'une autre base contient aussi.
    Q_INVOKABLE void removeBase(qint64 source);
    // Les joueurs d'une base, et ceux qu'on en a écartés (leurs parties retirées, et
    // ignorées aux imports suivants de la même base).
    // Les joueurs d'une base, les plus présents d'abord ; la réponse vient par basePlayersReady.
    Q_INVOKABLE void requestBasePlayers(qint64 source, const QString &filter);
    Q_INVOKABLE QStringList baseExclusions(qint64 source) const;
    Q_INVOKABLE void excludeBasePlayer(qint64 source, const QString &name);
    Q_INVOKABLE void includeBasePlayer(qint64 source, const QString &name);
    // site: "lichess" or "chesscom". Lichess re-imports only games newer than the last import.
    Q_INVOKABLE void importOnline(const QString &site, const QString &user, int max);
    void importOnlineInto(const QString &site, const QString &user, int max, bool preparation, int months = 0);
    // Préparer un joueur (opponent.cpp). `site` : « lichess », « chesscom » (pseudo, parties
    // téléchargées à la suite des précédentes dans « Préparation : <pseudo> »), « fide »
    // (identifiant ou nom : nom officiel lu chez Lichess, puis ses parties de la
    // bibliothèque, diffusions comprises) ou « library » (un nom de la bibliothèque).
    Q_PROPERTY(QVariantMap opponent READ opponent NOTIFY opponentChanged)
    // L'analyse à plusieurs : {on, code, image, others, error, linked, here}.
    Q_PROPERTY(QVariantMap together READ together NOTIFY togetherChanged)
    Q_PROPERTY(QVariantMap upcoming READ upcoming NOTIFY upcomingChanged)
    Q_PROPERTY(QVariantMap entrantList READ entrantList NOTIFY entrantsChanged)
    Q_PROPERTY(QVariantMap nearby READ nearby NOTIFY nearbyChanged)
    Q_PROPERTY(QVariantMap playouts READ playouts NOTIFY playoutsChanged)
    Q_PROPERTY(QVariantMap deepAnalysis READ deepAnalysis NOTIFY deepAnalysisChanged)
    Q_PROPERTY(QStringList searchMoves READ searchMoves NOTIFY engineChanged)
    Q_PROPERTY(QVariantMap treeEvals READ treeEvals NOTIFY treeEvalsChanged)
    Q_PROPERTY(QVariantMap repertoireExam READ repertoireExam NOTIFY repertoireExamChanged)
    Q_PROPERTY(QVariantMap repertoirePlan READ repertoirePlan NOTIFY repertoirePlanChanged)
    Q_PROPERTY(QVariantMap strongLine READ strongLine NOTIFY strongLineChanged)
    Q_PROPERTY(QVariantMap statsAnswer READ statsAnswer NOTIFY statsAnswerChanged)
    Q_PROPERTY(QVariantMap interesting READ interesting NOTIFY interestingChanged)
    Q_PROPERTY(QVariantMap tried READ tried NOTIFY triedChanged)
    Q_PROPERTY(QVariantMap witness READ witness NOTIFY witnessChanged)
    Q_PROPERTY(QVariantMap humanGaps READ humanGaps NOTIFY humanGapsChanged)
    Q_PROPERTY(QVariantMap sideTrees READ sideTrees NOTIFY sideTreesChanged)
    Q_PROPERTY(QVariantMap practical READ practical NOTIFY practicalChanged)
    Q_PROPERTY(QVariantMap duel READ duel NOTIFY duelChanged)
    QVariantMap opponent() const { return opponent_; }
    // Les inscrits d'un tournoi (export Chess-Results) : [{name, elo, fideId, federation, games}].
    QVariantMap together() const;
    // Sans invitation, partage l'étude ouverte et en crée une ; avec, rejoint celle de l'autre.
    Q_INVOKABLE void startTogether(const QString &invitation, const QString &name);
    Q_INVOKABLE void stopTogether();
    Q_INVOKABLE void exportMistakes(const QString &url);
    // Un tournoi à venir, au format des agendas (.ics).
    Q_INVOKABLE void saveTournament(const QVariantMap &tournament, const QString &url);
    // Les tournois retenus : ceux d'un clic dans la liste FIDE ou les siens, avec l'inscription
    // et les frais {entry, travel, lodging}. Le même `id` remplace.
    Q_PROPERTY(QVariantList myTournaments READ myTournaments NOTIFY myTournamentsChanged)
    Q_INVOKABLE void keepTournament(const QVariantMap &tournament);
    Q_INVOKABLE void dropTournament(const QString &id);
    // Sa fiche sur chess-results.com, relue toutes les cinq minutes : {url, round, pairing,
    // checked, reading, error}. Vide : rien n'est guetté. Rend ce qui cloche dans l'adresse.
    Q_PROPERTY(QVariantMap pairingWatch READ pairingWatch NOTIFY pairingWatchChanged)
    Q_INVOKABLE QString watchPairings(const QString &address);
    Q_INVOKABLE void stopWatchingPairings();
    void notePairing(const QVariantMap &pairing);
    // Le classement national mois par mois, collé depuis sa page ; un texte vide l'efface.
    Q_INVOKABLE QString pasteNationalHistory(int profileIndex, const QString &text);
    Q_INVOKABLE void exportTournamentSheet(int profileIndex, const QVariantMap &event, const QString &url);
    Q_INVOKABLE void setTogetherRelay(const QString &address);
    Q_INVOKABLE QVariantMap togetherSettings() const;
    // Une page à envoyer à qui n'a pas Trait64 : elle s'ouvre dans un navigateur, montre
    // l'échiquier partagé et propose des coups.
    Q_INVOKABLE void saveTogetherPage(const QString &url);
    // La voix pendant l'analyse à plusieurs (voice_call.h).
    Q_PROPERTY(QObject *voiceCall READ voiceCall CONSTANT)
    QObject *voiceCall();
    Q_INVOKABLE void callTogether();
    // Diffuser la partie affichée dans une ronde de retransmission Lichess (broadcast_push.h).
    Q_PROPERTY(QObject *broadcastPush READ broadcastPush CONSTANT)
    QObject *broadcastPush();
    Q_INVOKABLE void startBroadcastPush(const QString &address);
    // La photo d'un vrai échiquier (board_photo.h). Rend {fen, node, moves} : la position de la
    // partie que la photo montre, ou à défaut les cases occupées, à corriger.
    Q_INVOKABLE QVariantMap readBoardPhoto(const QString &url, const QVariantList &corners, int turns);
    // La ronde qui vient et ce que l'on sait de l'adversaire : notes, plan, dernières rencontres.
    Q_INVOKABLE QVariantMap roundSheet() const;
    // Les tournois déclarés à la FIDE : {running, federation, error, rows}.
    QVariantMap upcoming() const { return upcoming_; }
    QVariantList myTournaments() const;
    QVariantMap pairingWatch() const;
    Q_INVOKABLE QVariantList federations() const;
    Q_INVOKABLE QString homeFederation() const;
    Q_INVOKABLE void fetchTournaments(const QString &federation);
    QVariantMap entrantList() const { return entrants_; }
    Q_INVOKABLE void readEntrants(const QString &url);
    Q_INVOKABLE void reloadEntrants();
    // La roue des ouvertures d'un répertoire, et la suite de coups d'un de ses secteurs.
    Q_INVOKABLE QVariantList repertoireWheel(qint64 id) const;
    Q_INVOKABLE void openRepertoireLine(qint64 id, const QString &line);
    // Leçons livrées : {games, endgames}, le texte de l'une, puis la lire, chercher ses coups ou
    // jouer sa finale contre le moteur.
    Q_INVOKABLE QVariantMap lessonCatalogue() const;
    Q_INVOKABLE QVariantMap lessonText(const QString &id) const;
    Q_INVOKABLE void openLesson(const QString &id, bool questions);
    Q_INVOKABLE void playLesson(const QString &id);
    Q_INVOKABLE void prepareOpponent(const QString &site, const QString &query);
    // La fiche FIDE officielle d'un joueur de la bibliothèque, demandée à Lichess :
    // {status: searching | ready | error, query, players: [...], error}.
    Q_PROPERTY(QVariantMap fideCard READ fideCard NOTIFY fideCardChanged)
    QVariantMap fideCard() const { return fideCard_; }
    // L'article de Wikipédia d'un joueur : {name, status, title, text, url, error}.
    Q_PROPERTY(QVariantMap biography READ biography NOTIFY biographyChanged)
    QVariantMap biography() const { return biography_; }
    Q_INVOKABLE void fetchBiography(const QString &name);
    Q_SIGNAL void biographyChanged();
    // Les portraits (portraits.cpp) : l'image choisie, sinon celle du profil, sinon une photo
    // libre de Wikimedia Commons. {name, photo, own, credit, page, findable, searching}.
    Q_INVOKABLE QVariantMap portrait(const QString &name, int elo = 0, const QString &fideId = {}, int year = 0) const;
    Q_INVOKABLE void setPlayerPhoto(const QString &name, const QString &url); // adresse vide : la retirer
    Q_INVOKABLE void fetchPortrait(const QString &name, int elo = 0, const QString &fideId = {}, int year = 0);
    // Ceux de la partie ouverte : {white, black}.
    Q_PROPERTY(QVariantMap portraits READ portraits NOTIFY portraitsChanged)
    QVariantMap portraits() const { return portraits_; }
    Q_SIGNAL void portraitsChanged();
    Q_INVOKABLE void lookupFide(const QString &name);
    // La base de référence (reference.cpp) : les rondes terminées des diffusions Lichess,
    // ajoutées sans doublon à « Référence — diffusions Lichess », et les fichiers de la base
    // élite de Lichess ou de TWIC importés à la main. {running, status, last, added}.
    Q_PROPERTY(QVariantMap reference READ reference NOTIFY referenceChanged)
    QVariantMap reference() const;
    Q_INVOKABLE void updateReference();
    // Toutes les parties des tournois français retransmis sur Lichess, dans une seule base.
    Q_INVOKABLE void updateFfe();
    // Synchronisation entre appareils (sync.cpp) par un dossier que l'utilisateur
    // synchronise lui-même : répertoires, études, profils, comptes (sans jeton) et
    // réglages, dans un paquet chiffré par une phrase de passe. Aucun serveur Trait64.
    Q_PROPERTY(QVariantMap syncState READ syncState NOTIFY syncChanged)
    QVariantMap syncState() const;
    Q_INVOKABLE void configureSync(const QString &folderUrl, const QString &passphrase, bool atStartup,
                                   const QString &user = {}, const QString &password = {});
    Q_INVOKABLE void syncNow();
    Q_INVOKABLE void forgetSync();
    // D'appareil à appareil, sans dossier, par un code QR (direct_sync.h).
    Q_PROPERTY(QObject *directSync READ directSync CONSTANT)
    QObject *directSync();
    void runSync(const std::function<QVariantMap()> &work, const std::function<void(const QVariantMap &)> &after);
    QVariantMap localSyncSettings() const;
    QString dataPath() const { return dataPath_; }
    QString databasePath() const;
    static QString qrImage(const QString &text);
    Q_INVOKABLE void setReferenceAtStartup(bool on) {
        settings_.setValue("reference/atStartup", on);
        emit referenceChanged();
    }
    Q_INVOKABLE void importReferenceFile(const QString &url, const QString &kind);
    // Le dossier (opponent_plan.cpp). Le plan contre lui quand vous avez les Blancs ou non ;
    // `filter` : {months, place : « board » ou « online », speeds, eloMin, eloMax, level, recent}.
    Q_PROPERTY(QVariantMap opponentPlan READ opponentPlan NOTIFY opponentPlanChanged)
    QVariantMap opponentPlan() const { return opponentPlan_; }
    Q_INVOKABLE void planOpponent(bool white, const QVariantMap &filter);
    // Un autre compte du même joueur, à rattacher ou à retirer.
    Q_INVOKABLE void joinOpponentAccount(const QString &site, const QString &query);
    Q_INVOKABLE void dropOpponentAccount(int index);
    Q_INVOKABLE void setOpponentNotes(const QString &text);
    Q_INVOKABLE void keepPlan(bool white, const QStringList &path, const QString &line);
    // {waiting} avant la partie ; puis {id, date, points, kept, planned, held, mine, played}.
    Q_INVOKABLE QVariantMap planOutcome() const;
    Q_INVOKABLE void reviewOpponent(int games);
    Q_INVOKABLE void reviewEntrants();
    Q_INVOKABLE QVariantMap opponentTree(bool white, const QStringList &path) const;
    Q_INVOKABLE QVariantList opponentWeaknesses() const;
    Q_INVOKABLE QVariantMap opponentEvolution() const;
    // Où il sort du répertoire `repertoire` (il joue l'autre couleur).
    Q_INVOKABLE QVariantMap opponentDeviations(qint64 repertoire) const;
    // Une ligne de son arbre dans une nouvelle étude ; une partie ouverte sur un pli donné.
    Q_INVOKABLE void openLine(const QStringList &path);
    Q_INVOKABLE void loadGameAtPly(qint64 id, int ply);
    Q_INVOKABLE void exportOpponentPdf(const QString &url);
    // La fiche d'avant-match du joueur préparé, en une page : à l'écran (HTML) puis en PDF.
    Q_INVOKABLE QString matchSheet(bool white, qint64 repertoire, const QString &reminders) const;
    Q_INVOKABLE void exportMatchSheet(const QString &url, bool white, qint64 repertoire, const QString &reminders);
    // Les nouveautés des forts joueurs dans les dernières parties arrivées :
    // {running, error, rows : voir Database::recentNovelties}.
    Q_PROPERTY(QVariantMap novelties READ novelties NOTIFY noveltiesChanged)
    QVariantMap novelties() const { return novelties_; }
    Q_INVOKABLE void requestNovelties(int minElo, int scanned);
    // Celles qui sont tombées dans vos lignes au fil des imports ; 0 les retire toutes.
    Q_PROPERTY(QVariantList preparationNews READ preparationNews NOTIFY noveltiesChanged)
    QVariantList preparationNews() const;
    Q_INVOKABLE void dismissPreparationNews(qint64 game = 0);
    // Une à deux pages à relire avant la ronde.
    Q_INVOKABLE void exportRepertoireSheet(qint64 id, const QString &url);
    Q_INVOKABLE void exportPocketRepertoire(qint64 id, const QString &url); // une petite page par ouverture
    // Une position prise au hasard dans ses répertoires, hors de toute révision : répond par
    // surpriseReady({id, name, fen, white, line, answers : [{uci, san}]}), vide sans répertoire.
    Q_INVOKABLE void requestSurprise();
    // Les lignes que l'on ne rencontre jamais (planRepertoire « unmet ») partent dans un second
    // répertoire, d'où « Comparer » les ramène.
    Q_INVOKABLE void setRepertoireAside(qint64 id, const QString &fen, const QString &uci);
    // Le bilan des parties affichées dans la bibliothèque (voir Database::batchReport).
    Q_PROPERTY(QVariantMap batch READ batch NOTIFY batchChanged)
    QVariantMap batch() const { return batch_; }
    Q_INVOKABLE void requestBatch();
    Q_INVOKABLE void exportBatch(const QString &url, const QString &name);
    // Ses autres parties au même début que celle-ci : répond par twinsReady.
    Q_INVOKABLE void requestTwins(qint64 id);
    // {name, city, from, to, schedule, rounds, opponents : [noms], repertoires : [numéros]}.
    Q_INVOKABLE void exportTravelFile(const QString &url, const QVariantMap &wanted);
    // {title, goal, minutes, solutions, items : [{fen, solution, text}]}.
    Q_INVOKABLE void exportLesson(const QString &url, const QVariantMap &lesson);
    Q_INVOKABLE void exportDiplomas(int index, const QVariantMap &wanted, const QString &url);
    Q_INVOKABLE void exportResultSlips(int index, int round, const QString &url);
    // Une finale contre les tables : {fen, verdict (1, 0, −1 pour le joueur, 2 inconnu), slip, was, mate, zeroing, local, missing}.
    Q_PROPERTY(QVariantMap tablePlay READ tablePlay NOTIFY tablePlayChanged)
    QVariantMap tablePlay() const { return tablePlay_; }
    // La copie sur clé USB : {folder, present, running, last, error}, vide si aucune n'est choisie.
    Q_PROPERTY(QVariantMap usbBackup READ usbBackup NOTIFY usbBackupChanged)
    QVariantMap usbBackup() const;
    Q_INVOKABLE void chooseUsbFolder(const QString &url); // vide : ne plus copier
    Q_INVOKABLE void copyToUsb();
    Q_PROPERTY(bool gamepadConnected READ gamepadConnected NOTIFY gamepadChanged)
    bool gamepadConnected() const { return gamepad_.connected(); }
    // Un cours dont chaque étape est un thème de ses propres fautes : [{tag, title}].
    Q_INVOKABLE void courseFromMistakes(const QString &name, const QVariantList &themes);
    // Plusieurs fichiers d'études d'un coup ; rend combien sont arrivés.
    Q_INVOKABLE int moveStudyEntries(const QStringList &entries, const QString &folder);
    // {active, id, seconds, remaining, score, errors}.
    Q_PROPERTY(QVariantMap repertoireSprint READ repertoireSprint NOTIFY sprintChanged)
    QVariantMap repertoireSprint() const { return sprint_; }
    Q_INVOKABLE void startRepertoireSprint(qint64 id, int seconds);
    // L'étude Lichess de la partie ouverte, et sa remise à jour sans rien perdre du vôtre.
    Q_INVOKABLE QString openLichessStudy() const;
    Q_INVOKABLE void updateLichessStudy();
    void finishOpponent(const QString &name, const QStringList &names, qint64 source);
    Q_INVOKABLE void cancelOnline();
    // Saved accounts ("lichess" / "chesscom"); adding one syncs it at once.
    QVariantList onlineAccounts() const;
    // `months` borne la première synchronisation : 1, 3, 6 ou 12 mois, 0 pour toutes les parties.
    Q_INVOKABLE void addOnlineAccount(const QString &site, const QString &user, int months = 0);
    Q_INVOKABLE void setAccountPeriod(int index, int months);
    Q_INVOKABLE void removeOnlineAccount(int index);
    Q_INVOKABLE void syncOnlineAccount(int index);
    // Jeton personnel Lichess pour l'explorateur d'ouvertures (vide : le retirer). Il ne
    // repart jamais vers l'interface : on dit seulement s'il y en a un.
    Q_INVOKABLE void setLichessToken(const QString &token);
    // Crée une étude Lichess (une ou plusieurs si plus de 63 chapitres) avec l'étude ouverte.
    Q_INVOKABLE void sendToLichessStudy(const QString &visibility);
    static QStringList lichessStudyBatches(const QStringList &pgns, int perStudy = 63);
    Q_INVOKABLE bool hasLichessToken() const;
    // Lie un jeton collé à un compte Lichess déjà enregistré (vide : le délier).
    Q_INVOKABLE void setAccountToken(int index, const QString &token);
    // Se connecter à Lichess dans le navigateur, comme En Croissant : le compte connecté
    // est ajouté s'il n'existe pas, et reçoit son jeton s'il existe.
    Q_INVOKABLE void connectLichess(bool toPlay = false);
    Q_INVOKABLE void cancelLichessLogin();
    t64::LichessPlay *lichessPlay() { return &lichessPlay_; }
    // Prépare le jeu sur Lichess avec le compte autorisé ; faux s'il n'y en a pas encore.
    Q_INVOKABLE bool openLichessPlay();
    Q_INVOKABLE void analyseOnlineGame(bool withFriend = false);
    Q_INVOKABLE bool lichessLoginRunning() const { return lichessLogin_ && lichessLogin_->running(); }
    // Fait entendre un jeu de sons (coup, prise, échec), pour le choisir à l'oreille.
    Q_INVOKABLE void previewSound(const QString &theme);
    Q_INVOKABLE void syncAllAccounts();
    void syncIfStale(); // si la dernière synchronisation date d'hier
    bool onlineFetching() const { return online_->busy(); }
    Q_INVOKABLE void exportFile(const QString &url, bool all = false);
    Q_INVOKABLE void backup(const QString &url);
    Q_INVOKABLE void openBackup(const QString &url);
    // Les sauvegardes que Trait64 a faites lui-même, de la plus récente à la plus ancienne :
    // automatiques, avant une mise à jour, avant une restauration, avant une migration.
    Q_INVOKABLE QVariantList backups() const;
    // Remplace la bibliothèque par une sauvegarde de la liste. La bibliothèque actuelle est
    // d'abord sauvegardée à son tour : une restauration se défait comme elle se fait.
    Q_INVOKABLE void restoreBackup(const QString &file);
    Q_INVOKABLE void deleteBackup(const QString &file);
    Q_INVOKABLE void clickSquare(const QString &square);
    Q_INVOKABLE void tryMove(const QString &from, const QString &to);
    Q_INVOKABLE void move(const QString &uci);
    // Saisie au clavier : les coups qui répondent à ce qui est tapé, en notation affichée,
    // et le coup joué quand un seul y répond.
    Q_INVOKABLE QVariantList typedMoves(const QString &text) const;
    // La saisie à une main (rounds.cpp) : les coups légaux {uci, san, key}, où key est la pièce
    // en anglais ou la colonne du pion ; les derniers coups joués ; le dernier coup, retiré.
    Q_INVOKABLE QVariantList legalMoves() const;
    Q_INVOKABLE QString pieceLetter(const QString &key) const;
    Q_INVOKABLE QString playedLine(int halfMoves) const;
    Q_INVOKABLE void dropLast();
    // « Demain, 14:00 » et « Ronde 5 · Dupont · avec les Blancs » ; vide sans ronde à venir.
    Q_INVOKABLE QStringList nextRoundText() const;
    QString glanceSnapshot() const; // ce que lisent les petits widgets du téléphone
    Q_INVOKABLE bool playTyped(const QString &text);
    // Tableau croisé du tournoi de cette partie ; vide, avec un message, s'il ne se fait pas.
    Q_INVOKABLE QVariantMap tournamentTable(qint64 gameId);
    // Correction des noms : les groupes d'écritures arrivent par nameVariantsChanged.
    Q_PROPERTY(QVariantMap nameVariants READ nameVariants NOTIFY nameVariantsChanged)
    QVariantMap nameVariants() const { return nameVariants_; }
    Q_INVOKABLE void findNameVariants(const QString &field);
    // Recherche de tournois : {text, running, rows}.
    Q_PROPERTY(QVariantMap tournamentList READ tournamentList NOTIFY tournamentListChanged)
    QVariantMap tournamentList() const { return tournamentList_; }
    Q_INVOKABLE void findTournaments(const QString &text);
    // La sélection de la bibliothèque en chiffres : parties par année, résultats, Elo.
    Q_PROPERTY(QVariantMap librarySummary READ librarySummary NOTIFY librarySummaryChanged)
    QVariantMap librarySummary() const { return librarySummary_; }
    Q_INVOKABLE void summarizeLibrary();
    QVariantList savedSearches() const { return settings_.value("savedSearches").toList(); }
    // Un nom déjà pris remplace la recherche du même nom.
    Q_INVOKABLE void saveSearch(const QString &name, const QVariantMap &search);
    Q_INVOKABLE void removeSearch(int index);
    // Les recherches gardées, avec leur nombre de parties d'aujourd'hui ; répond par searchCounts.
    Q_INVOKABLE void countSavedSearches();
    Q_INVOKABLE void countChain(const QVariantList &steps);
    // « mes défaites avec les Noirs en 2026 » → {filters, result, query, favorite, parts}.
    Q_INVOKABLE QVariantMap understandSearch(const QString &text) const;
    // Le nettoyage guidé et le portrait d'une base ; répondent par odditiesReady, baseReportReady.
    Q_INVOKABLE void requestOddities();
    Q_INVOKABLE void fixSwappedDates();
    Q_INVOKABLE void requestBaseReport(qint64 source);
    Q_PROPERTY(int undoableImport READ undoableImport NOTIFY importUndoable)
    int undoableImport() const { return lastImport_.added; }
    Q_INVOKABLE void undoImport();
    Q_PROPERTY(QString watchedFolder READ watchedFolder NOTIFY preferencesChanged)
    QString watchedFolder() const;
    Q_INVOKABLE void setWatchedFolder(const QString &url); // vide : plus aucun
    Q_INVOKABLE void readWatchedFolder();
    Q_INVOKABLE int treePlies() const;
    Q_INVOKABLE void setTreePlies(int plies);
    // Lit le texte de la zone au lieu d'un échiquier ; répond par screenText.
    Q_INVOKABLE void readCaptureText(double x, double y, double width, double height);
    // Retransmissions en direct (Lichess) : list, round, following, error, loading.
    Q_PROPERTY(QVariantMap live READ live NOTIFY liveChanged)
    QVariantMap live() const { return live_; }
    Q_INVOKABLE void liveList();
    Q_INVOKABLE void liveOpenRound(const QVariantMap &entry);
    // Ouvre la partie dans un onglet et la tient à jour tant qu'on la suit.
    Q_INVOKABLE void liveFollow(int gameIndex);
    // Le panneau se ferme : on cesse d'interroger Lichess, sauf pour la partie suivie.
    Q_INVOKABLE void liveClose();
    Q_INVOKABLE void liveStopFollowing();
    // Affiche une ronde reçue de Lichess et lance l'évaluation de ses échiquiers.
    void liveShowRound(const QVariantMap &round);
    Q_INVOKABLE void unifyNames(const QString &field, const QStringList &spellings, const QString &kept);
    Q_INVOKABLE void navigate(int node);
    Q_INVOKABLE QString fenAt(int node) const; // vide pour un nœud inconnu
    Q_INVOKABLE void step(int direction);
    Q_INVOKABLE void stepVariation(int delta);
    Q_INVOKABLE void flip();
    Q_INVOKABLE void setComment(const QString &comment);
    Q_INVOKABLE void setNag(int nag);
    Q_INVOKABLE void setTags(const QVariantMap &tags);
    Q_INVOKABLE void promote();
    Q_INVOKABLE void deleteVariation();
    Q_INVOKABLE void search(const QString &query, const QString &result, bool favorite, bool position,
                            bool trash);
    Q_INVOKABLE void favorite(qint64 id, bool value);
    Q_INVOKABLE void setMedals(qint64 id, int medals);
    Q_INVOKABLE void trash(qint64 id, bool value);
    Q_INVOKABLE void setCollection(qint64 id, const QString &collection);
    // Range toute la bibliothèque en collections par famille d'ouverture, sans rien
    // télécharger : la table ECO est embarquée.
    // Donne son code ECO à chaque partie qui n'en porte pas : la plupart des PGN n'en
    // portent aucun, et la recherche par ouverture restait alors vide en silence.
    // `speeds` : cadences gardées (bullet, blitz, rapid, classical, correspondence), ou toutes.
    Q_INVOKABLE void buildOpeningReport(const QStringList &speeds = {});
    QVariantMap openingReport() const { return report_; }
    // Le même dossier, demandé à Lichess : « lichess » pour les parties classées du site,
    // « masters » pour celles jouées sur l'échiquier. Rien n'est téléchargé.
    Q_INVOKABLE void buildOnlineReport(const QString &source, const QVariantMap &filters = {});
    Q_INVOKABLE void cancelOnlineReport();
    QVariantMap onlineReport() const { return onlineReport_; }
    QVariantMap syzygyDownload() const { return syzygyState_; }
    // « 3-4-5 » ou « 6 » : taille du paquet, place libre là où il irait, déjà présent.
    Q_INVOKABLE QVariantMap syzygyPack(const QString &pack) const;
    Q_INVOKABLE void downloadSyzygy(const QString &pack);
    Q_INVOKABLE void cancelSyzygyDownload();
    // Rapatrie une partie de Lichess dans la bibliothèque, par son identifiant.
    // Les moteurs d'échecs installés sur la machine, Stockfish en tête.
    Q_INVOKABLE QStringList detectEngines(bool everywhere = true) const;
    // Règle le premier trouvé comme moteur et rend son chemin, vide s'il n'y en a aucun.
    Q_INVOKABLE QString useDetectedEngine();
    // Profils et moteurs trouvés sur la machine : [{key, name, path, saved, remote, current}].
    Q_INVOKABLE QVariantList engineChoices() const;
    // Nomme un moteur ; un programme simplement trouvé devient un profil. Vide si c'est fait,
    // sinon la raison du refus.
    Q_INVOKABLE void addEngineFile(const QString &url);
    Q_INVOKABLE QString renameEngine(const QString &key, const QString &name);
    Q_INVOKABLE void forgetEngine(const QString &key);
    // Mesure la vitesse d'un moteur avec plus ou moins de fils : {running, key, error, best,
    // rows : [{threads, nps}]}. Le meilleur est le plus petit nombre qui n'y perd presque rien.
    Q_PROPERTY(QVariantMap engineSpeed READ engineSpeed NOTIFY engineSpeedChanged)
    QVariantMap engineSpeed() const { return speed_; }
    Q_INVOKABLE void measureEngine(const QString &key);
    Q_INVOKABLE void stopMeasure();
    // Refait le bilan affiché avec un autre moteur, puis rend le premier : ne restent que les
    // coups qu'ils jugent autrement, {engine, running, rows : [{node, move, first, second…}]}.
    Q_PROPERTY(QVariantMap secondOpinion READ secondOpinion NOTIFY reviewChanged)
    QVariantMap secondOpinion() const { return opinion_; }
    Q_INVOKABLE void askSecondOpinion(const QString &key);
    // Le temps passé sur chaque coup, d'après la pendule du PGN : {rows : [{node, white, move,
    // seconds}], white, black : {usual, faults, hasty}}. Vide sans pendule.
    Q_INVOKABLE QVariantMap moveClock() const;
    // Passe l'analyse affichée à ce moteur, en gardant l'effort et le nombre de lignes.
    Q_INVOKABLE void useEngine(const QString &key);
    Q_INVOKABLE void importOnlineGame(const QString &id);
    // L'identifiant d'une partie dans un lien Lichess, vide si le texte n'en est pas un.
    static QString lichessGameId(const QString &text);
    // { étude, chapitre } d'un lien d'étude Lichess ; chapitre vide pour l'étude entière.
    static QStringList lichessStudy(const QString &text);
    Q_INVOKABLE void importOnlineStudy(const QString &study, const QString &chapter);
    Q_INVOKABLE void classifyLibraryOpenings();
    // Le même classement, sans message : il suit chaque import, et un import réussi ne
    // doit pas échouer parce que le classement a manqué.
    void classifyQuietly(bool announce);
    QVariantMap openingPositions() const;
    Q_INVOKABLE void groupLibraryByOpening();
    Q_INVOKABLE void copyText(const QString &what);
    Q_INVOKABLE void setPreference(const QString &key, const QVariant &value);
    Q_INVOKABLE void retranslateUi(QObject *window);
    // Ce que contient le dossier des tables Syzygy, dit en une phrase pour les réglages.
    Q_INVOKABLE QString syzygyStatus(const QString &folder) const;
    Q_INVOKABLE QString moveLabel(const QString &san) const { return moveText(san.toStdString()); }
    Q_INVOKABLE QString uiText(const QString &text) const { return translator_->display(text); }
    // « 5 partie(s) » → « 5 parties » (app/counted.h).
    Q_INVOKABLE static QString counted(const QString &text) { return t64::counted(text); }
    // Le guide de l'utilisateur, en Markdown, dans la langue de l'interface.
    Q_INVOKABLE QString userGuide() const;
    // Vrai une seule fois, au tout premier lancement : l'interface propose alors le guide.
    Q_INVOKABLE bool firstLaunch();
    // Raccourcis clavier : le nom portable d'une touche pressée (« Ctrl+Shift+F »), vide pour
    // une touche de modification seule ; puis l'attribution, refusée si la combinaison sert
    // déjà ailleurs. Une combinaison vide rend celle d'origine.
    Q_INVOKABLE QString keyName(int key, int modifiers) const;
    Q_INVOKABLE QString setShortcut(const QString &action, const QString &sequence);
    Q_INVOKABLE void resetShortcuts();
    static const QList<QPair<QString, QString>> &defaultShortcuts();
    Q_INVOKABLE void startEngine();
    // « light », « balanced » ou « full » : ce que le moteur prend à la machine.
    Q_INVOKABLE void setEffort(const QString &name);
    Q_INVOKABLE void setWindowAway(bool away);
    Q_INVOKABLE void toggleAnalysis();
    // Le nombre de variantes du moteur (1 à 100), appliqué tout de suite : l'analyse en
    // cours repart avec ce nombre.
    Q_INVOKABLE void setEngineLines(int count);
    Q_INVOKABLE void toggleThreat();
    Q_INVOKABLE void addEngineLine(int index);
    Q_INVOKABLE void playComputer(bool humanWhite, bool spar = false);
    Q_INVOKABLE void stopPlaying();
    // Une finale d'entraînement : la position, le camp du joueur, le but (« win » ou
    // « draw ») et, pour un mat, le nombre de coups permis (0 = sans limite).
    // `elo` bride le moteur (0 : sans retenue). Deux buts de plus : « hold » (nulle ou mieux), et
    // pour les mini-jeux « promote » (promouvoir le premier) ou « stop » (l'empêcher).
    // Une finale au hasard avec ce matériel (« KRPvKR », le camp fort d'abord), jugée par les
    // tables : « win », on a le camp fort ; « draw », l'autre. Répond par drillReady.
    Q_INVOKABLE void requestRandomEndgame(const QString &material, const QString &goal, int elo);
    Q_INVOKABLE void startEndgame(const QString &key, const QString &fen, bool white, const QString &goal,
                                  int maxMoves, int elo = 0);
    Q_INVOKABLE QVariantMap endgameResults() const;
    // Un exercice préparé par le moteur ; la réponse vient par drillReady, vide si rien ne
    // convient. `kind` : « judge » (qui est mieux ?), « calm » (tactique ou coup calme ?),
    // « only » (un seul coup tient, `answer`), « convert » et « hold », où `theme` nomme l'avantage (pawn, exchange, piece, bishops) et
    // la partie contre le moteur commence aussitôt, à la force `elo` (0 : sans retenue).
    Q_INVOKABLE void requestDrill(const QString &kind, const QString &theme = {}, int elo = 0);
    // L'entraînement par structure de pions (formations.h) : les parties qui l'ont eue, par
    // formationReady, puis une position à deviner ou à jouer, du côté qui la porte ou non.
    // La position courante passée aux rayons : cases faibles, colonnes, centre, pression sur les
    // rois. {squares: case → {kind, side, white, black}, files: colonne → "open"/"white"/"black",
    // white, black: {weak, pressure, shield}}.
    Q_INVOKABLE QVariantMap radiography() const;
    // L'analyse avant moteur : la ligne principale, pour y poser ses impressions, puis la
    // comparaison entre les symboles notés avant le bilan et ce que le bilan a trouvé.
    Q_INVOKABLE QVariantList ownLine() const;
    Q_INVOKABLE QVariantList ownAnalysis(bool white) const;
    Q_INVOKABLE void requestFormation(int index, int profileIndex);
    Q_INVOKABLE void trainFormation(bool owner, bool guess);
    // Pour chaque structure, les répertoires qui y mènent (leurs noms) : on lit la pointe de
    // leurs lignes.
    Q_INVOKABLE QVariantList repertoireFormations() const;
    Q_INVOKABLE QString describePosition(bool speak = true);
    Q_INVOKABLE void takeBack();
    Q_INVOKABLE void createCard(const QString &title);
    Q_INVOKABLE void startCard(qint64 id);
    // Deviner le coup : la partie ouverte est rejouée depuis le début, et l'on cherche
    // chaque coup du camp choisi. Un essai par coup ; le coup de la partie est ensuite joué.
    Q_INVOKABLE void startGuessing(bool white);
    // La leçon d'une étude, comme les leçons interactives de Lichess mais hors ligne : chaque
    // chapitre se devine du côté de son en-tête Orientation (à défaut, du camp au trait),
    // et « Chapitre suivant » enchaîne. Les chapitres sans coup à trouver sont sautés.
    Q_INVOKABLE void startStudyLesson(qint64 source);
    Q_INVOKABLE void nextLessonChapter();
    // Questions d'entraînement, comme dans ChessBase : un coup de la ligne principale marqué
    // « [%tqu …] » est à trouver, en trois essais (3, 2 puis 1 point) ; les autres coups
    // se jouent d'eux-mêmes.
    Q_INVOKABLE void toggleQuestion();
    // L'éditeur de question du coup courant, pour l'entraîneur : énoncé, deux indices, points,
    // ce qu'on dit à l'élève qui trouve, et les autres coups de la position (les variantes
    // sœurs) acceptés ou expliqués. `setQuestion` écrit tout cela ; « marked » faux retire
    // la question.
    Q_INVOKABLE QVariantMap questionEditor() const;
    Q_INVOKABLE void setQuestion(const QVariantMap &question);
    // Pendant les questions : l'indice suivant de l'entraîneur, puis la case de la pièce à
    // jouer. Chacun coûte un point.
    Q_INVOKABLE void questionHint();
    // Un diagramme dans la notation après le coup courant (NAG 220).
    Q_INVOKABLE void toggleDiagram();
    // Un titre de rubrique avant le coup courant ([%title …] dans son commentaire) ; un
    // texte vide le retire.
    Q_INVOKABLE void setMoveTitle(const QString &title);
    // La position courante sur Lichess : son adresse et son QR code, en image SVG.
    Q_INVOKABLE QVariantMap positionQr() const;
    // L'exercice de Stoyko : les variantes écrites depuis la position courante, la fin de
    // chacune évaluée par le moteur, et ce que le moteur joue lui-même au départ.
    Q_PROPERTY(QVariantMap stoyko READ stoyko NOTIFY stoykoChanged)
    QVariantMap stoyko() const { return stoyko_; }
    Q_INVOKABLE void startStoyko();
    // L'explorateur de plans pour la structure de pions de l'échiquier, calculé à part.
    Q_PROPERTY(QVariantMap plans READ plans NOTIFY plansChanged)
    QVariantMap plans() const { return plans_; }
    // Les positions semblables à celle de l'échiquier, cherchées à part.
    Q_PROPERTY(QVariantMap similar READ similar NOTIFY similarChanged)
    QVariantMap similar() const { return similar_; }
    Q_INVOKABLE void findSimilar();
    // Les trajets habituels des pièces depuis la position : {fen, games, routes} ou {fen, running}.
    Q_PROPERTY(QVariantMap routes READ routes NOTIFY routesChanged)
    QVariantMap routes() const { return routes_; }
    Q_INVOKABLE void findRoutes();
    // Ouvre la partie et se place sur la position trouvée.
    Q_INVOKABLE void openSimilar(qint64 id, int node);
    Q_INVOKABLE void explorePlans();
    // Parties de la bibliothèque pas encore classées par clés stratégiques (à réindexer).
    Q_INVOKABLE int gamesWithoutThemes() const;
    Q_INVOKABLE void stopStoyko();
    Q_INVOKABLE void startQuestions();
    Q_INVOKABLE void revealCard();
    // Après une erreur : effacer ses repères pour réessayer, ou jouer le bon coup et
    // poursuivre l'exercice (il reste compté comme manqué).
    Q_INVOKABLE void retryTraining();
    Q_INVOKABLE void continueTraining();
    Q_INVOKABLE void finishTraining();
    Q_INVOKABLE void deleteCard(qint64 id);
    Q_INVOKABLE void loadExamples();
    Q_INVOKABLE void verifyDatabase();
    // Un journal à joindre à un signalement de bug : version, système, base, moteur,
    // réglages et derniers messages. Sans jeton ni mot de passe.
    Q_INVOKABLE QString diagnosticReport() const;
    // Le rapport d'un problème : le récit, la configuration, et le journal de l'arrêt s'il y en a eu
    // un. Ni nom, ni compte, ni chemin personnel ; rien ne part sans un geste.
    Q_INVOKABLE QString problemReport(const QString &story) const;
    Q_INVOKABLE void exportDiagnostic(const QString &url, const QString &report);
    Q_INVOKABLE static QUrl problemUrl(const QString &report);
    Q_INVOKABLE void openDataFolder();
    // --- discover.cpp : quiz, partie du jour, activité, aide pendant la partie, téléphone ---
    Q_INVOKABLE QVariantMap openingQuiz() const;
    Q_INVOKABLE QVariantMap eloQuiz() const;
    Q_INVOKABLE QVariantMap gameOfTheDay() const;
    Q_INVOKABLE QVariantList matePatterns() const;
    Q_INVOKABLE QVariantMap tryMate(const QString &fen, const QString &uci) const;
    Q_INVOKABLE QVariantMap activity(int weeks) const;
    Q_INVOKABLE QVariantList milestones() const;
    Q_INVOKABLE void rematch(); // la même partie, couleurs inversées
    // Reprendre contre le moteur la position d'avant ce nœud de la partie.
    Q_INVOKABLE void replayFrom(int node, bool humanWhite);
    Q_INVOKABLE QString sanOf(const QString &fen, const QString &uci) const;
    Q_INVOKABLE void askHint(); // la réponse vient par hintReady
    Q_INVOKABLE QVariantList ambiances() const;
    Q_INVOKABLE void applyAmbiance(const QString &name);
    Q_INVOKABLE void followTheme();
    Q_INVOKABLE void shareText(const QString &text);
    Q_INVOKABLE QString studyPgn() const;
    Q_INVOKABLE void keepAwake(bool on);
    Q_INVOKABLE void systemBars(const QColor &color, bool light);
    // Ce qu'une autre application, ou un raccourci de l'icône, vient d'envoyer.
    Q_INVOKABLE QVariantMap takeIncoming();
    void onApplicationState(Qt::ApplicationState state);
  signals:
    void screenCaptured();
    void screenRead(const QString &fen);
    void hintReady(const QVariantMap &hint);
    void coachWarning(const QVariantMap &warning);
    void gameEnded(const QVariantMap &game); // {engine, humanWhite, result}
    void changed();
    void libraryChanged();
    void layoutsChanged();
    void positionGamesChanged();
    void opponentChanged();
    void opponentPlanChanged();
    void entrantsChanged();
    void upcomingChanged();
    void myTournamentsChanged();
    void pairingWatchChanged();
    void roundPaired(const QString &text); // un nouvel adversaire : la fenêtre se signale
    void togetherChanged();
    void nearbyChanged();
    void rivalsChanged();
    void savedMovesChanged();
    void moveGraded(const QVariantMap &grade); // {move, grade : 0 mauvais, 1 moyen, 2 bon}
    void playoutsChanged();
    void practicalChanged();
    void deepAnalysisChanged();
    void treeEvalsChanged();
    void humanChanged();
    void peersChanged();
    void rehearsalEnded();
    void turingReady(const QVariantMap &found);
    void repertoireExamChanged();
    void repertoirePlanChanged();
    void strongLineChanged();
    void booksChanged();
    void statsAnswerChanged();
    void interestingChanged();
    void batchChanged();
    void twinsReady(const QVariantMap &found);
    void surpriseReady(const QVariantMap &position);
    void tablePlayChanged();
    void usbBackupChanged();
    void gamepadChanged();
    void gamepadPressed(const QString &button);
    void triedChanged();
    void witnessChanged();
    void humanGapsChanged();
    void sideTreesChanged();
    void duelChanged();
    void lessonsChanged();
    void referenceChanged();
    void syncChanged();
    void sourcesChanged();
    void basesMerged(qint64 id);
    void basePlayersReady(const QVariantList &players);
    void studyImagesChanged();
    void studyNavChanged();
    void notationChanged();
    void importsChanged();
    void repertoiresChanged();
    void courseChanged();
    // `saved` : l'inverse, les parties perdues un moment et sauvées.
    void wastedWinsReady(int profileIndex, const QVariantList &games, const QVariantList &saved);
    void statsReady(int profileIndex, const QVariantMap &stats);
    void styleReady(int profileIndex, const QVariantMap &style);
    void terrainsReady(int profileIndex, const QVariantMap &report);
    void endingsReady(int profileIndex, const QVariantMap &report);
    void skillsReady(int profileIndex, const QVariantMap &report);
    void tournamentsReady(int profileIndex, const QVariantList &events);
    void performancesReady(int profileIndex, const QVariantMap &report);
    void goalsReady(const QVariantList &report);
    void yearReviewReady(int profileIndex, int year, const QVariantMap &review);
    void slicesReady(int profileIndex, const QVariantMap &slices);
    void repertoireTaskChanged();
    void repertoireScanChanged();
    void followedChanged();
    void bookmarksChanged();
    void clocksChanged();
    void electronicBoardChanged();
    void correspondenceChanged();
    void extensionsChanged();
    void extensionAnswered(const QString &id, const QString &text, const QVariantMap &chart);
    void archiveUnlocked(const QString &url);
    void showAnalysisQueue();
    void preparationChanged();
    void reportChanged();
    void squaresChanged();
    void openingsChanged();
    void bookMovesChanged();
    void puzzlesChanged();
    void variantGameChanged();
    void fideCardChanged();
    void clubTournamentsChanged();
    void tabsChanged();
    void onlineReportChanged();
    void syzygyDownloadChanged();
    void nameVariantsChanged();
    void liveChanged();
    void savedSearchesChanged();
    void searchCounts(const QVariantList &counts);
    void chainCounted(const QVariantList &counts);
    void odditiesReady(const QVariantMap &found);
    void baseReportReady(const QVariantMap &report);
    void importUndoable(int games);
    void screenText(const QString &text);
    void tournamentListChanged();
    void librarySummaryChanged();
    void stoykoChanged();
    void drillReady(const QVariantMap &drill);
    void overlayChanged();
    void noveltiesChanged();
    void sprintChanged();
    void scoutChanged();
    void spokenAnswer(const QString &uci, const QString &heard); // uci vide : rien de compris
    void studentsChanged();
    void seriesEnded();
    void challengeOpened();
    void exerciseRecorded();
    void homeworkOpened(int index);
    void homeworkReturned(qint64 student);
    void journalChanged();
    void clubSquadsChanged();
    void arenasChanged();
    void sheetRead(const QString &text);
    void formationReady(const QVariantMap &report);
    void plansChanged();
    void similarChanged();
    void routesChanged();
    void searchChanged();
    void libraryOpened();
    void engineChanged();
    void preferencesChanged();
    void accountsChanged();
    void profilesChanged();
    void fideSyncChanged();
    void fideRecordChanged();
    void opponentRecordChanged();
    void nationalFound(const QVariantList &players, const QString &error);
    void busyChanged();
    void message(const QString &text, bool error = false);
    void promotionNeeded(const QString &prefix);
    void voiceDownloadNeeded();
    void showAnalysis();
    void engineSpeedChanged();
    void reviewChanged();

  private:
    void linkClubResult(); // reporte le résultat d'une partie de tournoi enregistrée
    int frenchNotation() const; // t64::Notation used to display SAN
    QString moveText(const std::string &san) const; // un coup affiché selon la notation choisie
    struct PreparationResult {
        QVariantList rows;
        QString error, fen;
        quint64 generation = 0;
    };
    QFutureWatcher<PreparationResult> preparationWorker_;
    std::shared_ptr<std::atomic_bool> cancelPreparation_;
    quint64 preparationGeneration_ = 0;
    bool preparationActive_ = false, preparationPending_ = false;
    QVariantMap preparation_, preparationFilters_;
    QString preparationFen_;
    void initPreparation();
    void startPreparation();
    struct RepertoireResult {
        QVariantMap overview, config;
        QString error, message, pgn;
        quint64 generation = 0;
        qint64 selected = 0;
        bool canceled = false;
    };
    QFutureWatcher<RepertoireResult> repertoireReader_, repertoireWriter_;
    std::shared_ptr<std::atomic_bool> cancelRepertoireRead_;
    std::shared_ptr<std::atomic<qint64>> repertoireProgress_ = std::make_shared<std::atomic<qint64>>(0);
    quint64 repertoireGeneration_ = 0;
    bool repertoiresEnabled_ = false, repertoireReadActive_ = false, repertoireReadPending_ = false;
    QVariantMap repertoireTask_;
    QTimer repertoirePoll_;
    void initRepertoires();
    void startRepertoireRead();
    void startRepertoireTask(
        const QString &operation,
        std::function<RepertoireResult(t64::Database &, const t64::RepertoireProgress &)> work);
    // depth 0 : la durée par position décide seule, comme pour une analyse ponctuelle.
    // Au-delà, c'est la profondeur qui décide et la durée devient un plafond.
    // Le moteur est celui choisi pour les bilans (préférence « reviewEngine »).
    QVariantMap analysisConfig(int milliseconds, int depth = 0) const;
    QVariantMap engineSetup(const QString &key) const;
    const QStringList &foundEngines() const;
    void keepCurrentEngine();
    t64::Uci gauge_;
    QVariantMap speed_;
    QList<int> speedLeft_;
    void nextMeasure();
    mutable std::optional<QStringList> foundEngines_;
    // Les pseudos sous lesquels ce profil joue. Partagé par le tableau de bord et par la
    // mise en revue : deux résolutions distinctes finiraient par désigner deux lots.
    QStringList profileAccountNames(int profileIndex) const;
    // Les mêmes, plus le nom du profil : les parties jouées sur l'échiquier portent celui-là.
    QStringList profileNames(int profileIndex) const;
    QTimer nightTimer_; // l'analyse de nuit : vérifiée toutes les cinq minutes
    bool nightHeld_ = false; // file mise en attente : le jour est venu, ou l'ordinateur est sur batterie
    void watchNight();
    // Les répertoires jugés la nuit, l'un après l'autre.
    QList<qint64> nightLines_;
    qint64 nightLine_ = 0;
    QString nightDate_;
    void judgeAtNight(const QString &night);
    void holdNightLines();
    void nightLineJudged(bool finished);
    qint64 selectedRepertoire_ = 0;
    QVariantList repertoires_;
    // Coups prévus par position, pour repertoireExit ; vidé dès qu'un répertoire change.
    mutable QHash<QString, QHash<qint64, QList<QPair<QString, QString>>>> plannedMoves_;
    QVariantMap repertoireState_, repertoireExercise_;
    bool trainingActive() const {
        return cardId_ || puzzleId_ || guessing_ || !repertoireExercise_.isEmpty();
    }
    void refreshRepertoires(bool overview = true);
    bool playRepertoireAnswer(const QString &uci);
    struct SearchResult {
        QVariantList rows;
        QString error;
        quint64 generation = 0;
    };
    static constexpr int libraryPageSize = 200;
    QFutureWatcher<SearchResult> searchWorker_;
    // Conversion d'un livre : le PGN écrit et le titre, ou un message d'erreur.
    QFutureWatcher<QStringList> bookReader_;
    std::shared_ptr<std::atomic_bool> cancelSearch_;
    quint64 searchGeneration_ = 0;
    bool searchActive_ = false, searchPending_ = false, searchEnabled_ = false;
    bool librarySearching_ = false, libraryHasNext_ = false;
    QString librarySearchStatus_;
    QVariantMap searchCursor_;
    QList<QVariantMap> searchCursors_;
    void initLibrarySearch();
    void requestLibrarySearch(bool resetPage = true);
    void startLibrarySearch();
    std::unique_ptr<t64::Content> content_;
    std::unique_ptr<t64::VoiceInput> voice_;
    std::unique_ptr<t64::BookReader> reader_;
    void setupReader();
    void setupCapture();
    Q_SLOT void portalAnswered(uint response, const QVariantMap &results);
    bool capturing_ = false;
    QFutureWatcher<QString> readingCapture_;
    void showPrinted(const t64::Game &game, int node);
    t64::Game printed_; // la dernière partie venue du livre
    std::unique_ptr<QObject> speech_; // QTextToSpeech, créé à la première annonce
    void initVoice();
    void announceMove(const std::string &san);
    bool pendingVoice_ = false;
    QString personaFen_; // position où un coup imité attend d'être joué
    QVariantList sources_, importHistory_;
    void initContent();
    void importSourceFile(const QString &url, const QVariantMap &source);
    // Au-delà de cette taille, un PGN s'importe par lots validés : l'import se met en pause,
    // reprend après une coupure, et ne tient jamais toute la base dans une transaction.
    // T64_LARGE_IMPORT l'abaisse pour les tests.
    static qint64 largeImport();
    void startLargeImport(const QString &path, const QVariantMap &source);
    // Où attendent les PGN tirés d'une archive tant que leur import n'est pas terminé.
    QString importFolder() const { return dataPath_ + "/imports"; }
    QString skippedNote(int skipped) const;
    void adoptLibrary(const QString &path);
    void takeAnnotations(bool replace);
    // La bibliothèque et ce qui vit à côté d'elle, dans un seul fichier.
    static void completeBackup(t64::Database &db, const QString &file, const QString &data,
                               const std::atomic_bool *stop = nullptr);
    // Met la copie préparée à la place de la bibliothèque ; en cas d'échec, l'ancienne revient.
    bool replaceLibrary(const QString &staged);
    struct ImportResult {
        int count = 0, duplicates = 0, skipped = 0;
        QString error, detail, operation = "import";
        bool canceled = false;
        QVariantMap job;
    };
    void finishDownloadedBase(const ImportResult &result);
    void watchPreparation(int arrived);
    QVariantMap sprint_;
    QTimer sprintTimer_;
    void tickSprint();
    void sprintAnswered(bool found);
    void endSprint(const QString &why);
    void revealRepertoireAnswer();
    void tryRandomEndgame(const QString &material, const QString &goal, int elo, int left);
    QString positionInWords(const QString &fen) const;
    QString dictated_; // la position qu'un exercice fait jouer à la voix
    bool scouting() const { return scout_["running"].toBool(); }
    void nextScout();
    void scouted(const QString &fen, const QVariantList &lines);
    void scoutFailed(const QString &error);
    void endScout();
    t64::Uci scoutEngine_;
    QVariantMap scout_;
    QStringList scoutTodo_, scoutLine_;
    QString scoutFen_, scoutRoot_;
    QVariantMap arenas_;
    QNetworkAccessManager *arenaNetwork_ = nullptr;
    // Le duel de puzzles sur le réseau local : la suite commune, et où en est chaque invité.
    struct Race {
        struct Puzzle {
            QString fen;
            QStringList solution;
        };
        struct Runner {
            size_t puzzle = 0;
            int step = 0, score = 0, errors = 0;
            QString fen, last;
        };
        std::vector<Puzzle> puzzles;
        QHash<QString, Runner> runners;
        qint64 deadline = 0;
        bool hostPlays = true;
    } race_;
    t64::ClubQuiz quiz_;
    QString quizMove(const QString &uci) const;
    QVariantList quizStandings() const;
    QJsonObject quizState(const QString &guest) const;
    QVariantList raceStandings() const;
    QJsonObject raceState(const QString &guest) const;
    void raceMove(const QString &id, const QString &uci);
    QString updatedStudy_;
    void mergeLichessStudy(const QString &study, const QByteArray &pgn);
    // Un long travail sur la bibliothèque, sur sa propre connexion et hors du fil de la
    // fenêtre. `work` remplit le résultat ; celui de « library » s'annonce par son `detail`.
    bool exportOtherBase(const QString &path, qint64 source);
    void runLibraryTask(const QString &operation, std::function<void(t64::Database &, ImportResult &)> work);
    QFutureWatcher<QVariantList> basePlayers_;
    QVariantMap basePlayersWanted_;
    void readBasePlayers();
    struct ImportView {
        std::mutex mutex;
        t64::ImportProgress progress;
        qint64 elapsed = 0, startBytes = 0;
    };
    bool resumableImport_ = false, verifying_ = false;
    QVariantList importJobs_;
    std::shared_ptr<ImportView> importView_ = std::make_shared<ImportView>();
    // La fenêtre se ferme : ce qui peut attendre le prochain lancement s'arrête.
    std::shared_ptr<std::atomic_bool> closing_ = std::make_shared<std::atomic_bool>(false);
    // Les positions qu'un import interrompu a laissées en attente (voir Database::arrange).
    void arrangeLeftovers();
    QString libraryTask_; // celle que runLibraryTask fait tourner, vide sinon
    std::unique_ptr<t64::Updater> updater_;
    QTimer backupTimer_;
    QFutureWatcher<QString> backupWorker_;
    std::shared_ptr<std::atomic_bool> backupStop_ = std::make_shared<std::atomic_bool>(false);
    void initReliability();
    QString dataPath_, sessionPath_;
    std::unique_ptr<t64::Database> db_;
    t64::Game game_, beforeTraining_;
    int node_ = 0, selected_ = -1, beforeNode_ = 0, importedGames_ = 0;
    qint64 gameId_ = 0, beforeId_ = 0, cardId_ = 0;
    QStringList solution_;
    int solutionIndex_ = 0;
    bool guessing_ = false, questions_ = false;
    int questionTries_ = 0, hintsUsed_ = 0;
    std::optional<t64::TrainingQuestion> question_;
    void advanceQuestions();
    // Pourquoi le coup joué n'est pas le bon : l'explication de l'entraîneur, ou la variante
    // de l'étude qui commence par ce coup, avec sa réfutation.
    QString questionMistake(const QString &uci) const;
    std::string studyPage(const t64::Game &game) const;
    int guessFound_ = 0, guessAsked_ = 0;
    // La leçon d'une étude : ses chapitres l'un après l'autre, en devinant les coups.
    QList<qint64> lesson_;
    int lessonIndex_ = -1, lessonFound_ = 0, lessonAsked_ = 0;
    bool lessonAdvancing_ = false;
    QString studiedLesson_; // la leçon livrée dont on cherche les coups
    QVariantMap entrants_, upcoming_;
    QNetworkAccessManager *upcomingNetwork_ = nullptr;
    void readPairing();
    QNetworkReply *pairingReply_ = nullptr;
    QTimer *pairingTimer_ = nullptr;
    QString pairingError_;
    void findEntrants(std::function<QVariantMap()> source);
    QString lessonLanguage() const;
    void keepLessonScore();
    // Les commentaires de la partie devinée suivent les coups joués : ce sont les
    // explications de l'auteur, la seule réponse d'un livre d'exercices.
    void copyGuessComment(int node, int ply);
    bool trainingFailed_ = false, trainingComplete_ = false, beforeDirty_ = false;
    // Le dernier coup faux d'un exercice : le coup, la réponse qui le punit, une phrase et
    // les flèches qui les montrent. Vidé au coup suivant, ou par « Réessayer ».
    QVariantMap trainingMistake_;
    bool flipped_ = false, dirty_ = false, busy_ = false, analysis_ = false, playing_ = false,
         humanWhite_ = true;
    QString query_, resultFilter_;
    bool favoritesOnly_ = false, positionFilter_ = false, trashFilter_ = false;
    QVariantMap state_, stats_;
    size_t notationSignature_ = 0;
    QVariantList squares_, games_, openings_, bookMoves_, cards_, engineLines_;
    QVariantMap heldEval_;
    t64::OpeningBook book_;
    qint64 puzzleId_ = 0, puzzleStarted_ = 0;
    QVariantMap puzzle_, puzzleStats_;
    QString puzzleTheme_, puzzleSource_;
    QElapsedTimer puzzleClock_;
    void refreshPuzzleStats();
    QFutureWatcher<QVariantMap> mistakeWorker_;
    QTimer mistakeTimer_;
    bool mistakesAnnounced_ = false;
    QStringList ownNames() const;
    int queueRecentReviews(int count);
    void initMistakes();
    void finishPuzzle();
    // Oublie le bilan ; ne l'annonce que s'il y en avait un, car le panneau du bilan se
    // reconstruit à chaque annonce, et chaque coup joué en faisait une.
    void clearReview() {
        if (review_.isEmpty() && reviewQuality_.isEmpty())
            return;
        review_.clear();
        reviewQuality_.clear();
        emit reviewChanged();
    }
    void servePuzzle(const QString &theme, const QString &source);
    bool woodpecker_ = false, daily_ = false;
    QVariantMap tablePlay_;
    QString tablesAsked_;
    t64::OpeningExplorer *tablesOnline_ = nullptr;
    bool tablesPlay() const;
    bool askTables();
    void tablesAnswered(const QString &fen, const QVariantMap &report);
    void askEngineReply();
    QTimer usbTimer_;
    QFutureWatcher<QString> usbWorker_;
    bool usbPresent_ = false;
    void watchUsb();
    void usbCopied();
    t64::Gamepad gamepad_;
    void setEconomy(bool on);
    QVariantMap endgame_; // finale en cours : key, goal, maxMoves, elo
    void checkMiniGame(const chess::Board &board);
    struct {
        QString kind, theme;
        int elo = 0, target = 0, attempts = 0;
    } drill_;
    t64::Uci *drillEngine_ = nullptr;
    QString drillFen_;
    std::function<void(const QVariantList &)> drillDone_;
    // Demande au moteur ses deux meilleurs coups dans cette position, sans toucher à
    // l'analyse affichée ; une nouvelle demande remplace celle en cours.
    void probe(const QString &fen, std::function<void(const QVariantList &)> done);
    bool offerDefence();
    void tryDrill();
    // Comme probe, mais une position déjà vue répond tout de suite.
    void ask(const QString &fen, std::function<void(const QVariantList &)> done);
    QHash<QString, QVariantList> helpLines_;
    QString trainedBranch_; // la position dont on ne révise que la suite
    QTimer learnedTimer_;
    QString coachBefore_, coachAfter_; // la position avant votre coup, puis celle qu'il laisse
    int coachNode_ = 0;
    void watchPlay();
    void countPlayedGame();
    // Une partie jouée ici vient de finir : elle compte dans l’activité, et l’interface le sait.
    void endedGame(bool engine);
    // La dernière partie contre le moteur, pour la revanche.
    struct {
        int minutes = 0, increment = 0, periodMoves = 0, periodMinutes = 0; // 0 minute : sans pendule
        QString mode;
        int black = 0; // les minutes des Noirs dans un Armageddon
    } lastClock_;
    mutable QVariantMap dayGame_;
    mutable std::pair<QDate, QString> dayGameKey_;
    QVariantList formationGames_;
    std::shared_ptr<std::atomic_int> formationRun_ = std::make_shared<std::atomic_int>(0);
    QVariantMap novelties_;
    t64::Simul *simul_ = nullptr;
    t64::Bughouse *bughouse_ = nullptr;
    t64::FriendGame *friendGame_ = nullptr;
    bool playingOnline() const; // contre quelqu'un : aucun moteur tant que cela dure
    void soundOnline(const QString &san);
    QTcpServer *overlay_ = nullptr;
    t64::DirectSync *directSync_ = nullptr;
    t64::VoiceCall *voiceCall_ = nullptr;
    t64::BroadcastPush *broadcastPush_ = nullptr;
    QSet<QString> liveAnnounced_; // parties de joueurs suivis déjà signalées
    QString reviewSnapshot() const;
    struct NearbyGuest {
        QString name, move, uci;
        qint64 seen = 0;
    };
    QTcpServer *nearbyServer_ = nullptr;
    QHash<QString, NearbyGuest> nearbyGuests_;
    QString nearbyToken_, nearbyUrl_, nearbyImage_, nearbyMode_, nearbySeat_;
    std::string nearbyNode_;
    bool nearbyPlaying_ = false, nearbyAnswering_ = false, nearbyHostWhite_ = false;
    bool nearbyWaits() const;
    bool clubWhite_ = true;
    int voteSeconds_ = 60;
    qint64 voteEnds_ = 0;
    QTimer *voteTimer_ = nullptr;
    bool voting() const;
    QVariantList votes() const;
    void openVote();
    void closeVote();
    QJsonObject nearbyState(const QString &guest) const;
    void answerNearby(QTcpSocket *socket);
    void nearbyMove(const QString &id, const QString &uci);
    void nearbyResign();
    void forgetNearbyAnswers();
    QByteArray pieceImage(const QString &name) const;
    QVariantMap playouts_, practical_, duel_, deep_, treeEvals_, humanGaps_, sideTrees_, repertoireExam_;
    QVariantMap repertoirePlan_, strongLine_, statsAnswer_, interesting_, batch_, tried_, witnessView_;
    struct Opinion {
        QString uci, san, eval;
        double score = 0;
    };
    QHash<QString, QMap<int, Opinion>> depthTrails_; // par position, puis par profondeur
    void followDepth(const QString &fen, const QVariantMap &first);
    t64::Uci *witness_ = nullptr;
    QString witnessKey_;
    void askWitness();
    QVariantMap explainRow(const QVariantMap &row, bool alternative) const;
    std::vector<std::pair<QString, t64::OpeningBook>> compared_;
    QStringList comparedPaths_;
    std::shared_ptr<std::atomic_bool> stopJudging_ = std::make_shared<std::atomic_bool>(false);
    QFuture<void> judging_;
    void noticeEngine();
    quint64 sideTreesAsked_ = 0;
    bool studyWriting_ = false;
    t64::Deepening *deepening_ = nullptr;
    QTimer deepRefresh_;
    void showDeepening();
    void saveDeepening() const;
    QString deepeningFile() const { return dataPath_ + "/analyse-profonde.json"; }
    QStringList searchMoves_;
    QString searchMovesFen_;
    t64::Uci *treeEngine_ = nullptr;
    QString treeEnginePath_;
    QHash<QString, QVariantMap> treeEvalCache_;
    t64::Playouts *playoutRunner_ = nullptr;
    t64::Game playoutGame(int index) const;
    void nextPractical();
    void answerOverlay(QTcpSocket *socket);
    void setBusy(bool busy);
    QVariantMap fideCard_;
    void finishEndgame(bool won, bool drawn);
    QVariantList puzzleOpenings_; // cache, vidé à chaque import
    struct VariantSession {
        t64::variant::Kind kind;
        std::vector<t64::variant::Position> positions;
        std::vector<t64::variant::Move> moves;
        QStringList sans;
        bool humanWhite = true;
        int opponent = 0, level = 4;
        QString result, reason;
    };
    std::optional<VariantSession> variant_;
    QProcess *fairy_ = nullptr;
    QByteArray fairyBuffer_;
    bool fairyReady_ = false, fairyThinking_ = false;
    int fairyGeneration_ = 0, fairyAsked_ = -1;
    void fairyLine(const QString &line);
    void fairyGo();
    void stopFairy();
    void applyVariantMove(const t64::variant::Move &move);
    void recordDaily(bool success);
    QString describeMove(const chess::Board &board, const chess::Move &move) const;
    void launchRush(int seconds, const QVariantList &ids);
    QVariantMap rush_; // active, seconds, score, errors, deadline (ms), best
    QList<qint64> rushSeen_;
    QTimer rushTimer_;
    QVariantMap series_; // celle en cours, puis son bilan
    QTimer seriesTimer_;
    QPointer<QNetworkReply> historyReply_;
    QString workPlace_;
    QElapsedTimer lastTouch_; // dernière touche, clic ou molette
    bool seriesActive() const { return series_.value("active").toBool(); }
    bool seriesStrict() const { return seriesActive() && series_.value("kind") == "exam"; }
    void beginSeries(const QString &kind, const QString &name, const QList<qint64> &ids, int minutes);
    void leaveSeries();
    void tickSeries();
    void scoreSeries(bool success);
    void endSeries(const QString &why);
    void keepChallengeResult(const QVariantMap &report);
    void writeChallenge(const QString &path, const QVariantMap &sheet) const;
    void beginWoodpecker(const QVariantList &ids, const QString &theme, const QString &source);
    void connectLichessPuzzles();
    void countWork();
    bool eventFilter(QObject *watched, QEvent *event) override;
    bool rushActive() const { return rush_.value("active").toBool(); }
    void tickRush();
    void endRush(const QString &why);
    void rushMiss();
    void recordRushAttempt(bool success);
    bool acceptPuzzleMate(const QString &uci);
    t64::OnlineGames *online_ = nullptr;
    t64::LichessLogin *lichessLogin_ = nullptr;
    t64::LichessPlay lichessPlay_;
    void beginLichessGame();
    // Le mode enfant (childhood.cpp) : une aide qui vient seule, des étoiles, tout est dit.
    bool childMode() const { return settings_.value("childMode", false).toBool(); }
    void childStop() { childWait_.stop(); }
    void watchChild();
    QTimer childWait_;
    QString childSeen_; // la position devant laquelle l'aide attend
    // Le jeton d'un compte Lichess enregistré (vide s'il n'est pas connecté), et celui
    // que l'explorateur utilise : le jeton collé à part, sinon celui d'un compte.
    QString accountToken(const QString &user) const;
    QString lichessToken() const;
    t64::OpeningExplorer *explorer_ = nullptr;
    t64::Biography *biographer_ = nullptr;
    QVariantMap biography_;
    QString keepPortrait(const QString &source) const;
    void refreshPortraits();
    void portraitsMoved();
    QString webPortrait(const QString &file) const;
    const t64::PortraitIndex &portraitIndex() const;
    void loadPortrait(const QString &file);
    mutable std::unique_ptr<t64::PortraitIndex> portraitIndex_;
    t64::PortraitLoader *portraitLoader_ = nullptr;
    QHash<QString, bool> portraitsAsked_; // une demande par photo et par lancement ; vrai tant qu'elle court
    QString portraitsKey_;
    QVariantMap portraits_;
    QVariantMap onlineReport_;
    t64::SyzygyDownload *syzygyLoader_ = nullptr;
    QVariantMap syzygyState_;
    QVariantMap nameVariants_; // field, running, groups, error
    t64::Broadcasts *broadcasts_ = nullptr;
    QVariantMap live_;
    QVariantMap tournamentList_;
    QVariantMap librarySummary_;
    int summaryGeneration_ = 0;
    QTimer assistRefresh_;
    QTimer *liveTimer_ = nullptr;
    bool liveWatching_ = false; // le panneau est ouvert
    int livePendingGame_ = -1;  // partie à ouvrir à la réception du PGN
    QStringList liveFollowed_;  // White, Black, Event de la partie suivie
    void ensureBroadcasts();
    void liveTick();
    t64::Uci *liveEngine_ = nullptr; // évalue les échiquiers de la ronde, un par un
    t64::Uci *stoykoEngine_ = nullptr;
    QVariantMap stoyko_;
    QVariantMap plans_;
    int plansGeneration_ = 0;
    QVariantMap similar_;
    int similarGeneration_ = 0;
    QVariantMap routes_;
    std::shared_ptr<std::atomic_bool> cancelRoutes_;
    QStringList stoykoMoves_; // les premiers coups écrits par le joueur
    QStringList stoykoQueue_; // positions à évaluer, la première étant le départ
    QString stoykoEvaluating_;
    void stoykoNext();
    QStringList liveQueue_;
    QString liveEvaluating_;
    QVariantMap liveEvals_; // FEN → {score, eval}
    void liveNextEval();
    void liveReceivedPgn(const QString &roundId, const QByteArray &pgn);
    QString syzygyFolder() const;
    QString onlineSource_, onlineKey_;
    QHash<QString, QVariantMap> onlineCache_;
    t64::FideSync *fide_ = nullptr;
    QVariantMap fideSync_;
    t64::FideRecord *fideRecord_ = nullptr;
    QVariantMap fideRecordState_;
    bool fideRecordStopped_ = false;
    // Le relevé FIDE de ce profil sur le disque ; vide sans identifiant.
    QString fideRecordPath(int profileIndex) const;
    void readRecord(int profileIndex, bool quiet);
    // Les fiches des profils relues chaque mois, si on l'a demandé.
    void checkFideRecords();
    void refreshNational(int profileIndex);
    t64::NationalRating *national_ = nullptr, *nationalRefresh_ = nullptr;
    QHash<QString, QDate> fideChecked_;
    QString sheetSummary(const QVariantMap &sheet) const;
    QDateTime nextRoundTime() const;
    QVariantMap lastSheet(int profileIndex) const; // le dernier relevé FIDE du profil
    QVariantList withOpeningNames(const QVariantList &rows) const;
    void printTournamentSheet(const QString &player, const QVariantMap &event, const QVariantMap &accuracies, const QString &path);
    void printMonthlyReport(int profileIndex, const QDate &first, const QVariantMap &report, const QString &path);
    void adoptRatings(const QString &fideId, const QVariantMap &record);
    void readOpponentRecord(const QString &fideId);
    void setOpponentRecord(const QVariantMap &state);
    t64::FideRecord *opponentSheets_ = nullptr;
    QVariantMap opponentRecord_, opponentCareer_;
    std::vector<t64::LogGame> opponentGames_;
    int fideProfile_ = -1;
    QStringList fideSpeeds_;
    QString onlineSyncKey_, onlineFile_;
    qint64 onlineSyncTime_ = 0;
    // Le coup anticipé, joué dès que le moteur a répondu s'il est alors légal.
    bool premoving() const;
    void setPremove(int from, int to);
    void playPremove();
    int premoveFrom_ = -1, premoveTo_ = -1;
    int drawOfferedAt_ = -100; // demi-coup de la dernière offre refusée
    QHash<QString, t64::NameList> nameLists_;
    qint64 namesRead_ = 0;
    QList<int> syncQueue_;
    int syncedGames_ = 0;
    int syncingAccount_ = -1;
    void nextAccountSync();
    void accountSynced(int added);
    void openBook();
    QString engineStatus_ = "Moteur déconnecté";
    QSettings settings_;
    QHash<QString, QString> studyImages_;
    void loadStudyImages();
    std::unique_ptr<t64::UiTranslator> translator_;
    QTimer autosave_, analysisTimer_;
    // Plusieurs clics sur − / + ne relancent le moteur qu'une fois, à la pause.
    QTimer linesRestart_;
    RowsModel *moveRowsModel_ = new RowsModel(this);
    RowsModel *moveFlowModel_ = new RowsModel(this);
    RowsModel *openingsModel_ = new RowsModel(this);
    RowsModel *engineLinesModel_ = new RowsModel(this);
    // Le nuage de Lichess, interrogé 400 ms après le dernier coup parcouru ; les réponses,
    // trouvées ou non, sont gardées pour ne demander qu'une fois chaque position.
    void requestCloud(const QString &fen);
    int playMoveTime() const;
    // Adversaire « humain » : choix parmi plusieurs suites du moteur, ouvertures d'un
    // joueur de la bibliothèque s'il en imite un.
    bool humanStyle() const;
    bool maiaStyle() const;
    int maiaElo() const;
    void playMaiaMove();
    void askMaia(const QString &fen, const std::function<void(const t64::Maia::View &)> &then);
    void maiaTurn();
    int rehearsed() const;
    bool duoRefuses(const QString &uci);
    // Le niveau joué : celui du réglage, ou celui du joueur imité en sparring.
    int playElo() const;
    // Le nom d'un camp à l'écran : « Blancs » et « Noirs », les noms par défaut d'une
    // étude, ou « ? », deviennent ceux de la langue choisie.
    QString playerLabel(const std::string &name, bool white) const;
    void playEngineMove(const QString &uci, const QString &fen);
    void chooseHumanMove(const QString &fen, const QVariantList &lines);
    bool playPersonaMove();
    void playBookReply(const QString &uci);
    QString repertoireReply() const;
    void publishScan(bool running, const QString &error = {});
    void nextScanQuery();
    std::unique_ptr<t64::RepertoireScan> scan_;
    t64::OpeningExplorer *scanFeed_ = nullptr;
    QVariantMap repertoireScan_, scanFilters_;
    quint64 scanGeneration_ = 0;
    void readElectronicBoard();
    void followElectronicBoard();
    void xfccCall(const QByteArray &body, bool move, std::function<void(const QByteArray &)> done);
    void launchExtension(const QString &id, const QByteArray &script, const QVariantList &games);
    void applyExtension(const QVariantMap &result, const std::vector<int> &line, int node);
    void findTranspositions();
    QVariantMap transpositions_;
    ElectronicBoard *eboard_ = nullptr;
    bool eboardTurned_ = false, xfccBusy_ = false, extensionRunning_ = false;
    QNetworkAccessManager *xfccNetwork_ = nullptr;
    QString xfccPassword_;
    QVariantList xfccGames_;
    int xfccOpen_ = 0;           // la partie du serveur affichée
    std::uint64_t xfccStart_ = 0; // la position où elle attend un coup
    bool shuffledTraining_ = false, unlocking_ = false;
    std::unique_ptr<QTemporaryDir> unlocked_; // l'archive déchiffrée, effacée à la suivante
    void nextFollowed();
    void followedChecked();
    void refreshFollowed();
    void followedCounted(const QVariantList &counted);
    QList<int> followQueue_;
    int checkingFollowed_ = -1;
    bool countingFollowed_ = false, recountFollowed_ = false;
    QStringList personaNames_;
    QString personaFor_;
    bool sparring_ = false;
    QStringList sparNames_;
    int sparElo_ = 0;
    // La partie de ligue : la force du rival et la ronde. `nextLeague_` attend le départ, qui
    // remet tout le reste à zéro.
    struct LeagueGame {
        int elo = 0, round = 0;
    } leagueGame_, nextLeague_;
    // Un adversaire choisi (app/rivals.cpp) : sa force, sa façon de jouer, ses débuts favoris.
    struct RivalGame {
        bool active = false;
        QString key; // où compter le résultat ; vide : nulle part
        int elo = 0;
        QString style = QStringLiteral("maia"), rule; // style : « maia », « human » ou « engine »
        QStringList lines;
        bool counted = false;
    } rival_, nextRival_;
    void beginPlay();
    void launchRival(RivalGame rival, const QString &name, const QString &event, bool humanWhite, int minutes, int increment,
                     const std::string &fen = {});
    QString rivalLine() const;
    void rivalGameEnded(const QString &result);
    void spar(const QStringList &names, const QString &name, int elo, bool humanWhite, int minutes, int increment,
              const QStringList &path);
    // Deux contre deux, un coup chacun : Blancs 1, Noirs 1, Blancs 2, Noirs 2. Sans nom, Maia.
    struct TeamGame {
        bool active = false, moving = false;
        int elo = 1500;
        std::array<QString, 4> names;
        QString asked;
    } team_;
    int teamSeat() const;
    QString teamName() const;
    void teamTurn();
    bool voiceGame_ = false;
    qint64 deafUntil_ = 0;
    void endVoiceGame();
    // Les coups repris : la position d'avant, et le coup.
    std::vector<std::pair<QString, QString>> takenBack_;
    QVariantList savedMoves_;
    int takeBackRun_ = 0;
    int takeBacksLeft() const;
    void weighTakeBacks();
    void weighTakeBack(size_t index);
    void saveLeague(const QVariantMap &league);
    void fillLeague(const QVariantMap &previous, QVariantMap me, int centre);
    void leagueGameEnded(const QString &result);
    // Les adversaires à règle : combien de bons coups le joueur a faits, et ce que valait la
    // position du moteur après son dernier coup (−1 : inconnu).
    int rulePraise_ = 0;
    double ruleHeld_ = -1;
    QString playRule() const;
    int ruleElo(int base) const;
    t64::OpeningExplorer *cloud_ = nullptr;
    QTimer cloudTimer_;
    QString cloudFen_;
    QVariantMap cloudEval_, human_;
    // Une partie avec Maia : « rehearse » (répéter une position), « hand » ou « brain » (en équipe).
    struct MaiaGame {
        QString kind;
        int elo = 0, moves = 0, start = 0;
    } maiaGame_, nextMaia_;
    QString duoPiece_, duoFen_; // la pièce annoncée, et la position où elle vaut
    bool duoMoving_ = false;
    QVariantMap peers_;
    QThreadPool humanPool_;
    QTimer dailySync_;
    std::atomic_int humanRun_{0};
    int ownLevel_ = 0; // 0 : inconnu
    bool ownLevelStale_ = true;
    QHash<QString, QVariantMap> cloudCache_;
    int forkChoice_ = 0; // le coup que → jouera à une bifurcation
    // Les lignes de chaque position analysée, la plus profonde gardée : revenir sur une
    // position la montre aussitôt, à la profondeur déjà atteinte.
    QString engineFen_;
    QHash<QString, QVariantList> lineCache_;
    QStringList lineCacheOrder_;
    t64::Uci engine_;
    t64::Comparison comparison_;
    t64::Tournament tournament_;
    QString tournamentFile_, tournamentTitle_;
    QStringList bookOpenings(int count, int plies);
    t64::AnalysisQueue analysisQueue_;
    void initAnalyses();
    QFutureWatcher<ImportResult> importer_;
    std::shared_ptr<std::atomic_bool> cancelTask_ = std::make_shared<std::atomic_bool>(false);
    std::shared_ptr<std::atomic_int> taskProgress_ = std::make_shared<std::atomic_int>(0);
    QTimer taskPoll_;
    struct Snapshot {
        t64::Game game;
        int node = 0;
        qint64 id = 0;
        bool dirty = false;
        size_t bytes = 0;
    };
    struct Study {
        Snapshot position;
        std::deque<Snapshot> undo, redo;
        QVariantList review;
        bool aired = false;  // diffusé sur Lichess au fil des coups
        bool shared = false; // l'onglet de l'analyse à plusieurs
        bool book = false;   // l'onglet des coups lus dans un livre
        bool reading = false; // l'étude qu'on travaillait en ouvrant ce livre
    };
    std::vector<Study> studies_;
    // L'analyse à plusieurs (app/together.cpp).
    QString togetherCode_, togetherImage_, togetherName_, togetherId_, togetherSince_, togetherError_;
    QByteArray togetherSent_, togetherBuffer_;
    QHash<QString, std::pair<qint64, QString>> togetherSeen_;
    QHash<QString, int> togetherLast_;
    QJsonObject togetherHeld_;
    // Une grande étude voyage en morceaux, puis par différences avec le dernier texte envoyé
    // (togetherOwn_) ; chacun garde le dernier texte reçu de chaque participant.
    QString togetherOwn_;
    void tellTogether(QJsonObject body);
    void tryTogether(const QJsonObject &wish);
    QHash<QString, QString> togetherTexts_;
    QHash<QString, std::pair<int, QList<QByteArray>>> togetherPieces_;
    QHash<QString, qint64> togetherAsked_; // la dernière étude entière demandée à chacun
    QList<QByteArray> togetherQueue_;
    QPointer<QNetworkReply> togetherPosting_;
    void postTogether();
    int togetherCount_ = 0;
    size_t togetherNodes_ = 0; // la taille de l'arbre au dernier envoi
    bool togetherWaiting_ = false, togetherLinked_ = false;
    QTimer togetherSend_, togetherRetry_;
    QNetworkAccessManager *togetherNetwork_ = nullptr;
    QNetworkReply *togetherStream_ = nullptr;
    bool togetherHere() const;
    QUrl togetherUrl(const QString &suffix = {}) const;
    void listenTogether();
    void sendTogether();
    void followTogether();
    void receiveTogether(const QByteArray &packed);
    void applyTogether();
    // L'étude de la partie ouverte et ses chapitres, relus quand la partie ou la base change.
    void queueReviews(int depth, std::function<QVariantList(t64::Database &)> choose, std::function<void(int)> tell);
    void startModelGame(const QVariantList &rows);
    void reviewNames(const QStringList &names, int depth, bool again = false, int most = 1000);
    QVariantMap studyNav_;
    qint64 studyHint_ = 0, navGame_ = -1;
    void updateStudyNav(bool force = false);
    void syncStudyFile(qint64 source);
    int activeTab_ = 0;
    std::deque<Snapshot> undo_, redo_;
    QVariantList review_, players_;
    QVariantMap reviewAccuracy_, reviewQuality_;
    QVariantMap report_;
    // Dossiers déjà calculés, tant que le fichier de la bibliothèque n'a pas bougé : sur
    // une grosse base, revenir à une position courante ne relit pas un million de lignes.
    QHash<QString, QVariantMap> reportCache_;
    QString reportStamp() const;
    std::shared_ptr<QTemporaryFile> unpackedStudy_;
    QStringList pendingStudies_;
    QFutureWatcher<int> classifier_;
    void readEndgame(qint64 code);
    QFutureWatcher<std::pair<qint64, QVariantMap>> endgameWorker_;
    QHash<qint64, QVariantMap> endgames_; // par matériel, jusqu'au prochain changement de la bibliothèque
    qint64 endgameCode_ = -1;
    void updateStatistics();
    QFutureWatcher<bool> statisticsWorker_;
    bool classifyAnnounces_ = false;
    QFutureWatcher<QVariantMap> statsWorker_;
    std::optional<std::pair<int, QVariantMap>> statsNext_; // demandé pendant le calcul précédent
    QFutureWatcher<QVariantMap> styleWorker_;
    int styleNext_ = -1;
    // Les fiches d'un profil se lisent hors du fil de la fenêtre : sur un disque lent ou une
    // très grosse base, elle restait figée jusqu'à ce que le système propose de la fermer.
    struct Sheet {
        bool running = false;
        std::function<void()> next;
    };
    std::array<Sheet, 32> sheets_;
    void readSheet(int sheet, std::function<QVariantMap(t64::Database &)> read, std::function<void(QVariantMap)> deliver);
    int terrainAsked_ = 0, endingAsked_ = 0;
    std::shared_ptr<std::atomic_bool> endingStop_ = std::make_shared<std::atomic_bool>(false);
    std::shared_ptr<std::atomic_bool> terrainStop_ = std::make_shared<std::atomic_bool>(false);
    QString terrainLabel(const QVariantMap &row) const;
    static QVariantMap terrainPlan(const QVariantMap &mine, const QVariantMap &his);
    QFutureWatcher<QVariantMap> reportWorker_;
    // Les parties passées par la position affichée (panneau « Parties » de l'analyse).
    QFutureWatcher<QVariantMap> positionGamesWorker_;
    QVariantMap positionGames_, opponent_, opponentPlan_;
    QVariantMap joining_; // le dossier ouvert, pendant qu'on lui cherche un autre compte
    QVariantMap opponentFile(const QString &name) const;
    void keepOpponentFile(const QVariantMap &change);
    void gatherAccounts();
    void restoreOpponent();
    bool mergeJoined(const QStringList &names);
    QNetworkAccessManager *opponentNetwork_ = nullptr;
    void sendLichessBatch(const QStringList &batches, const QString &title, const QString &visibility,
                          const QStringList &urls);
    QStringList countryQueue_; // comptes Chess.com dont on attend encore le pays
    QHash<QString, QString> countriesFound_;
    void nextChesscomCountry();
    void restrictPrivateFiles();
    std::pair<QVariantMap, QStringList> otbTarget(int profileIndex) const;
    t64::Broadcasts *referenceFeed_ = nullptr;
    QFutureWatcher<QVariantMap> syncWorker_;
    QString syncStatus_;
    void applySyncSettings(const QVariantMap &remote);
    QStringList referenceQueue_, referenceDone_;
    QByteArray referencePgn_;
    QString referenceStatus_;
    bool referenceRunning_ = false;
    void nextReferenceRound();
    void finishReference();
    t64::Broadcasts *ffeFeed_ = nullptr;
    bool ffeRunning_ = false;
    QString ffeStatus_;
    QList<QPair<QString, int>> ffeSearches_;
    QVariantMap ffeFound_;
    QStringList ffeQueue_, ffeDone_, ffeFinished_;
    QByteArray ffePgn_;
    void nextFfeStep();
    void finishFfe(const QString &status);
    qint64 positionGamesGeneration_ = 0;
    bool positionGamesPending_ = false;
    std::shared_ptr<std::atomic_bool> cancelPositionGames_;
    std::shared_ptr<std::atomic_bool> cancelReport_;
    QStringList reportSpeeds_;
    qint64 reportGeneration_ = 0;
    bool reportPending_ = false;
    QVariantMap advancedFilters_, playerProfile_;
    t64::Uci reviewer_;
    t64::Game reviewGame_;
    std::vector<int> reviewNodes_;
    QVariantList reviewScores_;
    bool reviewing_ = false;
    int reviewIndex_ = 0, reviewMilliseconds_ = 500, reviewDepth_ = 0, reviewEpoch_ = 0, reviewPass_ = 0,
        reviewDone_ = 0;
    bool reviewTwoPasses_ = true;
    void rebuildReview();
    // Le premier bilan, mis de côté pendant qu'un second moteur refait la partie.
    struct Verdict {
        QVariantList rows, scores;
        QVariantMap quality, accuracy;
    };
    std::optional<Verdict> firstOpinion_;
    QVariantMap opinion_;
    QString opinionKey_;
    void settleOpinion(bool finished);
    QString reviewError_;
    QTimer clock_;
    QElapsedTimer clockElapsed_, commentEdit_;
    int commentNode_ = -1;
    bool beforeFlipped_ = false;
    qint64 whiteMs_ = 0, blackMs_ = 0;
    int incrementMs_ = 0;
    // La pendule : « fischer » (incrément ajouté), « bronstein » (le temps pris rendu, au plus
    // l'incrément), « delay » (le décompte attend l'incrément à chaque coup) ; et, pour les
    // cadences classiques, une période de plus tous les `periodMoves_` coups.
    QString clockMode_ = "fischer";
    int periodMoves_ = 0;
    qint64 periodMs_ = 0, moveUsedMs_ = 0;
    bool clockRunning_ = false, localGame_ = false;
    QString clockResult_;
    bool armageddon_ = false; // la nulle y fait gagner les Noirs
    int lastComposition_ = -1;
    void remember();
    Snapshot snapshot() const;
    void restore(const Snapshot &snapshot);
    void storeTab(bool history = true);
    void initFeatures();
    QVariantList annotations() const;
    QVariantList annotationsAt(int node) const;
    QVariantList squareTexts() const;
    std::vector<int> shownLine() const;
    void requestReviewPosition();
    t64::Effort reviewEffort(int index) const;
    void finishReviewPosition(const QString &fen, const QVariantList &lines);
    void tickClock();
    void afterClockMove(bool white);
    void detectOpening();
    static std::pair<QString, QString> openingAt(const std::string &fen); // code ECO et nom, vides hors du catalogue
    QString repertoireSheetHtml(qint64 id) const;
    void printTravelFile(const QString &path, const QVariantMap &wanted, const QVariantList &files) const;
    void refresh(bool changedContent = false);
    void refreshLibrary();
    void checkpoint();
    // En arrière-plan pour l'enregistrement automatique : l'écriture se termine par une
    // synchronisation du disque, qui pouvait geler l'interface sur un disque lent.
    void writeSession(bool background = false);
    QFutureWatcher<QString> sessionWriter_;
    void replaceGame(t64::Game game, qint64 id = 0);
    void adoptGame(t64::Game game, qint64 id);
    // Publie ce qui a réellement changé depuis la dernière fois, clé par clé et liste
    // par liste, puis « changed » pour ceux qui écoutent tout.
    void publish();
    void refreshNotation();
    QQmlPropertyMap *stateObject_ = nullptr, *cells_ = nullptr, *preferencesMap_ = nullptr;
    void syncPreferences();
    QVariantList moveRows_, moveFlow_;
    QVariantList shownSquares_, shownOpenings_, shownBook_, shownTabs_;
    int heardNode_ = 0;
    quint64 published_ = 0, synced_ = 0; // combien d'annonces : celle qu'une autre a doublée s'arrête
    // La menace se demande pour une position : la quitter y met fin d'elle-même.
    int threatNode_ = -1;
    bool threatActive() const { return analysis_ && threatNode_ == node_; }
    QVariantMap shownPuzzles_;
    // Relève une seule fois les anciens réglages par défaut qui bridaient le moteur.
    struct ImportSpan {
        std::pair<qint64, qint64> before, after;
        int added = 0;
    };
    std::pair<qint64, qint64> importBefore_;
    ImportSpan lastImport_; // ce que « Annuler le dernier import » défera
    void rememberImport(int added);
    QVariantMap searchStep(const QVariantMap &saved) const;
    QPointer<QFileSystemWatcher> folderWatcher_;
    QTimer folderTimer_;
    void watchFolder();
    void importFinished();
    void linesArrived(const QVariantList &lines);
    void unleashEngineOnce();
    void calmEngineOnce();
    static QString effortLevel(int threads, int hash, int depth);
    bool away_ = false;
    // Rang de la partie ouverte dans la liste de la bibliothèque, -1 si absente.
    int gameIndex() const;
    void importBytes(const QByteArray &bytes);
    void requestEngine();
    QString positionCommand() const;
    std::deque<QString> recentMessages_;
    void importOnlineDownload(const QString &downloaded);
    void orientForOwnGame();
    // Fils et table de hachage des moteurs : le réglage s'il existe, sinon ce que la
    // machine peut donner (tous les cœurs moins un), bornés à ses cœurs et à sa mémoire.
    int engineThreads() const;
    int engineHashMb() const;
    QString localPath(const QString &url) const; // lève une exception pour une adresse distante
    QString checkedPath(const QString &url);     // la même, annoncée par un message ; vide si refusée
    void fail(const std::exception &e);
};

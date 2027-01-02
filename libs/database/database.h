// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "names.h"
#include "crosstable.h"
#include "game.h"
#include <QDate>
#include <QDateTime>
#include <QIODevice>
#include <QHash>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QVariantList>
#include <QVariantMap>
#include <array>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <set>

namespace t64 {
class BaseWriter;
// Ce qu'un bilan dit d'une position : la meilleure suite et les chances des Blancs, sur cent.
struct MoveVerdict {
    QVariantMap best;
    bool known = false;
    double white = 50;
};
using RepertoireProgress = std::function<bool(qint64)>;
struct ImportProgress {
    qint64 job = 0, bytes = 0, total = 0, processed = 0, added = 0, committed = 0, committedBytes = 0,
           skipped = 0;
    bool verifying = true;
    // Une fois les parties lues, leurs positions se rangent (voir arrange) : tant de parties sur tant.
    bool arranging = false;
    qint64 arranged = 0, toArrange = 0;
};
// Ce qu'on garde des parties d'un joueur ; un champ vide garde tout.
struct StatsFilter {
    int days = 0;                 // les derniers jours seulement
    int side = 0;                 // 1 : avec les Blancs, -1 : avec les Noirs
    QString cadence, ending;      // « blitz »… ; « mate », « time »…
    QString strength;             // l'adversaire : « weaker », « equal » (± 100) ou « stronger »
    bool empty() const { return !days && !side && cadence.isEmpty() && ending.isEmpty() && strength.isEmpty(); }
};
// Une tranche des parties d'un joueur : une période, l'échiquier ou l'écran.
struct GameSlice {
    enum Place { Anywhere, Board, Online };
    QString from, to; // « 2026.01.01 », bornes comprises ; vide : sans borne
    Place place = Anywhere;
};
// Les parties d'un adversaire à retenir pour le préparer.
struct PrepFilter {
    int months = 0; // les derniers mois seulement ; 0 : toutes
    GameSlice::Place place = GameSlice::Anywhere;
    QList<int> speeds;          // GameSpeed ; vide : toutes
    int eloMin = 0, eloMax = 0; // l'Elo de ses adversaires
    int level = 0;              // son Elo, s'il n'est écrit dans aucune partie
    bool recent = true;         // une partie d'un an pèse moitié moins
};
// Le pays en deux lettres, d'après un code FIDE, ISO ou celui d'un site.
QString isoCountry(const QString &code);
struct Puzzle {
    QString ref, fen, solution, themes, source;
    int rating = 1500, popularity = 0;
    QString openings; // étiquettes d'ouverture Lichess (« Sicilian_Defense … »)
};
struct PuzzleWish {
    QStringList themes;
    QString source, tag;
    int min = 0, max = 4000, moves = 0;
    bool missed = false;
};
struct PuzzleAttempt {
    QString ref;
    bool success = false;
    QDateTime at;
};
// Copie un fichier de toute taille par morceaux ; lève une erreur, et ne laisse rien, si elle échoue.
void copyFile(const QString &from, const QString &to, const std::atomic_bool *canceled = nullptr);
enum GameSpeed { Bullet = 1, Blitz, Rapid, Classical, Correspondence };
// La cadence d'une partie d'après son tournoi et l'en-tête de son PGN.
int gameSpeed(const QString &event, const QString &header);

class Database {
  public:
    static constexpr int defaultCacheKib = 32 * 1024;
    // Un bilan lit chaque partie une seule fois : garder ses pages ne servirait à personne.
    static constexpr int readOnceKib = 4 * 1024;
    explicit Database(const QString &path, int cacheKib = defaultCacheKib);
    ~Database();
    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;
    qint64 save(const Game &game, qint64 id = 0, const QString &collection = {});
    int importGames(const std::vector<Game> &games, const std::function<bool(int)> &progress = {});
    int importPgnFile(const QString &path, const std::function<bool(int)> &progress,
                      const QVariantMap &source = {}, int *skipped = nullptr);
    QVariantList sources() const;
    // L'usage d'un recueil : « games » (des parties jouées, dont les joueurs entrent dans
    // l'onglet Joueurs) ou « study » (études, cours, exercices : leurs « joueurs » sont des
    // titres de chapitres).
    void setSourcePurpose(qint64 source, const QString &purpose);
    // Retire un recueil de la base : ses parties qui n'appartiennent à aucun autre recueil
    // vont à la corbeille ; le fichier, s'il y en a un, reste sur le disque.
    int removeSource(qint64 source);
    // Réunit plusieurs bases en une nouvelle ; les bases d'origine et leurs parties restent
    // telles quelles, une partie pouvant appartenir à plusieurs bases. `unique` ne garde qu'un
    // exemplaire d'une même partie venue de deux fichiers (mêmes coups, joueurs et date),
    // le plus annoté. Rend {id, games, duplicates}.
    QVariantMap mergeSources(const QString &title, const QList<qint64> &sources, bool unique,
                             const std::function<bool()> &keepGoing = {});
    // Les bases choisies par un filtre (« sourceIds », ou « sourceId » seul), prêtes pour un
    // IN(…) ; vide : toutes.
    static QString sourceList(const QVariantMap &filters);
    // Retire d'une base les parties d'un joueur, et l'écarte des imports suivants de cette
    // base ; rend le nombre de parties retirées. `sourcePlayers` liste les joueurs de la base.
    int excludePlayer(qint64 source, const QString &name);
    QVariantList sourcePlayers(qint64 source, const QString &filter, int limit = 30) const;
    QStringList excludedPlayers(qint64 source) const;
    int playerGameCount(const QString &name) const;
    // Enregistre une partie et la range dans une base (créée au besoin) ; rend son numéro.
    qint64 addGameToSource(const QVariantMap &source, const Game &game);
    // Le pays des comptes en ligne, demandé une fois aux sites et gardé : nom en minuscules
    // → code (FR, GB-ENG…), vide si le compte n'en indique pas.
    QHash<QString, QString> playerCountries() const;
    void savePlayerCountries(const QHash<QString, QString> &countries);
    // Les adversaires de ces joueurs sur un site (« lichess » ou « chesscom ») dont on ignore
    // encore le pays, les plus joués d'abord.
    QStringList opponentsWithoutCountry(const QStringList &names, const QString &platform, int limit) const;
    void includePlayer(qint64 source, const QString &name);
    // Vrai pour une partie d'un joueur écarté de cette base.
    std::function<bool(const Game &)> exclusionFilter(qint64 source) const;
    // Le fichier d'un recueil a changé de nom ou de dossier : son chemin suit.
    void moveSourcePath(const QString &from, const QString &to);
    // Le recueil devient celui d'un fichier de l'explorateur (le fichier existe déjà).
    void linkSourceFile(qint64 source, const QString &path);
    // Le fichier d'un recueil lié à l'explorateur, vide sinon.
    QString sourceFile(qint64 source) const;
    // L'étude (recueil) qui contient la partie ; `prefer` l'emporte s'il la contient.
    qint64 studyOf(qint64 game, qint64 prefer = 0) const;
    // Les chapitres d'un recueil, dans l'ordre choisi (à défaut, celui de l'import).
    // Un recueil vide, à remplir chapitre par chapitre depuis l'onglet Études.
    qint64 createCollection(const QString &title);
    QVariantList sourceChapters(qint64 source, int limit = 2000) const;
    // Ajoute une partie à la fin du recueil et rend son identifiant.
    qint64 addChapter(qint64 source, const Game &game);
    // Monte (delta < 0) ou descend un chapitre ; rend faux s'il est déjà au bout.
    bool moveChapter(qint64 source, qint64 game, int delta);
    // Retire un chapitre du recueil ; la partie va à la corbeille si aucun autre recueil
    // ne la tient. Rend vrai dans ce cas.
    bool removeChapter(qint64 source, qint64 game);
    QVariantList importHistory() const;
    qint64 createImportJob(const QString &path, const QVariantMap &source = {});
    QVariantMap runImportJob(qint64 id, const std::function<bool(const ImportProgress &)> &progress = {},
                             const QString &replacement = {}, int batchSize = 250, int workers = 1);
    // Verse dans les index les positions qu'un import a déposées, triées ; en attendant, ces
    // parties sont dans les listes mais pas dans les recherches par position. Rend faux si
    // `progress` l'arrête : la suite reprendra où elle en est, à l'appel suivant.
    bool arrange(const std::function<bool(qint64 done, qint64 total)> &progress = {}, int piece = 100000);
    qint64 incomingGames() const;
    // L'index des fiches (facts.cpp), qui dispense de relire les PGN pour trier ou compter. Une
    // bibliothèque d'avant la 1.14.1 le reçoit en tâche de fond ; faux si quelqu'un devait écrire.
    bool hasFacts() const;
    bool prepareFacts(const std::shared_ptr<std::atomic_bool> &canceled);
    QVariantList importJobs() const;
    QVariantMap importJob(qint64 id) const;
    void forgetImportJob(qint64 id);
    qint64 createAnalysisJob(const QString &pgn, const QVariantMap &config, bool variations, int total,
                             qint64 gameId = 0);
    // Parmi les `count` parties les plus récentes, celles qui restent à passer en revue :
    // non supprimées et pas déjà parcourues à une profondeur au moins égale.
    QVariantList recentGamesToReview(int count, int depth) const;
    // Les parties d'un joueur qui restent à passer en revue. Mêmes règles de
    // correspondance que reviewSummary : sans cela on analyserait un lot et le tableau
    // de bord en compterait un autre.
    // Avec `engine`, aussi les parties qu'un autre moteur a déjà jugées, même plus loin.
    QVariantList gamesToReviewFor(const QStringList &names, int depth, int count = 1000,
                                  const QString &engine = {}) const;
    // Bilan agrégé des parties d'un joueur. `names` sont les pseudos sous lesquels il
    // joue : un profil en rassemble plusieurs. Seules les parties déjà passées en revue
    // comptent, et chaque note est prise du côté où le joueur se trouvait.
    QVariantMap reviewSummary(const QStringList &names) const;
    // Domaines de jeu (tactique, stratégie, conversion, défense, ouverture, finale,
    // temps) d'un joueur sur ses parties passées au moteur.
    QVariantMap skillProfile(const QStringList &names) const;
    // Toutes les parties où l'un de ces noms joue, passées en revue ou non.
    int gamesCountFor(const QStringList &names) const;
    // Même bilan, découpé par mois, du plus récent au plus ancien. Sert à comparer le
    // joueur à sa propre progression plutôt qu'à une référence extérieure.
    QVariantList reviewHistory(const QStringList &names, int months = 12) const;
    // La précision des deux camps dans ces parties, si elles sont passées en revue : id → [Blancs, Noirs].
    QVariantMap accuracies(const QList<qint64> &ids) const;
    // L'étalonnage de la force estimée : chaque camp d'une partie passée en revue, avec
    // son Elo et au moins quinze coups mesurés, donne un point (précision, Elo).
    std::vector<std::pair<double, double>> accuracyEloSamples(int limit = 20000) const;
    // Les plus récentes d'abord ; limit > 0 borne la liste (la vue n'en montre qu'une page).
    QVariantList analysisJobs(int limit = 0) const;
    // La plus ancienne tâche en attente, 0 s'il n'y en a pas.
    qint64 nextQueuedAnalysis() const;
    // Nombre de tâches en attente ou en cours.
    int pendingAnalyses() const;
    QVariantMap analysisJob(qint64 id, bool includePgn = true) const;
    QVariantList analysisResults(qint64 id, int offset = 0, int limit = 200) const;
    void setAnalysisStatus(qint64 id, const QString &status, const QString &error = QStringLiteral(""));
    void setAnalysisIdentity(qint64 id, const QVariantMap &identity);
    void recoverAnalyses();
    void forgetAnalysis(qint64 id);
    void saveAnalysisResult(qint64 id, int ordinal, int node, const QString &fen, const QVariantList &lines,
                            const QString &cacheKey = {}, bool cached = false);
    QVariantList cachedAnalysis(const QString &key) const;
    void clearAnalysisCache();
    qint64 createRepertoire(const QString &name, bool white, const Game &root,
                            const RepertoireProgress &progress = {}, qint64 model = 0);
    QVariantList repertoires() const;
    // Étiquettes libres d'une base ou d'un recueil (« sources ») ou d'un répertoire : au plus
    // douze, sans doublon à la casse près, sans virgule, quarante caractères chacune.
    void setTags(const QString &table, qint64 id, const QStringList &tags);
    static QStringList cleanTags(const QStringList &tags);
    QVariantMap repertoire(qint64 id) const;
    void renameRepertoire(qint64 id, const QString &name);
    void deleteRepertoire(qint64 id);
    void addToRepertoire(qint64 id, const Game &game, qint64 model = 0,
                         const RepertoireProgress &progress = {});
    int importRepertoireFile(qint64 id, const QString &path, const RepertoireProgress &progress = {});
    // Le même import, depuis du PGN déjà en mémoire : la couche application déplie
    // elle-même les études compressées, la décompression ne vit pas dans cette couche.
    int importRepertoirePgn(qint64 id, const QByteArray &pgn, const RepertoireProgress &progress = {});
    QVariantMap repertoireOverview(qint64 id, const std::shared_ptr<std::atomic_bool> &canceled = {}) const;
    void importRepertoire(qint64 id, const std::vector<Game> &games);
    QVariantList repertoireMoves(qint64 id, const QString &fen) const;
    // Les coups prévus ici par chaque répertoire, en une requête : {répertoire : [(uci, san)…]}.
    QHash<qint64, QList<QPair<QString, QString>>> plannedMoves(const QString &fen) const;
    void editRepertoireMove(qint64 id, const QString &fen, const QString &uci, const QString &note,
                            bool principal);
    void removeRepertoireMove(qint64 id, const QString &fen, const QString &uci);
    Game exportRepertoire(qint64 id, const RepertoireProgress &progress = {}) const;
    // `shuffled` tire une position au hasard, autre que `except` : on ne la reconnaît plus à
    // l'ordre des lignes.
    // `under` ne garde que les positions que le répertoire atteint depuis celle-ci.
    QVariantMap nextRepertoirePosition(qint64 id, bool includeFuture = false, bool shuffled = false,
                                       const QString &except = {}, const QString &under = {}) const;
    void reviewRepertoire(qint64 id, const QString &fen, bool success);
    // Les états passés d'une partie enregistrée, du plus récent au plus ancien : {id, saved}.
    QVariantList gameVersions(qint64 game) const;
    QString versionPgn(qint64 version) const;
    // Les chapitres d'une étude Lichess déjà en bibliothèque : adresse du chapitre, partie.
    QHash<QString, qint64> lichessChapters(const QString &study) const;
    // Le carnet de tournoi.
    QVariantList dueForecast(int days) const; // cartes dues ce jour-là et avant, à partir d'aujourd'hui
    QVariantList journal() const;
    qint64 saveJournalEntry(const QVariantMap &entry);
    void removeJournalEntry(qint64 id);
    // Les élèves et leurs devoirs.
    QVariantList students() const;
    qint64 saveStudent(const QVariantMap &student);
    void removeStudent(qint64 id);
    QVariantList homework(qint64 student) const;
    qint64 addHomework(qint64 student, const QString &uuid, const QString &title, const QString &due, const QVariantMap &content);
    void removeHomework(qint64 id);
    // Range les réponses d'un devoir rendu ; rend son élève, 0 si ce devoir n'est pas d'ici.
    qint64 returnHomework(const QString &uuid, const QVariantMap &answers);
    QVariantList repertoireWeaknesses(qint64 id) const;
    QVariantList repertoireGaps(qint64 id) const;
    // La part des parties de la bibliothèque qui restent dans le répertoire, en suivant à
    // chaque coup adverse les fréquences jouées et, pour soi, le premier coup préparé.
    // `chances` donne, par « clé|coup », la part des parties qui sortent par ce coup-là.
    struct RepertoirePosition {
        QString fen;
        bool whiteToMove = true;
        std::vector<std::pair<QString, QString>> moves; // coup, clé d'arrivée ; principal d'abord
    };
    struct RepertoireGraph {
        bool white = true;
        QString root; // clé de la position de départ
        QHash<QString, RepertoirePosition> positions;
    };
    RepertoireGraph repertoireGraph(qint64 id) const;
    // L'avis d'un moteur sur un coup préparé, vu de son camp, en pions.
    struct Verdict {
        QString key, fen, uci, engine, bestSan;
        double score = 0, best = 0;
    };
    // ---- La tenue d'une base (housekeeping.cpp) ----
    // Le dernier numéro de partie et de base : pris avant et après un import, ils le délimitent.
    std::pair<qint64, qint64> importMark() const;
    // Met à la corbeille les parties arrivées entre les deux ; rend leur nombre.
    int undoImport(std::pair<qint64, qint64> before, std::pair<qint64, qint64> after);
    // Des recherches enchaînées : [{join : « and », « or » ou « not », query, result, favorite,
    // position, filters}]. Rend le nombre de parties après chaque étape ; search() relit le
    // résultat par le filtre « chain ».
    QList<qint64> chainSearch(const QVariantList &steps, const std::shared_ptr<std::atomic_bool> &canceled = {}) const;
    qint64 countSearch(const QVariantMap &step, const std::shared_ptr<std::atomic_bool> &canceled = {}) const;
    // Ce qui cloche dans les en-têtes : {date, result, same, empty, elo} → {count, fixable, rows}.
    QVariantMap oddities(int limit) const;
    int fixSwappedDates();
    // {games, years, results, elo, openings, doubles} d'une base.
    QVariantMap baseReport(qint64 source) const;
    // ---- Le parcours (course.cpp) ----
    // Le rappel visé propre à un répertoire, en %, ou 0 s'il suit le réglage général.
    int repertoirePace(qint64 id) const;
    void setRepertoirePace(qint64 id, int target);
    // La ligne qui apprend le plus de coups jamais révisés, depuis la racine ou depuis `from` :
    // {id, name, white, fen, fresh, steps : [{fen, uci, san, note, mine, fresh, after}]}.
    QVariantMap lineToLearn(qint64 id, const QString &from = {}) const;
    // Les coups souvent manqués, tous répertoires mêlés : [{repertoire, name, fen, missed, reviews, white, answers}].
    QVariantList hardPositions(int limit) const;
    // Repousse toutes les révisions de `days` jours, le retard étalé au retour ; négatif : les ramène.
    void pauseReviews(int days);
    // Des parties gagnées par de forts joueurs dans les ouvertures de ces noms, de leur couleur.
    QVariantList modelGames(const QStringList &names, int limit) const;
    // Les puzzles de cette tranche dont la solution laisse un avantage à convertir : [{fen, solution}].
    QVariantList winningPuzzles(int from, int to, const QString &theme, int limit) const;
    // Le classement récent en ligne, d'après les parties passées en bilan : {elo, rapid, games}.
    QVariantMap reviewedLevel(const QStringList &names) const;
    void logRepertoire(qint64 id, int kind, int count, const QString &fen, const QString &san);
    void keepVerdict(qint64 repertoire, const Verdict &verdict);
    std::vector<Verdict> unjudgedMoves(qint64 repertoire, const QString &engine) const;
    // Les coups jugés par un autre moteur, ou par une autre version : à rejuger.
    int outdatedVerdicts(const QString &engine) const;
    QHash<QString, double> repertoireReach(const RepertoireGraph &graph, const QHash<qint64, QHash<QString, int>> &played) const;
    // {rows : [{kind, fen, uci, san, chance, …}], counts, judged, moves, engine} ; `kind` est
    // « refuted », « changed », « forgotten », « missing » ou « rare ».
    QVariantMap repertoireExam(qint64 id) const;
    // Les positions du répertoire à revoir avant de jouer ces noms : [{fen, chance, sans, path, answers}].
    QVariantList likelyPositions(qint64 repertoire, const QStringList &names, int most = 10) const;
    // Ses lignes, de la plus fréquente à la plus rare : {root, coverage, cut, gaps (repertoireGaps),
    // lines : [{sans, moves, fen, chance, due, missed, reserve (passe par un second choix)}]}.
    QVariantMap repertoirePlan(qint64 id) const;
    // Les autres ordres de coups qui mènent à ses positions : [{fen, moves, sans, count, total, game}].
    QVariantList moveOrders(qint64 id, int most = 30) const;
    // Les réponses préparées que les adversaires de ces noms n'ont jamais jouées malgré l'occasion :
    // [{fen, uci, san, sans, occasions, cards (révisions en moins), count, total}].
    QVariantList neverMet(qint64 id, const QStringList &names, int most = 60) const;
    // Passe ce coup et ses suites dans le répertoire `name` ; rend les positions retirées.
    int setAside(qint64 id, const QString &fen, const QString &uci, const QString &name);
    // Un second choix par position fréquente : [{fen, chance, main, second : {uci, san, games, score}, ready}].
    QVariantList backupMoves(qint64 id, int most = 40) const;
    int borrowMoves(qint64 into, qint64 from, const QString &fen);
    // Par jour : [{day, added, removed, changed, changes : [{kind (1, -1, 0), fen, san}]}].
    QVariantList repertoireHistory(qint64 id, int days = 365) const;
    // La suite la plus jouée au-dessus de cet Elo moyen : [{uci, san, count, white, draw, black, total}].
    QVariantList strongLine(const QString &fen, int elo, int plies = 12) const;
    // Une question libre à ses parties : deux critères croisés (« colour », « speed », « opening »,
    // « strength », « year », « month », « weekday », « hour », « length », « ending »), {rows, columns : valeurs,
    // cells : [[{games, score, performance, accuracy}]]}. Un second critère vide donne une colonne.
    QVariantMap crossStats(const QStringList &names, const QString &rows, const QString &columns, const StatsFilter &filter = {}) const;
    // Les parties à montrer, d'après leur bilan : [{id, white, black, date, result, interest, reasons}].
    // Sans nom, toute la bibliothèque.
    QVariantList interestingGames(const QStringList &names, int most = 100) const;
    // Le dernier Elo connu de l'un de ces noms, 0 sinon.
    int recentElo(const QStringList &names) const;
    qint64 lastGameId() const;
    // Range des bases dans un dossier, « Tournois/2026 » ; vide : plus de dossier.
    void setFolder(const QVariantList &sources, const QString &folder);
    // Rend au disque la place des parties effacées. Rend les tailles avant et après.
    std::pair<qint64, qint64> compact();
    // Marque-pages : {id, name, fen, game, path}. `game` vaut 0 sans partie enregistrée.
    QVariantList bookmarks() const;
    QVariantMap bookmark(qint64 id) const;
    void addBookmark(const QString &name, const QString &fen, qint64 game, const QStringList &path);
    void removeBookmark(qint64 id);
    // Pour chaque joueur suivi {name, site, since} : combien de parties de lui sont entrées
    // depuis `since`, et sous quelles graphies. Seules les parties récentes sont lues.
    QVariantList gamesSince(const QVariantList &players) const;
    struct Coverage {
        double covered = 1;
        QHash<QString, double> chances;
    };
    Coverage repertoireCoverage(qint64 id) const;
    // Deux répertoires position par position : combien de positions chacun a en propre,
    // combien ils partagent, et celles où ils ne préparent pas les mêmes coups.
    QVariantMap compareRepertoires(qint64 first, qint64 second) const;
    // L'écart entre un répertoire et les parties réellement jouées : combien de parties y
    // sont entrées, dans combien le joueur a quitté sa propre préparation, et où. Personne
    // d'autre ne peut le dire : il faut le répertoire et le corpus du joueur au même endroit.
    QVariantMap repertoireGap(qint64 repertoire, const QStringList &names, int limit = 50,
                              const std::shared_ptr<std::atomic_bool> &canceled = {},
                              bool opponent = false) const;
    void exportSource(QIODevice &output, qint64 source) const;
    // Les parties d'une base (0 : toute la bibliothèque) dans une base SCID ou ChessBase.
    // `progress` reçoit le nombre de parties lues et arrête tout en rendant faux. Renvoie
    // celles que le format ne sait pas dire.
    int exportTo(BaseWriter &writer, qint64 source, const std::function<bool(int)> &progress = {}) const;
    Game load(qint64 id) const;
    QVariantList search(const QString &query = {}, const QString &result = {}, bool favorite = false,
                        const QString &position = {}, bool trash = false, const QVariantMap &filters = {},
                        const std::shared_ptr<std::atomic_bool> &canceled = {}) const;
    QVariantMap stats() const;
    // Le tableau croisé du tournoi d'une partie : les parties du même événement, la même
    // année quand la date la donne. Plus de 3 000 parties : refusé, ce n'est plus un
    // tournoi (« Rated blitz game » de Lichess). Voir crosstable.h ; ajoute « event ».
    QVariantMap tournament(qint64 gameId) const;
    // Les tournois de la bibliothèque (événement et année), les plus récents d'abord :
    // [{event, year, games, players, elo (moyen, 0 si inconnu), gameId (pour le tableau)}].
    // `text` filtre le nom, sans casse.
    QVariantList tournaments(const QString &text = {}, int limit = 500) const;
    // Les écritures d'un même joueur (field « player ») ou d'un même tournoi (« event »)
    // regroupées : [{names : [{name, games}], games}], les plus jouées d'abord.
    QVariantList nameVariants(const QString &field, int limit = 300) const;
    // Les noms déjà employés, du plus au moins fréquent (« player », « event », « site »,
    // « annotator ») : de quoi compléter la saisie.
    NameList nameList(const QString &field, int limit = 100000) const;
    // Le nombre de parties de chaque joueur demandé, toutes graphies voisines réunies. Une
    // seule lecture de la base, quel que soit le nombre de noms.
    QHash<QString, qint64> gamesOf(const QStringList &players) const;
    // La roue d'un répertoire : un secteur par coup, large comme le nombre de lignes qui en
    // partent. [{depth, from, span, san, line (coups UCI), due (part à revoir, 0 à 1)}]
    QVariantList repertoireWheel(qint64 id, int depth = 8) const;
    // Réécrit `from` en `to` dans les colonnes et l'en-tête PGN ; rend le nombre de parties.
    qint64 renameName(const QString &field, const QString &from, const QString &to);
    QVariantList explorer(const QString &position) const;
    // Dossier d'une position : ce que la bibliothèque sait de ce qui s'y joue. Les coups
    // avec leur score, le même découpage par force des joueurs — un coup qui réussit chez
    // les amateurs et disparaît au-dessus de 2300 ne se voit pas autrement — et les
    // parties les mieux classées qui y sont passées.
    // `speeds` : les cadences gardées (bullet, blitz, rapid, classical, correspondence), ou
    // toutes. Il y a aussi `years` (parties et résultats par année) et `pioneers`, les
    // premières parties datées à être passées par là.
    QVariantMap openingReport(const QString &fen, int models = 6,
                              const std::shared_ptr<std::atomic_bool> &canceled = {},
                              const QStringList &speeds = {}) const;
    // Les trajets habituels des pièces depuis une position : pour chaque pièce, le chemin que
    // les `limit` parties les mieux classées lui ont fait suivre (routes.cpp).
    QVariantMap pieceRoutes(const std::string &fen, int limit = 300,
                            const std::shared_ptr<std::atomic_bool> &canceled = {}) const;
    QVariantList positionStatistics(const QString &fen, const QVariantMap &filters = {},
                                    const std::shared_ptr<std::atomic_bool> &canceled = {}) const;
    void favorite(qint64 id, bool value);
    // Les médailles d'une partie, comme dans ChessBase : un bit par médaille, voir
    // Main.qml (meilleure partie, nouveauté, sacrifice…).
    void setMedals(qint64 id, int medals);
    // Les parties qui ont atteint ce matériel, par résultat : les probabilités de finale.
    QVariantMap materialResults(qint64 code) const;
    // Les dernières parties (au plus `limit`) dont la ligne principale finit sur un mat.
    std::vector<Game> gamesEndingInMate(int limit) const;
    void trash(qint64 id, bool value);
    void collection(qint64 id, const QString &value);
    // Étiquette chaque partie avec le nom de famille de son ouverture, d'après la table
    // ECO fournie par l'appelant. Renvoie le nombre de parties rangées.
    int groupByOpening(const QVariantMap &labels, const RepertoireProgress &progress = {});
    // Donne son code ECO à chaque partie qui n'en a pas. `ecoByPosition` associe la clé
    // de position (son empreinte Zobrist, en texte) au code : la table vient de
    // l'appelant, qui seul a la ressource. Renvoie le nombre de parties classées.
    // La même table, donnée une fois pour toutes : les parties écrites ensuite reçoivent leur
    // code en entrant, sans qu'il faille les réécrire toutes après un grand import.
    static void useOpeningCodes(const QVariantMap &ecoByPosition);
    int classifyOpenings(const QVariantMap &ecoByPosition, const RepertoireProgress &progress = {});
    QByteArray exportPgn() const;
    void exportPgn(QIODevice &output) const;
    void validateOutputPath(const QString &path) const;
    void backup(const QString &path, const std::atomic_bool *canceled = nullptr);
    // Ce que SQLite doit savoir des tables pour prendre le bon index : sans cela, chercher les
    // parties d'un joueur relit toute la base. À refaire quand elle a beaucoup grossi.
    bool needsStatistics() const;
    void updateStatistics();
    void reloadStatistics(); // celles qu'une autre connexion vient d'écrire
    // Rapide : la structure du fichier seule, sans recouper chaque index avec sa table — vingt fois
    // plus court sur une grande base, et assez pour une copie.
    QString integrity(const std::shared_ptr<std::atomic_bool> &canceled = {}, bool quick = false) const;
    // Puzzle bank: insert ignores references already present; returns the number added.
    int addPuzzles(const std::vector<Puzzle> &puzzles);
    // An unsolved puzzle near `rating` (± spread), optionally of a theme and a source.
    // Un puzzle manqué revient : le lendemain, puis trois et sept jours après chaque
    // réussite. Trois réussites de suite, et il est tenu pour acquis. Rend le plus ancien
    // puzzle dû, ou rien. `now` ne sert qu'aux tests.
    QVariantMap duePuzzle(const QString &theme = {}, const QString &source = {},
                          const QDateTime &now = QDateTime::currentDateTimeUtc()) const;
    int duePuzzles(const QDateTime &now = QDateTime::currentDateTimeUtc()) const;
    QList<qint64> puzzlesToReview(const QDateTime &now) const;
    QVariantMap nextPuzzle(int rating, int spread = 150, const QString &theme = {},
                           const QString &source = {}) const;
    // Une série fixe pour la méthode Woodpecker : `count` puzzles tirés au hasard près de
    // `rating`, puis un puzzle par son identifiant.
    QList<qint64> pickPuzzles(int count, int rating, int spread = 200, const QString &theme = {},
                              const QString &source = {}) const;
    QVariantMap puzzle(qint64 id) const;
    void recordPuzzle(qint64 id, bool success, double seconds, int ratingAfter, const QDateTime &at = QDateTime::currentDateTimeUtc());
    QVariantMap puzzleStats() const;
    // Une série au choix : un des thèmes, une origine, un niveau, une longueur en coups du joueur
    // (0 : toutes), déjà manqués, portant une étiquette personnelle.
    QList<qint64> choosePuzzles(const PuzzleWish &wish, int count) const;
    // Les puzzles qui ressemblent le plus à celui-là, hors de ses propres parties.
    QList<qint64> twinPuzzles(qint64 puzzle, int count) const;
    qint64 lastMissedPuzzle() const; // à défaut, la dernière faute tirée de ses parties ; 0 : rien
    QList<qint64> puzzleIds(const QStringList &refs) const; // dans l'ordre demandé, sans les absents
    // Des tentatives faites ailleurs ; une même tentative relue ne compte qu'une fois.
    int addAttempts(const std::vector<PuzzleAttempt> &attempts);
    QVariantMap puzzleNote(qint64 puzzle) const; // {note, tags}, vide s'il n'y en a pas
    void savePuzzleNote(qint64 puzzle, const QString &note, const QStringList &tags);
    QVariantList puzzleTags() const; // [{tag, count}]
    // Une faute commise pressé par la pendule : {fen, solution, played, seconds, game, ply, …}.
    QVariantMap hurriedPosition() const;
    // Une séance d'exercice, puis par exercice : {kind, count, best, pace, rows}.
    void recordExercise(const QString &kind, double score, int total, double seconds);
    QVariantList exerciseRecords() const;
    // Le temps de travail par domaine, et par semaine : [{monday, seconds, areas}].
    void addWork(const QString &area, int seconds, const QDate &day = QDate::currentDate());
    QVariantList workByWeek(int weeks, const QDate &today = QDate::currentDate()) const;
    // Les fautes de ces joueurs dans les bilans terminés, rendues en exercices « mine » : une
    // faute déjà connue compte une fois de plus au lieu de se doubler. {games, found, again}.
    QVariantMap harvestMistakes(const QStringList &names, int budget = 200);
    // Marque « peersFind » les fautes que les joueurs de son niveau évitent, « peersMiss » les
    // autres. `found` reçoit la position et le bon coup ; `stop` garde ce qui est déjà jugé.
    void labelPeers(const std::function<bool(const QString &fen, const QString &uci)> &found, const std::atomic_bool &stop,
                    int budget = 500);
    // La partie d'où vient un exercice : {game, ply, played, white, black, date, times}.
    QVariantMap puzzleOrigin(qint64 puzzle) const;
    // Où ces fautes se commettent : {tag, count, left} par thème, le plus fréquent d'abord.
    QVariantList mistakeThemes() const;
    // Les mêmes en PGN : la position, la solution, et le coup joué en commentaire.
    QByteArray mistakesPgn() const;
    // Un coup joué dans une partie déjà analysée, à juger avant de voir la réponse : une fois
    // sur deux une vraie faute, l'autre fois un bon coup. Sans nom, toutes les parties
    // analysées conviennent. Vide si aucun bilan n'en contient.
    QVariantMap moveToJudge(const QStringList &names, bool blunder) const;
    // Les familles d'ouvertures des puzzles Lichess, des plus fournies aux plus rares :
    // [{tag, count, success, attempts}].
    QVariantList puzzleOpenings() const;
    // Le puzzle du jour : le même pour tout le monde à une date donnée, pris dans la base
    // Lichess entre 1400 et 2200.
    QVariantMap dailyPuzzle(const QDate &day) const;
    // First main-line move no other game of the library played from that position.
    // `self` is the game's own library id (its moves are not counted), 0 if unsaved.
    QVariantMap novelty(const Game &game, qint64 self = 0) const;
    // Les nouveautés des forts joueurs parmi les `scanned` dernières parties arrivées : une
    // position jouée au moins `known` fois, puis un coup que personne n'avait joué. Celles qui
    // passent par `prepared` (clés de positions d'un répertoire) viennent d'abord.
    QVariantList recentNovelties(int minElo, int scanned, int known, const QSet<QString> &prepared,
                                 const std::atomic_bool *cancel = nullptr) const;
    QList<qint64> eventGames(const QString &event) const; // les parties d'un tournoi, par son nom exact
    // Writes the library's opening statistics as a Polyglot book, weighted by games played,
    // keeping moves played at least `minGames` times. Returns the number of entries.
    int exportPolyglot(const QString &path, int minGames = 2) const;
    void addCard(const QString &title, const QString &fen, const QString &moves);
    QVariantList cards() const;
    void review(qint64 id, bool success);
    void deleteCard(qint64 id);
    QVariantList players() const;
    QVariantMap player(const QString &name) const;
    // Le répertoire d'un joueur, tiré de ses parties : ses lignes régulières sur les
    // `plies` premiers demi-coups, avec les Blancs et avec les Noirs (nombre et score), et
    // l'évolution de ses premiers choix année par année.
    QVariantMap playerRepertoire(const QString &name, int plies = 8, int lines = 6) const;
    QVariantMap playerRepertoire(const QStringList &names, int plies = 8, int lines = 6) const;
    // La dernière partie entre ces deux joueurs depuis cette date, `white` : le premier a les
    // Blancs ; {id, date, points}, ou rien.
    // Leurs dernières rencontres, toutes couleurs : [{id, date, white, points}].
    QVariantList meetings(const QStringList &mine, const QStringList &his, int limit) const;
    QVariantMap latestDuel(const QStringList &mine, const QStringList &his, bool white, const QString &since) const;
    // Préparer un adversaire (opponent.cpp). Les graphies de son nom dans la bibliothèque ;
    // ses parties rattachées à une base (créée au besoin), dont on rend l'identifiant ; ses
    // coups à la position atteinte par `path` (coups UCI depuis le départ) quand il a la
    // couleur `white` : {fen, games, score, hisTurn, moves : [{uci, san, games, score, last}]} ;
    // les ouvertures (ECO) où il marque moins de 40 % sur au moins `minimum` parties.
    // Deux joueurs face à face : {first, second, wins, draws, losses, meetings, openings}.
    QVariantMap duel(const QString &first, const QString &second) const;
    QVariantMap yearReview(const QStringList &names, int year) const;
    QStringList playerSpellings(const QString &name) const;
    qint64 collectPlayerGames(const QVariantMap &source, const QStringList &names);
    // Les coups joués depuis une position, restreints à certains joueurs ou à une tranche
    // d'Elo. `sample` borne les parties lues : au premier coup, toute la base y passe.
    struct TreeFilter {
        QStringList names;         // vide : tout le monde
        int side = 0;              // les parties où ces joueurs ont les Blancs (1), les Noirs (-1), ou les deux
        int eloMin = 0, eloMax = 0; // moyenne des deux joueurs ; 0 : sans borne
        int sample = 40000;
    };
    QVariantList filteredTree(const QString &fen, const TreeFilter &filter) const;
    QVariantMap opponentTree(const QStringList &names, bool white, const QStringList &path) const;
    // Son classement moyen sur ses dernières parties classées ; 0 s'il n'en a aucune.
    int recentRating(const QStringList &names, int games = 20) const;
    // Les lignes jouées par ces joueurs dans une ouverture (code ECO, ou son préfixe) : chaque
    // ligne suit les coups tant qu'assez de parties les partagent, avec sa fréquence, son
    // score et une partie pour l'ouvrir. Une ligne par couleur et par embranchement.
    QVariantList openingLines(const QStringList &names, const QString &eco, int maxPlies = 16) const;
    QVariantList opponentWeaknesses(const QStringList &names, int minimum = 5) const;
    // Le dossier contre `his`, quand `mine` a les Blancs ou non (forecast.cpp) : scénarios probables,
    // plan de partie, points forts et faibles corrigés de l'Elo, changements, forme et pendule.
    // Les écarts (`gap`) sont en points pour cent parties, ramenés vers zéro quand il y en a peu.
    QVariantMap preparation(const QStringList &his, const QStringList &mine, bool white, const PrepFilter &filter, const QDate &today) const;
    // Statistiques personnelles (stats.cpp) : {cadences : [{cadence, games, score, rating,
    // recent, date}], openings : [{eco, games, score, performance}], weeks : [{weeksAgo,
    // games}] sur douze semaines jusqu'à `today`}.
    // `openings` porte aussi `leaks`, celles qui coûtent le plus de points, et `endings` la
    // façon dont les parties finissent, par cadence.
    QVariantMap personalStats(const QStringList &names, const QDate &today, const StatsFilter &filter = {}) const;
    // Ce que vaut une tranche de ses parties : résultats, Elo, performance, jours joués, plus
    // belle victoire, ouvertures par couleur et, pour celles passées au moteur, précision par
    // phase, fautes, conversion, défense et finales. De quoi en comparer deux.
    QVariantMap sliceReport(const QStringList &names, const GameSlice &slice) const;
    // Le PGN des dernières parties d'un joueur (et s'il avait les Blancs), puis un
    // échantillon de toute la bibliothèque : de quoi mesurer son style et le comparer.
    QList<QPair<QString, bool>> playerPgns(const QStringList &names, int limit) const;
    QStringList samplePgns(int limit) const;
    // Des parties d'au moins `plies` demi-coups prises au hasard, sans parcourir la table.
    QStringList recentPgns(int count) const; // les dernières parties entrées
    QStringList randomPgns(int count, int plies) const;
    // Une partie au hasard dont les deux Elo sont connus ; 0 s'il n'y en a pas.
    qint64 randomRatedGame() const;
    // La partie du jour : la même toute la journée, décisive et de bon niveau.
    qint64 gameOfDay(const QDate &day) const;
    // Exercices, révisions et bilans par jour (« 2026-12-23 » → nombre), depuis `first`.
    QHash<QString, int> activityByDay(const QDate &first) const;
    int reviewedGames() const;
    // Les parties l'une après l'autre, jusqu'à ce que `visit` rende faux : celles de ces joueurs,
    // la plus récente d'abord, ou, sans nom, toute la base à partir d'une partie au hasard.
    struct ScannedGame {
        qint64 id = 0;
        QString pgn, white, black, result;
        int elo = 0; // la somme des deux
    };
    void scanGames(const QStringList &names, const std::function<bool(const ScannedGame &)> &visit) const;
    // Les parties ajoutées après `after` (par identifiant croissant), de ces joueurs si la
    // liste n'est pas vide.
    QList<qint64> gameIdsAfter(qint64 after, const QStringList &names, int limit) const;
    // Ses parties à la pendule, sous l'un de ces noms, pour tournamentLog et performanceReport.
    std::vector<LogGame> boardGames(const QStringList &names) const;
    // L'usage de la pendule par cadence (voir t64::ClockUse). Les parties pas encore lues
    // le sont une fois, gardées dans clock_stats ; au plus `budget` par appel.
    QVariantMap clockReport(const QStringList &names, int budget = 5000);
    // Où ce joueur marque plus ou moins que d'habitude, par structure de pions et par type de
    // position (terrains.h) : {games, unread, score, rows, strengths, weaknesses}. L'écart tient
    // compte de l'Elo des adversaires. Les parties pas encore classées le sont, `budget` par appel.
    QVariantMap terrainReport(const QStringList &names, int budget = 20000,
                              const std::atomic_bool *stop = nullptr);
    // Ses finales par type (endings.h) : {games, reached, rows:[{type, games, score, better,
    // conversion, worse, saves, elo, low, high, lost, samples}]}.
    // Les parties de ces noms qui partagent le plus long début avec celle-ci, la plus proche d'abord :
    // [{id, white, black, date, result, event, mine (avec les Blancs), shared (demi-coups communs)}].
    QVariantList twinGames(qint64 id, const QStringList &names, int limit = 40) const;
    // Le bilan d'un lot quelconque (briefs.cpp). Avec des noms, les précisions sont celles de ce
    // joueur, et `score` son résultat ; sans, celles des deux camps.
    QVariantMap batchReport(const QList<qint64> &ids, const QStringList &names) const;
    QVariantMap endingReport(const QStringList &names, const std::shared_ptr<std::atomic_bool> &canceled = {}) const;
    // Les `weeks` dernières semaines (lundi à dimanche, la plus ancienne d'abord) : parties,
    // score, précision et gaffes par partie au moteur, part de zeitnot, exercices réussis.
    // Une mesure sans donnée de la semaine vaut null.
    QVariantList weeklyProgress(const QStringList &names, const QDate &today, int weeks);
    // Les défaites passées au moteur et ce qui les a décidées (t64::SideFindings) : causes,
    // mats manqués, abandons prématurés, avec les parties en cause pour y aller voir.
    QVariantMap lossFindings(const QStringList &names) const;
    // Cartes de chaleur du joueur, par couleur : 64 compteurs (a1 d'abord) pour ses fautes
    // (`errors`), ses pièces perdues (`losses`) et son roi maté (`mated`), et `games`, le
    // nombre de parties passées au moteur qui les nourrissent.
    QVariantMap squareHeatmaps(const QStringList &names) const;
    // Les parties où le joueur a eu une position gagnante sans la gagner, avec la dernière
    // position où il la tenait encore : [{id, ply, white, opponent, date, chances}].
    QVariantList wastedWins(const QStringList &names, int limit = 50) const;
    // L'inverse : les parties perdues à un moment et pourtant nulles ou gagnées, avec leur pire
    // position, même forme.
    QVariantList savedGames(const QStringList &names, int limit = 50) const;
    // Relève ces positions pour les bilans d'avant leur apparition, tant que leurs évaluations
    // sont encore gardées.
    void fillWinningPositions();
    // Les premiers coups SAN d'un texte PGN, sans commentaires ni variantes : de quoi
    // grouper des parties par ligne sans les rejouer.
    static QStringList openingMoves(const QString &pgn, int plies);
    // L'explorateur de plans : manœuvres et ruptures jouées depuis cette structure de pions,
    // dans les `limit` parties les mieux classées qui l'ont eue (plans.cpp).
    QVariantMap plans(const std::string &fen, int limit = 400,
                      const std::shared_ptr<std::atomic_bool> &canceled = {}) const;
    // Les positions semblables : même matériel et même camp au trait, les plus proches case
    // par case de `fen` (un pion déplacé compte double), une par partie, parmi les
    // `candidates` parties les mieux classées où ce matériel a paru (plans.cpp).
    QVariantList similarPositions(const std::string &fen, int limit = 30, int candidates = 1500,
                                  const std::shared_ptr<std::atomic_bool> &canceled = {}) const;
    QVariantList duplicates() const;
    // Fusionne les doublons : même ligne principale, mêmes joueurs, même résultat. La partie
    // la plus annotée reste ; les autres lui apportent commentaires, variantes et en-têtes
    // manquants, puis passent à la corbeille. Rend {groups, removed}.
    // Recopie ce qui se lit encore de `source` dans une base neuve `target`, puis en
    // recalcule les index (repair.cpp). Rend {games, rows, lost, integrity}.
    static QVariantMap salvage(const QString &source, const QString &target,
                               const std::function<bool(int)> &progress = {});
    // Compare la bibliothèque à une autre base Trait64, partie par partie (même suite de
    // coups) : {mine, theirs, common, onlyMine, onlyTheirs, players : les joueurs les plus
    // présents parmi les parties qui manquent ici}.
    QVariantMap compareWith(const QString &other) const;
    QVariantMap mergeDuplicates(const std::function<bool(int)> &progress = {});
    // Parties encore sans clés stratégiques : celles d'avant le schéma 15, à réindexer.
    int gamesWithoutThemes() const;
    // `plies` change la profondeur de l'arbre (20, 40 ou 60 demi-coups) ; 0 la garde.
    int rebuildIndexes(const std::function<bool(int)> &progress = {}, int plies = 0);
    int indexPlies() const { return plies_; }
    void readIndexDepth(); // après un changement fait par une autre connexion
    QString path() const { return path_; }
    // Demi-coups de la ligne principale dont chaque position est indexée. Au-delà, une
    // partie se retrouve par son matériel et ses pions, puis en étant rejouée.
    static constexpr int indexedPlies = 40; // sauf réglage contraire de la bibliothèque
    // Cache de pages d'une connexion ordinaire. Celui de SQLite, 2 Mo, fait relire le
    // disque à chaque recherche dès que la bibliothèque compte quelques milliers de parties.
    static qint64 materialCode(std::string_view fen);
    static qint64 materialCode(const QString &pieces);
    // Placement partiel : « Ke1 Pd4 pd5 » — une lettre de pièce (majuscule pour les
    // Blancs, comme dans une FEN) et sa case. Rend, par case de 0 (a8) à 63 (h1) dans
    // l'ordre d'une FEN, la pièce exigée ou 0 ; lève une erreur si le texte ne se lit pas.
    static std::array<signed char, 64> parsePlacement(const QString &text);
    static bool placementMatches(const std::array<signed char, 64> &wanted, std::string_view fen);

  private:
    QVariantList turnedGames(const QString &table, const QString &results, const QStringList &names, int limit) const;
    QHash<QString, qint64> headerCounts(const QString &header, int newest = 0) const;
    bool enhanced_ = false, fts_ = false;
    bool keyed_ = false; // schema 8: positions indexed by Zobrist key, not FEN text
    void upgradeV8(int originalVersion);
    void createPuzzleTables();
    void createExerciseTables();
    void createCourseTables();
    static qint64 hashKey(const std::string &fen);
    static qint64 pawnsKey(const std::string &fen);
    static qint64 nodeKey(const Node &node) { return node.hash ? qint64(node.hash) : hashKey(node.fen); }
    void upgradeV3(int originalVersion);
    void upgradeV4(int originalVersion);
    void upgradeV5(int originalVersion);
    void upgradeV6(int originalVersion);
    void upgradeV7(int originalVersion);
    void upgradeV9(int originalVersion);
    void upgradeV10(int originalVersion);
    void upgradeV11(int originalVersion);
    void upgradeV12(int originalVersion);
    void upgradeV13(int originalVersion);
    void upgradeV14(int originalVersion);
    void upgradeV15(int originalVersion);
    void upgradeV16(int originalVersion);
    void upgradeV17(int originalVersion);
    void upgradeV18(int originalVersion);
    void upgradeV19(int originalVersion);
    void upgradeV20(int originalVersion);
    void upgradeV21(int originalVersion);
    QVariantMap computeOpeningReport(qint64 key, int models, const std::shared_ptr<std::atomic_bool> &canceled,
                                     const QString &speeds) const;
    // La cadence des parties passées par cette position, lue une fois (speeds.cpp).
    void readSpeeds(qint64 key, const std::shared_ptr<std::atomic_bool> &canceled) const;
    static QString speedClause(const QStringList &speeds);
    // Schéma 12 : index allégé. Voir lightindex.cpp.
    bool light_ = false;
    // Voir incoming.cpp : un import dépose ses positions au lieu de les ranger une à une.
    bool incoming_ = false;
    void createIncomingTables();
    void createSmallFacts();
    QString facts() const;
    static bool onlyFacts(const QString &text);
    static qint64 incomingLimit();
    bool arrangeInterrupted() const;
    mutable int importing_ = 0; // ImportCache en cours : le premier règle, le dernier rétablit
    struct ImportCache {
        const Database &db;
        explicit ImportCache(const Database &d);
        ~ImportCache();
        ImportCache(const ImportCache &) = delete;
        ImportCache &operator=(const ImportCache &) = delete;
        static qint64 cacheMegabytes();
    };
    // Tout ce qu'une partie écrit dans la base, calculé sans la base : l'import le prépare sur
    // ses fils de lecture, et le fil d'écriture ne fait plus que des requêtes.
    struct Prepared {
        QStringList tags; // White, Black, Event, Date, Result, ECO, Site, Round
        QString pgn, digest, fingerprint;
        int whiteElo = 0, blackElo = 0, plies = 0;
        unsigned themes = 0;
        struct Move {
            qint64 key;
            QString uci, san;
        };
        std::vector<Move> moves;
        std::vector<std::pair<int, qint64>> variations;
        std::map<std::pair<qint64, qint64>, bool> signatures;
        std::set<qint64> materials;
        // Les mêmes lignes en JSON, pour un import : voir incoming.cpp.
        QString packedMoves, packedSignatures, packedMaterials;
        void pack();
        bool excluded = false, unreadable = false, empty = false;
    };
    qint64 rowCount(const char *table) const; // d'une table temporaire
    int plies_ = indexedPlies;
    static Prepared prepare(const Game &game, int plies);
    // La partie d'un PGN, prête à écrire ; illisible ou écartée, elle le dit au lieu de lever.
    static Prepared prepareRecord(const std::string &pgn, const std::function<bool(const Game &)> &excluded, int plies);
    qint64 write(const Prepared &game, qint64 id, const QString &collection, const Game *legacy = nullptr);
    void saveLegacyIndex(const Game &game, qint64 id);
    void indexGame(const Prepared &game, qint64 id, bool existing);
    void forgetSignatures(const Prepared &game, qint64 id);
    void packSignatures();
    void retireOpeningStats(qint64 id);
    void creditOpeningStats(qint64 id);
    qint64 changeMark() const;
    bool collectPositionMatches(const QString &fen, const std::shared_ptr<std::atomic_bool> &canceled) const;
    // Aucun index ne répond à « ces pièces sur ces cases » : les parties sont rejouées
    // toutes, une fois par motif, et la liste est gardée tant que la base ne change pas.
    void collectPlacementMatches(const QString &pattern,
                                 const std::shared_ptr<std::atomic_bool> &canceled) const;
    // De même pour une requête CQL (cql.h), variantes comprises.
    void collectCqlMatches(const QString &query, const std::shared_ptr<std::atomic_bool> &canceled) const;
    // La partie commune : rejoue la bibliothèque une fois par `key`, garde les parties où
    // `matches` accepte une position, et les range dans la table temporaire `table`.
    void collectReplayMatches(const QString &key, const char *table,
                              const std::function<bool(const Game &)> &matches,
                              const std::shared_ptr<std::atomic_bool> &canceled,
                              const std::function<bool(std::string_view)> &possible = {}) const;
    static constexpr int sparseMatches = 20000;
    QSqlQuery &statement(const QString &text) const;
    QString namedEvent(const QString &event) const;
    void bindEvent(QSqlQuery &q, QString event) const;
    mutable std::map<QString, QSqlQuery> statements_;
    mutable bool lateValid_ = false, lateSparse_ = false;
    mutable qint64 lateKey_ = 0, lateState_ = 0;
    void writeAnalysisStatus(qint64 id, const QString &status, const QString &error);
    // Calcule et enregistre le bilan chiffré d'une analyse menée à son terme.
    void keepVersion(qint64 id, const QString &digest);
    void recordGameReview(qint64 job, qint64 game, int depth, const QString &engine);
    QHash<int, MoveVerdict> jobVerdicts(qint64 job) const;
    std::pair<int, int> harvestGame(qint64 job, qint64 game, bool white);
    void labelCauses(); // pourquoi chaque faute : le temps, l'ouverture, la finale ou le calcul
    void writeLabels(const std::vector<std::pair<qint64, QString>> &labelled);
    qint64 registerSource(const QVariantMap &source);
    void linkSource(qint64 source, qint64 game);
    void recordImport(qint64 source, const QString &file, const QString &digest, int processed, int added);
    QString connection_, path_;
    QSqlDatabase db_;
    void sql(const QString &query) const;
    void lockFor(const QString &name) const;
    // Tout ou rien, et une seule écriture sur le disque au lieu d'une par requête.
    void together(const QString &name, const std::function<void()> &work) const;
};
} // namespace t64

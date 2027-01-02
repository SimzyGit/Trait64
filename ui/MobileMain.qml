// SPDX-License-Identifier: AGPL-3.0-or-later
// L'interface téléphone et tablette : cinq onglets au pouce (accueil, jouer, échiquier, parties,
// entraînement), une loupe qui trouve toute fonction par son nom, et les mêmes fenêtres que sur
// l'ordinateur, en plein écran. Chargée sous Android, ou avec T64_MOBILE=1.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

ApplicationWindow {
    id: win
    objectName: "mobileWindow"
    visible: true
    width: 412
    height: 860
    title: "Trait64"
    function rehearseOpening(eco, white) { maiaDialog.load().prepare(eco, white); maiaDialog.open() }
    readonly property var prefs: controller.preferences
    readonly property color accent: prefs.accentColor
    readonly property real textScale: (prefs.fontScale || 1) * (prefs.uiScale || 1)
    property int page: 0 // 0 accueil, 1 jouer, 2 échiquier, 3 parties, 4 entraînement
    property string widgetShown: "" // ce que le widget affiche déjà : ne le réécrire que s'il change
    property bool preloadDialogs: false // lu par LazyDialog : les fenêtres se créent à la demande
    property string promotionPrefix: ""
    readonly property alias plan: dayPlan
    color: prefs.background
    font.family: prefs.fontFamily
    font.pixelSize: Math.round(14 * textScale)
    palette: paint
    UserPalette { id: paint; onChanged: Qt.callLater(win.repaint) }
    function repaint() { palette = paint }

    // ---- Toutes les fonctions, en un seul endroit ----
    // Les pages y prennent leurs tuiles et la loupe y cherche : une ligne ici suffit pour
    // qu'une fonction existe sur le téléphone.
    readonly property var tools: [
        {key: "play", group: "", icon: "play", title: qsTr("Jouer"), detail: qsTr("Un adversaire à votre niveau"), run: () => win.page = 1},
        {key: "import", group: "", icon: "import", title: qsTr("Importer"), detail: qsTr("PGN, comptes, diagramme"), run: () => win.openImport()},
        {key: "session", group: "train", icon: "training", title: qsTr("Séance de 20 minutes"), detail: qsTr("Préparée pour vous"), run: () => { if (!controller.state.training) session.begin(dayPlan.session()) }},
        {key: "programme", group: "train", icon: "trophy", title: qsTr("Préparer un tournoi"), detail: qsTr("Un programme jusqu’à la première ronde"), run: () => programmeDialog.open()},
        {key: "week", group: "train", icon: "check", title: qsTr("Plan de la semaine"), detail: qsTr("Votre temps libre, réparti selon vos parties"), run: () => weekDialog.open()},
        {key: "round", group: "games", icon: "trophy", title: qsTr("Ma prochaine ronde"), detail: qsTr("Jour, heure, adversaire"), run: () => roundDialog.open()},
        {key: "day", group: "games", icon: "trophy", title: qsTr("Mode tournoi"), detail: qsTr("La ronde, l’adversaire, la partie à recopier"), run: () => dayDialog.open()},
        {key: "photo", group: "games", icon: "image", title: qsTr("Photo d’un échiquier"), detail: qsTr("Retrouver la position de la partie"), run: () => photoDialog.open()},
        {key: "entry", group: "games", icon: "pencil", title: qsTr("Saisie rapide"), detail: qsTr("Recopier une partie d’une seule main"), run: () => { controller.newGame(); entryDialog.open() }},
        {key: "homework", group: "train", icon: "pencil", title: qsTr("Mes devoirs"), detail: qsTr("Donnés par votre entraîneur"), run: () => homeworkDialog.open()},
        {key: "coach", group: "train", icon: "players", title: qsTr("Mes élèves"), detail: qsTr("Donner un devoir, lire les réponses"), run: () => coachDialog.open()},
        {key: "lessons", group: "train", icon: "book", title: qsTr("Leçons"), detail: qsTr("50 parties et 36 finales commentées"), run: () => lessonsDialog.open()},
        {key: "clock", group: "play", icon: "coordinates", title: qsTr("Pendule d’échecs"), detail: qsTr("Pour un vrai échiquier"), run: () => clockDialog.open()},
        {key: "variants", group: "play", icon: "shuffle", title: qsTr("Variantes d’échecs"), detail: qsTr("Crazyhouse, Atomic…"), run: () => variantsDialog.open()},
        {key: "endgames", group: "play", icon: "endgame", title: qsTr("Positions à jouer"), detail: qsTr("Finales et avantages à convertir"), run: () => endgamesDialog.open()},
        {key: "chess960", group: "play", icon: "board", title: qsTr("Chess960"), detail: qsTr("Une position de départ au hasard"), run: () => { controller.newChess960(Math.floor(Math.random() * 960)); win.page = 2 }},
        {key: "rivals", group: "play", icon: "trophy", title: qsTr("Adversaires"), detail: qsTr("Galerie, échelle, rival du mois"), run: () => rivalsDialog.open()},
        {key: "friend", group: "play", icon: "players", title: qsTr("Jouer avec un ami"), detail: qsTr("À distance, par invitation"), run: () => friendPlay.open()},
        {key: "bughouse", group: "play", icon: "grid", title: qsTr("Blitz à quatre"), detail: qsTr("Deux échiquiers, deux équipes"), run: () => bughouseDialog.open()},
        {key: "resume", group: "play", icon: "undo", title: qsTr("Reprendre cette position"), detail: qsTr("Contre Maia, à la force de l’adversaire"), run: () => controller.resumeAgainstRival()},
        {key: "league", group: "play", icon: "trophy", title: qsTr("Ligue"), detail: qsTr("Neuf rivaux, une ronde à la fois"), run: () => leagueDialog.open()},
        {key: "simul", group: "play", icon: "grid", title: qsTr("Simultanée"), detail: qsTr("Plusieurs échiquiers à la fois"), run: () => simulDialog.open()},
        {key: "correspondence", group: "play", icon: "sync", title: qsTr("Par correspondance"), detail: qsTr("Parties ICCF"), run: () => correspondenceDialog.open()},

        {key: "puzzles", group: "train", icon: "puzzle", title: qsTr("Puzzles"), detail: qsTr("Par thème, par ouverture, course"), run: () => puzzlesDialog.open()},
        {key: "path", group: "train", icon: "trophy", title: qsTr("Mon parcours"), detail: qsTr("Votre niveau, vos cours, la pause des révisions"), run: () => pathDialog.open()},
        {key: "hard", group: "train", icon: "book", title: qsTr("Coups difficiles"), detail: qsTr("Ce que vos répertoires vous refusent encore"), run: () => learnDialog.load().startHard()},
        {key: "model", group: "train", icon: "openings", title: qsTr("Une partie modèle de vos ouvertures"), detail: qsTr("Trouver les coups du vainqueur"), run: () => controller.playModelGame()},
        {key: "series", group: "train", icon: "check", title: qsTr("Séries et examen"), detail: qsTr("Composer, s’examiner, défier le club"), run: () => seriesDialog.open()},
        {key: "records", group: "train", icon: "chart", title: qsTr("Records et temps de travail"), detail: qsTr("Par exercice, semaine par semaine"), run: () => recordsDialog.open()},
        {key: "mates", group: "train", icon: "trophy", title: qsTr("Mats types"), detail: qsTr("Seize images à connaître"), run: () => matesDialog.open()},
        {key: "mind", group: "train", icon: "bulb", title: qsTr("De tête"), detail: qsTr("Visualiser, juger, défendre"), run: () => mindDialog.open()},
        {key: "openingQuiz", group: "train", icon: "openings", title: qsTr("Quelle ouverture ?"), detail: qsTr("La reconnaître à sa position"), run: () => openingQuizDialog.open()},
        {key: "turing", group: "train", icon: "engine", title: qsTr("Humain ou machine ?"), detail: qsTr("Deux suites, une seule jouée par des humains"), run: () => turingDialog.open()},
        {key: "maia", group: "play", icon: "players", title: qsTr("Jouer avec Maia"), detail: qsTr("Répéter une ouverture, main et cerveau"), run: () => maiaDialog.open()},
        {key: "guessElo", group: "train", icon: "guess", title: qsTr("Devinez l’Elo"), detail: qsTr("Une partie, un niveau"), run: () => guessEloDialog.open()},
        {key: "challenges", group: "train", icon: "grid", title: qsTr("Défis de l’échiquier"), detail: qsTr("Cavalier, huit dames, course"), run: () => challengesDialog.open()},
        {key: "coordinates", group: "train", icon: "coordinates", title: qsTr("Coordonnées"), detail: qsTr("Nommer les cases en 30 s"), run: () => coordinatesDialog.open()},
        {key: "formations", group: "train", icon: "board", title: qsTr("Structures de pions"), detail: qsTr("Les plans de chacune"), run: () => formationsDialog.open()},
        {key: "stoyko", group: "train", icon: "pencil", title: qsTr("Calcul"), detail: qsTr("L’exercice de Stoyko"), run: () => stoykoDialog.open()},
        {key: "cards", group: "train", icon: "cards", title: qsTr("Mes cartes"), detail: controller.stats.due > 0 ? qsTr("%1 à réviser").arg(controller.stats.due) : qsTr("Tout est à jour"), run: () => controller.nextDueCard()},
        {key: "repertoires", group: "train", icon: "book", title: qsTr("Répertoires"), detail: qsTr("Apprendre vos ouvertures"), run: () => repertoiresDialog.open()},
        {key: "activity", group: "train", icon: "chart", title: qsTr("Mon activité"), detail: qsTr("Série, étapes, calendrier"), run: () => activityDialog.open()},

        {key: "review", group: "board", icon: "review", title: qsTr("Bilan de la partie"), detail: qsTr("Fautes, précision, courbe"), run: () => reviewDialog.open()},
        {key: "own", group: "board", icon: "pencil", title: qsTr("Ma propre analyse"), detail: qsTr("La mienne d’abord, le moteur ensuite"), run: () => ownDialog.open()},
        {key: "lichess", group: "play", icon: "play", title: qsTr("Jouer sur Lichess"), detail: qsTr("Un adversaire en ligne, avec votre compte"), run: () => onlineDialogPlay.open()},
        {key: "arenas", group: "play", icon: "trophy", title: qsTr("Arènes Lichess"), detail: qsTr("En cours et à venir"), run: () => arenasDialog.open()},
        {key: "together", group: "play", icon: "sync", title: qsTr("Analyser à plusieurs"), detail: qsTr("La même étude, par Internet"), run: () => togetherDialog.open()},
        {key: "upcoming", group: "play", icon: "trophy", title: qsTr("Tournois à venir"), detail: qsTr("Près de chez vous, par pays"), run: () => upcomingDialog.open()},
        {key: "nearby", group: "play", icon: "qr", title: qsTr("Échiquier partagé"), detail: qsTr("Jouer ou suivre par code QR"), run: () => nearbyDialog.open()},
        {key: "practical", group: "board", icon: "bulb", title: qsTr("Coups pratiques"), detail: qsTr("Les plus durs à parer"), run: () => practicalDialog.open()},
        {key: "playouts", group: "board", icon: "shuffle", title: qsTr("Parties simulées"), detail: qsTr("Le moteur joue la suite"), run: () => playoutsDialog.open()},
        {key: "duel", group: "games", icon: "players", title: qsTr("Comparer deux joueurs"), detail: qsTr("Face à face dans vos bases"), run: () => duelDialog.open()},
        {key: "twins", group: "board", icon: "compare", title: qsTr("Comparer deux de mes parties"), detail: qsTr("La même ouverture, deux histoires"), run: () => twinsDialog.open()},
        {key: "batch", group: "games", icon: "review", title: qsTr("Bilan d’un lot"), detail: qsTr("Les parties affichées, sur une page"), run: () => batchDialog.open()},
        {key: "twoPlayers", group: "train", icon: "players", title: qsTr("Duel sur le même écran"), detail: qsTr("La course aux puzzles à deux"), run: () => twoPlayersDialog.open()},
        {key: "surprise", group: "train", icon: "shuffle", title: qsTr("Test surprise"), detail: qsTr("Une position de vos répertoires"), run: () => surpriseDialog.load().ask()},
        {key: "plans", group: "board", icon: "preparation", title: qsTr("Plans typiques"), detail: qsTr("Où vont les pièces"), run: () => plansDialog.open()},
        {key: "similar", group: "board", icon: "duplicates", title: qsTr("Parties semblables"), detail: qsTr("Même structure"), run: () => similarDialog.open()},
        {key: "tree", group: "board", icon: "merge", title: qsTr("Arbre des variantes"), detail: qsTr("Toute l’étude d’un coup d’œil"), run: () => treeDialog.open()},
        {key: "online", group: "board", icon: "live", title: qsTr("Livre en ligne"), detail: qsTr("Lichess, maîtres, finales"), run: () => onlineDialog.open()},
        {key: "reader", group: "board", icon: "book", title: qsTr("Lire un livre"), detail: qsTr("PDF ou EPUB, coups et diagrammes à toucher"), run: () => readerDialog.open()},
        {key: "editor", group: "board", icon: "position", title: qsTr("Composer une position"), detail: qsTr("Poser les pièces à la main"), run: () => editorDialog.open()},
        {key: "scan", group: "board", icon: "image", title: qsTr("Scanner un diagramme"), detail: qsTr("Un livre, un écran, en photo"), run: () => scanDialog.open()},
        {key: "paste", group: "board", icon: "paste", title: qsTr("Coller"), detail: qsTr("PGN, FEN ou lien copié"), run: () => { controller.pasteClipboard(); win.page = 2 }},
        {key: "share", group: "board", icon: "export", title: qsTr("Partager la partie"), detail: qsTr("Vers n’importe quelle application"), run: () => controller.shareText(controller.studyPgn())},
        {key: "gif", group: "board", icon: "nav-play", title: qsTr("Animer en GIF"), detail: qsTr("La partie en image animée"), run: () => gifDialog.open()},
        {key: "video", group: "board", icon: "nav-play", title: qsTr("Vidéo verticale"), detail: qsTr("La partie en MP4, prête à partager"), run: () => videoDialog.open()},
        {key: "qr", group: "board", icon: "qr", title: qsTr("QR code"), detail: qsTr("Passer la position à un autre écran"), run: () => qrDialog.open()},
        {key: "bookmarks", group: "board", icon: "tag", title: qsTr("Signets"), detail: qsTr("Positions à retrouver"), run: () => bookmarksDialog.open()},
        {key: "exportPgn", group: "board", icon: "file", title: qsTr("Enregistrer en fichier"), detail: qsTr("PGN ou page web"), run: () => exportDialog.open()},
        {key: "versions", group: "board", icon: "restore", title: qsTr("Versions de l’étude"), detail: qsTr("Revenir à un état passé"), run: () => versionsDialog.open()},
        {key: "undo", group: "board", icon: "undo", title: qsTr("Annuler"), detail: qsTr("Défaire la dernière modification"), run: () => controller.undo()},

        {key: "accounts", group: "games", icon: "accounts", title: qsTr("Comptes en ligne"), detail: "Lichess, Chess.com", run: () => accountsDialog.open()},
        {key: "downloads", group: "games", icon: "download", title: qsTr("Télécharger une base"), detail: qsTr("Tournois, champions, puzzles"), run: () => downloadsDialog.open()},
        {key: "players", group: "games", icon: "players", title: qsTr("Joueurs"), detail: qsTr("Fiches et statistiques"), run: () => playersDialog.open()},
        {key: "profile", group: "games", icon: "profiles", title: qsTr("Mon profil"), detail: qsTr("Bilans, performances, ouvertures"), run: () => profileDialog.open()},
        {key: "prepare", group: "games", icon: "preparation", title: qsTr("Préparer un adversaire"), detail: qsTr("Ce qu’il joue, où il souffre"), run: () => opponentDialog.open()},
        {key: "tournaments", group: "games", icon: "trophy", title: qsTr("Tournois"), detail: qsTr("Tableaux et classements"), run: () => tournamentsDialog.open()},
        {key: "live", group: "games", icon: "live", title: qsTr("En direct"), detail: qsTr("Les tournois retransmis"), run: () => liveDialog.open()},
        {key: "followed", group: "games", icon: "check", title: qsTr("Joueurs suivis"), detail: qsTr("Leurs nouvelles parties"), run: () => followedDialog.open()},
        {key: "studies", group: "games", icon: "studies", title: qsTr("Études"), detail: qsTr("Cours et chapitres"), run: () => studiesDialog.open()},
        {key: "charts", group: "games", icon: "chart", title: qsTr("La bibliothèque en chiffres"), detail: qsTr("Résultats, ouvertures, années"), run: () => chartsDialog.open()},
        {key: "sheet", group: "games", icon: "pencil", title: qsTr("Feuille de partie"), detail: qsTr("La recopier ou la photographier"), run: () => sheetDialog.open()},
        {key: "club", group: "games", icon: "grid", title: qsTr("Tournoi de club"), detail: qsTr("Appariements et classement"), run: () => clubDialog.open()},
        {key: "journal", group: "games", icon: "note", title: qsTr("Carnet de tournoi"), detail: qsTr("Sommeil, forme, humeur et résultats"), run: () => journalDialog.open()},
        {key: "teams", group: "games", icon: "players", title: qsTr("Interclubs"), detail: qsTr("Composition et score du match"), run: () => teamsDialog.open()},
        {key: "elo", group: "games", icon: "tools", title: qsTr("Calcul Elo et normes"), detail: qsTr("Avant, pendant, après un tournoi"), run: () => eloDialog.open()},

        {key: "settings", group: "app", icon: "settings", title: qsTr("Paramètres"), detail: qsTr("Apparence, langue, moteur, guide"), run: () => settingsDialog.open()},
        {key: "problem", group: "app", icon: "tools", title: qsTr("Signaler un problème"), detail: "", run: () => problemDialog.open()},
        {key: "guide", group: "app", icon: "guide", title: qsTr("Guide d’utilisation"), detail: "", run: () => guideDialog.load().openAt(1)},
        {key: "tour", group: "app", icon: "info", title: qsTr("Revoir la visite"), detail: "", run: () => tourDialog.open()},
        {key: "appearance", group: "app", icon: "palette", title: qsTr("Pièces, couleurs, police…"), detail: "", run: () => settingsDialog.load().show("board")},
        {key: "bar", group: "app", icon: "tools", title: qsTr("Composer mes raccourcis"), detail: qsTr("Ceux de l’accueil"), run: () => barDialog.open()},
        {key: "backups", group: "app", icon: "backup", title: qsTr("Sauvegardes"), detail: "", run: () => backupsDialog.open()},
        {key: "sync", group: "app", icon: "sync", title: qsTr("Synchroniser"), detail: qsTr("Avec votre ordinateur"), run: () => syncDialog.open()}
    ]
    readonly property var homeTools: ["play", "import", "session", "clock"]
    readonly property var homeBar: { const mine = (prefs.phoneBar || []).filter(k => tools.some(t => t.key === k)); return pick(mine.length ? mine : homeTools) }
    function group(name) { return tools.filter(t => t.group === name) }
    function pick(keys) { return keys.map(k => tools.find(t => t.key === k)) }
    readonly property string workPlace: endgamesDialog.shown ? "endgames" : lessonsDialog.shown || formationsDialog.shown ? "strategy" : repertoiresDialog.shown || openingQuizDialog.shown ? "openings"
        : mindDialog.shown || matesDialog.shown || stoykoDialog.shown ? "tactics" : page === 2 ? "analysis" : ""
    onWorkPlaceChanged: controller.setWorkPlace(workPlace)
    function notePuzzle() { puzzleNoteDialog.open() }
    function open(key) { const tool = tools.find(t => t.key === key); if (tool) tool.run() }
    function daily() { controller.startDailyPuzzle(); if (controller.puzzles.active) page = 2 }
    function openTools(heading, name) { toolsDialog.load().show(heading, group(name)) }
    function openBoardMenu() { openTools(qsTr("Avec cette position"), "board") }
    function openImport() { toolsDialog.load().show(qsTr("Ajouter des parties"), [{key: "file", icon: "file", title: qsTr("Un fichier"), detail: qsTr("PGN, ChessBase, SCID, archive"), run: () => importDialog.open()}].concat(pick(["paste", "accounts", "downloads", "sheet", "scan"]))) }
    function openSearch() { searchDialog.open() }
    function askResign() { resignDialog.open() }
    function notify(text, error) { toastLabel.text = text; toast.error = !!error; toast.open(); toastTimer.restart() }

    PuzzleThemes { id: puzzleThemes }
    DayPlan {
        id: dayPlan
        backend: controller
        themeLabel: tag => puzzleThemes.label(tag)
        onTool: name => name === "judge" ? mindDialog.load().openMode("MindJudge.qml") : win.open(name)
    }

    // Le bouton retour d'Android : la fenêtre ouverte se ferme, puis on revient à l'accueil.
    onClosing: function(close) {
        const dialog = dialogs.children.find(d => d.shown)
        if (dialog) { close.accepted = false; dialog.close() }
        else if (page !== 0) { close.accepted = false; page = 0 }
    }

    // Changer de langue relit tous les textes, comme sur l'ordinateur : les pages déjà
    // ouvertes restaient dans l'ancienne.
    readonly property string uiLanguage: controller.preferences.language
    onUiLanguageChanged: controller.retranslateUi(win)
    background: Rectangle { color: win.color }
    header: Rectangle {
        implicitHeight: bar.implicitHeight + (session.running ? session.implicitHeight : 0); color: win.color
        visible: !win.lying
        height: visible ? implicitHeight : 0
        RowLayout {
            id: bar
            width: parent.width; spacing: 0
            Label { Layout.fillWidth: true; leftPadding: 16; elide: Text.ElideRight; font.weight: Font.DemiBold; font.pixelSize: Math.round(20 * win.textScale)
                text: ["Trait64", qsTr("Jouer"), controller.state.training ? qsTr("Exercice") : controller.state.playing ? qsTr("Partie") : qsTr("Analyse"), qsTr("Parties"), qsTr("S’entraîner")][win.page] || "" }
            TButton { objectName: "phoneNew"; visible: win.page === 2 && !controller.state.training && !controller.state.playing; flat: true; implicitWidth: 46; implicitHeight: 50; glyph: "new"; text: qsTr("Nouvelle étude"); onClicked: controller.newGame() }
            TButton { objectName: "phoneSave"; visible: win.page === 2 && !controller.state.training && !controller.state.playing; flat: true; implicitWidth: 46; implicitHeight: 50; glyph: "save"; text: qsTr("Enregistrer"); onClicked: controller.saveGame() }
            TButton { objectName: "phoneSearch"; flat: true; implicitWidth: 46; implicitHeight: 50; glyph: "search"; text: qsTr("Rechercher une fonction"); onClicked: searchDialog.open() }
            TButton { objectName: "phoneSettings"; flat: true; implicitWidth: 46; implicitHeight: 50; glyph: "settings"; text: qsTr("Paramètres"); onClicked: settingsDialog.open() }
        }
        TrainingSession { id: session; anchors.top: bar.bottom; width: parent.width; onFinished: minutes => win.notify(controller.counted(qsTr("Séance terminée : %1 minute(s) de travail.").arg(minutes))) }
    }

    StackLayout {
        anchors.fill: parent; anchors.leftMargin: win.sideTabs ? rail.width : 0
        currentIndex: win.page
        PhoneHome { objectName: "mobileHome"; backend: controller; shell: win }
        Loader { active: win.page === 1 || item; sourceComponent: PhonePlay { objectName: "mobilePlay"; backend: controller; shell: win } }
        PhoneBoard { objectName: "mobileAnalysis"; backend: controller; shell: win }
        Loader { active: win.page === 3 || item; sourceComponent: PhoneLibrary { objectName: "mobileLibrary"; backend: controller; shell: win } }
        Loader {
            active: win.page === 4 || item
            sourceComponent: PhonePage {
                id: training; objectName: "mobileTraining"; columns: width >= 860 ? 2 : 1
                PhoneTile { Layout.fillWidth: true; Layout.preferredWidth: 1; wide: true; accent: true; glyph: "training"; title: qsTr("Séance de 20 minutes"); detail: qsTr("Vos cartes, vos erreurs, votre point faible"); enabled: !session.running && !controller.state.training; onClicked: win.open("session") }
                PhoneTile { objectName: "mobilePuzzles"; Layout.fillWidth: true; Layout.preferredWidth: 1; wide: true; glyph: "puzzle"; title: qsTr("Puzzles"); detail: qsTr("Votre classement : %1").arg(controller.puzzles.rating || 1500); onClicked: controller.puzzles.total > 0 ? controller.startPuzzle("", "") : puzzlesDialog.open() }
                PhoneTools { Layout.fillWidth: true; Layout.columnSpan: training.columns; tools: win.group("train").filter(t => t.key !== "session" && t.key !== "puzzles") }
            }
        }
    }

    readonly property bool lying: height <= 480 && width > height
    // Une tablette couchée garde son bandeau, et ses onglets passent à gauche, sous le pouce.
    readonly property bool sideTabs: lying || (width > height && Math.min(width, height) >= 600)
    footer: PhoneTabs { win: win; visible: !win.sideTabs; height: visible ? implicitHeight : 0 }
    PhoneTabs { id: rail; win: win; rail: true; visible: win.sideTabs; height: parent.height }

    // ---- Les fenêtres : créées à la première ouverture ----
    Item {
        id: dialogs
        anchors.fill: parent
        LazyDialog { id: toolsDialog; objectName: "mobileToolsDialog"; TDialog {
            id: sheet
            property var shownTools: []
            function show(heading, list) { title = heading; shownTools = list.map(t => Object.assign({}, t, {run: () => { sheet.close(); t.run() }})); open() }
            modal: true; anchors.centerIn: parent; standardButtons: Dialog.Close; width: Math.min(640, parent.width - 32); height: Math.min(parent.height - 32, 720)
            PhonePage { anchors.fill: parent; gap: 0; PhoneTools { Layout.fillWidth: true; tools: sheet.shownTools } }
        } }
        LazyDialog { id: searchDialog; objectName: "mobileSearchDialog"; TDialog {
            id: finder
            title: qsTr("Rechercher une fonction"); modal: true; anchors.centerIn: parent; standardButtons: Dialog.Close
            width: Math.min(640, parent.width - 32); height: parent.height - 32
            // Sans accents ni majuscules : « repertoire » trouve « Répertoires ».
            function plain(text) { return text.normalize("NFD").replace(/[\u0300-\u036f]/g, "").toLowerCase() }
            onOpened: { find.clear(); find.forceActiveFocus() }
            ColumnLayout {
                anchors.fill: parent
                TTextField { id: find; objectName: "phoneFind"; Layout.fillWidth: true; placeholderText: qsTr("Pendule, finales, sauvegarde…"); inputMethodHints: Qt.ImhNoPredictiveText }
                ListView {
                    objectName: "phoneFound"
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
                    model: { const wanted = finder.plain(find.text.trim()); return win.tools.filter(t => finder.plain(t.title + " " + t.detail).indexOf(wanted) >= 0) }
                    delegate: PhoneTile { required property var modelData; width: ListView.view.width; wide: true; glyph: modelData.icon; title: modelData.title; detail: modelData.detail; onClicked: { finder.close(); modelData.run() } }
                    Label { anchors.centerIn: parent; visible: parent.count === 0; text: qsTr("Rien à ce nom."); color: win.prefs.muted }
                }
            }
        } }
        LazyDialog { id: settingsDialog; objectName: "mobileSettingsDialog"; SettingsDialog { objectName: "settingsDialog"; shell: win; phone: true
            onAsked: what => win.open({engines: "settings", moreEngines: "downloads", queue: "review"}[what] || what) } }
        LazyDialog { id: tourDialog; objectName: "mobileTourDialog"; QuickTour { backend: controller; phone: true; onGuideRequested: guideDialog.load().openAt(1) } }
        LazyDialog { id: guideDialog; objectName: "mobileGuideDialog"; Guide { backend: controller } }
        LazyDialog { id: summaryDialog; objectName: "mobileSummaryDialog"; GameSummary { backend: controller; onRematch: { controller.rematch(); win.page = 2 } onReviewRequested: reviewDialog.open() } }
        LazyDialog { id: clockDialog; objectName: "mobileClockDialog"; ChessClock { backend: controller } }
        LazyDialog { id: openingQuizDialog; objectName: "mobileOpeningQuizDialog"; OpeningQuiz { backend: controller; onExplore: fen => { controller.setFen(fen); win.page = 2 } } }
        LazyDialog { id: turingDialog; objectName: "mobileTuringDialog"; HumanOrMachine { backend: controller; onOpenGame: id => { controller.loadGame(id); win.page = 2 } } }
        LazyDialog { id: maiaDialog; objectName: "mobileMaiaDialog"; MaiaDialog { backend: controller; onStarted: win.page = 2 } }
        Connections {
            target: controller
            function onRehearsalEnded() { reviewDialog.open() }
            function onHomeworkOpened(index) { homeworkDialog.load().show(index) }
            function onSeriesEnded() { seriesDialog.load().showReport() }
            function onChallengeOpened() { seriesDialog.load().showChallenge() }
            function onHomeworkReturned(student) { coachDialog.load().show(student) }
        }
        LazyDialog { id: guessEloDialog; objectName: "mobileGuessEloDialog"; GuessElo { backend: controller; onOpenGame: id => { controller.loadGame(id); win.page = 2 } } }
        LazyDialog { id: matesDialog; objectName: "mobileMatesDialog"; MatePatterns { backend: controller } }
        LazyDialog { id: challengesDialog; objectName: "mobileChallengesDialog"; BoardChallenges { backend: controller } }
        LazyDialog { id: learnDialog; objectName: "mobileLearnDialog"; LearnLine { backend: controller } }
        LazyDialog { id: pathDialog; objectName: "mobilePathDialog"; LevelPath { backend: controller; onTool: name => win.open(({opponentPrep: "prepare", book: "reader"})[name] || name) } }
        LazyDialog { id: seriesDialog; objectName: "mobileSeriesDialog"; Series { backend: controller } }
        LazyDialog { id: recordsDialog; objectName: "mobileRecordsDialog"; Records { backend: controller } }
        LazyDialog { id: puzzleNoteDialog; objectName: "mobilePuzzleNoteDialog"; PuzzleNote { backend: controller } }
        LazyDialog { id: activityDialog; objectName: "mobileActivityDialog"; Activity { backend: controller } }
        LazyDialog { id: puzzlesDialog; objectName: "mobilePuzzlesDialog"; Puzzles { backend: controller } }
        LazyDialog { id: clubDialog; objectName: "mobileClubDialog"; ClubTournament { backend: controller } }
        LazyDialog { id: variantsDialog; objectName: "mobileVariantsDialog"; Variants { backend: controller } }
        LazyDialog { id: downloadsDialog; objectName: "mobileDownloadsDialog"; Downloads { backend: controller } }
        LazyDialog { id: reviewDialog; objectName: "mobileReviewDialog"; Review { backend: controller } }
        LazyDialog { id: editorDialog; objectName: "mobileEditorDialog"; PositionEditor { backend: controller; onClosed: win.page = 2 } }
        LazyDialog { id: treeDialog; objectName: "mobileTreeDialog"; VariationTree { backend: controller } }
        LazyDialog { id: togetherDialog; objectName: "mobileTogetherDialog"; Together { backend: controller } }
        LazyDialog { id: coachDialog; objectName: "mobileCoachDialog"; Coach { backend: controller } }
        LazyDialog { id: homeworkDialog; objectName: "mobileHomeworkDialog"; Homework { backend: controller } }
        LazyDialog { id: journalDialog; objectName: "mobileJournalDialog"; Journal { backend: controller } }
        LazyDialog { id: teamsDialog; objectName: "mobileTeamsDialog"; ClubTeams { backend: controller } }
        LazyDialog { id: arenasDialog; objectName: "mobileArenasDialog"; Arenas { backend: controller; onPlay: onlineDialogPlay.open() } }
        LazyDialog { id: versionsDialog; objectName: "mobileVersionsDialog"; Versions { backend: controller } }
        LazyDialog { id: roundDialog; objectName: "mobileRoundDialog"; NextRound { backend: controller; onPrepareRequested: opponentDialog.open() } }
        LazyDialog { id: photoDialog; objectName: "mobilePhotoDialog"; BoardPhoto { objectName: "boardPhoto"; backend: controller; onEditRequested: fen => { editorDialog.load().toOpen = fen; editorDialog.open() } } }
        LazyDialog { id: dayDialog; objectName: "mobileDayDialog"; TournamentDay { backend: controller; onRoundRequested: roundDialog.open(); onPrepareRequested: name => opponentDialog.load().prepareName(name)
            onEntryRequested: { controller.newGame(); entryDialog.open() } onWarmupRequested: session.begin(dayPlan.warmup(() => surpriseDialog.load().ask())) } }
        LazyDialog { id: entryDialog; objectName: "mobileEntryDialog"; PhoneEntry { backend: controller; onSaveRequested: {
            const mine = controller.profiles[0]
            if (mine) entrySheet.load().askFromBoard(0, mine.name); else { controller.saveGame(); win.page = 2 }
        } } }
        LazyDialog { id: entrySheet; objectName: "mobileEntrySheet"; OtbGameDialog { backend: controller } }
        LazyDialog { id: barDialog; objectName: "mobileBarDialog"; ToolbarEditor { backend: controller; preference: "phoneBar"; most: 8; standard: win.homeTools
            commands: win.tools.map(t => ({key: t.key, text: t.title, icon: t.icon})) } }
        LazyDialog { id: weekDialog; objectName: "mobileWeekDialog"; WeekPlan { backend: controller; plan: dayPlan } }
        LazyDialog { id: programmeDialog; objectName: "mobileProgrammeDialog"; Programme { backend: controller; plan: dayPlan } }
        LazyDialog { id: upcomingDialog; objectName: "mobileUpcomingDialog"; Upcoming { backend: controller } }
        LazyDialog { id: nearbyDialog; objectName: "mobileNearbyDialog"; Nearby { backend: controller } }
        LazyDialog { id: practicalDialog; objectName: "mobilePracticalDialog"; Practical { backend: controller } }
        LazyDialog { id: playoutsDialog; objectName: "mobilePlayoutsDialog"; Playouts { backend: controller } }
        LazyDialog { id: duelDialog; objectName: "mobileDuelDialog"; ComparePlayers { backend: controller } }
        LazyDialog { id: plansDialog; objectName: "mobilePlansDialog"; Plans { backend: controller } }
        LazyDialog { id: similarDialog; objectName: "mobileSimilarDialog"; Similar { backend: controller } }
        LazyDialog { id: ownDialog; objectName: "mobileOwnDialog"; OwnAnalysis { backend: controller } }
        LazyDialog { id: mindDialog; objectName: "mobileMindDialog"; MindTraining { backend: controller } }
        LazyDialog { id: lessonsDialog; objectName: "mobileLessonsDialog"; Lessons { backend: controller } }
        LazyDialog { id: onlineDialogPlay; objectName: "mobileOnlinePlay"; OnlinePlay { backend: controller } }
        LazyDialog { id: friendPlay; objectName: "mobileFriendPlay"; OnlinePlay { backend: controller; friendly: true } }
        LazyDialog { id: rivalsDialog; objectName: "mobileRivalsDialog"; Rivals { backend: controller; onStarted: win.page = 2 } }
        LazyDialog { id: bughouseDialog; objectName: "mobileBughouseDialog"; Bughouse { backend: controller } }
        LazyDialog { id: twinsDialog; objectName: "mobileTwinsDialog"; TwinGames { backend: controller } }
        LazyDialog { id: batchDialog; objectName: "mobileBatchDialog"; BatchReport { backend: controller } }
        LazyDialog { id: twoPlayersDialog; objectName: "mobileTwoPlayersDialog"; TwoPlayers { backend: controller } }
        LazyDialog { id: surpriseDialog; objectName: "mobileSurpriseDialog"; SurprisePosition { backend: controller; onPositionOpened: win.page = 2 } }
        LazyDialog { id: endgamesDialog; objectName: "mobileEndgamesDialog"; Endgames { backend: controller } }
        LazyDialog { id: formationsDialog; objectName: "mobileFormationsDialog"; Formations { backend: controller } }
        LazyDialog { id: stoykoDialog; objectName: "mobileStoykoDialog"; Stoyko { backend: controller } }
        LazyDialog { id: coordinatesDialog; objectName: "mobileCoordinatesDialog"; Coordinates { } }
        LazyDialog { id: repertoiresDialog; objectName: "mobileRepertoiresDialog"; Repertoires { backend: controller } }
        LazyDialog { id: accountsDialog; objectName: "mobileAccountsDialog"; Accounts { backend: controller } }
        LazyDialog { id: opponentDialog; objectName: "mobileOpponentDialog"; OpponentPrep { backend: controller } }
        LazyDialog { id: tournamentsDialog; objectName: "mobileTournamentsDialog"; TournamentFinder { backend: controller; crosstable: crosstableDialog } }
        LazyDialog { id: crosstableDialog; objectName: "mobileCrosstableDialog"; Crosstable { backend: controller } }
        LazyDialog { id: liveDialog; objectName: "mobileLiveDialog"; Live { backend: controller } }
        LazyDialog { id: followedDialog; objectName: "mobileFollowedDialog"; FollowedPlayers { backend: controller; onGamesRequested: player => { controller.searchLibrary("", "", false, false, false, {players: player.spellings, afterId: player.since}); win.page = 3 } } }
        LazyDialog { id: chartsDialog; objectName: "mobileChartsDialog"; LibraryCharts { backend: controller } }
        LazyDialog { id: sheetDialog; objectName: "mobileSheetDialog"; Scoresheet { backend: controller } }
        LazyDialog { id: eloDialog; objectName: "mobileEloDialog"; EloCalculator { backend: controller } }
        LazyDialog { id: leagueDialog; objectName: "mobileLeagueDialog"; League { backend: controller; onStarted: win.page = 2 } }
        LazyDialog { id: simulDialog; objectName: "mobileSimulDialog"; Simul { backend: controller } }
        LazyDialog { id: correspondenceDialog; objectName: "mobileCorrespondenceDialog"; Correspondence { backend: controller; onShown: win.page = 2 } }
        LazyDialog { id: bookmarksDialog; objectName: "mobileBookmarksDialog"; Bookmarks { backend: controller; onShown: win.page = 2 } }
        LazyDialog { id: qrDialog; objectName: "mobileQrDialog"; PositionQr { backend: controller } }
        LazyDialog { id: backupsDialog; objectName: "mobileBackupsDialog"; Backups { backend: controller } }
        LazyDialog { id: syncDialog; objectName: "mobileSyncDialog"; SyncDialog { backend: controller } }
        // Les pages larges de l'ordinateur se font glisser de côté quand l'écran est trop étroit.
        component Wide: TDialog {
            id: wide
            default property Component body
            property real tall: 0 // une page trop haute pour l'écran défile d'un bloc
            modal: true; anchors.centerIn: parent; standardButtons: Dialog.Close; width: parent.width - 32; height: parent.height - 32
            Flickable {
                anchors.fill: parent; clip: true; interactive: contentHeight > height
                contentHeight: Math.max(height, width < 620 ? wide.tall : 0)
                Loader { width: parent.width; height: parent.height; active: wide.visible || item; sourceComponent: wide.body }
            }
        }
        LazyDialog { id: profileDialog; objectName: "mobileProfileDialog"; Wide { title: qsTr("Mon profil"); tall: 1000; ProfilePage { backend: controller; onCalculatorRequested: eloDialog.open() } } }
        LazyDialog { id: playersDialog; objectName: "mobilePlayersDialog"; Wide { title: qsTr("Joueurs"); Players { backend: controller; onPrepareOpponent: opponentDialog.open(); onPreparePlayer: opponentDialog.open(); onImportOnline: accountsDialog.open(); onShowFollowed: followedDialog.open() } } }
        LazyDialog { id: studiesDialog; objectName: "mobileStudiesDialog"; Wide { id: studiesWide; title: qsTr("Études"); tall: 900; StudiesPage { backend: controller; onLearnAsked: id => learnDialog.load().start(id, false); onOpenDetails: { studiesWide.close(); win.page = 2 } } } }
        LazyDialog { id: onlineDialog; objectName: "mobileOnlineDialog"; TDialog {
            id: online
            title: qsTr("Livre en ligne"); modal: true; anchors.centerIn: parent; standardButtons: Dialog.Close; width: Math.min(640, parent.width - 32); height: parent.height - 32
            OnlineExplorer { anchors.fill: parent; backend: controller; active: online.visible }
        } }
        // Le livre sous l'échiquier, ou à côté quand l'écran est couché.
        LazyDialog { id: readerDialog; objectName: "mobileReaderDialog"; TDialog {
            title: qsTr("Lire un livre"); modal: true; anchors.centerIn: parent; standardButtons: Dialog.Close; width: parent.width - 16; height: parent.height - 16
            GridLayout {
                id: readerSpace
                readonly property bool wide: width > height
                anchors.fill: parent; columns: wide ? 2 : 1; columnSpacing: 8; rowSpacing: 4
                Board { visible: !readerPage.shelf; backend: controller; coordinates: false; Layout.preferredWidth: readerSpace.wide ? Math.min(parent.height, parent.width * .45) : Math.min(parent.width, parent.height * .4); Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignHCenter | Qt.AlignTop }
                BookReader { id: readerPage; backend: controller; Layout.fillWidth: true; Layout.fillHeight: true }
            }
        } }
        LazyDialog { id: problemDialog; objectName: "mobileProblemDialog"; ReportProblem { backend: controller } }
        LazyDialog { id: resignDialog; TDialog {
            title: qsTr("Abandonner la partie ?"); modal: true; anchors.centerIn: parent; standardButtons: Dialog.Yes | Dialog.No; width: Math.min(360, parent.width - 48)
            onAccepted: controller.resignGame()
        } }
        LazyDialog { id: promotionDialog; objectName: "mobilePromotionDialog"; TDialog {
            title: qsTr("Choisir la promotion"); modal: true; anchors.centerIn: parent; standardButtons: Dialog.NoButton; width: Math.min(340, parent.width - 48)
            RowLayout {
                width: parent.width; spacing: 8
                Rows {
                    model: ["q", "r", "b", "n"]
                    AbstractButton {
                        required property string modelData
                        objectName: "promote_" + modelData
                        Layout.fillWidth: true; Layout.preferredWidth: 1; implicitHeight: width
                        Accessible.name: ({q: qsTr("Dame"), r: qsTr("Tour"), b: qsTr("Fou"), n: qsTr("Cavalier")})[modelData]
                        background: Rectangle { radius: 12; color: parent.down ? win.prefs.line : win.prefs.raised }
                        contentItem: Item { Piece { anchors.fill: parent; code: (win.promotionPrefix[1] === "7" ? "w" : "b") + parent.parent.modelData.toUpperCase(); pieceStyle: win.prefs.pieceStyle; customPath: win.prefs.customPiecePath } }
                        onClicked: { promotionDialog.close(); controller.move(win.promotionPrefix + modelData) }
                    }
                }
            }
        } }
    }
    Native.FileDialog { id: importDialog; title: qsTr("Importer des parties"); onAccepted: controller.importFile(selectedFile.toString()) }
    Native.FileDialog { id: exportDialog; title: qsTr("Enregistrer en fichier"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pgn"; nameFilters: ["PGN (*.pgn)", qsTr("Page HTML autonome, étude ouverte (*.html)")]; onAccepted: controller.exportFile(selectedFile.toString(), false) }
    Native.FileDialog { id: videoDialog; title: qsTr("Partie en vidéo verticale"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "mp4"; nameFilters: [qsTr("Vidéo MP4 (*.mp4)")]; onAccepted: controller.exportVideo(selectedFile.toString()) }
    Native.FileDialog { id: gifDialog; title: qsTr("Animer la partie en GIF"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "gif"; nameFilters: [qsTr("Animation GIF (*.gif)")]; onAccepted: controller.exportGif(selectedFile.toString(), 80) }
    // Le sélecteur d'Android propose l'appareil photo à côté de la galerie.
    Native.FileDialog {
        id: scanDialog; title: qsTr("Scanner un diagramme"); nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp)")]
        onAccepted: { const fen = controller.readDiagramImage(selectedFile.toString()); if (fen) { controller.setFen(fen); win.page = 2 } }
    }

    Popup {
        id: toast
        objectName: "toast"
        property bool error: false
        parent: Overlay.overlay; x: (parent.width - width) / 2; y: parent.height - height - 78; width: Math.min(520, parent.width - 24); padding: 14; closePolicy: Popup.NoAutoClose
        background: Rectangle { radius: 14; color: toast.error ? "#7a3a30" : "#2b3138" }
        contentItem: Label { id: toastLabel; wrapMode: Text.WordWrap; color: "#ffffff"; TapHandler { onTapped: toast.close() } }
    }
    Timer { id: toastTimer; interval: 5000; onTriggered: toast.close() }

    Connections {
        target: controller
        function onMessage(text, error) { win.notify(controller.uiText(text), error) }
        function onPromotionNeeded(prefix) { win.promotionPrefix = prefix; promotionDialog.open() }
        function onShowAnalysis() { win.page = 2 }
        function onGameEnded(game) { if (game.engine) summaryDialog.load().show(game.humanWhite, game.result) }
        function onPreferencesChanged() { win.paintBars() }
        function onPuzzlesChanged() {
            const puzzles = controller.puzzles, daily = puzzles.daily || {}
            const shown = [new Date().toDateString(), daily.done, daily.streak, puzzles.total].join()
            if (shown !== win.widgetShown) { win.widgetShown = shown; controller.updateWidget(); controller.updateReminder() }
        }
    }
    // Un exercice ou une partie qui commence, d'où que ce soit, mène à l'échiquier ; l'écran
    // reste allumé tant qu'on y joue.
    readonly property bool active: !!controller.state.training || !!controller.state.playing || !!controller.state.clockRunning
    readonly property bool training: !!controller.state.training
    onTrainingChanged: if (training) page = 2
    onActiveChanged: controller.keepAwake(active)
    // Retour d'un toucher sur le widget, d'un raccourci de l'icône ou d'un partage.
    Connections {
        target: Qt.application
        function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) win.answer() }
    }
    function paintBars() { controller.systemBars(prefs.background, Qt.color(prefs.background).hslLightness > .5) }
    function answer() {
        if (controller.takeWidgetRequest()) { daily(); return }
        const sent = controller.takeIncoming()
        if (sent.file) controller.importFile(sent.file)
        else if (sent.text) { controller.openText(sent.text); page = 2 }
        else if (sent.action === "daily") daily()
        else if (sent.action === "review") { controller.nextDueCard(); if (controller.state.training) page = 2 }
        // Un code scanné avec l'appareil photo : la fenêtre s'ouvre remplie, rien ne part sans accord.
        else if ((sent.action || "").startsWith("sync/")) { syncDialog.load().offered = "trait64:" + sent.action; syncDialog.open() }
        else if (/^[a-z0-9-]{32,40}$/.test(sent.action || "")) { togetherDialog.load().offered = sent.action; togetherDialog.open() }
        else if (["play", "scan", "clock"].includes(sent.action)) open(sent.action)
    }
    Component.onCompleted: { controller.updateWidget(); controller.updateReminder(); paintBars(); answer() }
    Timer { interval: 500; running: !Qt.application.arguments.includes("--smoke-test"); onTriggered: if (controller.firstLaunch()) tourDialog.open() }
}

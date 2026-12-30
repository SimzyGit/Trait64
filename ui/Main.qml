import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

ApplicationWindow {
    id: win
    width: Math.max(minimumWidth,Math.min(1440,Screen.desktopAvailableWidth)); height: Math.max(minimumHeight,Math.min(940,Screen.desktopAvailableHeight))
    minimumWidth: 960; minimumHeight: 640
    visible: true
    title: "Trait64 — " + controller.state.title + (controller.state.dirty ? " •" : "")
    onClosing: function(close) { if(controller.updater.state.status==="installing") close.accepted=false }
    // Drop a PGN, FEN, EPD or T64 file anywhere in the window to import it.
    DropArea {
        id: fileDrop; objectName: "fileDrop"; anchors.fill: parent; z: 1000
        readonly property var accepted: /\.(pgn|fen|epd|t64|pdf|epub)$/i
        function firstFile(urls) { for (var i = 0; i < urls.length; ++i) if (accepted.test(urls[i].toString())) return urls[i].toString(); return "" }
        onEntered: function(drag) { drag.accepted = drag.hasUrls && firstFile(drag.urls) !== "" && !controller.busy }
        onDropped: function(drop) {
            var file = firstFile(drop.urls)
            if (file === "") return
            drop.acceptProposedAction()
            if (/\.(pdf|epub)$/i.test(file)) win.showReader(file)
            else labelImport.load().ask(file)
        }
        Rectangle {
            anchors.fill: parent; visible: fileDrop.containsDrag; color: Qt.rgba(0, 0, 0, .35)
            Label { anchors.centerIn: parent; text: qsTr("Déposer pour importer"); color: "white"; font.pixelSize: 22; font.bold: true }
        }
    }
    Updates {id:updatesDialog;objectName:"updatesDialog";parent:Overlay.overlay;backend:controller.updater;app:controller}
    // Une version trouvée s'annonce d'elle-même : le seul bouton coloré en bas de fenêtre passait inaperçu.
    Connections {target:controller.updater;function onOffered(){if(!updatesDialog.opened)updatesDialog.open()}}
    property int page: 0
    // Les tests inspectent chaque fenêtre secondaire sans passer par son bouton : elles y
    // sont créées d'emblée (voir LazyDialog).
    property bool preloadDialogs: Qt.application.organization === "Trait64Tests"
    property bool light: controller.preferences.lightTheme
    property color bg: controller.preferences.background
    property color panel: controller.preferences.panel
    property color raised: controller.preferences.raised
    property color line: controller.preferences.line
    property color edge: controller.preferences.edge
    property color fg: controller.preferences.foreground
    property color muted: controller.preferences.muted
    property color accent: controller.preferences.accentColor
    property bool exportAll: false
    property string promotionPrefix: ""
    property int selectedGame: 0
    property int selectedMedals: 0
    // Les clés stratégiques (themes.h), dans l'ordre de leurs bits.
    readonly property var themeKeys: ["isolatedQueenPawn","hangingPawns","advancedPassedPawn","doubledPawns","oppositeBishops","bishopPair","carlsbad","maroczy","stonewall","queenlessMiddlegame"]
    readonly property var themeNames: [qsTr("Pion isolé en d"), qsTr("Pions pendants"), qsTr("Pion passé avancé"), qsTr("Pions doublés"), qsTr("Fous de couleurs opposées"), qsTr("Paire de fous"), qsTr("Structure Carlsbad"), qsTr("Étau de Maróczy"), qsTr("Stonewall"), qsTr("Milieu de jeu sans dames")]
    // Les médailles de ChessBase, un bit chacune, dans son ordre.
    readonly property var medalNames: [qsTr("Meilleure partie"), qsTr("Décisive pour le tournoi"), qsTr("Modèle d’ouverture"),
        qsTr("Nouveauté"), qsTr("Structure de pions"), qsTr("Stratégie"), qsTr("Tactique"), qsTr("Attaque"),
        qsTr("Sacrifice"), qsTr("Défense"), qsTr("Matériel"), qsTr("Jeu des pièces"), qsTr("Finale"),
        qsTr("Gaffe tactique"), qsTr("Erreur stratégique"), qsTr("Personnelle")]
    // Le bandeau d'une course aux puzzles : score, vies restantes, temps.
    TrainingStatus {id:trainingStatus;backend:controller}
    // L'aide pendant une partie : la case à regarder, et la gaffe que le coach vient de voir.
    property var hint:({})
    property var coachWarning:null
    readonly property bool playingNow:!!controller.state.playing
    onPlayingNowChanged:if(!playingNow)coachWarning=null
    DayPlan {id:dayPlan;backend:controller;themeLabel:tag=>puzzlesDialog.themeLabel(tag)
        onTool:name=>({stoyko:stoykoDialog,mind:mindDialog,formations:formationsDialog,endgames:endgamesDialog})[name]?({stoyko:stoykoDialog,mind:mindDialog,formations:formationsDialog,endgames:endgamesDialog})[name].open():mindDialog.load().openMode("MindJudge.qml")}
    // Le handicap : la position de départ sans une pièce du camp du moteur (pion f,
    // cavalier b, tour a, dame), le roque perdu avec la tour.
    function applyOdds(kind, engineWhite) {
        if (!(kind > 0)) return
        var rows = ["rnbqkbnr", "pppppppp", "8", "8", "8", "8", "PPPPPPPP", "RNBQKBNR"]
        var row = kind === 1 ? (engineWhite ? 6 : 1) : (engineWhite ? 7 : 0)
        var file = [0, 5, 1, 0, 3][kind]
        var cells = rows[row].split("")
        cells[file] = "1"
        rows[row] = cells.join("").replace(/1+/g, function(m) { return String(m.length) })
        var castle = kind === 3 ? (engineWhite ? "Kkq" : "KQk") : "KQkq"
        controller.setPosition(rows.join("/") + " w " + castle + " - 0 1", false)
    }
    function medalList(mask) { return medalNames.filter(function(name, i) { return (mask & (1 << i)) !== 0 }).join(", ") }
    property var nav: [qsTr("Bases"), qsTr("Parties"), qsTr("Analyse"), qsTr("Ouvertures"), qsTr("Entraînement"), qsTr("Outils"), qsTr("Joueurs"), qsTr("Profils"), qsTr("Études"), qsTr("Accueil")]
    // Le ruban : les commandes des menus, rangées comme dans ChessBase. Les menus restent
    // pour l'interface classique (Affichage → Interface classique) ; chaque commande garde
    // ici le même texte, déjà traduit.
    readonly property var ribbonTabs: [
        {title: qsTr("Fichier"), groups: [
            {title: qsTr("Nouveau"), items: [
                {name: "ribbonNew", text: qsTr("Nouvelle étude"), icon: "new", large: true, run: function() { controller.newGame(); win.page = 2 }},
                {text: qsTr("Nouvelle partie Chess960…"), icon: "shuffle", run: function() { chess960Dialog.open() }},
                {text: qsTr("Variantes…"), icon: "play", run: function() { variantsDialog.open() }},
                {text: qsTr("Coller un PGN"), icon: "paste", run: function() { pgnDialog.open() }}]},
            {title: qsTr("Ouvrir"), items: [
                {text: qsTr("Ouvrir une bibliothèque…"), icon: "database", large: true, run: function() { openDatabaseDialog.open() }},
                {name: "ribbonImport", text: qsTr("Importer des parties…"), icon: "import", large: true, run: function() { importDialog.open() }},
                {text: qsTr("Imports PGN reprenables…"), icon: "resume", run: function() { importsDialog.open() }},
                {text: qsTr("Comptes Lichess et Chess.com…"), icon: "accounts", run: function() { accountsDialog.open() }}]},
            {title: qsTr("Enregistrer"), items: [
                {name: "ribbonSave", text: qsTr("Enregistrer l’étude"), icon: "save", large: true, on: function() { return !controller.state.training }, run: function() { controller.saveGame() }},
                {text: qsTr("Exporter la bibliothèque…"), icon: "export", run: function() { win.openExport(true) }},
                {text: qsTr("Exporter un livre Polyglot…"), icon: "book", run: function() { polyglotDialog.open() }},
                {text: qsTr("Exporter l’étude en PDF…"), icon: "pdf", run: function() { pdfOptions.open() }}]},
            {title: qsTr("Sauvegarde"), items: [
                {text: qsTr("Sauvegarde complète…"), icon: "backup", run: function() { backupDialog.open() }},
                {text: qsTr("Restaurer une sauvegarde…"), icon: "restore", run: function() { backupsDialog.open() }},
                {text: qsTr("Compacter la bibliothèque…"), icon: "database", on: function() { return !controller.busy }, run: function() { compactDialog.open() }},
                {name: "ribbonSync", text: qsTr("Synchroniser entre appareils…"), icon: "sync", run: function() { syncDialog.open() }}]},
            {title: "", items: [
                {text: qsTr("Quitter"), icon: "quit", large: true, run: function() { win.close() }}]}]},
        {title: qsTr("Accueil"), groups: [
            {title: qsTr("Presse-papiers"), items: [
                {text: qsTr("Copier la FEN"), icon: "copy", run: function() { controller.copyText("fen") }},
                {text: qsTr("Copier le PGN"), icon: "copy", run: function() { controller.copyText("pgn") }},
                {text: qsTr("Charger une FEN…"), icon: "paste", run: function() { fenDialog.open() }}]},
            {title: qsTr("Édition"), items: [
                {text: qsTr("Annuler", "modification"), icon: "undo", quick: true, on: function() { return controller.state.canUndo }, run: function() { controller.undo() }},
                {text: qsTr("Rétablir"), icon: "redo", quick: true, on: function() { return controller.state.canRedo }, run: function() { controller.redo() }},
                {text: qsTr("Marque-pages…"), icon: "tag", hint: qsTr("Ctrl+D marque la position affichée"), run: function() { bookmarksDialog.open() }},
                {text: qsTr("Éditer la position…"), icon: "board", run: function() { positionEditor.open() }}]},
            {title: qsTr("Partie"), items: [
                {text: qsTr("Informations de la partie…"), icon: "info", large: true, run: function() { tagsDialog.open() }},
                {text: controller.state.playing ? qsTr("Arrêter la partie") : qsTr("Jouer une partie…"), icon: "play", large: true, run: function() { controller.state.playing ? controller.stopPlaying() : playDialog.open() }},
                {name: "ribbonTakeBack", text: qsTr("Reprendre le coup"), icon: "undo", hint: qsTr("Revient à votre dernier trait (Ctrl+Retour arrière)"), on: function() { return controller.state.playing && controller.state.canBack }, run: function() { controller.takeBack() }},
                {text: qsTr("Échiquier électronique…"), icon: "board", run: function() { electronicDialog.open() }},
                {text: qsTr("Correspondance…"), icon: "queue", run: function() { correspondenceDialog.open() }},
                {name: "ribbonSheet", text: qsTr("Feuille de partie en photo…"), icon: "image", run: function() { sheetDialog.open() }},
                {name: "ribbonTogether", text: qsTr("Analyser à plusieurs…"), icon: "sync", run: function() { togetherDialog.open() }},
                {name: "ribbonNearby", text: qsTr("Échiquier partagé…"), icon: "qr", run: function() { nearbyDialog.open() }},
                {name: "ribbonOverlay", text: qsTr("Incrustation pour le direct…"), icon: "live", run: function() { overlayDialog.open() }},
                {text: qsTr("Ouvrir sur un téléphone (QR)…"), icon: "qr", run: function() { positionQr.open() }},
                {text: qsTr("Exporter le diagramme…"), icon: "image", run: function() { diagramDialog.open() }}]},
            {title: qsTr("Fenêtres"), wide: true, items: [
                {text: win.nav[0], icon: "database", large: true, run: function() { win.page = 0 }},
                {text: win.nav[1], icon: "library", large: true, run: function() { win.page = 1 }},
                {text: win.nav[2], icon: "board", large: true, run: function() { win.page = 2 }}]}]},
        {title: qsTr("Base"), groups: [
            {title: qsTr("Recherche"), items: [
                {text: qsTr("Recherche avancée…"), icon: "search", large: true, run: function() { win.page = 1; advancedDialog.open() }},
                {text: qsTr("Parties de la position"), icon: "position", large: true, run: function() { win.bestGamesHere() }},
                {text: qsTr("Doublons de coups"), icon: "duplicates", run: function() { win.page = 1; controller.findDuplicates() }},
                {text: qsTr("Fusionner les doublons"), icon: "merge", on: function() { return !controller.busy }, run: function() { win.page = 1; controller.mergeDuplicates() }},
                {text: qsTr("Corriger les noms…"), icon: "pencil", run: function() { namesDialog.open() }}]},
            {title: qsTr("Préparation"), items: [
                {name: "ribbonDuel", text: qsTr("Comparer deux joueurs…"), icon: "players", run: function() { duelDialog.open() }},
                {name: "ribbonPrepare", text: qsTr("Préparer un joueur…"), icon: "preparation", large: true, run: function() { opponentPrep.open() }},
                {text: qsTr("Dossier de la position…"), icon: "report", run: function() { openingReportDialog.open() }},
                {text: qsTr("Préparation par position…"), icon: "position", run: function() { preparationDialog.open() }},
                {name: "ribbonUpcoming", text: qsTr("Tournois à venir…"), icon: "trophy", run: function() { upcomingDialog.open() }},
                {text: qsTr("Mes répertoires…"), icon: "studies", run: function() { repertoiresDialog.open() }}]},
            {title: qsTr("Référence"), items: [
                {name: "ribbonReference", text: qsTr("Base de référence…"), icon: "reference", large: true, run: function() { referenceBase.open() }},
                {name: "ribbonNovelties", text: qsTr("Nouveautés de la semaine…"), icon: "novelty", run: function() { noveltiesDialog.open() }},
                {name: "ribbonFfe", text: qsTr("Base FFE"), icon: "trophy", hint: qsTr("Les parties des tournois français retransmis sur Lichess, dans une seule base."), run: function() { referenceBase.open() }},
                {text: qsTr("Tournois en direct…"), icon: "live", run: function() { liveDialog.open() }},
                {text: qsTr("Joueurs"), icon: "players", run: function() { win.page = 6 }}]},
            {title: qsTr("Outils"), items: [
                {text: qsTr("Comparer avec une autre base…"), icon: "compare", run: function() { compareLibraryDialog.open() }},
                {text: qsTr("Fusionner des bases…"), icon: "merge", on: function() { return controller.sources.length > 1 && !controller.busy }, run: function() { mergeBasesDialog.load().ask(win.openBaseIds.length > 1 ? win.openBaseIds : win.selectedBaseId > 0 ? [win.selectedBaseId] : []) }},
                {text: qsTr("Tournois de la bibliothèque…"), icon: "trophy", run: function() { tournamentFinder.open() }},
                {text: qsTr("Organiser un tournoi…"), icon: "trophy", run: function() { clubTournament.open() }},
                {name: "ribbonLichess", text: qsTr("Jouer sur Lichess…"), icon: "play", run: function() { onlinePlay.open() }},
                {name: "ribbonLeague", text: qsTr("Ligue…"), icon: "trophy", run: function() { leagueDialog.open() }},
                {name: "ribbonSimul", text: qsTr("Simultanée…"), icon: "grid", run: function() { simulDialog.open() }},
                {text: qsTr("Graphiques de la sélection…"), icon: "chart", run: function() { libraryCharts.open() }},
                {text: qsTr("Fusionner les parties affichées en une étude"), icon: "merge", on: function() { return controller.games.length > 1 }, run: function() { controller.mergeShownGames() }},
                {text: qsTr("Retirer les parties d’un joueur…"), icon: "players", on: function() { return win.selectedBaseId > 0 }, run: function() { removePlayerDialog.ask(win.selectedBaseId) }},
                {text: qsTr("Supprimer la base…"), icon: "trash", on: function() { return win.selectedBaseId > 0 }, run: function() { removeBaseDialog.ask(win.selectedBaseId) }}]}]},
        {title: qsTr("Partie"), groups: [
            {title: qsTr("Bilan"), items: [
                {name: "ribbonOwnAnalysis", text: qsTr("Mon analyse d’abord…"), icon: "pencil", on: function() { return !controller.state.training }, run: function() { ownDialog.open() }},
                {text: qsTr("Bilan de la partie…"), icon: "review", large: true, on: function() { return !controller.state.training }, run: function() { reviewDialog.open() }},
                {text: qsTr("Chercher la nouveauté"), icon: "novelty", run: function() { controller.findNovelty() }},
                {text: qsTr("Identifier l’ouverture"), icon: "openings", run: function() { controller.identifyOpening() }},
                {text: qsTr("Tableau du tournoi"), icon: "grid", on: function() { return controller.state.savedId > 0 }, run: function() { crosstableDialog.load().show(controller.state.savedId) }}]},
            {title: qsTr("Structure"), items: [
                {text: qsTr("Lire un livre à côté de l’échiquier"), icon: "book", run: function() { win.showReader() }},
                {name: "ribbonPractical", text: qsTr("Coups pratiques"), icon: "bulb", run: function() { practicalDialog.open() }},
                {name: "ribbonPlayouts", text: qsTr("Parties simulées…"), icon: "shuffle", run: function() { playoutsDialog.open() }},
                {text: qsTr("Plans de cette structure"), icon: "bulb", run: function() { plansDialog.open() }},
                {text: qsTr("Positions semblables"), icon: "duplicates", run: function() { similarDialog.open() }},
                {text: qsTr("Créer une carte d’entraînement"), icon: "cards", run: function() { cardDialog.open() }}]},
            {title: qsTr("Exporter"), items: [
                {text: qsTr("Exporter le diagramme…"), icon: "image", run: function() { diagramDialog.open() }},
                {text: qsTr("Animer la partie en GIF…"), icon: "play", run: function() { gifDialog.open() }},
                {text: qsTr("Partie en vidéo verticale…"), icon: "play", run: function() { videoDialog.open() }},
                {text: qsTr("Exporter l’étude en PDF…"), icon: "pdf", run: function() { pdfOptions.open() }},
                {text: qsTr("Envoyer vers une étude Lichess…"), icon: "export", run: function() { lichessStudyDialog.open() }},
                {text: qsTr("Exporter cette étude"), icon: "export", run: function() { win.openExport(false) }}]}]},
        {title: qsTr("Moteur"), groups: [
            {title: qsTr("Analyse"), items: [
                {name: "ribbonAnalysis", text: controller.state.analysis ? qsTr("Arrêter l’analyse") : qsTr("Analyser la position"), icon: controller.state.analysis ? "stop" : "engine", large: true,
                 on: function() { return !controller.state.training }, run: function() { controller.toggleAnalysis() }},
                {text: qsTr("Analyses en arrière-plan…"), icon: "queue", large: true, run: function() { analysisQueueDialog.open() }}]},
            {title: qsTr("Moteurs"), items: [
                {text: qsTr("Comparer plusieurs moteurs…"), icon: "compare", run: function() { compareDialog.open() }},
                {text: qsTr("Tournoi de moteurs…"), icon: "trophy", run: function() { tournamentDialog.open() }},
                {text: qsTr("Moteurs et bases à télécharger…"), icon: "download", run: function() { downloadsDialog.open() }}]},
            {title: qsTr("Réglages"), items: [
                {text: qsTr("Paramètres du moteur…"), icon: "sliders", large: true, run: function() { settingsDialog.open() }}]}]},
        {title: qsTr("Entraînement"), groups: [
            {title: qsTr("Exercices"), items: [
                {text: qsTr("Puzzles tactiques…"), icon: "puzzle", large: true, run: function() { puzzlesDialog.open() }},
                {text: qsTr("Coordonnées…"), icon: "coordinates", run: function() { coordinatesDialog.open() }},
                {text: qsTr("Mats types…"), icon: "trophy", run: function() { matesDialog.open() }},
                {text: qsTr("Quelle ouverture ?"), icon: "openings", run: function() { openingQuizDialog.open() }},
                {text: qsTr("Devinez l’Elo"), icon: "guess", run: function() { guessEloDialog.open() }},
                {text: qsTr("Défis de l’échiquier"), icon: "grid", run: function() { challengesDialog.open() }},
                {text: qsTr("Pendule d’échecs"), icon: "resume", run: function() { clockDialog.open() }},
                {text: qsTr("Mon activité"), icon: "chart", run: function() { activityDialog.open() }},
                {name: "ribbonLessons", text: qsTr("Leçons…"), icon: "book", run: function() { lessonsDialog.open() }},
                {text: qsTr("Positions à jouer…"), icon: "endgame", run: function() { endgamesDialog.open() }},
                {text: qsTr("Calcul de tête…"), icon: "bulb", run: function() { mindDialog.open() }},
                {name: "ribbonFormations", text: qsTr("Structures de pions…"), icon: "board", run: function() { formationsDialog.open() }},
                {name: "ribbonElo", text: qsTr("Calculateur Elo et normes…"), icon: "chart", run: function() { eloDialog.open() }},
                {text: qsTr("Vérifier mes variantes (exercice de Stoyko)…"), icon: "check", run: function() { stoykoDialog.open() }}]},
            {title: qsTr("Deviner"), items: [
                {text: qsTr("Deviner les coups des Blancs"), icon: "guess", on: function() { return !controller.busy }, run: function() { controller.startGuessing(true) }},
                {text: qsTr("Deviner les coups des Noirs"), icon: "guess", on: function() { return !controller.busy }, run: function() { controller.startGuessing(false) }},
                // Le mode entraîneur : sans ce bouton, le ruban n'y donnait aucun accès.
                {text: qsTr("Rédiger la question…"), icon: "pencil", on: function() { return !controller.state.training && controller.state.node > 0 }, run: function() { questionEditor.load().edit() }},
                {text: qsTr("Répondre aux questions de l’étude"), icon: "help", on: function() { return !controller.busy }, run: function() { controller.startQuestions() }}]},
            {title: qsTr("Révision"), items: [
                {text: qsTr("Réviser la prochaine carte"), icon: "cards", large: true, on: function() { return (controller.stats.due || 0) > 0 }, run: function() { controller.nextDueCard() }},
                {text: qsTr("Réviser un répertoire…"), icon: "studies", run: function() { repertoiresDialog.open() }},
                {text: qsTr("Tableau d’entraînement"), icon: "training", run: function() { win.page = 4 }}]}]},
        {title: qsTr("Affichage"), groups: [
            {title: qsTr("Apparence"), items: [
                {text: win.light ? qsTr("Thème sombre") : qsTr("Thème clair"), icon: "theme", large: true, run: function() { controller.setPreference("lightTheme", !win.light); controller.setPreference("backgroundColor", "") }},
                {text: qsTr("Pièces, échiquier et couleurs…"), icon: "palette", large: true, run: function() { appearanceDialog.open() }}]},
            {title: qsTr("Disposition"), items: [
                {text: qsTr("Mode présentation"), icon: "fullscreen", checked: function() { return win.presenting }, run: function() { win.togglePresentation() }},
                {text: qsTr("Lire la position à voix haute"), icon: "help", run: function() { controller.message(controller.describePosition(), false) }},
                {text: qsTr("Échiquier seul"), icon: "board", checked: function() { return win.boardOnly }, run: function() { win.boardOnly = !win.boardOnly; win.page = 2 }},
                {text: qsTr("Deux échiquiers côte à côte"), icon: "two-boards", run: function() { win.showSideBySide() }},
                {text: qsTr("Plein écran"), icon: "fullscreen", checked: function() { return win.visibility === Window.FullScreen }, run: function() { win.toggleFullScreen() }},
                {text: qsTr("Dispositions de travail…"), icon: "layout", run: function() { layoutsDialog.open() }},
                {text: qsTr("Disposition d’origine"), icon: "reset", run: function() { win.resetDock() }}]},
            {title: qsTr("Aides au jeu"), items: [
                {text: qsTr("Analyse assistée"), icon: "bulb", checked: function() { return !!controller.preferences.assistedAnalysis }, run: function() { controller.setPreference("assistedAnalysis", !controller.preferences.assistedAnalysis) }},
                {text: qsTr("Pièces en prise"), icon: "warning", checked: function() { return !!controller.preferences.showHanging }, run: function() { controller.setPreference("showHanging", !controller.preferences.showHanging) }},
                {name: "ribbonXray", text: qsTr("Radiographie"), icon: "search", hint: qsTr("Cases faibles, colonnes ouvertes, centre et pression sur les rois."), checked: function() { return !!controller.preferences.showXray }, run: function() { controller.setPreference("showXray", !controller.preferences.showXray) }},
                {text: qsTr("Relations d’attaque"), icon: "arrows", checked: function() { return !!controller.preferences.showAttacks }, run: function() { controller.setPreference("showAttacks", !controller.preferences.showAttacks) }},
                {text: qsTr("Couper le son"), icon: "sound", checked: function() { return !controller.preferences.sounds }, run: function() { controller.setPreference("sounds", !controller.preferences.sounds) }},
                {text: qsTr("Annoncer les coups"), icon: "sound", checked: function() { return !!controller.preferences.announceMoves }, run: function() { controller.setPreference("announceMoves", !controller.preferences.announceMoves) }},
                {name: "ribbonVoice", text: qsTr("Jouer à la voix"), icon: "mic", checked: function() { return controller.voice.state === "listening" }, run: function() { controller.toggleVoiceInput() }}]},
            {title: qsTr("Interface"), items: [
                {name: "ribbonCroissant", text: qsTr("Style En Croissant"), icon: "menu", hint: qsTr("Barre latérale et barre de menus au lieu du ruban."), run: function() { win.applyStyle("croissant") }},
                {name: "ribbonStyle", text: qsTr("Style d’interface…"), icon: "layout", run: function() { settingsDialog.open() }},
                {text: qsTr("Paramètres…"), icon: "settings", run: function() { settingsDialog.open() }}]}]},
        {title: qsTr("Aide"), groups: [
            {title: qsTr("Aide"), items: [
                {text: qsTr("Guide de l’utilisateur"), icon: "guide", large: true, run: function() { guideDialog.load().openAt(0) }},
                {text: qsTr("Visite guidée"), icon: "info", run: function() { tourDialog.open() }},
                {text: qsTr("Aide et raccourcis"), icon: "help", run: function() { helpDialog.open() }},
                {text: qsTr("Raccourcis clavier…"), icon: "keyboard", run: function() { shortcutsDialog.open() }},
                {text: qsTr("Rechercher une commande…"), icon: "search", run: function() { commands.open() }}]},
            {title: qsTr("Version"), items: [
                {text: qsTr("Mises à jour…"), icon: "update", large: true, run: function() { updatesDialog.open() }},
                {text: qsTr("Extensions…"), icon: "tools", run: function() { extensionsDialog.open() }}]}]}
    ]
    palette.window: bg; palette.windowText: fg; palette.base: panel; palette.text: fg
    palette.button: panel; palette.buttonText: fg; palette.mid: line
    palette.alternateBase: raised; palette.highlight: accent; palette.highlightedText: contrast(accent)
    palette.placeholderText: muted
    // Le groupe « désactivé » ne suit pas les lignes ci-dessus : en thème sombre, un bouton
    // grisé (pendant un import, par exemple) se peignait en blanc, son texte illisible.
    palette.disabled.window: bg; palette.disabled.windowText: muted; palette.disabled.base: panel; palette.disabled.text: muted
    palette.disabled.button: panel; palette.disabled.buttonText: fg; palette.disabled.mid: line; palette.disabled.alternateBase: raised
    // « light » et « dark » sont des nuances de surface, pas des couleurs de texte : le
    // thème Basic s'en sert comme fond du survol des menus. Affectés au texte, ils
    // peignaient l'entrée survolée en noir sur noir — ou en blanc sur blanc en thème
    // sombre —, rendant illisible ce que l'on désignait.
    palette.dark: Qt.darker(panel, light ? 1.12 : 1.4)
    palette.light: Qt.rgba(accent.r, accent.g, accent.b, .16)
    palette.midlight: raised
    palette.shadow: line
    palette.brightText: light ? "#ffffff" : "#101010"
    color: bg
    font.family: controller.preferences.fontFamily
    font.pixelSize: Math.round(12*textScale)
    function contrast(c){function linear(v){return v<=.04045?v/12.92:Math.pow((v+.055)/1.055,2.4)}return .2126*linear(c.r)+.7152*linear(c.g)+.0722*linear(c.b)>.179?"#171b21":"#ffffff"}
    property double selectedBaseId:0
    // Plusieurs bases ouvertes ensemble : la liste, l'arbre et les filtres portent sur toutes.
    property var openBaseIds:[]
    property var advanced:({})
    function applyAdvanced(){var f=Object.assign({},advanced);f.sourceId=selectedBaseId;f.sourceIds=openBaseIds;f.pawnStructure=positionCheck.checked&&pawnCheck.checked;controller.searchLibrary(searchField.text,resultBox.currentIndex===0?"":resultBox.currentText,favoriteCheck.checked,positionCheck.checked,trashCheck.checked,f)}
    function filterLibrary() {applyAdvanced()}
    // L'échiquier seul : la notation et le moteur s'effacent, l'échiquier prend la place.
    property bool boardOnly:false

    // ---- Panneaux ancrés -------------------------------------------------------------
    // La disposition : trois zones (gauche, droite, sous l'échiquier), chacune une liste de
    // piles {panels, current, size}. Elle se garde dans les préférences, en JSON.
    // Celle d'origine suit la fenêtre de partie de ChessBase : l'échiquier sur toute la
    // hauteur à gauche ; à droite, la notation, puis la référence (arbre, parties, livre)
    // et le moteur. Sous l'échiquier, les panneaux le réduisaient au tiers de la fenêtre.
    readonly property var dockDefault: ({left: [], bottom: [],
        right: [{panels: ["notation", "notes"], current: 0}, {panels: ["tree", "games", "book", "online"], current: 0},
                {panels: ["engine", "graph"], current: 0}]})
    // Lue une fois : liée aux préférences, elle recréerait tous les panneaux au moindre
    // réglage changé (la langue, une couleur), et chacun perdrait son défilement.
    property var dockLayout: dockDefault
    Component.onCompleted: { dockLayout = parseDock(controller.preferences.dockLayout); page = controller.preferences.startPage || 0 }
    property bool dockDragging: false
    property string dockDragged: ""
    property var dockHandler: null
    property var dockPending: null
    property rect dockArea: Qt.rect(0, 0, 0, 0)
    signal dockSelect(string panel)
    function parseDock(text) {
        try {
            var d = JSON.parse(text)
            if (d && (d.left || d.right || d.bottom))
                return {left: d.left || [], right: d.right || [], bottom: d.bottom || []}
        } catch (e) {}
        return JSON.parse(JSON.stringify(dockDefault))
    }
    function saveDock(d) { dockLayout = d; controller.setPreference("dockLayout", JSON.stringify(d)) }
    function copyDock() { return JSON.parse(JSON.stringify(dockLayout)) }
    function panelTitle(id) {
        return ({notation: qsTr("Notation"), tree: qsTr("Arbre"), games: qsTr("Parties"), book: qsTr("Livre"), online: qsTr("Lichess"),
                 notes: qsTr("Notes"), graph: qsTr("Courbe"), engine: qsTr("Moteur"), board2: qsTr("Second échiquier"),
                 reader: qsTr("Lecteur")})[id] || id
    }
    function panelComponent(id) {
        return ({notation: panelNotation, tree: panelTree, games: panelGames, book: panelBook, online: panelOnline,
                 notes: panelNotes, graph: panelGraph, engine: panelEngine, board2: panelSecondBoard,
                 reader: panelReader})[id] || null
    }
    function panelHeight(id) { return Math.round((({notes: 104, graph: 140, engine: 165, tree: 185, games: 185, book: 185, online: 185})[id] || 280) * win.textScale) }
    function detachable(id) { return id === "notation" || id === "graph" }
    function detachName(id) { return id }
    function locate(d, id) {
        for (var zone of ["left", "right", "bottom"])
            for (var i = 0; i < d[zone].length; ++i) {
                var at = d[zone][i].panels.indexOf(id)
                if (at >= 0) return {zone: zone, stack: i, index: at}
            }
        return null
    }
    function removePanel(d, id) {
        var at = locate(d, id)
        if (!at) return
        var s = d[at.zone][at.stack]
        s.panels.splice(at.index, 1)
        s.current = Math.max(0, Math.min(s.current || 0, s.panels.length - 1))
        if (!s.panels.length) d[at.zone].splice(at.stack, 1)
    }
    // L'onglet choisi et la taille d'une pile changent sans tout redessiner : l'objet est
    // modifié en place, puis seulement enregistré.
    function rememberCurrent(zone, position, index) {
        var s = dockLayout[zone] && dockLayout[zone][position]
        if (!s) return
        s.current = index
        controller.setPreference("dockLayout", JSON.stringify(dockLayout))
    }
    function rememberSizes(zone, column) {
        var list = dockLayout[zone] || []
        for (var i = 0; i < list.length && i < column.count; ++i) {
            var item = column.itemAt(i)
            if (item) list[i].size = Math.round(column.orientation === Qt.Vertical ? item.height : item.width)
        }
        controller.setPreference("dockLayout", JSON.stringify(dockLayout))
    }
    function selectPanel(id) {
        var at = locate(dockLayout, id)
        if (!at) return
        rememberCurrent(at.zone, at.stack, at.index)
        dockSelect(id)
    }
    function closePanel(id) { var d = copyDock(); removePanel(d, id); saveDock(d) }
    function showPanel(id) {
        if (locate(dockLayout, id)) { win.page = 2; selectPanel(id); return }
        var d = copyDock()
        d.right.push({panels: [id], current: 0})
        saveDock(d)
        win.page = 2
    }
    // Le second échiquier à gauche du principal, comme deux fenêtres côte à côte.
    function showSideBySide() {
        win.page = 2
        var d = copyDock()
        removePanel(d, "board2")
        d.left.unshift({panels: ["board2"], current: 0})
        saveDock(d)
    }
    // Le livre à gauche de l'échiquier, assez large pour s'y lire.
    function showReader(file) {
        if (!locate(dockLayout, "reader")) {
            var d = copyDock()
            d.left.unshift({panels: ["reader"], current: 0})
            saveDock(d)
        }
        win.page = 2; selectPanel("reader")
        if (file) controller.readBook(file)
    }
    function togglePanel(id) { if (locate(dockLayout, id)) closePanel(id); else showPanel(id) }
    function resetDock() { saveDock(JSON.parse(JSON.stringify(dockDefault))) }
    function beginDockDrag(id, handler) {
        var r = analysisSplit.mapToItem(dockOverlay, 0, 0)
        dockArea = Qt.rect(r.x, r.y, analysisSplit.width, analysisSplit.height)
        dockDragged = id; dockHandler = handler; dockPending = null; dockDragging = true
    }
    function endDockDrag() {
        if (!dockDragging) return
        dockGhost.Drag.drop()
        dockDragging = false; dockHandler = null
        // Appliqué après coup : l'onglet qu'on lâche appartient à une pile que le
        // déplacement va recréer, et elle ne doit pas disparaître dans son propre signal.
        Qt.callLater(commitDock)
    }
    function dropPanel(zone, position, where) { dockPending = {id: dockDragged, zone: zone, position: position, where: where} }
    function commitDock() {
        var p = dockPending
        dockPending = null; dockDragged = ""
        if (!p) return
        var d = copyDock(), list = d[p.zone], target = p.position >= 0 ? list[p.position] : null
        if (target && target.panels.indexOf(p.id) >= 0 && (p.where === "tab" || target.panels.length === 1)) return
        if (target) target.mark = true
        removePanel(d, p.id)
        var index = -1
        for (var i = 0; i < list.length; ++i) if (list[i].mark) { index = i; delete list[i].mark }
        if (p.where === "tab" && index >= 0) {
            list[index].panels.push(p.id)
            list[index].current = list[index].panels.length - 1
        } else {
            if (index < 0) index = p.where === "start" ? 0 : list.length
            else if (p.where === "after") index += 1
            for (var j = 0; j < list.length; ++j) delete list[j].size
            list.splice(index, 0, {panels: [p.id], current: 0})
        }
        saveDock(d)
    }

    // Les panneaux de l'analyse. Chacun vit dans une pile (DockStack.qml) que l'on place
    // à la souris ; ces composants en sont le contenu, créé là où le panneau est rangé.
    Component {id:panelNotation
        Item {
                                    MoveNotebook {anchors.fill:parent;anchors.margins:6;
                                        backend: controller; textScale: win.textScale; outerViewport: analysisViewport
                                        foreground: win.fg; muted: win.muted; accent: win.accent
                                        raised: win.raised; lineColor: win.line
                                    }
        }
    }
    Component {id:panelTree
        Item {
                                    // Opening tree: move, games, result bar (White / draws / Black), score.
                                    ListView {id:miniExplorer;anchors.fill:parent;anchors.margins:6;objectName:"openingTree";model:controller.openingsModel;clip:true;spacing:0
                                        // Une autre position, d'autres coups : on repart du haut, en-tête compris.
                                        readonly property string shownFen:controller.state.fen||""
                                        onShownFenChanged:positionViewAtBeginning()
                                        // Les parties qui passent par ici, les mieux classées d'abord : la
                                        // bibliothèque filtrée sur la position, triée par Elo.
                                        // En finale, le score de ce matériel dans la bibliothèque, quelle
                                        // que soit la place des pièces.
                                        footer:Column {width:miniExplorer.width
                                            // Dans le pied et non centré sur la liste : dans un panneau bas,
                                            // le message recouvrait les liens qui suivent.
                                            Label {width:parent.width;padding:8;wrapMode:Text.WordWrap;horizontalAlignment:Text.AlignHCenter;visible:controller.openings.length===0;text:win.pastOpeningIndex()?qsTr("L’arbre couvre les 20 premiers coups. Au-delà, la recherche de position retrouve les parties."):qsTr("Aucune suite dans votre base.");color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                                            Label {objectName:"endgameOdds";width:parent.width;padding:6;wrapMode:Text.WordWrap;color:win.muted
                                                readonly property var odds:controller.state.endgame||({})
                                                visible:(odds.games||0)>0
                                                text:controller.counted(qsTr("Ce matériel dans la bibliothèque : %1 partie(s) · Blancs %2 % · nulles %3 % · Noirs %4 %").arg(odds.games||0)
                                                    .arg(Math.round(100*(odds.white||0)/Math.max(1,odds.games||0))).arg(Math.round(100*(odds.draws||0)/Math.max(1,odds.games||0)))
                                                    .arg(Math.round(100*(odds.black||0)/Math.max(1,odds.games||0))))}
                                            // Les clés stratégiques de la position.
                                            Label {objectName:"positionThemes";width:parent.width;leftPadding:6;rightPadding:6;bottomPadding:6;wrapMode:Text.WordWrap;color:win.muted
                                                readonly property var keys:controller.state.themes||[]
                                                visible:keys.length>0
                                                text:qsTr("Clés stratégiques : %1").arg(keys.map(function(k){return win.themeNames[win.themeKeys.indexOf(k)]||k}).join(" · "))}
                                            // La tendance : le score des Blancs selon l'écart d'Elo, quand il est connu.
                                            Label {objectName:"endgameTrend";width:parent.width;leftPadding:6;rightPadding:6;bottomPadding:6;wrapMode:Text.WordWrap;color:win.muted
                                                readonly property var rows:(controller.state.endgame||{}).byElo||[]
                                                readonly property var names:[qsTr("Blancs plus forts"),qsTr("Elo proches"),qsTr("Noirs plus forts")]
                                                visible:rows.some(function(r){return r.games>0})
                                                text:qsTr("Score des Blancs selon l’Elo : %1").arg(rows.map(function(r,i){return r.games>0?names[i]+" "+r.score+" % ("+r.games+")":""}).filter(function(t){return t}).join(" · "))
                                                ToolTip.visible:trendHover.hovered;ToolTip.delay:500
                                                ToolTip.text:qsTr("« Plus forts » : au moins 100 points d’Elo d’avance. Les parties sans Elo ne comptent pas ici.")
                                                HoverHandler {id:trendHover}}
                                            TButton {objectName:"bestGamesHere";width:parent.width;flat:true;text:qsTr("Meilleures parties de cette position")+"  →";onClicked:win.bestGamesHere()}
                                            TButton {objectName:"plansHere";width:parent.width;flat:true;text:qsTr("Plans de cette structure")+"  →";onClicked:plansDialog.open()}
                                            TButton {objectName:"similarHere";width:parent.width;flat:true;text:qsTr("Positions semblables")+"  →";onClicked:similarDialog.open()}
                                        }
                                        header:RowLayout {width:miniExplorer.width;spacing:8
                                            Label {text:qsTr("Coup");Layout.preferredWidth:58;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                                            Label {text:qsTr("Parties");Layout.preferredWidth:58;horizontalAlignment:Text.AlignRight;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                                            Label {text:qsTr("Blancs · nulles · Noirs");Layout.fillWidth:true;Layout.minimumWidth:0;elide:Text.ElideRight;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                                            Label {text:qsTr("Score");Layout.preferredWidth:44;horizontalAlignment:Text.AlignRight;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                                        }
                                        delegate:ItemDelegate {
                                            id:treeRow
                                            required property var modelData
                                            readonly property real total:modelData.white+modelData.draw+modelData.black
                                            width:miniExplorer.width;padding:3;onClicked:controller.move(modelData.uci)
                                            Accessible.name:modelData.san+", "+controller.counted(modelData.count+qsTr(" partie(s)"))
                                            contentItem:RowLayout {spacing:8
                                                Label {text:modelData.san;Layout.preferredWidth:58;font.weight:Font.DemiBold}
                                                Label {text:modelData.count;Layout.preferredWidth:58;horizontalAlignment:Text.AlignRight}
                                                ResultBar {Layout.fillWidth:true;Layout.preferredHeight:implicitHeight;Layout.alignment:Qt.AlignVCenter;white:treeRow.modelData.white;draw:treeRow.modelData.draw;black:treeRow.modelData.black;line:win.line;fontSize:Math.round(10*win.textScale)}
                                                Label {text:treeRow.total?Math.round(100*(treeRow.modelData.white+treeRow.modelData.draw/2)/treeRow.total)+" %":"—";Layout.preferredWidth:44;horizontalAlignment:Text.AlignRight;color:win.muted}
                                            }
                                        }
                                    }
        }
    }
    // Les parties de la bibliothèque passées par la position affichée, les mieux classées
    // d'abord, comme la liste de référence de ChessBase. Un double-clic ouvre la partie
    // dans un onglet, sur le coup où elle atteint la position.
    Component {id:panelGames
        Item {
            id:gamesPanel
            readonly property bool shown:!!parent&&!!parent.panelActive&&win.page===2
            readonly property string fen:controller.state.fen||""
            readonly property var found:controller.positionGames
            readonly property var rows:found.fen===fen?(found.games||[]):[]
            function refresh(){if(shown)controller.requestPositionGames()}
            // Après la mise à jour des liaisons : demandée pendant celle de « fen », la
            // recherche changeait « found » au milieu du calcul de « rows » (boucle de liaison).
            onShownChanged:Qt.callLater(refresh)
            onFenChanged:Qt.callLater(refresh)
            Connections {target:controller;function onLibraryChanged(){gamesPanel.refresh()}}
            Component.onCompleted:refresh()
            ColumnLayout {anchors.fill:parent;anchors.margins:6;spacing:4
                RowLayout {Layout.fillWidth:true;spacing:6
                    Label {objectName:"positionGamesCount";Layout.fillWidth:true;elide:Text.ElideRight;color:win.muted
                        font.pixelSize:Math.round(11*win.textScale)
                        text:gamesPanel.found.running&&gamesPanel.rows.length===0?qsTr("Recherche des parties…")
                            :gamesPanel.rows.length>=400?qsTr("Au moins 400 parties passées par cette position")
                            :controller.counted(qsTr("%1 partie(s) passée(s) par cette position").arg(gamesPanel.rows.length))}
                    BusyIndicator {running:!!gamesPanel.found.running;visible:running;implicitWidth:18;implicitHeight:18}
                }
                ListView {
                    id:positionGameList;objectName:"positionGames"
                    Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:gamesPanel.rows;reuseItems:true
                    ScrollBar.vertical:ScrollBar {}
                    delegate:Rectangle {
                        required property var modelData
                        required property int index
                        width:positionGameList.width;height:Math.round(26*win.textScale)
                        color:rowHover.hovered?win.raised:index%2?"transparent":Qt.rgba(win.fg.r,win.fg.g,win.fg.b,.025)
                        HoverHandler {id:rowHover;cursorShape:Qt.PointingHandCursor}
                        TapHandler {onDoubleTapped:controller.loadGameAt(modelData.id,gamesPanel.fen)}
                        ToolTip.visible:rowHover.hovered;ToolTip.delay:700
                        ToolTip.text:qsTr("Double-cliquez pour ouvrir la partie sur cette position.")
                        RowLayout {anchors.fill:parent;anchors.leftMargin:6;anchors.rightMargin:6;spacing:8
                            Label {Layout.fillWidth:true;elide:Text.ElideRight;font.pixelSize:Math.round(12*win.textScale)
                                text:(modelData.white||"?")+(modelData.whiteElo>0?" "+modelData.whiteElo:"")+" – "+(modelData.black||"?")+(modelData.blackElo>0?" "+modelData.blackElo:"")}
                            Label {text:modelData.result||"*";font.pixelSize:Math.round(12*win.textScale);font.weight:Font.DemiBold}
                            Label {Layout.preferredWidth:Math.round(36*win.textScale);horizontalAlignment:Text.AlignRight;color:win.muted
                                font.pixelSize:Math.round(11*win.textScale);text:String(modelData.date||"").slice(0,4).replace(/\?/g,"")}
                            Label {Layout.preferredWidth:Math.round(120*win.textScale);elide:Text.ElideRight;color:win.muted
                                font.pixelSize:Math.round(11*win.textScale);text:modelData.event||""}
                        }
                    }
                }
            }
        }
    }
    // Un second échiquier : une autre étude ouverte, à côté de celle qu'on travaille. Le
    // moteur, l'arbre et la notation suivent l'échiquier actif ; un clic les échange.
    Component {id:panelSecondBoard
        Item {
            id:secondPanel
            readonly property var others:controller.tabs.map((t,i)=>Object.assign({index:i},t)).filter(t=>!t.active)
            property int choice:0
            readonly property var tab:others.length?others[Math.min(choice,others.length-1)]:null
            ColumnLayout {anchors.fill:parent;anchors.margins:6;spacing:6
                Label {visible:!secondPanel.tab;Layout.fillWidth:true;Layout.fillHeight:true;wrapMode:Text.Wrap;color:win.muted
                       horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
                       text:qsTr("Ouvrez une deuxième étude (Nouvelle étude, ou une partie de la bibliothèque) : elle s’affiche ici, à côté de l’échiquier principal.")}
                TComboBox {visible:secondPanel.others.length>1;Layout.fillWidth:true;model:secondPanel.others.map(t=>t.title+(t.move?" · "+t.move:""))
                           onActivated:secondPanel.choice=currentIndex}
                Item {visible:!!secondPanel.tab;Layout.fillWidth:true;Layout.fillHeight:true
                    Board {objectName:"secondBoard";backend:controller;interactive:false;coordinates:controller.preferences.coordinates
                           squares:secondPanel.tab?controller.squaresForFen(secondPanel.tab.fen,secondPanel.tab.lastUci):[]
                           width:Math.min(parent.width,parent.height);height:width;anchors.centerIn:parent
                           TapHandler {onTapped:if(secondPanel.tab)controller.switchTab(secondPanel.tab.index)}
                           HoverHandler {cursorShape:Qt.PointingHandCursor}}
                }
                RowLayout {visible:!!secondPanel.tab;Layout.fillWidth:true;spacing:6
                    Label {Layout.fillWidth:true;elide:Text.ElideRight;color:win.muted;font.pixelSize:Math.round(11*win.textScale)
                           text:secondPanel.tab?secondPanel.tab.title+(secondPanel.tab.move?" · "+secondPanel.tab.move:""):""}
                    TButton {objectName:"swapBoards";text:qsTr("Rendre actif");onClicked:controller.switchTab(secondPanel.tab.index)
                             ToolTip.visible:hovered;ToolTip.text:qsTr("Le moteur, l’arbre et la notation passent à cet échiquier.")}
                }
            }
        }
    }
    Component {id:panelBook
        Item {
                                    ListView {id:bookList;anchors.fill:parent;anchors.margins:6;objectName:"bookMoves";model:controller.bookMoves;clip:true;spacing:0
                                        delegate:ItemDelegate {
                                            required property var modelData
                                            width:bookList.width;padding:3;onClicked:controller.move(modelData.uci)
                                            Accessible.name:modelData.san+", "+modelData.percent+qsTr(" % du livre")
                                            contentItem:RowLayout {spacing:8
                                                Label {text:modelData.san;Layout.preferredWidth:58;font.weight:Font.DemiBold}
                                                Rectangle {Layout.preferredWidth:Math.max(2,140*modelData.percent/100);implicitHeight:8;color:win.accent;opacity:.7}
                                                Label {text:modelData.percent+" %";color:win.muted;Layout.fillWidth:true}
                                            }
                                        }
                                        Label {anchors.centerIn:parent;width:parent.width-24;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap;visible:controller.bookMoves.length===0
                                            text:controller.preferences.bookPath?qsTr("Position absente du livre."):qsTr("Aucun livre d’ouvertures (.bin, .ctg, .abk ou .bkt) : indiquez-le dans Paramètres.")
                                            color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                                    }
        }
    }
    Component {id:panelOnline
        Item {
            OnlineExplorer {objectName:"onlineExplorer";backend:controller;anchors.fill:parent;anchors.margins:6
                            active:!!parent.parent&&!!parent.parent.panelActive&&win.page===2}
        }
    }
    Component {id:panelReader
        BookReader {objectName:"bookReader";backend:controller}
    }
    Component {id:panelNotes
        Item {
            ColumnLayout {anchors.fill:parent;spacing:0
                                // Les symboles d'annotation, comme dans En Croissant : le coup, la position,
                                // les idées. Un clic pose le symbole, un second l'ôte ; un symbole de coup
                                // ou de position remplace le précédent de sa famille.
                                Flow {objectName:"nagPalette";Layout.fillWidth:true;Layout.margins:4;spacing:3;visible:!controller.state.training
                                    // Initiative, attaque… existent pour chaque camp : celui qui vient de jouer.
                                    readonly property bool blackMoved:!!controller.state.whiteTurn
                                    readonly property var groups:[
                                        [[3,"!!",qsTr("Excellent coup")],[1,"!",qsTr("Bon coup")],[5,"!?",qsTr("Coup intéressant")],[6,"?!",qsTr("Coup douteux")],
                                         [2,"?",qsTr("Erreur")],[4,"??",qsTr("Gaffe")],[7,"□",qsTr("Seul coup")]],
                                        [[18,"+−",qsTr("Les Blancs gagnent")],[16,"±",qsTr("Avantage blanc")],[14,"⩲",qsTr("Léger avantage blanc")],[10,"=",qsTr("Égalité")],
                                         [13,"∞",qsTr("Position incertaine")],[15,"⩱",qsTr("Léger avantage noir")],[17,"∓",qsTr("Avantage noir")],[19,"−+",qsTr("Les Noirs gagnent")]],
                                        [[146,"N",qsTr("Nouveauté")],[36,"↑",qsTr("Initiative"),1],[40,"→",qsTr("Attaque"),1],[132,"⇆",qsTr("Contre-jeu"),1],
                                         [44,"=∞",qsTr("Compensation"),1],[32,"⟳",qsTr("Avance de développement"),1],[22,"⨀",qsTr("Zugzwang"),1],
                                         [140,"Δ",qsTr("Avec l’idée"),0],[138,"⊕",qsTr("Zeitnot"),1]]]
                                    Repeater {model:parent.groups.length
                                        Row {required property int index;spacing:2
                                            readonly property var symbols:parent.groups[index]
                                            Repeater {model:parent.symbols
                                                AbstractButton {
                                                    required property var modelData
                                                    readonly property int nag:modelData[0]+(modelData[3]&&parent.parent.parent.blackMoved?1:0)
                                                    readonly property bool on:(controller.state.nags||[]).indexOf(nag)>=0
                                                    objectName:"nag"+modelData[0]
                                                    enabled:controller.state.node>0
                                                    width:Math.max(Math.round(24*win.textScale),symbol.implicitWidth+8);height:Math.round(24*win.textScale)
                                                    hoverEnabled:true;focusPolicy:Qt.TabFocus
                                                    Accessible.name:modelData[2];Accessible.checked:on;Accessible.role:Accessible.CheckBox
                                                    ToolTip.visible:hovered;ToolTip.delay:300;ToolTip.text:modelData[2]
                                                    contentItem:Label {id:symbol;text:parent.modelData[1];horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
                                                        font.weight:Font.DemiBold;color:parent.on?win.fg:win.muted}
                                                    background:Rectangle {radius:4;color:parent.on?Qt.rgba(win.accent.r,win.accent.g,win.accent.b,.2):parent.hovered?win.raised:"transparent"
                                                        border.color:parent.on?win.accent:win.line;opacity:parent.enabled?1:.4}
                                                    onClicked:controller.setNag(nag)}}
                                            Rectangle {width:1;height:Math.round(20*win.textScale);color:win.line;anchors.verticalCenter:parent.verticalCenter}
                                        }}
                                    TButton {text:qsTr("Effacer");flat:true;enabled:(controller.state.nags||[]).length>0;onClicked:controller.setNag(0)}
                                    TButton {text:"↑";enabled:controller.state.node>0;onClicked:controller.promote();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Promouvoir en ligne principale")}
                                }
                                ScrollView {Layout.fillWidth:true;Layout.fillHeight:true;Layout.leftMargin:4;Layout.rightMargin:4;Layout.bottomMargin:4
                                    TextArea {id:note;objectName:"positionNote";text:controller.state.comment;readOnly:controller.state.training;placeholderText:qsTr("Une idée, un plan, une question…");wrapMode:TextEdit.Wrap;font.pixelSize:Math.round(12*controller.preferences.fontScale*controller.preferences.uiScale);selectByMouse:true
                                        onTextChanged:if(activeFocus&&text!==controller.state.comment)controller.setComment(text)
                                    }
                                }
            }
        }
    }
    Component {id:panelGraph
        Item {
                            ColumnLayout {anchors.fill:parent;anchors.margins:6;spacing:4;visible:controller.review.length>0
                                RowLayout {Layout.fillWidth:true;spacing:6
                                    Label {text:qsTr("Évaluations du point de vue des Blancs");elide:Text.ElideRight;Layout.fillWidth:true;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                                    TButton {text:qsTr("Détails");flat:true;onClicked:reviewDialog.open();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Ouvrir le bilan complet : précision par phase, fautes expliquées, exercices.")}
                                }
                                EvalGraph {Layout.fillWidth:true;Layout.fillHeight:true;backend:controller}
                            }
            Label {anchors.centerIn:parent;width:parent.width-24;visible:controller.review.length===0;wrapMode:Text.Wrap
                   horizontalAlignment:Text.AlignHCenter;color:win.muted
                   text:qsTr("La courbe paraît après le bilan de la partie (bouton Bilan).")}
        }
    }
    Component {id:panelEngine
        Item {
                            ColumnLayout {anchors.fill:parent;anchors.margins:6;spacing:4
                                // L'état du moteur passe au-dessus des boutons quand le panneau est
                                // étroit : sur une seule rangée, les boutons le recouvraient.
                                GridLayout {id:engineHeader;Layout.fillWidth:true;readonly property bool narrow:width<420*win.textScale;columnSpacing:6;rowSpacing:2
                                    columns:engineStatusLabel.implicitWidth+engineControls.implicitWidth+6>width?1:2
                                    Label {id:engineStatusLabel;visible:text!=="";text:win.systemText(controller.engineStatus)+(controller.state.opening?" · "+controller.state.opening:"");elide:Text.ElideRight;Layout.fillWidth:true;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                                    RowLayout {id:engineControls;spacing:6;Layout.alignment:Qt.AlignRight
                                    // Sans moteur configuré, « Analyser » ne mène nulle part et rien
                                    // ne dit où en choisir un : premier mur venu pour qui découvre.
                                    TButton {visible:!controller.preferences.enginePath;text:qsTr("Choisir un moteur…");accent:true
                                             // D'abord chercher : la plupart du temps Stockfish est déjà là.
                                             onClicked:{if(controller.useDetectedEngine()==="")settingsDialog.open()}
                                             ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Stockfish depuis votre distribution, ou un moteur du catalogue dans Bibliothèque → Téléchargements.")}
                                    // Le nombre de lignes, comme les boutons − / + de ChessBase.
                                    RowLayout {visible:!!controller.preferences.enginePath;spacing:0
                                        TButton {objectName:"fewerLines";text:"−";flat:true;implicitWidth:26;visible:!engineHeader.narrow;enabled:controller.preferences.multiPV>1
                                                 onClicked:controller.setEngineLines(controller.preferences.multiPV-1)
                                                 Accessible.name:qsTr("Une ligne de moins")}
                                        // Un clic propose les nombres courants, la molette ajuste d'une ligne.
                                        Label {objectName:"engineLineCount";text:controller.preferences.multiPV===1?qsTr("1 ligne"):qsTr("%1 lignes").arg(controller.preferences.multiPV);color:win.muted
                                               font.pixelSize:Math.round(11*win.textScale);Layout.minimumWidth:Math.round(52*win.textScale);horizontalAlignment:Text.AlignHCenter
                                               ToolTip.visible:countHover.hovered&&!linesMenu.visible;ToolTip.text:qsTr("Lignes du moteur (1 à 100). Plus de lignes coûtent de la profondeur.")
                                               HoverHandler {id:countHover;cursorShape:Qt.PointingHandCursor}
                                               TapHandler {onTapped:linesMenu.popup()}
                                               WheelHandler {onWheel:function(event){controller.setEngineLines(controller.preferences.multiPV+(event.angleDelta.y>0?1:-1))}}
                                               Menu {id:linesMenu
                                                   Repeater {model:[1,3,5,10,20,50,100]
                                                       MenuItem {required property int modelData;text:modelData===1?qsTr("1 ligne"):qsTr("%1 lignes").arg(modelData)
                                                           checkable:true;checked:controller.preferences.multiPV===modelData;onTriggered:controller.setEngineLines(modelData)}}
                                                   // Panneau étroit : le nuage et la menace quittent la rangée pour ce menu.
                                                   MenuSeparator {visible:engineHeader.narrow;height:visible?implicitHeight:0}
                                                   MenuItem {visible:engineHeader.narrow;height:visible?implicitHeight:0;text:qsTr("Nuage");checkable:true;checked:!!controller.preferences.cloudEval
                                                       onTriggered:controller.setPreference("cloudEval",!controller.preferences.cloudEval)}
                                                   MenuItem {visible:engineHeader.narrow;height:visible?implicitHeight:0;text:qsTr("Menace");checkable:true;checked:!!controller.state.threat
                                                       enabled:!controller.state.training&&!controller.state.playing;onTriggered:controller.toggleThreat()}}}
                                        TButton {objectName:"moreLines";text:"+";flat:true;implicitWidth:26;visible:!engineHeader.narrow;enabled:controller.preferences.multiPV<100
                                                 onClicked:controller.setEngineLines(controller.preferences.multiPV+1)
                                                 Accessible.name:qsTr("Une ligne de plus")}
                                    }
                                    TButton {objectName:"toggleCloud";visible:!!controller.preferences.enginePath&&!engineHeader.narrow;text:qsTr("Nuage");accent:!!controller.preferences.cloudEval
                                             onClicked:controller.setPreference("cloudEval",!controller.preferences.cloudEval)
                                             ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Montre aussitôt l’analyse que Lichess garde pour la position, souvent plus profonde. La position est envoyée à Lichess.")}
                                    TButton {objectName:"toggleThreat";visible:!!controller.preferences.enginePath&&!engineHeader.narrow;text:qsTr("Menace");accent:!!controller.state.threat;enabled:!controller.state.training&&!controller.state.playing;onClicked:controller.toggleThreat();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Ce que jouerait l’adversaire si vous passiez votre tour (touche M).")}
                                    TButton {objectName:"toggleEngineAnalysis";visible:!!controller.preferences.enginePath;text:controller.state.analysis?qsTr("Arrêter"):qsTr("Analyser");accent:!controller.state.analysis;enabled:!controller.state.training;onClicked:controller.toggleAnalysis()}
                                    }
                                }
                                // Le nuage de Lichess, tant qu'il voit plus loin que le moteur local.
                                RowLayout {objectName:"cloudEvalRow";Layout.fillWidth:true;spacing:8
                                    readonly property var c:controller.cloudEval
                                    visible:controller.state.analysis&&!!c.eval&&c.depth>((controller.engineLines[0]||{}).fen===controller.engineFen?(controller.engineLines[0].depth||0):0)
                                    Label {text:"☁ "+(parent.c.eval||"");font.weight:Font.DemiBold;Layout.preferredWidth:Math.round(56*win.textScale);horizontalAlignment:Text.AlignHCenter}
                                    Label {text:parent.c.line||"";elide:Text.ElideRight;Layout.fillWidth:true}
                                    Label {text:qsTr("Lichess · d%1").arg(parent.c.depth||0);color:win.muted;font.pixelSize:Math.round(11*win.textScale)}
                                }
                                // La difficulté : combien de coups gardent l'essentiel des chances du meilleur.
                                Label {objectName:"positionDifficulty";Layout.fillWidth:true;elide:Text.ElideRight;color:kept===1?win.accent:win.muted;font.pixelSize:Math.round(11*win.textScale)
                                    readonly property var lines:controller.engineLines
                                    readonly property int kept:win.goodMoves(lines,!!controller.state.whiteTurn)
                                    visible:controller.state.analysis&&kept>0&&lines[0].fen===controller.engineFen
                                    text:kept===1?qsTr("Un seul bon coup : le suivant perd %1 % de chances de gain.").arg(Math.round(win.moverChances(lines[0],controller.state.whiteTurn)-win.moverChances(lines[1],controller.state.whiteTurn)))
                                        :kept===lines.length?qsTr("Au moins %1 coups se valent.").arg(kept):qsTr("%1 bons coups.").arg(kept)
                                    ToolTip.visible:goodHover.hovered;ToolTip.text:qsTr("Un bon coup garde au moins neuf dixièmes des chances de gain du meilleur, à cinq points près. Trois lignes ou plus donnent une idée plus juste.")
                                    HoverHandler {id:goodHover}}
                                ListView {
                                    Layout.fillWidth:true;Layout.fillHeight:true;visible:controller.state.analysis;clip:true;model:controller.engineLinesModel;spacing:2
                                    // Dix mises à jour par seconde remplacent tout le modèle : les lignes
                                    // sont recyclées au lieu d'être recréées à chaque fois.
                                    reuseItems:true
                                    delegate:RowLayout {
                                        required property var modelData
                                        required property int index
                                        width:ListView.view.width;spacing:8
                                        // Une ligne de la position précédente, en attendant les nouvelles.
                                        opacity:modelData.fen===controller.engineFen?1:.4
                                        // L'évaluation en pastille, claire si les Blancs sont mieux, sombre sinon, comme
                                        // sur Lichess : le signe se lit avant le chiffre.
                                        Rectangle {Layout.preferredWidth:Math.round(56*win.textScale);Layout.preferredHeight:Math.round(20*win.textScale);radius:4
                                            readonly property bool black:String(modelData.eval).indexOf("-")===0||String(modelData.eval).indexOf("#-")===0
                                            color:black?"#2a2926":"#f4f1ea";border.color:win.line
                                            Label {anchors.centerIn:parent;text:modelData.eval;font.weight:Font.DemiBold;color:parent.black?"#f4f1ea":"#2a2926"
                                                   font.pixelSize:Math.round(12*win.textScale)}}
                                        // Gain, nulle, perte selon le moteur (vus des Blancs), comme dans
                                        // Nibbler : une évaluation de +1 ne dit pas si la nulle reste probable.
                                        Item {objectName:"engineWdl";visible:!!modelData.wdl;Layout.preferredWidth:44;Layout.preferredHeight:8
                                            readonly property var w:modelData.wdl||[0,1000,0]
                                            Row {anchors.fill:parent
                                                Rectangle {width:parent.width*parent.parent.w[0]/1000;height:parent.height;color:"#f4f1ea"}
                                                Rectangle {width:parent.width*parent.parent.w[1]/1000;height:parent.height;color:"#9a958b"}
                                                Rectangle {width:parent.width*parent.parent.w[2]/1000;height:parent.height;color:"#2a2926"}}
                                            Rectangle {anchors.fill:parent;color:"transparent";border.color:win.line;radius:1}
                                            HoverHandler {id:wdlHover}
                                            ToolTip.visible:wdlHover.hovered;ToolTip.delay:300
                                            ToolTip.text:qsTr("Blancs %1 % · nulle %2 % · Noirs %3 % (estimation du moteur)").arg(Math.round(w[0]/10)).arg(Math.round(w[1]/10)).arg(Math.round(w[2]/10))}
                                        Label {text:controller.moveLabel(modelData.san);elide:Text.ElideRight;Layout.fillWidth:true}
                                        Label {text:"d"+modelData.depth+" · "+Math.round(Number(modelData.nps)/1000)+" kN/s";color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                                        TButton {text:"+";flat:true;implicitWidth:24;implicitHeight:22;onClicked:controller.addEngineLine(index);ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Ajouter cette ligne à l’étude")}
                                    }
                                }
                                Label {Layout.fillWidth:true;Layout.fillHeight:true;visible:!controller.state.analysis&&!!controller.preferences.enginePath
                                       verticalAlignment:Text.AlignTop;topPadding:6;wrapMode:Text.Wrap;color:win.muted;font.pixelSize:Math.round(11*win.textScale)
                                       text:qsTr("« Analyser » lance le moteur sur la position affichée ; il suit chaque coup joué ou parcouru.")}
                            }
        }
    }
    // Les panneaux détachés : une fenêtre par demande, détruite à sa fermeture.
    function detach(panel) {
        var component = Qt.createComponent("PanelWindow.qml")
        var w = component.createObject(win, {backend: controller, panel: panel})
        if (w) w.show()
        return w
    }
    // Une disposition : la place de l'échiquier, les hauteurs du panneau de droite,
    // l'échiquier seul ou non, et l'onglet de notation ouvert.
    function currentLayout(name) {
        return {name: name, ratio: boardPanel.width / Math.max(1, analysisSplit.width),
                dock: JSON.stringify(dockLayout), boardOnly: win.boardOnly}
    }
    // Un style prédéfini : ses barres, et la disposition des panneaux qui va avec.
    readonly property var croissantDock: ({left: [], bottom: [],
        right: [{panels: ["notation", "tree", "games", "book", "online"], current: 0},
                {panels: ["notes"], current: 0}, {panels: ["engine", "graph"], current: 0}]})
    function applyStyle(style) {
        controller.setPreference("interfaceStyle", style)
        saveDock(JSON.parse(JSON.stringify(style === "croissant" ? croissantDock : dockDefault)))
    }
    function applyInterfaceProfile(p) {
        controller.applyInterfaceProfile(p.name)
        if (p.dock) saveDock(parseDock(p.dock))
    }
    function applyLayout(layout) {
        win.page = 2
        win.boardOnly = !!layout.boardOnly
        controller.setPreference("analysisPanelRatio", layout.ratio)
        if (layout.dock) saveDock(parseDock(layout.dock))
    }
    // Le coup fautif sous les yeux, d'après le bilan : relu à chaque coup et à chaque bilan.
    readonly property var reviewSpot:(controller.review,controller.reviewMarks(controller.state.node))
    // La place de la partie dans vos répertoires, ajoutée à la ligne d'état sous l'échiquier.
    // Une propriété, pas un appel dans le libellé : recalculée quand la position change, pas
    // à chaque message.
    readonly property string repertoireNoteText: repertoireNote(controller.state.fen, controller.repertoires, controller.state.training, controller.state.playing)
    function repertoireNote(fen, repertoires, training, playing) {
        if (training || playing || !controller.state.node || !(repertoires||[]).length) return ""
        const exit = controller.repertoireExit()
        if (!exit.name) return ""
        const expected = (exit.expected||[]).slice(0, 3).join(", ")
        if (exit.inside) return "  ·  "+qsTr("Répertoire « %1 » : suite prévue %2").arg(exit.name).arg(expected)
        return "  ·  "+(exit.mine?qsTr("Vous quittez « %1 » avec %2 (prévu : %3)"):qsTr("L’adversaire sort de « %1 » avec %2 (prévu : %3)")).arg(exit.name).arg(exit.move).arg(expected)
    }
    property int windowedState:Window.Windowed // fenêtre ou agrandie, à retrouver en quittant le plein écran
    function setFullScreen(on){
        if(on===(visibility===Window.FullScreen))return
        if(on)windowedState=visibility===Window.Maximized?Window.Maximized:Window.Windowed
        visibility=on?Window.FullScreen:windowedState
    }
    function toggleFullScreen(){setFullScreen(visibility!==Window.FullScreen)}
    property bool presenting:false
    property bool boardOnlyBefore:false
    function togglePresentation(){
        presenting=!presenting
        if(presenting){boardOnlyBefore=boardOnly;page=2}
        boardOnly=presenting||boardOnlyBefore
        setFullScreen(presenting)
    }
    function bestGamesHere(){page=1;positionCheck.checked=true;pawnCheck.checked=false;trashCheck.checked=false;var f=Object.assign({},advanced);f.sort="elo";f.reverse=false;advanced=f;applyAdvanced()}
    // Une recherche enregistrée : tout ce que la bibliothèque filtre, sous un nom.
    function currentSearch(){return {text:searchField.text,result:resultBox.currentIndex,favorite:favoriteCheck.checked,position:positionCheck.checked,pawns:pawnCheck.checked,trash:trashCheck.checked,filters:Object.assign({},advanced)}}
    function applySearch(s){page=1;searchField.text=s.text||"";resultBox.currentIndex=s.result||0;favoriteCheck.checked=!!s.favorite;positionCheck.checked=!!s.position;pawnCheck.checked=!!s.pawns;trashCheck.checked=!!s.trash;advanced=Object.assign({},s.filters||{});searchTimer.stop();applyAdvanced()}
    function sortLibrary(key){var f=Object.assign({},advanced);f.reverse=(f.sort||"updated")===key?!f.reverse:false;f.sort=key;advanced=f;applyAdvanced()}
    Connections {target:controller;function onBasesMerged(id){win.openBase(id)}
        function onLibraryOpened(){win.selectedBaseId=0;win.openBaseIds=[];win.advanced=({});baseBox.currentIndex=0;win.filterLibrary()}}
    readonly property var baseFilters:["PGN (*.pgn)",qsTr("Base SCID (*.si4)"),qsTr("Base ChessBase (*.cbh)")]
    function openExport(all) {exportAll=all;exportDialog.open()}
    // Depuis la fenêtre des bases : la liste des parties de cette base.
    // Comme dans ChessBase, une base s'ouvre sur toutes ses parties : les filtres restés
    // d'une recherche précédente sont levés.
    function openBases(ids) {if(ids.length<2){if(ids.length)openBase(ids[0]);return}openBaseIds=ids;showBase(0)}
    function openBase(id) {openBaseIds=[];showBase(id)}
    function showBase(id) {selectedBaseId=id;baseBox.settle()
        searchField.text="";resultBox.currentIndex=0;favoriteCheck.checked=false;positionCheck.checked=false;pawnCheck.checked=false;trashCheck.checked=false
        advanced=({});searchTimer.stop();page=1;filterLibrary()}

    property real uiScale: controller.preferences.uiScale
    property real textScale: controller.preferences.fontScale * uiScale
    property string uiLanguage: controller.preferences.language
    onUiLanguageChanged: controller.retranslateUi(win)
    function systemText(text) { var language=controller.preferences.language; return controller.uiText(text) }
    Rectangle {anchors.fill: parent; color: win.bg}
    // Classic desktop structure: menu bar, a slim row of workspace tabs, then dense panes.
    // Ce que l'interface montre, selon le style choisi (Paramètres → Interface).
    readonly property bool showRibbon: !!controller.preferences.showRibbon
    readonly property bool showMenus: !!controller.preferences.showMenuBar
    readonly property bool showSidebar: !!controller.preferences.showSidebar
    readonly property bool showPageTabs: !!controller.preferences.showPageTabs
    menuBar: showMenus ? classicMenus : null
    MenuBar {
        id: classicMenus
        visible: win.showMenus
        objectName: "mainMenuBar"
        font.pixelSize: Math.round(12*win.textScale)
        // La barre de menus prend le ton du fond, avec un filet dessous : en blanc pur, elle
        // tranchait sur le papier du thème clair comme une bande rapportée.
        background: Rectangle {
            implicitHeight: 28*win.uiScale
            color: win.bg
            Rectangle {anchors.bottom:parent.bottom;width:parent.width;height:1;color:win.line;opacity:.6}
        }
        Menu { title: qsTr("&Fichier")
            MenuItem {text: qsTr("Nouvelle étude"); onTriggered: controller.newGame()}
            MenuItem {text: qsTr("Importer des parties…"); onTriggered: importDialog.open()}
            MenuItem {text: qsTr("Comptes Lichess et Chess.com…"); onTriggered: accountsDialog.open()}
            MenuItem {text: qsTr("Bilan de vos compétences…"); onTriggered: skillDialog.open()}
            MenuItem {text: qsTr("Imports PGN reprenables…"); onTriggered: importsDialog.open()}
            MenuSeparator {}
            MenuItem {text: qsTr("Enregistrer l’étude"); enabled: !controller.state.training; onTriggered: controller.saveGame()}
            MenuItem {text: qsTr("Exporter la bibliothèque…"); onTriggered: win.openExport(true)}
            MenuItem {text: qsTr("Exporter un livre Polyglot…"); onTriggered: polyglotDialog.open()}
            MenuSeparator {}
            MenuItem {text: qsTr("Ouvrir une bibliothèque…"); onTriggered: openDatabaseDialog.open()}
            MenuItem {text: qsTr("Sauvegarde complète…"); onTriggered: backupDialog.open()}
            MenuItem {text: qsTr("Restaurer une sauvegarde…"); onTriggered: backupsDialog.open()}
            MenuItem {objectName: "syncMenu"; text: qsTr("Synchroniser entre appareils…"); onTriggered: syncDialog.open()}
            MenuItem {text: qsTr("Trait64 sur une clé USB…"); onTriggered: portableDialog.open()}
            MenuSeparator {}
            MenuItem {text: qsTr("Quitter"); onTriggered: win.close()}
        }
        Menu { title: qsTr("É&dition")
            MenuItem {text: qsTr("Annuler", "modification"); enabled: controller.state.canUndo; onTriggered: controller.undo()}
            MenuItem {text: qsTr("Rétablir"); enabled: controller.state.canRedo; onTriggered: controller.redo()}
            MenuSeparator {}
            MenuItem {text: qsTr("Copier la FEN"); onTriggered: controller.copyText("fen")}
            MenuItem {text: qsTr("Ouvrir sur un téléphone (QR)…"); onTriggered: positionQr.open()}
            MenuItem {text: qsTr("Copier le PGN"); onTriggered: controller.copyText("pgn")}
            MenuItem {text: qsTr("Charger une FEN…"); onTriggered: fenDialog.open()}
            MenuItem {text: qsTr("Éditer la position…"); onTriggered: positionEditor.open()}
            MenuItem {objectName: "captureScreen"; text: qsTr("Lire un échiquier à l’écran…"); onTriggered: controller.captureScreen(win)}
        }
        Menu { title: qsTr("&Partie")
            MenuItem {text: qsTr("Informations de la partie…"); onTriggered: tagsDialog.open()}
            MenuItem {text: controller.state.playing ? qsTr("Arrêter la partie") : qsTr("Jouer une partie…"); onTriggered: controller.state.playing ? controller.stopPlaying() : playDialog.open()}
            MenuItem {text: qsTr("Nouvelle partie Chess960…"); onTriggered: chess960Dialog.open()}
            MenuItem {text: qsTr("Variantes…"); onTriggered: variantsDialog.open()}
            MenuItem {text: qsTr("Jouer sur Lichess…"); onTriggered: onlinePlay.open()}
            MenuItem {text: qsTr("Ligue…"); onTriggered: leagueDialog.open()}
            MenuItem {text: qsTr("Simultanée…"); onTriggered: simulDialog.open()}
            MenuItem {text: qsTr("Feuille de partie en photo…"); onTriggered: sheetDialog.open()}
            MenuItem {objectName: "togetherMenu"; text: qsTr("Analyser à plusieurs…"); onTriggered: togetherDialog.open()}
            MenuItem {text: qsTr("Tournois à venir…"); onTriggered: upcomingDialog.open()}
            MenuItem {objectName: "nearbyMenu"; text: qsTr("Échiquier partagé…"); onTriggered: nearbyDialog.open()}
            MenuItem {text: qsTr("Incrustation pour le direct…"); onTriggered: overlayDialog.open()}
            MenuSeparator {}
            MenuItem {text: qsTr("Mon analyse d’abord…"); enabled: !controller.state.training; onTriggered: ownDialog.open()}
            MenuItem {text: qsTr("Bilan de la partie…"); enabled: !controller.state.training; onTriggered: reviewDialog.open()}
            MenuItem {text: qsTr("Chercher la nouveauté"); onTriggered: controller.findNovelty()}
            MenuItem {text: qsTr("Identifier l’ouverture"); onTriggered: controller.identifyOpening()}
            MenuItem {text: qsTr("Tableau du tournoi"); enabled: controller.state.savedId > 0; onTriggered: crosstableDialog.load().show(controller.state.savedId)}
            MenuSeparator {}
            MenuItem {text: qsTr("Exporter le diagramme…"); onTriggered: diagramDialog.open()}
            MenuItem {text: qsTr("Animer la partie en GIF…"); onTriggered: gifDialog.open()}
            MenuItem {text: qsTr("Partie en vidéo verticale…"); onTriggered: videoDialog.open()}
            MenuItem {text: qsTr("Exporter l’étude en PDF…"); onTriggered: pdfOptions.open()}
            MenuItem {text: qsTr("Envoyer vers une étude Lichess…"); onTriggered: lichessStudyDialog.open()}
        }
        Menu { title: qsTr("&Moteur")
            MenuItem {text: controller.state.analysis ? qsTr("Arrêter l’analyse") : qsTr("Analyser la position"); enabled: !controller.state.training; onTriggered: controller.toggleAnalysis()}
            MenuItem {text: qsTr("Analyses en arrière-plan…"); onTriggered: analysisQueueDialog.open()}
            MenuItem {text: qsTr("Comparer plusieurs moteurs…"); onTriggered: compareDialog.open()}
            MenuItem {text: qsTr("Tournoi de moteurs…"); onTriggered: tournamentDialog.open()}
            MenuSeparator {}
            MenuItem {text: qsTr("Moteurs et bases à télécharger…"); onTriggered: downloadsDialog.open()}
            MenuItem {text: qsTr("Paramètres du moteur…"); onTriggered: settingsDialog.open()}
        }
        Menu { title: qsTr("&Base")
            MenuItem {text: qsTr("Bibliothèque"); onTriggered: win.page = 1}
            MenuItem {text: qsTr("Recherche avancée…"); onTriggered: {win.page = 1; advancedDialog.open()}}
            MenuItem {text: qsTr("Doublons de coups"); onTriggered: {win.page = 1; controller.findDuplicates()}}
            MenuItem {text: qsTr("Fusionner les doublons"); enabled: !controller.busy; onTriggered: {win.page = 1; controller.mergeDuplicates()}}
            MenuItem {objectName: "duelMenu"; text: qsTr("Comparer deux joueurs…"); onTriggered: duelDialog.open()}
            MenuItem {objectName: "prepareOpponentMenu"; text: qsTr("Préparer un joueur…"); onTriggered: opponentPrep.open()}
            MenuItem {objectName: "referenceMenu"; text: qsTr("Base de référence…"); onTriggered: referenceBase.open()}
            MenuItem {text: qsTr("Nouveautés de la semaine…"); onTriggered: noveltiesDialog.open()}
            MenuItem {text: qsTr("Comparer avec une autre base…"); onTriggered: compareLibraryDialog.open()}
            MenuItem {text: qsTr("Tournois de la bibliothèque…"); onTriggered: tournamentFinder.open()}
            MenuItem {text: qsTr("Organiser un tournoi…"); onTriggered: clubTournament.open()}
            MenuItem {text: qsTr("Graphiques de la sélection…"); onTriggered: libraryCharts.open()}
            MenuItem {text: qsTr("Supprimer la base…"); enabled: win.selectedBaseId > 0; onTriggered: removeBaseDialog.ask(win.selectedBaseId)}
            MenuItem {text: qsTr("Fusionner les parties affichées en une étude"); enabled: controller.games.length > 1; onTriggered: controller.mergeShownGames()}
            MenuItem {text: qsTr("Tournois en direct…"); onTriggered: liveDialog.open()}
            MenuSeparator {}
            MenuItem {text: qsTr("Dossier de la position…"); onTriggered: openingReportDialog.open()}
            MenuItem {text: qsTr("Préparation par position…"); onTriggered: preparationDialog.open()}
            MenuItem {text: qsTr("Mes répertoires…"); onTriggered: repertoiresDialog.open()}
            MenuItem {text: qsTr("Joueurs"); onTriggered: win.page = 6}
        }
        Menu { title: qsTr("&Entraînement")
            MenuItem {text: qsTr("Puzzles tactiques…"); onTriggered: puzzlesDialog.open()}
            MenuItem {text: qsTr("Coordonnées…"); onTriggered: coordinatesDialog.open()}
            MenuItem {text: qsTr("Mats types…"); onTriggered: matesDialog.open()}
            MenuItem {text: qsTr("Quelle ouverture ?"); onTriggered: openingQuizDialog.open()}
            MenuItem {text: qsTr("Devinez l’Elo"); onTriggered: guessEloDialog.open()}
            MenuItem {text: qsTr("Défis de l’échiquier"); onTriggered: challengesDialog.open()}
            MenuItem {text: qsTr("Pendule d’échecs"); onTriggered: clockDialog.open()}
            MenuItem {text: qsTr("Mon activité"); onTriggered: activityDialog.open()}
            MenuItem {objectName: "lessonsMenu"; text: qsTr("Leçons de stratégie et de finales…"); onTriggered: lessonsDialog.open()}
            MenuItem {text: qsTr("Positions à jouer…"); onTriggered: endgamesDialog.open()}
            MenuItem {text: qsTr("Calcul de tête…"); onTriggered: mindDialog.open()}
            MenuItem {text: qsTr("Structures de pions…"); onTriggered: formationsDialog.open()}
            MenuItem {text: qsTr("Calculateur Elo et normes…"); onTriggered: eloDialog.open()}
            MenuItem {text: qsTr("Deviner les coups des Blancs"); enabled: !controller.busy; onTriggered: controller.startGuessing(true)}
            MenuItem {text: qsTr("Deviner les coups des Noirs"); enabled: !controller.busy; onTriggered: controller.startGuessing(false)}
            MenuItem {text: qsTr("Coup à trouver (question d’entraînement)"); checkable: true; checked: !!controller.state.question; enabled: !controller.state.training && controller.state.node > 0; onTriggered: controller.toggleQuestion()}
            MenuItem {text: qsTr("Rédiger la question…"); enabled: !controller.state.training && controller.state.node > 0; onTriggered: questionEditor.load().edit()}
            MenuItem {text: qsTr("Répondre aux questions de l’étude"); enabled: !controller.busy; onTriggered: controller.startQuestions()}
            MenuItem {text: qsTr("Vérifier mes variantes (exercice de Stoyko)…"); onTriggered: stoykoDialog.open()}
            MenuItem {text: qsTr("Réviser la prochaine carte"); enabled: (controller.stats.due||0) > 0; onTriggered: controller.nextDueCard()}
            MenuItem {text: qsTr("Réviser un répertoire…"); onTriggered: repertoiresDialog.open()}
            MenuItem {text: qsTr("Tableau d’entraînement"); onTriggered: win.page = 4}
        }
        Menu { title: qsTr("&Affichage")
            MenuItem {text: win.light ? qsTr("Thème sombre") : qsTr("Thème clair"); onTriggered: {controller.setPreference("lightTheme", !win.light); controller.setPreference("backgroundColor", "")}}
            MenuItem {text: qsTr("Pièces, échiquier et couleurs…"); onTriggered: appearanceDialog.open()}
            MenuItem {text: qsTr("Arbre des variantes"); onTriggered: variationTreeDialog.open()}
            MenuItem {text: qsTr("Échiquier seul"); checkable: true; checked: win.boardOnly; onTriggered: {win.boardOnly = checked; win.page = 2}}
            TabsMenu {backend: controller; names: win.nav}
            Menu { title: qsTr("Détacher dans une fenêtre")
                MenuItem {objectName: "detachBoard"; text: qsTr("Échiquier"); onTriggered: win.detach("board")}
                MenuItem {text: qsTr("Notation"); onTriggered: win.detach("notation")}
                MenuItem {text: qsTr("Courbe du bilan"); onTriggered: win.detach("graph")}
            }
            Menu { title: qsTr("Panneaux")
                Repeater {
                    model: ["notation", "tree", "games", "book", "online", "notes", "engine", "graph", "board2", "reader"]
                    MenuItem {required property string modelData
                        text: win.panelTitle(modelData); checkable: true
                        checked: !!win.locate(win.dockLayout, modelData); onTriggered: win.togglePanel(modelData)}
                }
                MenuSeparator {}
                MenuItem {objectName: "resetDock"; text: qsTr("Disposition d’origine"); onTriggered: win.resetDock()}
            }
            MenuItem {objectName: "readBeside"; text: qsTr("Lire un livre à côté de l’échiquier"); onTriggered: win.showReader()}
            MenuItem {objectName: "sideBySide"; text: qsTr("Deux échiquiers côte à côte"); onTriggered: win.showSideBySide()}
            MenuItem {text: qsTr("Dispositions de travail…"); onTriggered: layoutsDialog.open()}
            MenuItem {text: qsTr("Plein écran"); checkable: true; checked: win.visibility === Window.FullScreen; onTriggered: win.toggleFullScreen()}
            MenuItem {text: qsTr("Analyse assistée"); checkable: true; checked: !!controller.preferences.assistedAnalysis; onTriggered: controller.setPreference("assistedAnalysis", checked)}
            MenuItem {text: qsTr("Pièces en prise"); checkable: true; checked: !!controller.preferences.showHanging; onTriggered: controller.setPreference("showHanging", checked)}
            MenuItem {text: qsTr("Radiographie"); checkable: true; checked: !!controller.preferences.showXray; onTriggered: controller.setPreference("showXray", !controller.preferences.showXray)}
            MenuItem {text: qsTr("Relations d’attaque"); checkable: true; checked: !!controller.preferences.showAttacks; onTriggered: controller.setPreference("showAttacks", checked)}
            MenuItem {objectName: "muteSounds"; text: qsTr("Couper le son"); checkable: true; checked: !controller.preferences.sounds; onTriggered: controller.setPreference("sounds", !checked)}
            MenuItem {text: qsTr("Annoncer les coups"); checkable: true; checked: !!controller.preferences.announceMoves; onTriggered: controller.setPreference("announceMoves", checked)}
            MenuItem {text: qsTr("Jouer à la voix"); checkable: true; checked: controller.voice.state === "listening"; onTriggered: controller.toggleVoiceInput()}
            MenuItem {objectName: "ribbonInterface"; text: qsTr("Style ChessBase"); onTriggered: win.applyStyle("chessbase")}
            MenuItem {text: qsTr("Style d’interface…"); onTriggered: settingsDialog.open()}
            MenuItem {text: qsTr("Raccourcis clavier…"); onTriggered: shortcutsDialog.open()}
            MenuItem {text: qsTr("Rechercher une commande…"); onTriggered: commands.open()}
            MenuSeparator {}
            MenuItem {text: qsTr("Paramètres…"); onTriggered: settingsDialog.open()}
        }
        Menu { objectName:"helpMenu"; title: qsTr("&Aide")
            MenuItem {text: qsTr("Guide de l’utilisateur"); onTriggered: guideDialog.load().openAt(0)}
            MenuItem {text: qsTr("Visite guidée"); onTriggered: tourDialog.open()}
            MenuItem {text: qsTr("Aide et raccourcis"); onTriggered: helpDialog.open()}
            MenuItem {text: qsTr("Mises à jour…"); onTriggered: updatesDialog.open()}
        }
    }
    // Une seule navigation, à gauche, comme ChessBase 18 et En Croissant : la rangée
    // d'onglets du haut répétait la barre de menus. Repliée en icônes si la fenêtre est
    // étroite ou si on le demande.
    ColumnLayout {
        anchors.fill: parent; spacing: 0
    Ribbon {
        id: ribbon; objectName: "ribbon"
        visible: win.showRibbon
        Layout.fillWidth: true
        tabs: win.ribbonTabs
        minimized: !!controller.preferences.ribbonMinimized
        // Au-delà d'un sixième de la hauteur, l'échiquier y perdrait trop.
        autoCollapse: (slim ? 64 : 114) * win.textScale > win.height * .16
        // Les commandes de la page ouverte ; l'onglet reste libre ensuite.
        readonly property var tabOfPage: ({0: 2, 1: 2, 2: 3, 3: 2, 4: 5, 5: 1, 6: 2, 7: 1, 8: 3, 9: 1})
        Connections {target: win; function onPageChanged() {if (ribbon.slim) ribbon.current = ribbon.tabOfPage[win.page] ?? 1}}
        Component.onCompleted: if (slim) current = tabOfPage[win.page] ?? 1
        onMinimizedChanged: if (minimized !== !!controller.preferences.ribbonMinimized) controller.setPreference("ribbonMinimized", minimized)
    }
    TrainingSession {
        id: session; objectName: "trainingSession"; Layout.fillWidth: true
        onFinished: minutes => controller.message(controller.counted(qsTr("Séance terminée : %1 minute(s) de travail.").arg(minutes)), false)
    }
    RowLayout {
        Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0
        T64Sidebar {
            id: sidebar; objectName: win.showPageTabs ? "sidebar" : "workspaceTabs"
            visible: win.showSidebar
            Layout.fillHeight: true; Layout.preferredWidth: implicitWidth
            currentPage: win.page; preferences: controller.preferences
            collapsed: !!controller.preferences.sidebarCompact || win.width < 1280
            onPageRequested: function(index) { win.page = index }
            onActionRequested: function(action) {
                if (action === "preparationDialog") preparationDialog.open()
                else if (action === "engineSettings" || action === "settingsDialog") settingsDialog.open()
                else if (action === "collapse") controller.setPreference("sidebarCompact", !controller.preferences.sidebarCompact)
            }
        }
    ColumnLayout {
        Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0
            Rectangle {
                Layout.fillWidth: true; implicitHeight: 34 * controller.preferences.uiScale; color: win.bg
                Rectangle {anchors.bottom: parent.bottom; width: parent.width; height: 1; color: win.line}
                RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 14*win.uiScale; anchors.rightMargin: 8*win.uiScale; spacing: 6
                    Label {visible: !win.showPageTabs; text: win.nav[win.page] || ""; font.weight: Font.DemiBold; Layout.alignment: Qt.AlignVCenter}
                    Label {visible: !win.showPageTabs; text: "·  " + controller.state.title; elide: Text.ElideRight; color: win.muted; Layout.fillWidth: true; Layout.minimumWidth: 0; Layout.alignment: Qt.AlignVCenter}
                    // Les fenêtres de travail en onglets, comme celles de ChessBase : bases,
                    // liste de parties, partie, et le reste.
                    ListView {
                        id: pageTabs; objectName: win.showPageTabs ? "workspaceTabs" : ""
                        visible: win.showPageTabs
                        readonly property bool compact: win.width < 1240 * win.textScale
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumWidth: 0
                        orientation: ListView.Horizontal; clip: true; spacing: 0
                        interactive: contentWidth > width; boundsBehavior: Flickable.StopAtBounds
                        readonly property var hiddenTabs: (controller.preferences.hiddenTabs || []).map(Number)
                        // L’onglet ouvert reste visible même décoché : on sait toujours où l’on est.
                        model: [9, 0, 1, 2, 3, 8, 4, 6, 7, 5].filter(p => hiddenTabs.indexOf(p) < 0 || p === win.page)
                        cacheBuffer: 4000 // tous les onglets existent, même hors de vue
                        Accessible.role: Accessible.PageTabList
                        delegate: AbstractButton {
                            id: pageTab
                            required property int modelData
                            readonly property bool active: win.page === modelData
                            objectName: "pageTab" + modelData
                            height: pageTabs.height
                            width: implicitContentWidth + 22 * win.uiScale
                            hoverEnabled: true
                            focusPolicy: Qt.TabFocus
                            Accessible.role: Accessible.PageTab
                            Accessible.name: win.nav[modelData]
                            Accessible.selected: active
                            readonly property var icons: ({9: "home", 0: "database", 1: "library", 2: "analysis", 3: "openings",
                                                           8: "studies", 4: "training", 6: "players", 7: "profiles", 5: "tools"})
                            contentItem: Row {
                                spacing: 6
                                T64Icon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.round(15 * win.textScale); height: width
                                    source: "qrc:/assets/icons/" + pageTab.icons[pageTab.modelData] + ".svg"
                                    color: pageTab.active ? win.accent : win.muted
                                }
                                // Fenêtre étroite : l'icône seule pour les onglets inactifs.
                                Label {
                                    visible: pageTab.active || !pageTabs.compact
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: pageTab.modelData === 2 && controller.state.title ? win.nav[2] + " · " + controller.state.title : win.nav[pageTab.modelData]
                                    elide: Text.ElideRight
                                    width: Math.min(implicitWidth, 170 * win.textScale)
                                    color: pageTab.active ? win.fg : win.muted
                                    font.weight: pageTab.active ? Font.DemiBold : Font.Normal
                                }
                            }
                            background: Rectangle {
                                color: pageTab.active ? win.panel : pageTab.hovered ? win.raised : "transparent"
                                border.width: pageTab.visualFocus ? 2 : 0; border.color: win.accent
                                Rectangle {visible: pageTab.active; anchors.bottom: parent.bottom; width: parent.width; height: 2; color: win.accent}
                                Rectangle {anchors.right: parent.right; y: 6; width: 1; height: parent.height - 12; color: win.line; opacity: .6}
                            }
                            ToolTip.visible: hovered && pageTabs.compact && !active
                            ToolTip.text: win.nav[modelData]
                            onClicked: win.page = modelData
                            TapHandler { acceptedButtons: Qt.RightButton; onTapped: tabsMenu.popup() }
                        }
                    }
                    TButton {objectName: "commandPaletteButton"; text: "Ctrl K"; flat: true; Layout.alignment: Qt.AlignVCenter; Accessible.name: qsTr("Rechercher une commande"); onClicked: commands.open()}
                    TButton {id: appMenuButton; objectName: "appMenuButton"; text: "⚙"; flat: true; Layout.alignment: Qt.AlignVCenter; Accessible.name: qsTr("Apparence et langue"); onClicked: appearanceDialog.open()}
                }
            }
        StackLayout {
            id: pages
            onCurrentIndexChanged: if (!controller.preferences.reduceMotion) pageFade.restart()
            NumberAnimation {id: pageFade; target: pages; property: "opacity"; from: .4; to: 1; duration: 120; easing.type: Easing.OutCubic}
            Layout.fillWidth: true; Layout.fillHeight: true; currentIndex: win.page
            // Une marge franche autour des pages : à 6 px, le contenu collait au filet de la
            // barre latérale et la fenêtre paraissait trop pleine.
            Layout.leftMargin:14*win.uiScale;Layout.rightMargin:14*win.uiScale;Layout.topMargin:10*win.uiScale;Layout.bottomMargin:6*win.uiScale

            BasesPage {
                objectName: "basesPage"
                backend: controller
                onOpenBase: function(id) { win.openBase(id) }
                onOpenBases: function(ids) { win.openBases(ids) }
                onMergeBases: function(ids) { mergeBasesDialog.load().ask(ids) }
                onImportGames: importDialog.open()
                onOpenLibrary: openDatabaseDialog.open()
                onEditFolder: function(ids, folder) { folderDialog.load().ask(ids, folder) }
                onEditTags: function(b) { if (b) baseTagsDialog.load().ask("base", b.id, b.title, b.tags) }
                onRemoveBase: function(id) { removeBaseDialog.ask(id) }
                onRemovePlayer: function(id) { removePlayerDialog.ask(id) }
            }

            // LIBRARY
            ScrollView {id:libraryViewport;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
            ColumnLayout {width:libraryViewport.availableWidth;height:Math.max(libraryViewport.availableHeight,implicitHeight);spacing:12
                // Une seule rangée : la base, la recherche, Importer. Le reste du travail sur
                // la base (exports, classements, comptes, téléchargements) attend dans le menu
                // « Base » : onze boutons sur deux rangées écrasaient la recherche.
                RowLayout {Layout.fillWidth:true;spacing:8
                    TComboBox {id:baseBox;onlyFirstOption:true;objectName:"baseSelector";Layout.preferredWidth:200*win.textScale;Layout.minimumWidth:120*win.textScale;textRole:"title";valueRole:"id";model:[{id:0,title:qsTr("Toutes les bases")}].concat(win.openBaseIds.length>1?[{id:-1,title:qsTr("%1 bases ouvertes").arg(win.openBaseIds.length)}]:[]).concat(controller.sources.map(b=>({id:b.id,title:b.title+((b.tags||[]).length?"   #"+b.tags.join("  #"):""),tags:b.tags||[],name:b.title})));onActivated:{if(currentValue<0)return;win.openBaseIds=[];win.selectedBaseId=currentValue;settle();win.filterLibrary()} onModelChanged:settle()
                        function settle(){currentIndex=Math.max(0,indexOfValue(win.openBaseIds.length>1?-1:win.selectedBaseId))}}
                    // Supprimer la base choisie : visible seulement quand une base l'est.
                    TButton {objectName:"baseTags";visible:win.selectedBaseId>0;text:qsTr("Étiquettes…");onClicked:{var b=controller.sources.find(x=>Number(x.id)===Number(win.selectedBaseId));if(b)baseTagsDialog.load().ask("base",b.id,b.title,b.tags)}}
                    TButton {objectName:"removeBase";visible:win.selectedBaseId>0;text:qsTr("Supprimer…");onClicked:removeBaseDialog.ask(win.selectedBaseId)
                        ToolTip.visible:hovered;ToolTip.delay:400;ToolTip.text:qsTr("Supprimer cette base et mettre ses parties à la corbeille")}
                    TTextField {id:searchField;objectName:"librarySearch";placeholderText:qsTr("Rechercher un joueur, un code ECO, un tournoi…");Layout.fillWidth:true;Layout.minimumWidth:0;onTextChanged:searchTimer.restart();onAccepted:{searchTimer.stop();win.filterLibrary()}}
                    TComboBox {id:resultBox;model:["Tous résultats","1-0","0-1","1/2-1/2","*"];onActivated:win.filterLibrary();Layout.preferredWidth:140*win.textScale}
                    TButton {text:qsTr("Recherche avancée");onClicked:advancedDialog.open()}
                    // Les recherches enregistrées, et de quoi garder celle qui est à l'écran.
                    TButton {id:savedButton;objectName:"savedSearches";text:qsTr("Recherches  ▾");onClicked:savedMenu.popup(savedButton,0,savedButton.height)
                        Menu {id:savedMenu
                            MenuItem {text:qsTr("Enregistrer cette recherche…");onTriggered:saveSearchDialog.open()}
                            MenuSeparator {visible:controller.savedSearches.length>0}
                            Instantiator {model:controller.savedSearches
                                delegate:MenuItem {required property var modelData;text:modelData.name;onTriggered:win.applySearch(modelData)}
                                onObjectAdded:function(index,object){savedMenu.insertItem(index+2,object)}
                                onObjectRemoved:function(index,object){savedMenu.removeItem(object)}}
                            MenuSeparator {visible:controller.savedSearches.length>0}
                            Menu {id:deleteSearchMenu;title:qsTr("Supprimer");enabled:controller.savedSearches.length>0
                                Instantiator {model:controller.savedSearches
                                    delegate:MenuItem {required property var modelData;required property int index;text:modelData.name;onTriggered:controller.removeSearch(index)}
                                    onObjectAdded:function(index,object){deleteSearchMenu.insertItem(index,object)}
                                    onObjectRemoved:function(index,object){deleteSearchMenu.removeItem(object)}}}
                        }
                    }
                    TButton {text:qsTr("+  Importer");accent:true;enabled:!controller.busy;onClicked:importDialog.open()}
                    TButton {id:libraryMenuButton;objectName:"libraryMenuButton";text:qsTr("Base  ▾");onClicked:libraryMenu.popup(libraryMenuButton,0,libraryMenuButton.height)
                        Menu {id:libraryMenu
                            MenuItem {text:qsTr("Téléchargements…");onTriggered:downloadsDialog.open()}
                            MenuItem {text:qsTr("Comptes en ligne…");objectName:"showAccounts";onTriggered:accountsDialog.open()}
                            MenuItem {text:qsTr("Imports reprenables…");objectName:"showImports";onTriggered:importsDialog.open()}
                            MenuSeparator {}
                            MenuItem {text:qsTr("Exporter la bibliothèque…");onTriggered:win.openExport(true)}
                            MenuItem {text:qsTr("Exporter cette base…");enabled:win.selectedBaseId>0;onTriggered:sourceExportDialog.open()}
                            MenuItem {objectName:"exportPolyglot";text:qsTr("Exporter un livre Polyglot…");onTriggered:polyglotDialog.open()}
                            MenuSeparator {}
                            MenuItem {objectName:"classifyOpenings";text:qsTr("Classer les ouvertures");enabled:!controller.busy;onTriggered:controller.classifyLibraryOpenings()}
                            MenuItem {objectName:"groupByOpening";text:qsTr("Ranger par ouverture");enabled:!controller.busy;onTriggered:controller.groupLibraryByOpening()}
                            MenuItem {text:qsTr("Doublons de coups");onTriggered:controller.findDuplicates()}
                            MenuItem {text:qsTr("Fusionner les doublons");enabled:!controller.busy;onTriggered:controller.mergeDuplicates()}
                            MenuItem {objectName:"mergeShown";text:qsTr("Fusionner les parties affichées en une étude");enabled:controller.games.length>1;onTriggered:controller.mergeShownGames()}
                            MenuItem {text:qsTr("Corriger les noms…");objectName:"showNames";onTriggered:namesDialog.open()}
                            MenuSeparator {}
                            MenuItem {text:qsTr("Mes compétences…");objectName:"showSkills";onTriggered:skillDialog.open()}
                        }
                    }
                }
                Flow {Layout.fillWidth:true;spacing:6
                    TChip {id:favoriteCheck;text:qsTr("Favoris");onToggled:win.filterLibrary()}
                    TChip {id:positionCheck;objectName:"positionFilter";text:qsTr("Position de l’échiquier");onToggled:win.filterLibrary()}
                    TChip {id:pawnCheck;objectName:"pawnStructureFilter";text:qsTr("Même structure de pions");visible:positionCheck.checked
                        ToolTip.visible:hovered;ToolTip.text:qsTr("Parties qui atteignent la structure de pions de l’échiquier, quelles que soient les autres pièces.")
                        onToggled:win.filterLibrary()}
                    TChip {id:trashCheck;text:qsTr("Corbeille");onToggled:win.filterLibrary()}
                    TButton {text:qsTr("Annuler la recherche");visible:controller.librarySearching;onClicked:controller.cancelLibrarySearch()}
                }
                Label {text:controller.busy?qsTr("Traitement en cours…"):controller.librarySearchStatus;color:win.muted;font.pixelSize:Math.round(11*win.textScale);Layout.fillWidth:true;wrapMode:Text.WordWrap}
                // Dense game table, one row per game, like a ChessBase or SCID list.
                // Le tableau et, à côté, un aperçu : on y fait défiler les coups de la partie
                // choisie sans quitter l’onglet ni perdre l’étude en cours d’analyse.
                RowLayout {
                    Layout.fillWidth:true;Layout.fillHeight:true;spacing:10
                    ColumnLayout {
                        Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumWidth:360;spacing:0
                        Rectangle {Layout.fillWidth:true;implicitHeight:24*win.textScale;color:win.raised;border.color:win.line
                            RowLayout {anchors.fill:parent;anchors.leftMargin:6;anchors.rightMargin:6;spacing:8
                                // Un clic sur un titre trie sur sa colonne, un second l'inverse ; la
                                // flèche dit l'ordre en cours. N° revient à l'ordre de modification.
                                // Le modèle ne dépend pas de la taille du texte : il en dépendait, et
                                // chaque cran de Ctrl + molette recréait les titres pendant que la rangée
                                // les plaçait. Qt 6.4 gardait alors un pointeur mort (plantage vu sous
                                // ASan, une fois sur trois). Les largeurs se calculent dans chaque titre.
                                Repeater {
                                    id: headings
                                    property var rows: [{t:qsTr("N°"),c:"number",k:"updated"},{t:qsTr("Blancs"),c:"",k:"white"},{t:"Elo",c:"elo",k:"whiteElo"},
                                           {t:qsTr("Noirs"),c:"",k:"black"},{t:"Elo",c:"elo",k:"blackElo"},{t:qsTr("Résultat"),c:"result",k:"result"},
                                           {t:qsTr("Coups"),c:"moves",k:"length"},{t:"ECO",c:"eco",k:"eco"},
                                           {t:qsTr("Événement"),c:"event",k:"event"},{t:qsTr("Lieu"),c:"site",k:"site"},{t:qsTr("Ronde"),c:"round",k:"round"},{t:qsTr("Date"),c:"date",k:"date"},
                                           {t:"",c:"actions",k:""}]
                                    model: rows.length
                                    Label {required property int index; readonly property var modelData: headings.rows[index]
                                        readonly property real w:modelData.c===""?-1:modelData.c==="event"&&!libraryList.detailed||(modelData.c==="site"||modelData.c==="round")&&!libraryList.wide?0:libraryList.columns[modelData.c]
                                        readonly property bool active:modelData.k!==""&&((win.advanced.sort||"updated")===modelData.k||(win.advanced.sort==="elo"&&modelData.k.indexOf("Elo")>0))
                                        // Flèche vers le haut : de A à Z, du plus petit au plus grand.
                                        readonly property bool rising:["updated","whiteElo","blackElo","date"].indexOf(modelData.k)<0!==!!win.advanced.reverse
                                        text:modelData.t+(active?(rising?" ▲":" ▼"):"");visible:w!==0;elide:Text.ElideRight
                                        color:active?win.fg:win.muted;font.weight:active?Font.DemiBold:Font.Normal
                                        Layout.fillWidth:w<0;Layout.preferredWidth:w<0?80:w;Layout.maximumWidth:w<0?100000:w;Layout.minimumWidth:0
                                        Accessible.role:modelData.k?Accessible.ColumnHeader:Accessible.StaticText;Accessible.name:modelData.k?qsTr("Trier par %1").arg(modelData.t):text
                                        HoverHandler {enabled:modelData.k!=="";cursorShape:Qt.PointingHandCursor}
                                        TapHandler {enabled:modelData.k!=="";onTapped:win.sortLibrary(modelData.k)}
                                    }
                                }
                            }
                        }
                        ListView {id:libraryList;objectName:"libraryResults";TextZoom {}Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:180;clip:true;spacing:0;model:controller.games;enabled:!controller.librarySearching;opacity:enabled?1:.5
                            // Pas de recyclage des lignes : avec Qt 6.4, une ligne recyclée pendant
                            // que la taille du texte change (Ctrl + molette) laissait un pointeur
                            // mort dans sa mise en page, et le programme tombait (vu sous ASan,
                            // un passage sur quatre environ). Une page compte au plus 200 lignes.
                            reuseItems:false
                            readonly property bool detailed:width>900*win.textScale
                            // Lieu et ronde, comme dans ChessBase, quand la liste a la place.
                            readonly property bool wide:width>1180*win.textScale
                            readonly property var columns:({number:40*win.textScale,elo:42*win.textScale,result:56*win.textScale,moves:44*win.textScale,
                                                            eco:38*win.textScale,event:200*win.textScale,site:130*win.textScale,round:46*win.textScale,
                                                            date:82*win.textScale,actions:132*win.textScale})
                            ScrollBar.vertical:ScrollBar {}
                            delegate:Rectangle {required property var modelData;required property int index
                                // Des lignes de 24 pixels sans état de survol : on ne savait pas
                                // laquelle on visait avant de cliquer.
                                width:libraryList.width;height:controller.preferences.rowHeight*win.textScale
                                // La partie choisie pour l'aperçu reste marquée : sans cela, rien ne
                                // reliait l'aperçu à sa ligne.
                                readonly property bool picked:libraryPreview.gameId===modelData.id
                                color:picked?Qt.rgba(win.accent.r,win.accent.g,win.accent.b,.24)
                                     :rowHover.hovered?Qt.rgba(win.accent.r,win.accent.g,win.accent.b,controller.preferences.highContrast?.3:.15)
                                                      :(index%2?win.bg:win.panel)
                                HoverHandler {id:rowHover}
                                Rectangle {anchors.bottom:parent.bottom;width:parent.width;height:1;color:win.line;opacity:.5}
                                RowLayout {anchors.fill:parent;anchors.leftMargin:6;anchors.rightMargin:6;spacing:8
                                    // Mêmes contraintes que l'en-tête, colonne par colonne. Sans la
                                    // largeur préférée commune, les deux colonnes extensibles se
                                    // partageaient l'espace restant différemment des titres — « Noirs »
                                    // démarrait vingt-cinq pixels plus loin que son en-tête. Et sans
                                    // plafond, une valeur un peu large élargit sa colonne et pousse
                                    // toutes les suivantes.
                                    Label {text:modelData.id;Layout.preferredWidth:libraryList.columns.number;Layout.maximumWidth:libraryList.columns.number;Layout.minimumWidth:0;color:win.muted;elide:Text.ElideRight}
                                    Label {text:modelData.white;Layout.fillWidth:true;Layout.preferredWidth:80;Layout.minimumWidth:0;elide:Text.ElideRight;font.weight:modelData.result==="1-0"?Font.DemiBold:Font.Normal}
                                    Label {text:modelData.whiteElo>0?modelData.whiteElo:"";Layout.preferredWidth:libraryList.columns.elo;Layout.maximumWidth:libraryList.columns.elo;Layout.minimumWidth:0;color:win.muted}
                                    Label {text:modelData.black;Layout.fillWidth:true;Layout.preferredWidth:80;Layout.minimumWidth:0;elide:Text.ElideRight;font.weight:modelData.result==="0-1"?Font.DemiBold:Font.Normal}
                                    Label {text:modelData.blackElo>0?modelData.blackElo:"";Layout.preferredWidth:libraryList.columns.elo;Layout.maximumWidth:libraryList.columns.elo;Layout.minimumWidth:0;color:win.muted}
                                    // Le résultat en pastille, claire si les Blancs gagnent, sombre si ce sont
                                    // les Noirs, grise pour la nulle : la colonne se lit sans les chiffres.
                                    Item {Layout.preferredWidth:libraryList.columns.result;Layout.maximumWidth:libraryList.columns.result;Layout.minimumWidth:0;Layout.fillHeight:true
                                        readonly property string r:modelData.result||"*"
                                        Rectangle {anchors.verticalCenter:parent.verticalCenter;width:Math.min(parent.width,44*win.textScale);height:18*win.textScale;radius:4
                                            color:parent.r==="1-0"?"#f4f1ea":parent.r==="0-1"?"#2b2925":parent.r==="1/2-1/2"?"#a19c91":"transparent"
                                            border.color:parent.r==="*"?"transparent":win.line
                                            Label {anchors.centerIn:parent;text:parent.parent.r==="1/2-1/2"?"½-½":parent.parent.r
                                                color:parent.parent.r==="1-0"?"#2b2925":parent.parent.r==="*"?win.muted:"#f4f1ea"
                                                font.pixelSize:Math.round(11*win.textScale);font.weight:Font.DemiBold}}}
                                    Label {text:modelData.plies>0?Math.ceil(modelData.plies/2):"";Layout.preferredWidth:libraryList.columns.moves;Layout.maximumWidth:libraryList.columns.moves;Layout.minimumWidth:0;color:win.muted}
                                    Label {text:modelData.eco||"";Layout.preferredWidth:libraryList.columns.eco;Layout.maximumWidth:libraryList.columns.eco;Layout.minimumWidth:0;elide:Text.ElideRight}
                                    Label {visible:libraryList.detailed;text:[modelData.event,modelData.collection].filter(function(s){return !!s}).join(" · ");Layout.preferredWidth:libraryList.columns.event;Layout.maximumWidth:libraryList.columns.event;Layout.minimumWidth:0;elide:Text.ElideRight;color:win.muted}
                                    // « ? » est l'inconnu du PGN : un blanc se lit mieux.
                                    Label {visible:libraryList.wide;text:modelData.site&&modelData.site!=="?"?modelData.site:"";Layout.preferredWidth:libraryList.columns.site;Layout.maximumWidth:libraryList.columns.site;Layout.minimumWidth:0;elide:Text.ElideRight;color:win.muted}
                                    Label {visible:libraryList.wide;text:modelData.round&&modelData.round!=="?"&&modelData.round!=="-"?modelData.round:"";Layout.preferredWidth:libraryList.columns.round;Layout.maximumWidth:libraryList.columns.round;Layout.minimumWidth:0;elide:Text.ElideRight;color:win.muted}
                                    // Le PGN note une date inconnue « ????.??.?? » : un tiret se
                                    // lit mieux dans une colonne, et dit la même chose.
                                    Label {text:modelData.date && modelData.date.indexOf("?")<0 ? modelData.date : "—";Layout.preferredWidth:libraryList.columns.date;Layout.maximumWidth:libraryList.columns.date;Layout.minimumWidth:0;color:win.muted;elide:Text.ElideRight}
                                    RowLayout {Layout.fillWidth:false;Layout.preferredWidth:libraryList.columns.actions;Layout.maximumWidth:libraryList.columns.actions;spacing:2
                                        TButton {text:modelData.favorite?"★":"☆";implicitHeight:22;flat:true;Layout.preferredWidth:24;Accessible.name:qsTr("Favori");onClicked:controller.favorite(modelData.id,!modelData.favorite)}
                                        Label {objectName:"medalMark";visible:(modelData.medals||0)>0;text:"◆";color:controller.preferences.accentColor;Layout.preferredWidth:10
                                            HoverHandler {id:medalHover} ToolTip.visible:medalHover.hovered;ToolTip.text:win.medalList(modelData.medals||0)}
                                        // « Ouvrir » ne paraît que sur la ligne visée : répété sur deux cents lignes,
                                        // il faisait une colonne de boutons plus voyante que les parties. Un double
                                        // clic sur la ligne ouvre toujours la partie.
                                        TButton {text:qsTr("Ouvrir");implicitHeight:22;Layout.fillWidth:true;opacity:rowHover.hovered||activeFocus?1:0;onClicked:controller.loadGame(modelData.id)}
                                        TButton {text:"⋮";implicitHeight:22;flat:true;Layout.preferredWidth:24;Accessible.name:qsTr("Actions de la partie");onClicked:{win.selectedGame=modelData.id;win.selectedMedals=modelData.medals||0;collectionField.text=modelData.collection||"";gameMenu.open()}}
                                    }
                                }
                                // Un clic choisit la partie pour l'aperçu, un double-clic l'ouvre
                                // dans Analyse : regarder ne doit pas coûter l'étude en cours.
                                TapHandler {onSingleTapped:libraryPreview.gameId=modelData.id
                                            onDoubleTapped:controller.loadGame(modelData.id)}
                            }
                        }
                    }
                    // En dessous, l'aperçu mangerait les colonnes du tableau. Sa place se règle par
                    // la largeur : rendu visible pendant que la rangée se redimensionne, il
                    // restait par-dessus la liste (Qt 6.4).
                    Item {
                        readonly property bool shown:win.width>Math.round(1040*win.textScale)
                        readonly property real room:shown?Math.round(300*win.textScale):0
                        Layout.preferredWidth:room;Layout.minimumWidth:room;Layout.maximumWidth:room
                        Layout.leftMargin:shown?0:-parent.spacing
                        Layout.fillHeight:true
                        GamePreview {id:libraryPreview;objectName:"libraryPreview"
                            // La première de la liste tant qu'on n'a rien choisi : un panneau vide ne sert à rien.
                            function settle(){if(shown&&!controller.games.some(g=>g.id===gameId))gameId=controller.games.length?controller.games[0].id:0}
                            readonly property bool shown:parent.shown&&win.page===1
                            readonly property var games:controller.games
                            onGamesChanged:settle();onShownChanged:settle()
                            game:controller.games.find(g=>g.id===gameId)||({})
                            width:parent.width;visible:parent.shown
                            backend:controller;boardSide:Math.round(260*win.textScale)}
                    }
                }
                RowLayout {Layout.fillWidth:true;spacing:6
                    Label {text:(controller.stats.games||0)===1?qsTr("Une partie dans la bibliothèque"):qsTr("%1 parties dans la bibliothèque").arg(controller.stats.games||0);color:win.muted;Layout.fillWidth:true;elide:Text.ElideRight}
                    TButton {text:"‹";flat:true;objectName:"previousLibraryPage";Accessible.name:qsTr("Page précédente");enabled:!controller.librarySearching&&controller.libraryPage>1;onClicked:controller.previousLibraryPage()}
                    Label {text:qsTr("Page %1").arg(controller.libraryPage);color:win.muted}
                    TButton {text:"›";flat:true;objectName:"nextLibraryPage";Accessible.name:qsTr("Page suivante");enabled:!controller.librarySearching&&controller.libraryHasNext;onClicked:controller.nextLibraryPage()}
                }
            }}

            // ANALYSIS
            ScrollView {id:analysisViewport;objectName:"analysisViewport";contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
ColumnLayout {width:analysisViewport.availableWidth;height:Math.max(analysisViewport.availableHeight,implicitHeight);
                Layout.margins:0;spacing:win.height<820?8:14
                // Toolbar: open studies, training status, study actions.
                RowLayout {Layout.fillWidth:true;spacing:4
                    ListView {Layout.fillWidth:true;Layout.preferredHeight:28*win.uiScale;orientation:ListView.Horizontal;model:controller.tabs;spacing:4;clip:true
                        // Un onglet de document : titre et croix dans le même cadre, l'onglet ouvert
                        // marqué d'un trait d'accent. Deux boutons accolés, l'un vert plein, se
                        // lisaient comme deux commandes et non comme une étude ouverte.
                        delegate:Rectangle {id:studyTab;required property var modelData;required property int index
                            width:Math.min(240*win.textScale,Math.max(110*win.textScale,tabTitle.implicitWidth+tabClose.width+20*win.uiScale));height:28*win.uiScale
                            radius:4;color:modelData.active?win.panel:tabArea.containsMouse?win.raised:"transparent"
                            border.color:modelData.active?win.line:"transparent"
                            Rectangle {visible:studyTab.modelData.active;anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:1;height:2;color:win.accent}
                            MouseArea {id:tabArea;anchors.fill:parent;hoverEnabled:true;onClicked:controller.switchTab(studyTab.index)}
                            Label {id:tabTitle;anchors.left:parent.left;anchors.leftMargin:10*win.uiScale;anchors.right:tabClose.left;anchors.verticalCenter:parent.verticalCenter
                                   text:(studyTab.modelData.dirty?"• ":"")+studyTab.modelData.title;elide:Text.ElideRight
                                   font.weight:studyTab.modelData.active?Font.DemiBold:Font.Normal;color:studyTab.modelData.active?win.fg:win.muted}
                            TButton {id:tabClose;flat:true;text:"×";anchors.right:parent.right;anchors.rightMargin:3;anchors.verticalCenter:parent.verticalCenter
                                     implicitWidth:22*win.uiScale;implicitHeight:22*win.uiScale;Accessible.name:qsTr("Fermer l’étude");onClicked:controller.closeTab(studyTab.index)}
                            Accessible.role:Accessible.PageTab;Accessible.name:studyTab.modelData.title;Accessible.selected:studyTab.modelData.active
                        }
                    }
                    TButton {
                        objectName:"togetherBadge";visible:!!controller.together.on;flat:true;icon.source:"qrc:/assets/icons/sync.svg"
                        text:(controller.together.others||[]).length?qsTr("Avec %1").arg(controller.together.others.join(", ")):qsTr("Partagé")
                        onClicked:togetherDialog.open()
                    }
                    // Parcourir la base ou le recueil depuis l'analyse : la partie
                    // voisine de la liste de la bibliothèque remplace celle-ci, sans
                    // aller-retour par l'onglet ni onglet d'étude en plus.
                    // Dans une étude : les chapitres se suivent dans cet onglet, comme sur Lichess.
                    RowLayout {objectName:"studyNavBar";spacing:2;visible:!controller.state.training&&!!controller.studyNav.chapters
                        TButton {objectName:"previousChapter";text:"◀";glyph:"nav-back";flat:true;implicitWidth:26*win.textScale;implicitHeight:26*win.textScale
                                 enabled:controller.studyNav.index>0;onClicked:controller.stepStudyChapter(-1)
                                 Accessible.name:qsTr("Chapitre précédent");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Chapitre précédent de l’étude (Alt+←)")}
                        TComboBox {objectName:"studyChapterBox";Layout.preferredWidth:Math.min(260*win.textScale,win.width/4);implicitHeight:26*win.textScale
                                   model:(controller.studyNav.chapters||[]).map((c,i)=>(i+1)+". "+c.title);currentIndex:controller.studyNav.index===undefined?-1:controller.studyNav.index
                                   onActivated:function(i){controller.gotoStudyChapter(controller.studyNav.chapters[i].id)}
                                   ToolTip.visible:hovered;ToolTip.text:controller.studyNav.title||""}
                        TButton {objectName:"nextChapter";text:"▶";glyph:"nav-forward";flat:true;implicitWidth:26*win.textScale;implicitHeight:26*win.textScale
                                 enabled:!!controller.studyNav.chapters&&controller.studyNav.index<controller.studyNav.chapters.length-1;onClicked:controller.stepStudyChapter(1)
                                 Accessible.name:qsTr("Chapitre suivant");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Chapitre suivant de l’étude (Alt+→)")}
                    }
                    RowLayout {spacing:2;visible:!controller.state.training&&controller.state.gameCount>0&&!controller.studyNav.chapters
                        TButton {objectName:"previousGame";text:"◀";glyph:"nav-back";flat:true;implicitWidth:26*win.textScale;implicitHeight:26*win.textScale
                                 enabled:controller.state.gameIndex!==0;onClicked:controller.stepGame(-1)
                                 Accessible.name:qsTr("Partie précédente");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Partie précédente de la liste (Alt+←)")}
                        Label {color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)
                               text:controller.state.gameIndex>=0?qsTr("%1 / %2").arg(controller.state.gameIndex+1).arg(controller.state.gameCount)
                                                                 :qsTr("hors liste")}
                        TButton {objectName:"nextGame";text:"▶";glyph:"nav-forward";flat:true;implicitWidth:26*win.textScale;implicitHeight:26*win.textScale
                                 enabled:controller.state.gameIndex<controller.state.gameCount-1;onClicked:controller.stepGame(1)
                                 Accessible.name:qsTr("Partie suivante");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Partie suivante de la liste (Alt+→)")}
                    }
                    Label {visible:controller.state.training;Layout.maximumWidth:420;elide:Text.ElideRight;color:win.fg;font.weight:Font.DemiBold
                        text:trainingStatus.text}
                    TButton {objectName:"guessReveal";text:qsTr("Montrer le coup");visible:!!controller.state.guessing&&!controller.state.trainingComplete;onClicked:controller.revealCard()}
                    // Après une erreur : effacer ses flèches et réessayer, ou jouer le bon coup et
                    // continuer l'exercice (il reste compté comme manqué).
                    TButton {objectName:"retryTraining";text:qsTr("Réessayer");visible:controller.state.training&&!!(controller.state.mistake||{}).move;onClicked:controller.retryTraining()}
                    TButton {objectName:"continueTraining";text:qsTr("Continuer");visible:controller.state.training&&!controller.state.trainingComplete&&!!(controller.state.mistake||{}).move&&!controller.state.guessing
                             ToolTip.visible:hovered;ToolTip.text:qsTr("Joue le bon coup et poursuit l’exercice ; il reste compté comme manqué.");onClicked:controller.continueTraining()}
                    TButton {objectName:"questionHint";text:qsTr("Indice");visible:controller.state.coach.points!==undefined;onClicked:controller.questionHint()
                             ToolTip.visible:hovered;ToolTip.text:qsTr("Un indice de l’entraîneur, puis la case de la pièce à jouer ; chacun coûte un point.")}
                    TButton {objectName:"puzzleHint";text:qsTr("Indice");visible:controller.puzzles.active&&!controller.state.trainingComplete&&!(controller.puzzles.rush||{}).active;onClicked:controller.puzzleHint();ToolTip.visible:hovered;ToolTip.text:qsTr("Montre la pièce à jouer ; compte comme un échec.")}
                    TButton {objectName:"nextLessonChapter";text:controller.state.lessonIndex<controller.state.lessonCount?qsTr("Chapitre suivant"):qsTr("Terminer la leçon");accent:true;visible:controller.state.lessonCount>0&&controller.state.trainingComplete;onClicked:controller.nextLessonChapter()}
                    TButton {objectName:"continueDuel";accent:true;readonly property var duel:(controller.puzzles.rush||{}).duel||null
                             visible:!!duel&&duel.turn===1&&!(controller.puzzles.rush||{}).active
                             text:duel?qsTr("Au tour de %1").arg(duel.names[1]):"";onClicked:controller.continueDuel()}
                    TButton {objectName:"stopRush";text:qsTr("Arrêter la course");visible:!!(controller.puzzles.rush||{}).active;onClicked:controller.stopRush()}
                    TButton {objectName:"nextPuzzle";text:qsTr("Puzzle suivant");accent:true;visible:controller.puzzles.active&&controller.state.trainingComplete&&!(controller.puzzles.rush||{}).active;onClicked:controller.nextPuzzle()}
                    TButton {text:qsTr("Position suivante");visible:controller.state.repertoireTraining>0;enabled:controller.state.trainingComplete && (controller.state.repertoireShuffled || controller.state.repertoireDue>0);onClicked:controller.startRepertoireTraining(controller.state.repertoireTraining,controller.state.repertoireShuffled,controller.state.repertoireShuffled)}
                    TButton {text:controller.state.training?qsTr("Quitter l’exercice"):qsTr("Nouvelle étude");onClicked:controller.state.training?controller.finishTraining():controller.newGame()}
                    TButton {objectName:"saveStudy";text:controller.state.training?qsTr("Voir la solution"):qsTr("Enregistrer");accent:true;onClicked:controller.state.training?controller.revealCard():controller.saveGame()}
                    TButton {text:"⋮";Accessible.name:qsTr("Actions de l’étude");visible:!controller.state.training;onClicked:analysisMenu.open()}
                    TButton {text:"↶";Accessible.name:qsTr("Annuler le coup");enabled:controller.state.canUndo;onClicked:controller.undo();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Annuler le coup")}
                    TButton {text:"↷";Accessible.name:qsTr("Rétablir");enabled:controller.state.canRedo;onClicked:controller.redo();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Rétablir")}
                    TButton {text:qsTr("Bilan");enabled:!controller.state.training;onClicked:reviewDialog.open()}
                }
                SplitView {
                    id:analysisSplit;Layout.minimumHeight:365*win.textScale;
                    property real savedRatio:controller.preferences.analysisPanelRatio
                    readonly property real fittedBoardWidth:Math.max(290,Math.min(width*savedRatio,width-312))
                    onFittedBoardWidthChanged:if(boardPanel&&!resizing)boardPanel.SplitView.preferredWidth=fittedBoardWidth
objectName:"analysisSplit"
                    Layout.fillWidth:true;Layout.fillHeight:true;orientation:Qt.Horizontal
                    onResizingChanged:if(!resizing&&width>0)controller.setPreference("analysisPanelRatio",boardPanel.width/width)
                    handle:Rectangle {implicitWidth:5;color:SplitHandle.hovered||SplitHandle.pressed?win.line:"transparent";Rectangle {anchors.horizontalCenter:parent.horizontalCenter;width:1;height:parent.height;color:win.line}}
                    DockColumn {
                        objectName:"leftDock";dock:win;zone:"left"
                        visible:!win.boardOnly&&stacks.length>0
                        SplitView.preferredWidth:Math.round((win.locate(win.dockLayout,"reader")?460:300)*win.uiScale);SplitView.minimumWidth:220
                    }
                    ColumnLayout {
                        id:boardPanel;objectName:"boardPanel";SplitView.preferredWidth:analysisSplit.fittedBoardWidth;SplitView.minimumWidth:290;spacing:win.height<820?5:10
                        // La question de l'entraîneur pendant les questions : l'énoncé, les
                        // indices déjà donnés et les points encore à prendre.
                        Rectangle {objectName:"coachAlert";visible:!!win.coachWarning
                            Layout.fillWidth:true;Layout.leftMargin:Math.max(0,(parent.width-chessboard.width)/2);Layout.rightMargin:Layout.leftMargin
                            implicitHeight:alertRow.implicitHeight+12;radius:8;color:Qt.rgba(.75,.3,.2,.16);border.color:"#b3402f"
                            RowLayout {id:alertRow;anchors.fill:parent;anchors.margins:6;spacing:8
                                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:win.coachWarning?qsTr("%1 perd gros : attention à %2.").arg(win.coachWarning.move).arg(win.coachWarning.reply):""}
                                TButton {objectName:"coachTakeBack";accent:true;text:qsTr("Reprendre");onClicked:{win.coachWarning=null;controller.takeBack()}}
                                TButton {text:qsTr("Continuer");onClicked:win.coachWarning=null}
                            }
                        }
                        Rectangle {objectName:"coachPanel";visible:controller.state.coach.points!==undefined
                            Layout.fillWidth:true;Layout.leftMargin:Math.max(0,(parent.width-chessboard.width)/2);Layout.rightMargin:Layout.leftMargin
                            implicitHeight:coachText.implicitHeight+16;radius:8;color:"transparent";border.color:win.accent
                            ColumnLayout {id:coachText;anchors.fill:parent;anchors.margins:8;spacing:2
                                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;font.weight:Font.DemiBold
                                    text:controller.state.coach.text||qsTr("Trouvez le meilleur coup.")}
                                Repeater {model:controller.state.coach.hints||[]
                                    Label {required property string modelData;Layout.fillWidth:true;wrapMode:Text.WordWrap;text:"• "+modelData}}
                                Label {color:win.muted;text:qsTr("Points à prendre : %1 · essais restants : %2").arg(controller.state.coach.points||0).arg(controller.state.coach.tries||0)}
                            }
                        }
                        // Ces rangées suivent la largeur de l’échiquier sans la renvoyer à la colonne qui
                        // le mesure : autrement les deux se recalculaient l’un l’autre sans se poser.
                        Item {Layout.fillWidth:true;implicitHeight:children[0].implicitHeight
                        RowLayout {anchors.horizontalCenter:parent.horizontalCenter;width:Math.min(parent.width,chessboard.width)
                            BoardPortrait {objectName:"portraitTop";backend:controller;white:!!controller.state.flipped;side:Math.round(32*controller.preferences.uiScale)}
                            Rectangle {Layout.preferredWidth:10;Layout.preferredHeight:10;Layout.alignment:Qt.AlignVCenter;radius:4;color:controller.state.flipped?"#ffffff":"#1d2125";border.color:"#1d2125"}
                            Label {Layout.fillWidth:true;elide:Text.ElideRight;text:controller.state.flipped?controller.state.whiteName:controller.state.blackName;font.weight:Font.DemiBold}
                            Label {objectName:"takenTop";text:win.takenLine(!!controller.state.flipped);color:win.muted;font.pixelSize:Math.round(13*controller.preferences.fontScale*controller.preferences.uiScale)}
                            Label {text:controller.state.clockRunning?(controller.state.flipped?controller.state.whiteClock:controller.state.blackClock):((controller.state.flipped?controller.state.tags.WhiteElo:controller.state.tags.BlackElo)||"");color:win.muted}
                        }}
                        Item {
                            id:boardArea
                            Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:200
                            // La barre prend sa place d'abord : si l'échiquier se dimensionnait
                            // sur la largeur totale, les deux se poursuivraient sans se poser.
                            readonly property real barSpace:controller.preferences.evalBar?28:0
                            readonly property real fullSide:Math.max(0,Math.min(width-12-barSpace,height-12))
                            // Pendant qu'on tire la poignée, la taille suit la souris ; elle n'est
                            // enregistrée qu'au lâcher.
                            property real dragScale:-1
                            readonly property real side:fullSide*(dragScale>=0?dragScale:controller.preferences.boardScale)
                            Row {
                                anchors.centerIn:parent;spacing:boardArea.barSpace>0?5:0
                                // Hauteur tenue de l'échiquier lui-même, et non recalculée à
                                // côté : deux calculs parallèles finissent toujours par
                                // diverger d'un arrondi, et la barre ne tombe plus juste.
                                EvalBar {visible:boardArea.barSpace>0;width:22;height:chessboard.height;anchors.verticalCenter:parent.verticalCenter;backend:controller;flipped:controller.state.flipped}
                                Item {
                                    width:boardArea.side+12;height:width;anchors.verticalCenter:parent.verticalCenter
                                    // Une ombre douce plutôt qu'un cadre : l'échiquier se détache du
                                    // fond comme une planche posée, sans filet autour.
                                    Repeater {model:3
                                        Rectangle {required property int index
                                            anchors.centerIn:parent;anchors.verticalCenterOffset:2+index
                                            width:boardArea.side+4*(index+1);height:width;radius:8+3*index
                                            color:"#000000";opacity:(win.light?.07:.22)/(index+1)}}
                                    // La poignée de Lichess : tirer le coin agrandit ou réduit l'échiquier.
                                    // Au-delà de la place disponible, la colonne de l'échiquier s'élargit
                                    // aux dépens des panneaux ; un double-clic rend la pleine taille.
                                    Item {
                                        id:boardGrip;objectName:"boardResizeGrip"
                                        z:2;width:20;height:20;anchors.right:parent.right;anchors.bottom:parent.bottom
                                        visible:!controller.state.training
                                        property real startSide:0
                                        property real startPanel:0
                                        Canvas {anchors.fill:parent;opacity:gripArea.containsMouse||gripArea.pressed?1:.55
                                            onPaint:{var g=getContext("2d");g.reset();g.strokeStyle=win.muted;g.lineWidth=1.5
                                                for(var k=4;k<=12;k+=4){g.beginPath();g.moveTo(width-k,height-1);g.lineTo(width-1,height-k);g.stroke()}}}
                                        // Une MouseArea et non un DragHandler : l'échiquier dessous prendrait
                                        // le clic avant que le glisser ne commence.
                                        MouseArea {
                                            id:gripArea;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.SizeFDiagCursor;preventStealing:true
                                            property point startAt
                                            onPressed:function(mouse){var p=mapToItem(null,mouse.x,mouse.y);startAt=Qt.point(p.x,p.y)
                                                boardGrip.startSide=boardArea.side;boardGrip.startPanel=boardPanel.width;boardArea.dragScale=controller.preferences.boardScale}
                                            onPositionChanged:function(mouse){if(!pressed)return
                                                var p=mapToItem(null,mouse.x,mouse.y)
                                                var wanted=boardGrip.startSide+Math.max(p.x-startAt.x,p.y-startAt.y)
                                                var room=Math.max(1,boardArea.fullSide)
                                                boardArea.dragScale=Math.max(.5,Math.min(1,wanted/room))
                                                // Plus grand que la place : la colonne s'élargit, jusqu'à laisser 312 px aux panneaux.
                                                if(wanted>room)boardPanel.SplitView.preferredWidth=Math.min(analysisSplit.width-312,boardGrip.startPanel+(wanted-boardGrip.startSide))}
                                            onReleased:{if(boardArea.dragScale>=0)controller.setPreference("boardScale",boardArea.dragScale)
                                                boardArea.dragScale=-1;if(analysisSplit.width>0)controller.setPreference("analysisPanelRatio",boardPanel.width/analysisSplit.width)}
                                            onDoubleClicked:{boardArea.dragScale=-1;controller.setPreference("boardScale",1)}
                                        }
                                        ToolTip.visible:gripArea.containsMouse&&!gripArea.pressed;ToolTip.delay:600
                                        ToolTip.text:qsTr("Tirer pour redimensionner l’échiquier ; double-clic : pleine taille")
                                    }
                                    Board {id:chessboard;objectName:"chessboard";backend:controller;cornerRadius:5;hint:win.hint;
                                        // L'inclinaison en perspective donne le relief ; les clics suivent la transformation.
                                        transform:Rotation {origin.x:chessboard.width/2;origin.y:chessboard.height;axis.x:1;axis.y:0;axis.z:0;angle:controller.preferences.boardTilt||0}
                                        onTextRequested:function(square){squareTextDialog.ask(square)};hintThreat:!!controller.state.threat;pathLine:{const l=controller.engineLines[0];return controller.state.analysis&&controller.preferences.enginePaths&&!controller.state.threat&&!controller.state.training&&!controller.state.playing&&l&&l.fen===controller.engineFen?(l.uci||""):""}
                                        hintMoves:controller.state.analysis&&controller.preferences.engineArrows&&!controller.preferences.enginePaths&&!controller.state.training&&!controller.state.playing?controller.engineLines.filter(l=>l.fen===controller.engineFen).slice(0,3).map(l=>(l.uci||"").split(" ")[0]).filter(m=>m.length>=4).join(" "):"";coordinates:controller.preferences.coordinates;width:boardArea.side;height:width;anchors.centerIn:parent
                                        reviewMarks:(controller.state.mistake||{}).marks||win.reviewSpot.marks||[]}
                                }
                            }
                        }
                        Item {Layout.fillWidth:true;implicitHeight:children[0].implicitHeight
                        RowLayout {anchors.horizontalCenter:parent.horizontalCenter;width:Math.min(parent.width,chessboard.width)
                            BoardPortrait {objectName:"portraitBottom";backend:controller;white:!controller.state.flipped;side:Math.round(32*controller.preferences.uiScale)}
                            Rectangle {Layout.preferredWidth:10;Layout.preferredHeight:10;Layout.alignment:Qt.AlignVCenter;radius:4;color:controller.state.flipped?"#1d2125":"#ffffff";border.color:"#1d2125"}
                            Label {Layout.fillWidth:true;elide:Text.ElideRight;text:controller.state.flipped?controller.state.blackName:controller.state.whiteName;font.weight:Font.DemiBold}
                            Label {objectName:"takenBottom";text:win.takenLine(!controller.state.flipped);color:win.muted;font.pixelSize:Math.round(13*controller.preferences.fontScale*controller.preferences.uiScale)}
                            Label {text:controller.state.clockRunning?(controller.state.flipped?controller.state.blackClock:controller.state.whiteClock):((controller.state.flipped?controller.state.tags.BlackElo:controller.state.tags.WhiteElo)||"");color:win.muted}
                        }}
                        Item {Layout.fillWidth:true;implicitHeight:children[0].implicitHeight
                        RowLayout {id:boardTools;readonly property bool roomy:width>=620*controller.preferences.uiScale;spacing:6
                            anchors.horizontalCenter:parent.horizontalCenter;width:Math.min(parent.width,Math.max(chessboard.width,476))
                            TButton {text:"|◀";glyph:"nav-first";implicitWidth:38;padding:4;enabled:controller.state.canBack&&!controller.state.training;onClicked:controller.step(-2);Accessible.name:qsTr("Début de la partie");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Début")}
                            TButton {text:"◀";glyph:"nav-back";implicitWidth:38;padding:4;enabled:controller.state.canBack&&!controller.state.training;onClicked:controller.step(-1);Accessible.name:qsTr("Coup précédent");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Coup précédent")}
                            TButton {text:"▶";glyph:"nav-forward";implicitWidth:38;padding:4;enabled:controller.state.canForward&&!controller.state.training;onClicked:controller.step(1);Accessible.name:qsTr("Coup suivant");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Coup suivant")}
                            TButton {objectName:"autoplay";text:autoplay.running?"❚❚":"▶▶";glyph:autoplay.running?"nav-pause":"nav-play";implicitWidth:38;padding:4;enabled:autoplay.running||(controller.state.canForward&&!controller.state.training);onClicked:autoplay.running=!autoplay.running;Accessible.name:autoplay.running?qsTr("Arrêter la lecture"):qsTr("Lire la partie");ToolTip.visible:hovered||visualFocus;ToolTip.text:(autoplay.running?qsTr("Arrêter la lecture"):qsTr("Lire la partie"))+" ("+qsTr("Espace")+")"}
                            TButton {text:"▶|";glyph:"nav-last";implicitWidth:38;padding:4;enabled:controller.state.canForward&&!controller.state.training;onClicked:controller.step(2);Accessible.name:qsTr("Fin de la variante");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Fin de la variante")}
                            TButton {text:"⇅";glyph:"flip";implicitWidth:Math.max(38,contentItem.implicitWidth+12);onClicked:controller.flip();Accessible.name:qsTr("Retourner l’échiquier");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Retourner l’échiquier · F")}
                            // Taper un coup plutôt que le jouer à la souris : « Cf3 », « e4 », « O-O ».
                            // Entrée le joue dès qu'un seul coup répond ; les candidats s'affichent
                            // pendant la frappe.
                            TTextField {id:moveEntry;objectName:"moveEntry";visible:!controller.state.training&&(boardPanel.width>=600||activeFocus);Layout.preferredWidth:84*controller.preferences.uiScale;Layout.preferredHeight:26*controller.preferences.uiScale
                                placeholderText:qsTr("Coup…");selectByMouse:true;Accessible.name:qsTr("Taper un coup")
                                readonly property var matches:text.length?controller.typedMoves(text):[]
                                color:text.length&&!matches.length?"#c0392b":win.fg
                                onAccepted:{if(controller.playTyped(text))text=""}
                                Keys.onEscapePressed:{text="";focus=false}
                                ToolTip.visible:activeFocus&&text.length>0
                                ToolTip.text:matches.length===0?qsTr("Aucun coup légal ne s’écrit ainsi"):matches.length===1?qsTr("Entrée : %1").arg(matches[0].san)
                                            :matches.slice(0,8).map(function(m){return m.san}).join(" · ")+(matches.length>8?" …":"")}
                            Item {Layout.fillWidth:true}
                            TButton {id:positionActions;objectName:"positionActions";text:boardTools.roomy?qsTr("Position  ⋯"):"⋯";visible:!controller.state.training;onClicked:positionMenu.open();Accessible.name:qsTr("Outils de la position")
                                Menu {id:positionMenu;y:-height
                                    MenuItem {text:qsTr("Éditer la position");onTriggered:positionEditor.open()}
                                    MenuItem {text:qsTr("Copier la FEN");onTriggered:controller.copyText("fen")}
                                    MenuItem {text:qsTr("Ouvrir sur un téléphone (QR)…");onTriggered:positionQr.open()}
                                    MenuItem {text:qsTr("Charger une FEN");onTriggered:fenDialog.open()}
                                    MenuItem {text:qsTr("Exporter le diagramme");onTriggered:diagramDialog.open()}
                                    MenuSeparator {}
                                    MenuItem {text:controller.state.playing?qsTr("Arrêter la partie"):qsTr("Jouer une partie");onTriggered:controller.state.playing?controller.stopPlaying():playDialog.open()}
                                }
                            }
                            Label {objectName:"ruleElo";visible:controller.state.ruleElo>0;text:qsTr("Adversaire : %1 Elo").arg(controller.state.ruleElo||0);color:win.muted}
                            TButton {objectName:"playHint";text:qsTr("Indice");visible:controller.state.playing;onClicked:controller.askHint()
                                ToolTip.visible:hovered;ToolTip.text:qsTr("Montre la pièce à jouer.")}
                            TButton {objectName:"takeBackButton";text:qsTr("Reprendre");visible:controller.state.playing&&boardTools.roomy;enabled:controller.state.canBack;onClicked:controller.takeBack()}
                            TButton {text:controller.state.playing?qsTr("Arrêter"):qsTr("Jouer");visible:!controller.state.training&&boardTools.roomy;onClicked:controller.state.playing?controller.stopPlaying():playDialog.open()}
                        }}
                        // L'état et la réfutation d'un bilan partagent une bande de hauteur fixe :
                        // la note, ajoutée sous l'échiquier, le faisait rétrécir à chaque erreur.
                        Item {
                            id:boardMessage
                            readonly property string note:(controller.state.mistake||{}).note||win.reviewSpot.note||""
                            Layout.fillWidth:true
                            Layout.preferredHeight:Math.ceil(2.6*12*controller.preferences.fontScale*controller.preferences.uiScale)+4
                            Label {objectName:"reviewNote";visible:boardMessage.note!=="";text:boardMessage.note
                                anchors.fill:parent;anchors.leftMargin:8;anchors.rightMargin:8
                                color:"#c0523f";wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight
                                horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
                                font.pixelSize:Math.round(12*controller.preferences.fontScale*controller.preferences.uiScale)
                                HoverHandler {id:noteHover}
                                ToolTip.visible:noteHover.hovered&&truncated;ToolTip.text:text}
                            // Une bifurcation : les coups possibles, celui que → jouera en évidence
                            // (↑ ↓ pour en changer), comme sous l'échiquier de Lichess.
                            Row {objectName:"forkChooser";visible:boardMessage.note===""&&(controller.state.fork||[]).length>1
                                anchors.centerIn:parent;spacing:6
                                Repeater {model:controller.state.fork||[]
                                    AbstractButton {required property var modelData;required property int index
                                        readonly property bool chosen:index===(controller.state.forkChoice||0)
                                        height:Math.round(22*win.textScale);width:forkText.implicitWidth+16
                                        Accessible.name:modelData.san;Accessible.selected:chosen
                                        contentItem:Label {id:forkText;text:modelData.san;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
                                            font.weight:parent.chosen?Font.DemiBold:Font.Normal;color:parent.chosen?win.fg:win.muted}
                                        background:Rectangle {radius:4;color:parent.chosen?Qt.rgba(win.accent.r,win.accent.g,win.accent.b,.18):"transparent"
                                            border.color:parent.chosen?win.accent:win.line}
                                        onClicked:controller.navigate(modelData.id)}}
                                Label {text:"↑ ↓  →";color:win.muted;anchors.verticalCenter:parent.verticalCenter
                                    font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale)}
                            }
                            Label {visible:boardMessage.note===""&&(controller.state.fork||[]).length<2;anchors.centerIn:parent
                                text:win.systemText(controller.state.clockResult||controller.state.status)+win.repertoireNoteText;color:win.accent
                                width:Math.min(implicitWidth,parent.width-16);elide:Text.ElideRight
                                font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                        }
                        DockColumn {
                            objectName:"bottomDock";dock:win;zone:"bottom"
                            visible:!win.boardOnly&&stacks.length>0
                            Layout.fillWidth:true;Layout.preferredHeight:Math.min(Math.round(210*win.textScale),win.height*.24)
                        }
                    }
                    // Right column, ChessBase style: notation, tree and book above, the engine pane below.
                    // Les colonnes de panneaux, à la manière de Scid vs. PC : chaque panneau se
                    // glisse par son onglet d'une pile à l'autre ou sur un bord (DockStack.qml).
                    DockColumn {
                        id:analysisPanel;objectName:"analysisPanel";dock:win;zone:"right"
                        visible:!win.boardOnly&&stacks.length>0
                        SplitView.fillWidth:true;SplitView.minimumWidth:300
                    }
                }
            }
}

            // OPENINGS
            RowLayout {spacing:20*win.uiScale
                // Position et suites se lisent ensemble : l'échiquier joue le coup choisi à droite.
                ColumnLayout {
                    id:openingSide
                    // Les trajets habituels suivent la position, tant que la case est cochée.
                    readonly property var routes:showRoutes.checked&&controller.routes.fen===controller.state.fen?(controller.routes.routes||[]):[]
                    function follow() {if(showRoutes.checked&&win.page===3)controller.findRoutes()}
                    readonly property string fen:controller.state.fen||""
                    onFenChanged:routesDelay.restart()
                    Timer {id:routesDelay;interval:250;onTriggered:openingSide.follow()}
                    readonly property real side:Math.min(pages.width*.42,pages.height-150*win.textScale,560*win.uiScale)
                    visible:pages.width>760*win.textScale;Layout.fillHeight:true;Layout.fillWidth:false;Layout.preferredWidth:side;spacing:8
                    Loader {active:win.page===3&&openingSide.visible;Layout.preferredWidth:openingSide.side;Layout.preferredHeight:openingSide.side
                        sourceComponent:Board {objectName:"openingsBoard";backend:controller;routes:openingSide.routes;flipped:!!controller.state.flipped;coordinates:!!controller.preferences.coordinates}}
                    Label {objectName:"openingsName";text:controller.state.opening||qsTr("Position hors des ouvertures nommées");font.weight:Font.DemiBold;font.pixelSize:Math.round(15*win.textScale)
                        color:controller.state.opening?win.fg:win.muted;wrapMode:Text.WordWrap;Layout.fillWidth:true}
                    RowLayout {spacing:4
                        TButton {glyph:"nav-first";text:"|◀";flat:true;enabled:controller.state.canBack;onClicked:controller.step(-2);Accessible.name:qsTr("Position initiale")}
                        TButton {glyph:"nav-back";text:"◀";flat:true;enabled:controller.state.canBack;onClicked:controller.step(-1);Accessible.name:qsTr("Coup précédent")}
                        TButton {glyph:"nav-forward";text:"▶";flat:true;enabled:controller.state.canForward;onClicked:controller.step(1);Accessible.name:qsTr("Coup suivant")}
                        Item {Layout.fillWidth:true}
                        TButton {objectName:"openingsCopyFen";text:qsTr("Copier la FEN");flat:true;onClicked:controller.copyText("fen")}
                        TButton {text:qsTr("Analyser");flat:true;onClicked:win.page=2}
                    }
                    TCheckBox {id:showRoutes;objectName:"showRoutes";text:qsTr("Trajets habituels des pièces");Layout.fillWidth:true;onToggled:openingSide.follow()
                        ToolTip.visible:hovered;ToolTip.text:qsTr("Où vont les pièces dans les dix coups suivants, d’après les parties les mieux classées passées par cette position.")}
                    Label {objectName:"routesText";visible:showRoutes.checked;Layout.fillWidth:true;wrapMode:Text.WordWrap;maximumLineCount:4;elide:Text.ElideRight;color:win.muted;font.pixelSize:Math.round(11*win.textScale)
                        text:controller.routes.running?qsTr("Lecture des parties…"):controller.routes.error?controller.uiText(controller.routes.error):!openingSide.routes.length?qsTr("Trop peu de parties pour dégager un trajet.")
                            :openingSide.routes.slice(0,6).map(r=>controller.moveLabel(r.piece)+r.squares.join("–")+" "+r.share+" %").join(" · ")}
                    Item {Layout.fillHeight:true}
                }
                ColumnLayout {Layout.fillWidth:true;Layout.fillHeight:true;spacing:10
                    Flow {Layout.fillWidth:true;spacing:8
                        TButton {objectName:"openingReport";text:qsTr("Dossier de la position");accent:true;onClicked:openingReportDialog.open()
                            ToolTip.visible:hovered;ToolTip.text:qsTr("Les coups joués ici, leur score, le même découpage par force des joueurs, et les parties les mieux classées qui y sont passées.")}
                        TButton {text:qsTr("Préparer");onClicked:preparationDialog.open()} TButton {text:qsTr("Mes répertoires");objectName:"showRepertoires";onClicked:repertoiresDialog.open()} TButton {text:qsTr("Créer une carte depuis ici");onClicked:cardDialog.open()}}
                    // En-têtes alignés sur les colonnes des lignes.
                    RowLayout {Layout.fillWidth:true;Layout.leftMargin:12;Layout.rightMargin:12;spacing:12
                        Label {text:qsTr("Coup");Layout.preferredWidth:64*win.textScale;color:win.muted;font.pixelSize:Math.round(11*win.textScale)}
                        Label {text:qsTr("Parties");Layout.preferredWidth:64*win.textScale;horizontalAlignment:Text.AlignRight;color:win.muted;font.pixelSize:Math.round(11*win.textScale)}
                        Label {text:qsTr("Blancs / nulles / Noirs");Layout.fillWidth:true;elide:Text.ElideRight;color:win.muted;font.pixelSize:Math.round(11*win.textScale)}
                    }
                    ListView {id:openingList;objectName:"openingList";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:4;model:controller.openingsModel;ScrollBar.vertical:ScrollBar {}
                        delegate:Rectangle {
                            required property var modelData
                            width:openingList.width;height:(controller.preferences.rowHeight+8)*win.textScale;radius:4;color:rowOver.hovered?win.raised:win.panel;border.color:win.edge
                            Accessible.role:Accessible.Button;Accessible.name:controller.counted(qsTr("%1, %2 partie(s)").arg(modelData.san).arg(modelData.count));Accessible.onPressAction:controller.move(modelData.uci)
                            HoverHandler {id:rowOver;cursorShape:Qt.PointingHandCursor}
                            TapHandler {onTapped:controller.move(modelData.uci)}
                            RowLayout {anchors.fill:parent;anchors.leftMargin:12;anchors.rightMargin:12;spacing:12
                                Label {text:modelData.san;Layout.preferredWidth:64*win.textScale;font.weight:Font.DemiBold;font.pixelSize:Math.round(13*win.textScale)}
                                Label {text:Number(modelData.count).toLocaleString(Qt.locale(),"f",0);Layout.preferredWidth:64*win.textScale;horizontalAlignment:Text.AlignRight;color:win.muted}
                                ResultBar {Layout.fillWidth:true;Layout.preferredHeight:18*win.textScale;white:modelData.white;draw:modelData.draw;black:modelData.black;line:win.line;fontSize:Math.round(11*win.textScale)}
                            }
                        }
                        EmptyState {anchors.centerIn:parent;visible:controller.openings.length===0;icon:"qrc:/assets/icons/openings.svg";muted:win.muted
                            title:qsTr("Aucune partie ne continue depuis cette position.")
                            TButton {text:qsTr("Importer un PGN");onClicked:importDialog.open()}
                        }
                    }
                    Label {text:qsTr("Chaque partie compte une fois par coup. Les parties inachevées sont comptées mais exclues de la barre de résultats.");wrapMode:Text.WordWrap;Layout.fillWidth:true;font.pixelSize:Math.round(11*win.textScale);color:win.muted}
                }
            }

            // TRAINING
            ScrollView {id:trainingViewport;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
ColumnLayout {width:trainingViewport.availableWidth;height:Math.max(trainingViewport.availableHeight,implicitHeight);
                Layout.margins:0;spacing:20
                ColumnLayout {Layout.fillWidth:true
                    ColumnLayout {Layout.fillWidth:true;spacing:6;Label {text:qsTr("Vos propres lignes, avec des révisions espacées dans le temps.");Layout.fillWidth:true;wrapMode:Text.WordWrap;color:win.muted}}
                    Item {Layout.fillWidth:true}
                    TButton {text:qsTr("+  Créer une carte");accent:true;onClicked:cardDialog.open()}
                }
                Row {Layout.fillWidth:true;spacing:16
                    Repeater {model:[{title:"À réviser",key:"due"},{title:"Révisions effectuées",key:"reviews"},{title:"Réussites",key:"successes"}]
                        delegate:Rectangle {required property var modelData;width:(parent.width-32)/3;height:74*win.textScale;radius:8;color:win.panel;border.color:win.edge
                            ColumnLayout {anchors.fill:parent;anchors.margins:14;spacing:2;Label {text:win.systemText(modelData.title);Layout.fillWidth:true;wrapMode:Text.WordWrap;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)} Label {text:controller.stats[modelData.key]||0;font.family:controller.preferences.fontFamily;font.pixelSize:Math.round(30*controller.preferences.fontScale*controller.preferences.uiScale);font.weight:Font.Normal}}
                        }
                    }
                }
                Flow {Layout.fillWidth:true;spacing:8
                    TButton {objectName:"openPuzzles";text:qsTr("Puzzles");onClicked:puzzlesDialog.open()}
                    TButton {objectName:"openCoordinates";text:qsTr("Coordonnées");onClicked:coordinatesDialog.open()}
                    TButton {objectName:"openLessons";text:qsTr("Leçons");onClicked:lessonsDialog.open()}
                    TButton {objectName:"openEndgames";text:qsTr("Positions à jouer");onClicked:endgamesDialog.open()}
                    TButton {objectName:"openMates";text:qsTr("Mats types");onClicked:matesDialog.open()}
                    TButton {objectName:"openOpeningQuiz";text:qsTr("Quelle ouverture ?");onClicked:openingQuizDialog.open()}
                    TButton {objectName:"openGuessElo";text:qsTr("Devinez l’Elo");onClicked:guessEloDialog.open()}
                    TButton {objectName:"openChallenges";text:qsTr("Défis de l’échiquier");onClicked:challengesDialog.open()}
                    TButton {objectName:"openActivity";text:qsTr("Mon activité");onClicked:activityDialog.open()}
                    TButton {objectName:"openFormations";text:qsTr("Structures de pions");onClicked:formationsDialog.open()}
                    TButton {text:qsTr("Réviser un répertoire");onClicked:repertoiresDialog.open()}
                    TButton {text:qsTr("Réviser la prochaine carte");accent:true;enabled:(controller.stats.due||0)>0;onClicked:controller.nextDueCard()}
                    Label {text:qsTr("Aujourd’hui : ")+(controller.stats.todayReviews||0)+" / "+controller.preferences.dailyGoal+qsTr(" · Cette semaine : ")+(controller.stats.weekReviews||0);color:win.muted;height:28*win.uiScale;verticalAlignment:Text.AlignVCenter;leftPadding:8*win.uiScale}
                    Label {text:qsTr("Objectif");height:28*win.uiScale;verticalAlignment:Text.AlignVCenter;leftPadding:8*win.uiScale} TSpinBox {from:1;to:1000;value:controller.preferences.dailyGoal;onValueModified:controller.setPreference("dailyGoal",value)}
                    Label {text:qsTr("Rappel visé");height:28*win.uiScale;verticalAlignment:Text.AlignVCenter;leftPadding:8*win.uiScale}
                    TSpinBox {objectName:"recallTarget";from:70;to:97;value:controller.preferences.recallTarget;onValueModified:controller.setPreference("recallTarget",value)
                        textFromValue:v=>v+" %";valueFromText:t=>parseInt(t)
                        ToolTip.visible:hovered;ToolTip.text:qsTr("La chance de vous souvenir d’une carte au moment où elle revient. Plus haut : des révisions plus rapprochées.")}
                }
                ProgressBar {Layout.fillWidth:true;from:0;to:controller.preferences.dailyGoal;value:controller.stats.todayReviews||0}
                // Le programme du jour, tiré de vos données : vos cartes dues, vos propres
                // erreurs, votre thème tactique le plus faible, puis calcul et visualisation.
                ColumnLayout {objectName:"trainingPlan";Layout.fillWidth:true;spacing:6
                    readonly property var items:dayPlan.items
                    RowLayout {
                        Layout.fillWidth:true
                        Label {text:qsTr("Programme du jour");font.pixelSize:Math.round(13*controller.preferences.fontScale*controller.preferences.uiScale);font.weight:Font.DemiBold;Layout.fillWidth:true}
                        TButton {objectName:"startSession";text:qsTr("Séance de 20 minutes");accent:true;enabled:!session.running&&!controller.busy&&!controller.state.training
                            onClicked:session.begin(dayPlan.session())}
                    }
                    Repeater {model:parent.items.length
                        delegate:Rectangle {required property int index;readonly property var item:parent.items[index]||({})
                            Layout.fillWidth:true;implicitHeight:planRow.implicitHeight+12;radius:4;color:win.panel;border.color:win.edge
                            RowLayout {id:planRow;anchors.fill:parent;anchors.leftMargin:10;anchors.rightMargin:6;spacing:10
                                Label {text:(index+1)+".";color:win.muted}
                                Label {text:item.title||"";font.weight:Font.DemiBold}
                                Label {text:item.detail||"";color:win.muted;elide:Text.ElideRight;Layout.fillWidth:true}
                                TButton {text:qsTr("Commencer");enabled:!controller.busy&&!controller.state.training;onClicked:item.run()}
                            }
                        }
                    }
                }
                Label {text:qsTr("Mes cartes");font.pixelSize:Math.round(13*controller.preferences.fontScale*controller.preferences.uiScale);font.weight:Font.DemiBold;Layout.topMargin:4}
                ListView {id:trainingList;Layout.minimumHeight:180;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:8;model:controller.cards;ScrollBar.vertical:ScrollBar {}
                    delegate:Rectangle {required property var modelData;width:trainingList.width;height:64*win.textScale;radius:8;color:win.panel;border.color:win.edge
                        RowLayout {anchors.fill:parent;anchors.margins:16;spacing:16
                            Label {text:"◎";font.pixelSize:Math.round(30*controller.preferences.fontScale*controller.preferences.uiScale);color:win.accent}
                            ColumnLayout {Layout.fillWidth:true;spacing:6
                                Label {text:modelData.title;font.weight:Font.DemiBold;elide:Text.ElideRight;Layout.fillWidth:true}
                                Label {text:qsTr("Révision : ")+modelData.due+" · "+controller.counted(modelData.reviews+qsTr(" passage(s) · intervalle "))+modelData.interval+qsTr(" j");color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                            }
                            TButton {text:qsTr("Réviser");accent:true;onClicked:controller.startCard(modelData.id)}
                            TButton {text:"×";Accessible.name:qsTr("Supprimer la carte");onClicked:{deleteCardDialog.cardId=modelData.id;deleteCardDialog.open()}}
                        }
                    }
                    ColumnLayout {anchors.centerIn:parent;width:parent.width-24;visible:controller.cards.length===0;spacing:16
                        Label {text:qsTr("Vos variantes deviennent votre entraînement.");horizontalAlignment:Text.AlignHCenter;font.pixelSize:Math.round(18*controller.preferences.fontScale*controller.preferences.uiScale);Layout.alignment:Qt.AlignHCenter;Layout.fillWidth:true;wrapMode:Text.WordWrap}
                        Label {text:qsTr("Dans une étude, placez-vous avant les coups à apprendre,\npuis cliquez sur « Créer une carte ».");horizontalAlignment:Text.AlignHCenter;color:win.muted;Layout.alignment:Qt.AlignHCenter;Layout.fillWidth:true;wrapMode:Text.WordWrap}
                        TButton {text:qsTr("Ouvrir l’atelier");Layout.alignment:Qt.AlignHCenter;onClicked:win.page=2}
                    }
                }
            }
}

            // TOOLS
            ScrollView {id:toolsViewport;contentWidth:availableWidth;clip:true
                ColumnLayout {width:toolsViewport.availableWidth;spacing:20
                    Label {text:qsTr("Importer, sauvegarder, vérifier. Gardez la main sur vos données.");color:win.muted;wrapMode:Text.WordWrap;Layout.fillWidth:true}
                    GridLayout {columns:toolsViewport.availableWidth>1000*win.textScale?2:1;columnSpacing:18;rowSpacing:18;Layout.fillWidth:true
                        Rectangle {Layout.fillWidth:true;Layout.fillHeight:true;implicitHeight:children[0].implicitHeight+36;radius:8;color:win.panel;border.color:win.edge
                            ColumnLayout {anchors.fill:parent;anchors.margins:18;spacing:8
                                Label {text:qsTr("PGN & positions");font.pixelSize:Math.round(15*controller.preferences.fontScale*controller.preferences.uiScale);font.weight:Font.DemiBold}
                                Label {text:qsTr("Ouvrir un fichier ou coller une partie et ses variantes.");wrapMode:Text.WordWrap;Layout.fillWidth:true;color:win.muted}
                                Item {Layout.fillHeight:true}
                                Flow {Layout.fillWidth:true;spacing:8;TButton {text:qsTr("Coller un PGN");onClicked:pgnDialog.open()} TButton {text:qsTr("Charger une FEN");onClicked:fenDialog.open()}}
                            }
                        }
                        Rectangle {Layout.fillWidth:true;Layout.fillHeight:true;implicitHeight:children[0].implicitHeight+36;radius:8;color:win.panel;border.color:win.edge
                            ColumnLayout {anchors.fill:parent;anchors.margins:18;spacing:8
                                Label {text:qsTr("Sauvegarde complète");font.pixelSize:Math.round(15*controller.preferences.fontScale*controller.preferences.uiScale);font.weight:Font.DemiBold}
                                Label {text:qsTr("Parties, favoris, collections et cartes dans un fichier SQLite.");wrapMode:Text.WordWrap;Layout.fillWidth:true;color:win.muted}
                                Item {Layout.fillHeight:true}
                                Flow {Layout.fillWidth:true;spacing:8;TButton {text:qsTr("Sauvegarder");onClicked:backupDialog.open()} TButton {objectName:"openBackups";text:qsTr("Restaurer…");onClicked:backupsDialog.open()} TButton {text:qsTr("Ouvrir une base");onClicked:openDatabaseDialog.open()}}
                            }
                        }
                        Rectangle {Layout.fillWidth:true;Layout.fillHeight:true;implicitHeight:children[0].implicitHeight+36;radius:8;color:win.panel;border.color:win.edge
                            ColumnLayout {anchors.fill:parent;anchors.margins:18;spacing:8
                                Label {text:qsTr("Intégrité & diagnostic");font.pixelSize:Math.round(15*controller.preferences.fontScale*controller.preferences.uiScale);font.weight:Font.DemiBold}
                                Label {text:qsTr("Vérifiez la bibliothèque et comptez les positions légales depuis l’échiquier.");wrapMode:Text.WordWrap;Layout.fillWidth:true;color:win.muted}
                                Item {Layout.fillHeight:true}
                                Flow {Layout.fillWidth:true;spacing:8;TButton {objectName:"exportDiagnostic";text:qsTr("Journal de diagnostic…");onClicked:diagnosticDialog.open()} TButton {text:qsTr("Vérifier la base");enabled:!controller.busy;onClicked:controller.verifyDatabase()} TButton {text:qsTr("Réindexer");enabled:!controller.busy;onClicked:controller.rebuildIndexes()} TButton {objectName:"repairDatabase";text:qsTr("Réparer la base");enabled:!controller.busy;ToolTip.visible:hovered;ToolTip.text:qsTr("Recopie ce qui se lit encore dans une base neuve. L’original est gardé dans les sauvegardes.");onClicked:controller.repairDatabase()}}
                            }
                        }
                        Rectangle {Layout.fillWidth:true;Layout.fillHeight:true;implicitHeight:children[0].implicitHeight+36;radius:8;color:win.panel;border.color:win.edge
                            ColumnLayout {anchors.fill:parent;anchors.margins:18;spacing:8
                                Label {text:qsTr("Fichiers & exemples");font.pixelSize:Math.round(15*controller.preferences.fontScale*controller.preferences.uiScale);font.weight:Font.DemiBold}
                                Label {text:qsTr("Accédez aux fichiers locaux ou chargez les études de découverte.");wrapMode:Text.WordWrap;Layout.fillWidth:true;color:win.muted}
                                Item {Layout.fillHeight:true}
                                Flow {Layout.fillWidth:true;spacing:8;TButton {text:qsTr("Dossier local");onClicked:controller.openDataFolder()} TButton {text:qsTr("Exemples");onClicked:controller.loadExamples()}}
                            }
                        }
                    }
                    Rectangle {Layout.fillWidth:true;implicitHeight:children[0].implicitHeight+36;radius:8;color:win.panel;border.color:win.edge
                        ColumnLayout {anchors.fill:parent;anchors.margins:18;spacing:6
                            Label {text:qsTr("Trait64 est un logiciel libre.");font.pixelSize:Math.round(15*controller.preferences.fontScale*controller.preferences.uiScale);font.weight:Font.DemiBold}
                            Label {text:qsTr("C++23 · Qt6 · chess-library · moteurs UCI externes. Code sous AGPL-3.0-or-later.");color:win.muted;wrapMode:Text.WordWrap;Layout.fillWidth:true;font.pixelSize:Math.round(12*controller.preferences.fontScale*controller.preferences.uiScale)}
                        }
                    }
                    Item {implicitHeight:20}
                }
            }
            LazyPage {index:6;Players {backend:controller;Layout.margins:0;onShowFollowed:followedDialog.open();onPreparePlayer:function(name){preparationDialog.load().usePlayer(name)};onPrepareOpponent:function(name){opponentPrep.load().prepareName(name)};onImportOnline:accountsDialog.open()}}
            LazyPage {index:7;ProfilePage {objectName:"profilePage";backend:controller;onCalculatorRequested:index=>{eloDialog.load().profileIndex=index;eloDialog.open()}}}
            LazyPage {index:8;StudiesPage {objectName:"studiesPage";backend:controller;onOpenDetails:repertoiresDialog.open()}}
            LazyPage {index:9
                Home {
                    backend: controller
                    onNewStudy: controller.newGame()
                    onImportStudy: importDialog.open()
                    onResumeStudy: win.page = 2
                    onShowLibrary: win.page = 1
                    onShowTraining: win.page = 4
                    onShowRepertoires: repertoiresDialog.open()
                    onShowPreparation: preparationDialog.open()
                    onShowEngines: settingsDialog.open()
                    onShowActivity:activityDialog.open();onShowAccounts: accountsDialog.open()
                }
            }
        }
    }
    }
    }
    footer:Rectangle {
        height:Math.max(32,32*win.textScale);color:win.bg
        Rectangle {width:parent.width;height:1;color:win.line}
        RowLayout {anchors.fill:parent;anchors.leftMargin:22;anchors.rightMargin:22
            Label {text:controller.repertoireTask.running?controller.repertoireTask.status+" · "+controller.repertoireTask.positions+" positions":controller.busy?"●  "+controller.taskStatus:controller.state.dirty?qsTr("●  Modifications · récupération de session automatique"):qsTr("●  Prêt");font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale);color:win.muted;Layout.fillWidth:true;Layout.minimumWidth:0;elide:Text.ElideRight}
            TButton {visible:controller.busy;text:controller.resumableImport?qsTr("Mettre en pause"):qsTr("Interrompre");implicitHeight:Math.max(24,24*win.textScale);onClicked:controller.cancelTask()}
            Label {text:controller.state.training?qsTr("Entraînement local"):qsTr("Ctrl S  Enregistrer   ·   F  Retourner   ·   ← →  Parcourir");font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale);color:win.muted;visible:win.width>=1350*win.textScale}
            // Une version qui attend se voit ici, même après avoir fermé la proposition :
            // « plus tard » ne doit pas vouloir dire « introuvable ».
            TButton {objectName:"versionButton";accent:controller.updater.state.available&&controller.updater.state.status!=="installed"
                     text:accent?qsTr("Mise à jour %1 disponible").arg(controller.updater.state.version):"Trait64 / "+controller.updater.state.current;flat:!accent;implicitHeight:Math.max(26,26*win.textScale);font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale);onClicked:updatesDialog.open();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Versions et mises à jour")}
        }
    }

    Timer {id:searchTimer;interval:220;onTriggered:win.filterLibrary()}
    Connections {target:controller
        // Les messages du contrôleur sont écrits en français dans le code ; on les
        // traduit à l'affichage, où ils passent tous, plutôt qu'à chacun des cent
        // soixante endroits qui les produisent. Un texte sans traduction revient tel quel.
        function onMessage(text,error){toastLabel.text=controller.uiText(text);toast.error=error;toast.open();toastTimer.restart()}
        function onPromotionNeeded(prefix){win.promotionPrefix=prefix;promotionDialog.open()}
        function onVoiceDownloadNeeded(){voiceDownload.open()}
        function onShowAnalysis(){win.page=2}
        function onGameEnded(game){if(game.engine)summaryDialog.load().show(game.humanWhite,game.result)}
        function onHintReady(hint){win.hint=hint}
        function onCoachWarning(found){win.coachWarning=found}
        function onShowAnalysisQueue(){analysisQueueDialog.open()}
    }
    // Pas de fermeture à Échap : un Popup qui l'accepte prend tous les raccourcis de la
    // fenêtre, et pendant les six secondes du message ni les flèches ni Ctrl+Z ne
    // répondaient plus. Un clic, sur le message ou ailleurs, l'écarte toujours.
    Popup {id:toast;objectName:"toast";parent:Overlay.overlay;property bool error:false;x:(parent.width-width)/2;y:Math.max(8,parent.height-height-34);width:Math.min(760,win.width-280);height:toastLabel.implicitHeight+topPadding+bottomPadding;padding:18;closePolicy:Popup.CloseOnPressOutside
        background:Rectangle {color:toast.error?"#633c37":win.raised;border.color:toast.error?"#a86559":win.line;radius:4}
        // Il se pose devant les boutons de navigation : au moins qu'un clic l'écarte, au
        // lieu d'obliger à attendre qu'il s'efface.
        contentItem:Label {id:toastLabel;wrapMode:Text.WordWrap;color:toast.error?"#ffffff":win.fg
            MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor;onClicked:toast.close()}}
    }
    Timer {id:toastTimer;interval:6500;onTriggered:toast.close()}
    LazyDialog {id:preparationDialog;Preparation {objectName:"preparationDialog";backend:controller;openBaseIds:win.openBaseIds}}
    LazyDialog {id:mergeBasesDialog;MergeBases {objectName:"mergeBasesDialog";backend:controller}}
    LazyDialog {id:openingReportDialog;OpeningReport {objectName:"openingReportDialog";parent:Overlay.overlay;anchors.centerIn:parent;backend:controller}}
    LazyDialog {id:electronicDialog;ElectronicBoard {objectName:"electronicDialog";backend:controller}}
    LazyDialog {id:correspondenceDialog;Correspondence {objectName:"correspondenceDialog";backend:controller;onShown:win.page=2}}
    LazyDialog {id:extensionsDialog;Extensions {objectName:"extensionsDialog";backend:controller}}
    LazyDialog {id:bookmarksDialog;Bookmarks {objectName:"bookmarksDialog";backend:controller;onShown:win.page=2}}
    LazyDialog {id:folderDialog;TDialog {id:folderDialog;objectName:"folderDialog";title:qsTr("Ranger dans un dossier");anchors.centerIn:parent;modal:true;width:Math.min(480,win.width-32);standardButtons:Dialog.Ok|Dialog.Cancel
        property var ids:[]
        readonly property var known:{var all={};controller.sources.forEach(b=>{if(b.folder)all[b.folder]=true});return Object.keys(all).sort()}
        function ask(list,folder){ids=list;folderField.text=folder;open();folderField.forceActiveFocus()}
        onAccepted:controller.setBaseFolder(ids,folderField.text)
        ColumnLayout {width:folderDialog.availableWidth;spacing:10
            TTextField {id:folderField;objectName:"folderField";Layout.fillWidth:true;maximumLength:300;placeholderText:qsTr("Tournois/2026")}
            Flow {Layout.fillWidth:true;spacing:6;Repeater {model:folderDialog.known
                delegate:TButton {required property string modelData;text:modelData;onClicked:folderField.text=modelData}}}
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:win.muted;text:qsTr("Une barre oblique fait un sous-dossier. Laissez vide pour sortir la base de son dossier.")}
        }
    }}
    LazyDialog {id:passwordDialog;TDialog {id:passwordDialog;objectName:"passwordDialog";title:qsTr("Archive ChessBase protégée");anchors.centerIn:parent;modal:true;width:Math.min(460,win.width-32);standardButtons:Dialog.Ok|Dialog.Cancel
        property string url:""
        function ask(file){url=file;passwordField.clear();open();passwordField.forceActiveFocus()}
        onAccepted:controller.unlockArchive(url,passwordField.text)
        ColumnLayout {width:passwordDialog.availableWidth;spacing:10
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:qsTr("Cette archive .cbz est chiffrée. Donnez le mot de passe reçu avec elle ; il n’est pas conservé.")}
            TTextField {id:passwordField;objectName:"passwordField";Layout.fillWidth:true;echoMode:TextInput.Password;onAccepted:passwordDialog.accept()}
        }
    }}
    Connections {target:controller;function onArchiveUnlocked(url){labelImport.load().ask(url)}}
    TDialog {id:compactDialog;objectName:"compactDialog";title:qsTr("Compacter la bibliothèque");anchors.centerIn:parent;modal:true;width:Math.min(480,win.width-32);standardButtons:Dialog.Ok|Dialog.Cancel
        onAccepted:controller.compactLibrary()
        Label {width:compactDialog.availableWidth;wrapMode:Text.WordWrap;text:qsTr("La place laissée par les parties effacées est rendue au disque. Aucune partie n’est touchée ; une grande bibliothèque peut demander plusieurs minutes.")}
    }
    LazyDialog {id:followedDialog;FollowedPlayers {objectName:"followedDialog";backend:controller
        onGamesRequested:function(player){win.page=1;win.selectedBaseId=0;win.openBaseIds=[];searchField.text="";win.advanced={players:player.spellings,afterId:player.since};win.applyAdvanced()}}}
    LazyDialog {id:repertoiresDialog;Repertoires {objectName:"repertoiresDialog";backend:controller}}
    LazyDialog {id:importsDialog;Imports {objectName:"importsDialog";backend:controller}}
    LazyDialog {id:downloadsDialog;Downloads {objectName:"downloadsDialog";backend:controller;onConfigureEngines:settingsDialog.open()}}
    Native.FileDialog {id:sourceExportDialog;title:qsTr("Exporter cette base");fileMode:Native.FileDialog.SaveFile;defaultSuffix:selectedNameFilter.extensions[0]||"pgn";nameFilters:win.baseFilters;onAccepted:controller.exportSource(selectedFile.toString(),baseBox.currentValue)}
    Native.FileDialog {id:importDialog;title:qsTr("Importer des parties");nameFilters:[qsTr("Parties, positions et bases (*.pgn *.zip *.7z *.zst *.gz *.bz2 *.xz *.t64 *.epd *.fen *.db3 *.si3 *.si4 *.si5 *.cbh *.2cbh *.cbv *.cbz)"),qsTr("Tous les fichiers (*)")];onAccepted:labelImport.load().ask(selectedFile.toString())}
    Native.FileDialog {id:exportDialog;title:qsTr("Exporter en PGN, SCID, ChessBase…");fileMode:Native.FileDialog.SaveFile;defaultSuffix:selectedNameFilter.extensions[0]||"pgn";nameFilters:win.baseFilters.concat([qsTr("Page HTML autonome, étude ouverte (*.html)"),qsTr("Position EPD (*.epd)"),qsTr("Archive T64 expérimentale (*.t64)")]);onAccepted:controller.exportFile(selectedFile.toString(),win.exportAll)}
    Native.FileDialog {id:diagnosticDialog;title:qsTr("Enregistrer le journal de diagnostic");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"txt";nameFilters:[qsTr("Texte (*.txt)")];onAccepted:controller.exportDiagnostic(selectedFile.toString())}
    Native.FileDialog {id:backupDialog;title:qsTr("Créer une sauvegarde complète");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"sqlite";nameFilters:[qsTr("Bibliothèque Trait64 (*.sqlite)")];onAccepted:controller.backup(selectedFile.toString())}
    Native.FileDialog {id:openDatabaseDialog;title:qsTr("Ouvrir une bibliothèque Trait64");nameFilters:[qsTr("Bibliothèque Trait64 (*.sqlite)")];onAccepted:controller.openBackup(selectedFile.toString())}
    Native.FileDialog {id:engineFileDialog;title:qsTr("Choisir l’exécutable Stockfish ou UCI");onAccepted:{controller.setPreference("enginePath",selectedFile.toString());enginePathField.text=controller.preferences.enginePath}}

    TDialog {id:fenDialog;objectName:"fenDialog";title:qsTr("Charger une position FEN");anchors.centerIn:parent;width:Math.min(650,win.width-32);height:Math.min(340,win.height-32);modal:true;standardButtons:Dialog.Ok|Dialog.Cancel
        ScrollView {id:fenDialogViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
        ColumnLayout {width:fenDialogViewport.availableWidth;spacing:15
            Label {text:qsTr("Collez une FEN complète. L’étude en cours sera conservée dans votre bibliothèque.");wrapMode:Text.WordWrap;Layout.fillWidth:true;color:win.muted}
            TTextArea {id:fenField;Layout.fillWidth:true;Layout.preferredHeight:95;wrapMode:TextEdit.Wrap;selectByMouse:true;placeholderText:"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"}
        }
        }
        onAccepted:controller.setFen(fenField.text)
    }
    TDialog {id:pgnDialog;objectName:"pgnDialog";title:qsTr("Importer un PGN ou un lien Lichess");anchors.centerIn:parent;width:Math.min(700,win.width-32);height:Math.min(550,win.height-32);modal:true;standardButtons:Dialog.Ok|Dialog.Cancel
        ScrollView {anchors.fill:parent;TTextArea {id:pgnField;placeholderText:"[Event \"Mon étude\"]\n\n1. e4 e5 2. Nf3 *\n\nhttps://lichess.org/AbCd1234\nhttps://lichess.org/study/AbCd1234";wrapMode:TextEdit.Wrap;selectByMouse:true}}
        onAccepted:controller.importText(pgnField.text)
    }
    TDialog {id:promotionDialog;objectName:"promotionDialog";width:Math.min(650,win.width-32);title:qsTr("Choisir la promotion");anchors.centerIn:parent;modal:true
        Flow {width:parent.width;spacing:12;Repeater {model:[{label:qsTr("♛ Dame"),piece:"q"},{label:qsTr("♜ Tour"),piece:"r"},{label:qsTr("♝ Fou"),piece:"b"},{label:qsTr("♞ Cavalier"),piece:"n"}]
            delegate:TButton {required property var modelData;text:modelData.label;onClicked:{controller.move(win.promotionPrefix+modelData.piece);promotionDialog.close()}}
        }}
    }
    LazyDialog {id:cardDialog;TDialog {id:cardDialog;objectName:"cardDialog";title:qsTr("Créer une carte d’entraînement");anchors.centerIn:parent;width:Math.min(620,win.width-32);height:Math.min(360,win.height-32);modal:true;standardButtons:Dialog.Ok|Dialog.Cancel
        ScrollView {id:cardDialogViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
        ColumnLayout {width:cardDialogViewport.availableWidth;spacing:14
            Label {text:qsTr("La suite principale depuis la position actuelle sera à retrouver (40 demi-coups maximum). Placez-vous avant le premier coup à apprendre.");color:win.muted;wrapMode:Text.WordWrap;Layout.fillWidth:true}
            TTextField {id:cardTitle;placeholderText:qsTr("Ex. Italienne — mon plan avec les Blancs");Layout.fillWidth:true}
        }
        }
        onAccepted:controller.createCard(cardTitle.text)
    }}
    TDialog {id:deleteCardDialog;objectName:"deleteCardDialog";width:Math.min(580,win.width-32);property int cardId:0;title:qsTr("Supprimer cette carte ?");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Yes|Dialog.No
        Label {text:qsTr("L’activité déjà enregistrée restera dans votre progression.");width:parent.width;wrapMode:Text.WordWrap}
        onAccepted:controller.deleteCard(cardId)
    }
    LazyDialog {id:playDialog;TDialog {id:playDialog;objectName:"playDialog";title:qsTr("Partie locale");anchors.centerIn:parent;width:Math.min(620,win.width-32);height:Math.min(720,win.height-32);modal:true
        readonly property var clockModes:["fischer","bronstein","delay"]
        function currentClock(){return {minutes:clockMinutes.value,increment:clockIncrement.value,mode:clockModes[clockMode.currentIndex],periodMoves:periodMoves.value,periodMinutes:periodMoves.value?periodMinutes.value:0}}
        function useClock(c){clockMinutes.value=c.minutes;clockIncrement.value=c.increment;clockMode.currentIndex=Math.max(0,clockModes.indexOf(c.mode));periodMoves.value=c.periodMoves;if(c.periodMoves)periodMinutes.value=c.periodMinutes}
        function clockText(c){return c.minutes+(c.mode==="fischer"?"+":c.mode==="delay"?" d":" b")+c.increment+(c.periodMoves?" · "+c.periodMoves+" → +"+c.periodMinutes:"")}
        // Le tirage se fait au départ, et vaut pour le handicap comme pour la couleur.
        function whiteSide(){return playSide.currentIndex===2?Math.random()<.5:playSide.currentIndex===0}
        // Les réglages défilent ; les boutons qui lancent la partie restent en vue.
        footer:Pane {padding:12;topPadding:8;background:Rectangle {color:"transparent";Rectangle {width:parent.width;height:1;color:win.line;opacity:.7}}
            contentItem:Flow {layoutDirection:Qt.RightToLeft;spacing:8
                TButton {objectName:"startTimed";text:qsTr("Démarrer avec pendule");accent:true
                onClicked:{if(!playOpening.apply())return
                           var white=playDialog.whiteSide()
                           if(!playOpening.chosen)win.applyOdds(opponent.currentIndex===1?odds.currentIndex:0,!white)
                           controller.startTimedGame(clockMinutes.value,clockIncrement.value,opponent.currentIndex,white,playDialog.clockModes[clockMode.currentIndex],periodMoves.value,periodMinutes.value);playDialog.close()}}
                TButton {text:qsTr("Moteur sans pendule");visible:opponent.currentIndex===1
                onClicked:{if(!playOpening.apply())return
                           var white=playDialog.whiteSide()
                           if(!playOpening.chosen)win.applyOdds(odds.currentIndex,!white);controller.playComputer(white);playDialog.close()}}
            }
        }
        ScrollView {id:playDialogViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
        ColumnLayout {width:playDialogViewport.availableWidth;spacing:16
            TComboBox {id:opponent;model:["Deux joueurs sur cet ordinateur","Contre le moteur UCI"];currentIndex:1;Layout.fillWidth:true}
            GridLayout {columns:2;Layout.fillWidth:true;Label {text:qsTr("Minutes")} TSpinBox {id:clockMinutes;from:1;to:180;value:10;editable:true} Label {text:qsTr("Incrément (s)")} TSpinBox {id:clockIncrement;from:0;to:120;value:5;editable:true}}
            // Les cadences gardées : un clic les remet, une croix les retire.
            Flow {Layout.fillWidth:true;spacing:6
                Repeater {model:controller.clocks
                    TButton {id:savedClock;required property var modelData;required property int index;objectName:"savedClock"+index
                        text:playDialog.clockText(modelData);onClicked:playDialog.useClock(modelData)
                        TapHandler {acceptedButtons:Qt.RightButton;onTapped:controller.removeClock(savedClock.index)}
                        ToolTip.visible:hovered;ToolTip.text:qsTr("Clic droit : oublier cette cadence")}}
                TButton {objectName:"saveClock";flat:true;text:qsTr("Garder cette cadence");onClicked:controller.saveClock(playDialog.currentClock())}}
            TComboBox {id:playSide;objectName:"playSide";model:["Je joue les Blancs","Je joue les Noirs",qsTr("Couleur au hasard")];Layout.fillWidth:true}
            OpeningPicker {id:playOpening;objectName:"playOpening";backend:controller;Layout.fillWidth:true}
            // La cadence : l'incrément classique, Bronstein ou le délai simple ; une période
            // de temps en plus au n-ième coup pour les cadences longues.
            GridLayout {columns:2;Layout.fillWidth:true;columnSpacing:10
                Label {text:qsTr("Pendule")}
                TComboBox {id:clockMode;objectName:"clockMode";Layout.fillWidth:true
                    model:[qsTr("Incrément (Fischer)"),qsTr("Bronstein : le temps pris est rendu"),qsTr("Délai simple : le décompte attend")]}
                Label {text:qsTr("Période")}
                RowLayout {spacing:6
                    TSpinBox {id:periodMoves;objectName:"periodMoves";from:0;to:100;value:0;editable:true}
                    Label {text:qsTr("coups → +")}
                    TSpinBox {id:periodMinutes;objectName:"periodMinutes";from:0;to:180;value:30;editable:true;enabled:periodMoves.value>0}
                    Label {text:qsTr("min");color:win.muted}
                }
                Label {text:qsTr("Handicap");visible:opponent.currentIndex===1}
                TComboBox {id:odds;objectName:"playOdds";visible:opponent.currentIndex===1;Layout.fillWidth:true
                    model:[qsTr("Aucun"),qsTr("Le moteur joue sans le pion f"),qsTr("Le moteur joue sans un cavalier"),qsTr("Le moteur joue sans une tour"),qsTr("Le moteur joue sans la dame")]}
            }
            TCheckBox {objectName:"playBlind";Layout.fillWidth:true;Layout.preferredWidth:0;text:qsTr("Partie à l’aveugle");checked:controller.preferences.blindfold;onToggled:controller.setPreference("blindfold",checked)}
            TCheckBox {objectName:"playAnnounce";Layout.fillWidth:true;Layout.preferredWidth:0;text:qsTr("Annoncer les coups du moteur à voix haute");checked:controller.preferences.announceMoves;onToggled:controller.setPreference("announceMoves",checked)}
            // Des niveaux tout faits : la force limitée de Stockfish, à un rythme humain.
            Flow {Layout.fillWidth:true;visible:opponent.currentIndex===1;spacing:6
                Repeater {model:[{t:qsTr("Débutant"),e:800},{t:qsTr("Club"),e:1400},{t:qsTr("Confirmé"),e:1900},{t:qsTr("Expert"),e:2300},{t:qsTr("Maître"),e:2700},{t:qsTr("Maximum"),e:0}]
                    TButton {required property var modelData;objectName:"playLevel"+modelData.e;text:modelData.e?modelData.t+" · "+modelData.e:modelData.t
                        accent:controller.preferences.playElo===modelData.e
                        onClicked:{controller.setPreference("playElo",modelData.e);limitElo.checked=modelData.e>0;if(modelData.e)playEloValue.value=modelData.e}}}}
            RowLayout {Layout.fillWidth:true;visible:opponent.currentIndex===1;spacing:10
                TCheckBox {id:limitElo;objectName:"limitElo";text:qsTr("Limiter la force à");checked:controller.preferences.playElo>0
                    onToggled:controller.setPreference("playElo",checked?playEloValue.value:0)}
                TSpinBox {id:playEloValue;objectName:"playElo";from:800;to:3200;stepSize:50;editable:true;enabled:limitElo.checked
                    value:controller.preferences.playElo>0?controller.preferences.playElo:1500
                    onValueModified:if(limitElo.checked)controller.setPreference("playElo",value)}
                Label {text:qsTr("Elo");color:win.muted}
            }
            // Le style : la force bridée du moteur, ou un adversaire qui choisit parmi
            // plusieurs coups et se trompe à la mesure de son niveau.
            TComboBox {objectName:"playStyle";visible:opponent.currentIndex===1;Layout.fillWidth:true
                model:[qsTr("Moteur bridé : la force Elo du moteur"),qsTr("Humain : il hésite et se trompe à la mesure du niveau")]
                currentIndex:controller.preferences.playStyle==="human"?1:0
                onActivated:controller.setPreference("playStyle",currentIndex?"human":"engine")}
            // Une règle de plus : elle passe par l'adversaire « humain », qui choisit ses coups lui-même.
            TComboBox {objectName:"playRule";visible:opponent.currentIndex===1;Layout.fillWidth:true
                readonly property var rules:["","tiring","generous","attacker","trapper","defender"]
                model:[qsTr("Sans règle spéciale"),qsTr("Il se fatigue : 50 Elo de moins à chaque coup"),qsTr("Beau joueur : vos bons coups l’affaiblissent"),qsTr("Attaquant : il vise votre roi, quitte à sacrifier"),qsTr("Piégeur : il tend des appâts"),qsTr("Défenseur : il échange et se met à l’abri")]
                currentIndex:Math.max(0,rules.indexOf(controller.preferences.playRule))
                onActivated:controller.setPreference("playRule",rules[currentIndex])}
            TTextField {objectName:"playPersona";visible:opponent.currentIndex===1;Layout.fillWidth:true
                placeholderText:qsTr("Imiter un joueur de la bibliothèque (facultatif)")
                text:controller.preferences.playPersona
                onEditingFinished:controller.setPreference("playPersona",text)
                ToolTip.visible:hovered&&text.length===0;ToolTip.text:qsTr("Tant que la partie suit les siennes, le moteur joue les ouvertures de ce joueur, à la fréquence où il les joue.")}
            RowLayout {Layout.fillWidth:true;visible:opponent.currentIndex===1&&controller.repertoires.length>0;spacing:8
                Label {text:qsTr("Le moteur suit")}
                TComboBox {objectName:"playRepertoire";Layout.fillWidth:true;translateOptions:false
                    readonly property var choices:[{id:0,name:qsTr("aucun répertoire")}].concat(controller.repertoires)
                    model:choices.map(r=>r.name)
                    currentIndex:Math.max(0,choices.findIndex(r=>Number(r.id)===Number(controller.preferences.playRepertoire)))
                    onActivated:controller.setPreference("playRepertoire",choices[currentIndex].id)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Tant que la position s’y trouve, le moteur joue les coups de ce répertoire.")}
            }
            TCheckBox {objectName:"playCoach";visible:opponent.currentIndex===1;text:qsTr("Le coach me prévient des gaffes");checked:controller.preferences.playCoach;onToggled:controller.setPreference("playCoach",checked)}
            TCheckBox {objectName:"reviewAfterGame";text:qsTr("Bilan de la partie à la fin");checked:controller.preferences.reviewAfterGame;onToggled:controller.setPreference("reviewAfterGame",checked)}
            Label {text:qsTr("La partie démarre depuis la position de l’échiquier. Parcourir les coups arrête la pendule.");wrapMode:Text.WordWrap;Layout.fillWidth:true;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
        }
        }
    }}
    LazyDialog {id:tagsDialog;TDialog {id:tagsDialog;objectName:"tagsDialog";title:qsTr("Informations sur la partie");anchors.centerIn:parent;width:Math.min(700,win.width-32);height:Math.min(740,win.height-32);modal:true;standardButtons:Dialog.Close
        ScrollView {id:tagsDialogViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
        GridLayout {width:tagsDialogViewport.availableWidth;columns:2;columnSpacing:16;rowSpacing:10
            Repeater {model:["White","Black","Event","Site","Date","Round","Result","ECO","WhiteElo","BlackElo","Annotator"]
                delegate:ColumnLayout {required property string modelData;Layout.fillWidth:true;spacing:4
                    Label {text:({White:qsTr("Blancs"),Black:qsTr("Noirs"),Event:qsTr("Événement"),Site:qsTr("Lieu"),Date:qsTr("Date (AAAA.MM.JJ)"),Round:qsTr("Ronde"),Result:qsTr("Résultat : 1-0 / 0-1 / 1/2-1/2 / *"),ECO:qsTr("Code ECO"),WhiteElo:qsTr("Elo Blancs"),BlackElo:qsTr("Elo Noirs"),Annotator:qsTr("Annotateur")})[modelData];font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale);color:win.muted;wrapMode:Text.WordWrap;Layout.fillWidth:true}
                    RowLayout {
                        id:tagRow
                        Layout.fillWidth:true;spacing:6
                        readonly property string tag:parent.modelData
                        readonly property string field:({White:"player",Black:"player",Event:"event",Site:"site",Annotator:"annotator"})[tag]||""
                        function save(text) {if(text===(controller.state.tags[tag]||""))return;var t={};t[tag]=text;controller.setTags(t)}
                        NameField {objectName:"tag"+tagRow.tag;visible:tagRow.field!=="";backend:controller;field:tagRow.field;text:controller.state.tags[tagRow.tag]||"";Layout.fillWidth:true;onEditingFinished:tagRow.save(text);onChosen:tagRow.save(text)}
                        TTextField {visible:tagRow.field==="";text:controller.state.tags[tagRow.tag]||"";Layout.fillWidth:true;onEditingFinished:tagRow.save(text)}
                        TButton {objectName:"tagToday";visible:tagRow.tag==="Date";text:qsTr("Aujourd’hui");onClicked:tagRow.save(Qt.formatDate(new Date(),"yyyy.MM.dd"))}
                    }
                }
            }
        }
        }
    }}
    // Un mot sur une case : « avant-poste », « case faible »… Il part dans le PGN avec le coup.
    TDialog {id:squareTextDialog;objectName:"squareTextDialog";title:qsTr("Écrire sur une case");anchors.centerIn:parent;width:Math.min(420*win.uiScale,win.width-32);modal:true;standardButtons:Dialog.Ok|Dialog.Cancel
        function ask(square) {squareName.text=square;squareWords.text=written(square);open();(square?squareWords:squareName).forceActiveFocus()}
        function written(square) {var found=(controller.state.squareTexts||[]).find(t=>t.square===square);return found?found.text:""}
        GridLayout {anchors.fill:parent;columns:2;columnSpacing:12;rowSpacing:10
            Label {text:qsTr("Case")}
            TTextField {id:squareName;objectName:"squareName";Layout.preferredWidth:70*win.textScale;maximumLength:2;placeholderText:"e4";validator:RegularExpressionValidator {regularExpression:/^[a-h][1-8]$/}
                onTextEdited:if(acceptableInput&&squareTextDialog.written(text))squareWords.text=squareTextDialog.written(text)}
            Label {text:qsTr("Texte")}
            TTextField {id:squareWords;objectName:"squareWords";Layout.fillWidth:true;maximumLength:24;placeholderText:qsTr("Vide pour l’effacer");onAccepted:squareTextDialog.accept()}
        }
        onAccepted:controller.setSquareText(squareName.text,squareWords.text)
    }
    TabsMenu {id:tabsMenu;objectName:"tabsMenu";backend:controller;names:win.nav}
    Menu {id:analysisMenu;x:win.width-width-32;y:172
        MenuItem {text:qsTr("Analyses en arrière-plan");onTriggered:analysisQueueDialog.open()}
        MenuItem {text:qsTr("Comparer plusieurs moteurs");onTriggered:compareDialog.open()}
        MenuItem {objectName:"variationTreeItem";text:qsTr("Arbre des variantes");onTriggered:variationTreeDialog.open()}
        MenuItem {text:qsTr("Tournoi de moteurs");onTriggered:tournamentDialog.open()}
        MenuItem {text:qsTr("Éditer la position");onTriggered:positionEditor.open()}
        MenuItem {text:qsTr("Copier la position FEN");onTriggered:controller.copyText("fen")}
        MenuItem {text:controller.state.playing?qsTr("Arrêter la partie"):qsTr("Jouer une partie");onTriggered:controller.state.playing?controller.stopPlaying():playDialog.open()}
        MenuItem {objectName:"playFromHere";text:qsTr("Reprendre ici contre le moteur");enabled:!controller.state.playing&&controller.state.node>0
            onTriggered:controller.playFromHere(controller.state.fen.split(" ")[1]==="w")}
        MenuItem {text:qsTr("Nouvelle partie Chess960");onTriggered:chess960Dialog.open()}
        MenuItem {text:qsTr("Dupliquer l’étude");onTriggered:controller.duplicateStudy()}
        MenuItem {text:qsTr("Identifier et renseigner l’ouverture");onTriggered:controller.identifyOpening()}
        MenuItem {text:qsTr("Chercher la nouveauté");onTriggered:controller.findNovelty()}
        MenuItem {text:qsTr("Exporter le diagramme (PNG ou SVG)");onTriggered:diagramDialog.open()}
        MenuItem {text:qsTr("Exporter l’étude en PDF");onTriggered:pdfOptions.open()}
        MenuItem {objectName:"clearAnalysisItem";text:qsTr("Effacer l’analyse de la partie");onTriggered:controller.clearAnalysis()}
        MenuItem {objectName:"squareTextItem";text:qsTr("Écrire sur une case…");enabled:!controller.state.training;onTriggered:squareTextDialog.ask("")}
        MenuItem {text:qsTr("Effacer les flèches et cercles");onTriggered:controller.clearAnnotations()}
        MenuItem {text:qsTr("Abandonner la partie");visible:controller.state.playing;onTriggered:controller.resignGame()}
        MenuItem {objectName:"offerDrawItem";text:qsTr("Proposer la nulle");visible:controller.state.playing;onTriggered:controller.offerDraw()}
        MenuItem {text:qsTr("Réclamer la nulle");visible:controller.state.playing;onTriggered:controller.claimDraw()}
        MenuItem {text:qsTr("Informations de la partie");onTriggered:tagsDialog.open()}
        MenuItem {text:qsTr("Exporter cette étude");onTriggered:win.openExport(false)}
        MenuItem {text:qsTr("Copier le PGN");onTriggered:controller.copyText("pgn")}
        MenuItem {text:qsTr("Créer une carte depuis ici");onTriggered:cardDialog.open()}
        MenuSeparator {}
        MenuItem {text:qsTr("Promouvoir cette variante");enabled:controller.state.node>0;onTriggered:controller.promote()}
        MenuItem {text:qsTr("Supprimer ce coup et sa suite…");enabled:controller.state.node>0;onTriggered:deleteVariationDialog.open()}
    }
    TDialog {id:deleteVariationDialog;objectName:"deleteVariationDialog";width:Math.min(580,win.width-32);title:qsTr("Supprimer cette variante ?");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Yes|Dialog.No
        Label {text:qsTr("Le coup sélectionné et ses continuations seront retirés.");width:parent.width;wrapMode:Text.WordWrap}
        onAccepted:controller.deleteVariation()
    }
    Menu {id:gameMenu;x:win.width-width-40;y:220
        MenuItem {text:qsTr("Tableau du tournoi");onTriggered:crosstableDialog.load().show(win.selectedGame)}
        MenuItem {text:qsTr("Fusionner dans l’étude courante");onTriggered:controller.mergeGame(win.selectedGame)}
        MenuItem {text:qsTr("Modifier la collection");onTriggered:collectionDialog.open()}
        Menu {id:medalMenu;objectName:"medalMenu";title:qsTr("Médailles")
            Instantiator {model:win.medalNames.length
                delegate:MenuItem {required property int index;text:win.medalNames[index];checkable:true;checked:(win.selectedMedals&(1<<index))!==0
                    onTriggered:{win.selectedMedals^=(1<<index);controller.setMedals(win.selectedGame,win.selectedMedals)}}
                onObjectAdded:function(index,object){medalMenu.insertItem(index,object)}
                onObjectRemoved:function(index,object){medalMenu.removeItem(object)}
            }
        }
        MenuItem {text:trashCheck.checked?qsTr("Restaurer la partie"):qsTr("Mettre à la corbeille");onTriggered:controller.trash(win.selectedGame,!trashCheck.checked)}
    }
    // Un PGN ou une base, avant l'import : son étiquette (la collection de ses parties, un
    // recueil de la bibliothèque) et ce qu'il contient. Les positions et les archives
    // Trait64 s'importent sans question.
    LazyDialog {id:labelImport;TDialog {id:labelImport;objectName:"labelImportDialog";title:qsTr("Importer");anchors.centerIn:parent;modal:true;width:Math.min(520,win.width-32);standardButtons:Dialog.Ok|Dialog.Cancel
        property string url:""
        function ask(file) {
            if (/\.cbz$/i.test(file)) { passwordDialog.load().ask(file); return }
            if (!/\.(pgn|db3|si[45]|sn[45]|sg[45]|cbh|cbg|cbp|cbt|2cbh|2cbg|2cba|2lid|cbv)$/i.test(file)) { controller.importFile(file); return }
            url = file
            var name = decodeURIComponent(file.substring(file.lastIndexOf("/") + 1))
            labelField.text = name.substring(0, name.lastIndexOf(".")) || name
            studyKind.checked = false
            open()
        }
        ColumnLayout {anchors.fill:parent;spacing:8
            Label {text:qsTr("Étiquette");font.weight:Font.DemiBold}
            TTextField {id:labelField;objectName:"labelImportField";Layout.fillWidth:true;placeholderText:qsTr("Ex. Tournoi de Paris 2026, Cours de finales…")}
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;opacity:.7;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)
                text:qsTr("Elle devient la collection de ces parties : la bibliothèque les retrouve par elle. Laissez-la vide pour importer sans étiquette.")}
            // Le libellé revient à la ligne : traduit ou en grand, il dépassait du dialogue.
            TCheckBox {id:studyKind;objectName:"labelImportStudy";Layout.fillWidth:true;text:qsTr("Ce sont des études ou des cours, pas des parties jouées")
                contentItem:Label {text:studyKind.text;font:studyKind.font;wrapMode:Text.WordWrap;verticalAlignment:Text.AlignVCenter
                    leftPadding:studyKind.indicator.width+studyKind.spacing}
                ToolTip.visible:hovered;ToolTip.text:qsTr("Les noms qu’ils portent à la place des joueurs (chapitres, titres) n’entrent pas dans l’onglet Joueurs.")}
        }
        onAccepted:controller.importLabeled(url,labelField.text,studyKind.checked)
    }}
    TDialog {id:collectionDialog;objectName:"collectionDialog";title:qsTr("Collection de la partie");anchors.centerIn:parent;modal:true;width:440;standardButtons:Dialog.Ok|Dialog.Cancel
        TTextField {id:collectionField;anchors.fill:parent;placeholderText:qsTr("Ex. Préparation tournoi, Répertoire Blancs…")}
        onAccepted:controller.setCollection(win.selectedGame,collectionField.text)
    }
    LazyDialog {id:questionEditor;QuestionEditor {objectName:"questionEditor";backend:controller}}
    // La position lue passe par l'éditeur, à vérifier avant de créer l'étude.
    Loader {id:screenCapture;active:false
        sourceComponent:ScreenCapture {backend:controller}
        function show() {active=true;item.start()}
    }
    Connections {target:controller
        function onScreenCaptured() {screenCapture.show()}
        function onScreenRead(fen) {if(fen){positionEditor.load().toOpen=fen;positionEditor.open()}}
    }
    LazyDialog {id:positionEditor;PositionEditor {objectName:"positionEditor";backend:controller}}
    LazyDialog {id:analysisQueueDialog;AnalysisQueue {objectName:"analysisQueueDialog";backend:controller}}
    LazyDialog {id:reviewDialog;objectName:"reviewLazy";Review {objectName:"reviewDialog";backend:controller}}
    CompareEngines {id:compareDialog;objectName:"compareDialog";backend:controller}
    LazyDialog {id:tournamentDialog;Tournament {objectName:"tournamentDialog";backend:controller}}
    Puzzles {id:puzzlesDialog;objectName:"puzzlesDialog";backend:controller}
    LazyDialog {id:coordinatesDialog;Coordinates {objectName:"coordinatesDialog"}}
    LazyDialog {id:lessonsDialog;Lessons {objectName:"lessonsDialog";backend:controller}}
    LazyDialog {id:endgamesDialog;Endgames {objectName:"endgamesDialog";backend:controller}}
    LazyDialog {id:shortcutsDialog;Shortcuts {objectName:"shortcutsDialog";backend:controller}}
    LazyDialog {id:backupsDialog;Backups {objectName:"backupsDialog";backend:controller}}
    LazyDialog {id:crosstableDialog;Crosstable {objectName:"crosstableDialog";backend:controller}}
    LazyDialog {id:baseTagsDialog;TagsDialog {backend:controller}}
    LazyDialog {id:opponentPrep;OpponentPrep {backend:controller}}
    LazyDialog {id:referenceBase;ReferenceBase {backend:controller}}
    LazyDialog {id:syncDialog;SyncDialog {backend:controller}}
    LazyDialog {id:layoutsDialog;TDialog {id:layoutsDialog;objectName:"layoutsDialog";title:qsTr("Dispositions de travail");modal:true;anchors.centerIn:parent
        width:Math.min(460,parent.width-32);standardButtons:Dialog.Close
        ColumnLayout {anchors.fill:parent;spacing:8
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:win.muted
                text:qsTr("Une disposition retient la place de l’échiquier et celle de chaque panneau de l’analyse.")}
            RowLayout {Layout.fillWidth:true;spacing:6
                TTextField {id:layoutName;objectName:"layoutName";Layout.fillWidth:true;placeholderText:qsTr("Nom, par exemple « Préparation »")}
                TButton {objectName:"saveLayout";text:qsTr("Enregistrer");accent:true;enabled:layoutName.text.trim().length>0
                    onClicked:{controller.saveLayout(win.currentLayout(layoutName.text));layoutName.text=""}}
            }
            Repeater {model:controller.layouts
                RowLayout {required property var modelData;required property int index;Layout.fillWidth:true;spacing:6
                    Label {text:modelData.name;Layout.fillWidth:true;elide:Text.ElideRight}
                    TButton {text:qsTr("Appliquer");onClicked:{win.applyLayout(modelData);layoutsDialog.close()}}
                    TButton {text:qsTr("Supprimer");flat:true;onClicked:controller.removeLayout(index)}
                }
            }
        }
    }}
    Native.FileDialog {id:compareLibraryDialog;title:qsTr("Base Trait64 à comparer");nameFilters:[qsTr("Bibliothèques Trait64 (*.sqlite)"),qsTr("Tous les fichiers (*)")];onAccepted:controller.compareLibrary(selectedFile.toString())}
    LazyDialog {id:namesDialog;Names {objectName:"namesDialog";backend:controller}}
    LazyDialog {id:liveDialog;Live {objectName:"liveDialog";backend:controller}}
    LazyDialog {id:togetherDialog;Together {objectName:"togetherDialog";backend:controller}}
    LazyDialog {id:upcomingDialog;Upcoming {objectName:"upcomingTournaments";backend:controller}}
    LazyDialog {id:nearbyDialog;Nearby {objectName:"nearbyDialog";backend:controller}}
    LazyDialog {id:playoutsDialog;Playouts {objectName:"playoutsDialog";backend:controller}}
    LazyDialog {id:practicalDialog;Practical {objectName:"practicalDialog";backend:controller}}
    LazyDialog {id:duelDialog;ComparePlayers {objectName:"duelDialog";backend:controller}}
    LazyDialog {id:plansDialog;Plans {objectName:"plansDialog";backend:controller}}
    LazyDialog {id:similarDialog;Similar {objectName:"similarDialog";backend:controller}}
    // La suppression d'une base, confirmée : son nom, son nombre de parties, ce qui part à
    // la corbeille et ce qui reste.
    TDialog {id:removeBaseDialog;objectName:"removeBaseDialog";title:qsTr("Supprimer la base");anchors.centerIn:parent;modal:true
        width:Math.min(480,parent.width-32);standardButtons:Dialog.Cancel|Dialog.Ok
        property double baseId:0
        property var base:({})
        function ask(id){baseId=id;base=controller.sources.find(function(s){return s.id===id})||({});open()}
        onAccepted:{controller.removeBase(baseId);win.openBaseIds=[];win.selectedBaseId=0;baseBox.currentIndex=0;win.filterLibrary()}
        ColumnLayout {width:parent.width;spacing:8
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;font.weight:Font.DemiBold;text:removeBaseDialog.base.title||""}
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap
                text:controller.counted(qsTr("À la corbeille : %1 partie(s) de la bibliothèque, d’où vous pouvez les restaurer. Celles qu’une autre base contient aussi restent en place.").arg(removeBaseDialog.base.games||0))}
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:win.muted;visible:/^(lichess|chesscom):/.test(removeBaseDialog.base.slug||"")
                text:qsTr("Cette base est alimentée par un compte en ligne : retirez aussi le compte, sinon ses parties reviendront à la prochaine synchronisation.")}
        }
    }
    // Retirer d'une base les parties d'un joueur : on le cherche parmi ceux de la base, ses
    // parties partent, et les imports suivants de la base l'ignorent.
    TDialog {id:removePlayerDialog;objectName:"removePlayerDialog";title:qsTr("Retirer les parties d’un joueur");anchors.centerIn:parent;modal:true
        width:Math.min(520,parent.width-32);height:Math.min(560,parent.height-32);standardButtons:Dialog.Close
        property double baseId:0
        property var players:[]
        property var excluded:[]
        function refresh(){controller.requestBasePlayers(baseId,playerFilter.text);excluded=controller.baseExclusions(baseId)}
        Connections {target:controller;function onBasePlayersReady(players){removePlayerDialog.players=players}
            function onBusyChanged(){if(removePlayerDialog.visible&&!controller.busy)removePlayerDialog.refresh()}}
        function ask(id){baseId=id;players=[];playerFilter.text="";refresh();open()}
        ColumnLayout {anchors.fill:parent;spacing:8
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:win.muted
                text:qsTr("Ses parties quittent cette base (celles qu’aucune autre base ne garde vont à la corbeille) et ne reviendront pas quand la base sera actualisée.")}
            TTextField {id:playerFilter;objectName:"removePlayerFilter";Layout.fillWidth:true;placeholderText:qsTr("Nom du joueur…");onTextChanged:removePlayerDialog.refresh()}
            ListView {id:playerList;objectName:"removePlayerList";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:2;model:removePlayerDialog.players
                ScrollBar.vertical:ScrollBar{}
                delegate:RowLayout {required property var modelData;width:playerList.width
                    Label {text:modelData.name;Layout.fillWidth:true;elide:Text.ElideRight}
                    Label {text:controller.counted(qsTr("%n partie(s)","",modelData.games));color:win.muted}
                    TButton {text:qsTr("Retirer");enabled:!controller.busy;onClicked:controller.excludeBasePlayer(removePlayerDialog.baseId,modelData.name)}}
                EmptyState {anchors.centerIn:parent;visible:playerList.count===0;icon:"qrc:/assets/icons/search.svg";title:qsTr("Aucun joueur correspondant dans cette base.")}}
            Label {visible:removePlayerDialog.excluded.length>0;text:qsTr("Joueurs écartés");font.weight:Font.DemiBold}
            Flow {Layout.fillWidth:true;spacing:6;visible:removePlayerDialog.excluded.length>0
                Repeater {model:removePlayerDialog.excluded
                    TButton {required property string modelData;text:modelData+" ✕";ToolTip.visible:hovered;ToolTip.text:qsTr("Ne plus l’écarter");onClicked:{controller.includeBasePlayer(removePlayerDialog.baseId,modelData);removePlayerDialog.refresh()}}}}
        }
    }
    LazyDialog {id:mindDialog;MindTraining {objectName:"mindDialog";backend:controller}}
    LazyDialog {id:variantsDialog;Variants {objectName:"variantsDialog";backend:controller}}
    LazyDialog {id:variationTreeDialog;VariationTree {objectName:"variationTreeDialog";backend:controller}}
    LazyDialog {id:onlinePlay;OnlinePlay {objectName:"onlinePlay";backend:controller}}
    LazyDialog {id:leagueDialog;League {objectName:"leagueDialog";backend:controller;onStarted:win.page=2}}
    LazyDialog {id:simulDialog;Simul {objectName:"simulDialog";backend:controller}}
    LazyDialog {id:overlayDialog;StreamOverlay {objectName:"overlayDialog";backend:controller}}
    LazyDialog {id:noveltiesDialog;Novelties {objectName:"noveltiesDialog";backend:controller;onImportRequested:referenceBase.open()}}
    LazyDialog {id:sheetDialog;Scoresheet {objectName:"sheetDialog";backend:controller}}
    LazyDialog {id:portableDialog;Portable {objectName:"portableDialog";backend:controller}}
    LazyDialog {id:ownDialog;OwnAnalysis {objectName:"ownAnalysis";backend:controller}}
    LazyDialog {id:formationsDialog;Formations {objectName:"formationsDialog";backend:controller}}
    LazyDialog {id:eloDialog;EloCalculator {objectName:"eloCalculator";backend:controller}}
    LazyDialog {id:stoykoDialog;Stoyko {objectName:"stoykoDialog";backend:controller}}
    LazyDialog {id:positionQr;PositionQr {objectName:"positionQrDialog";backend:controller}}
    LazyDialog {id:libraryCharts;LibraryCharts {objectName:"libraryChartsDialog";backend:controller}}
    LazyDialog {id:clubTournament;ClubTournament {objectName:"clubTournamentDialog";backend:controller}}
    LazyDialog {id:tournamentFinder;TournamentFinder {objectName:"tournamentFinder";backend:controller;crosstable:crosstableDialog}}
    TDialog {id:saveSearchDialog;objectName:"saveSearchDialog";title:qsTr("Enregistrer cette recherche");anchors.centerIn:parent;modal:true;width:Math.min(440,win.width-32);standardButtons:Dialog.Ok|Dialog.Cancel
        onOpened:{searchName.text=searchField.text||"";searchName.forceActiveFocus()}
        onAccepted:controller.saveSearch(searchName.text,win.currentSearch())
        ColumnLayout {anchors.fill:parent
            Label {text:qsTr("Son nom, pour la retrouver dans le menu Recherches.");wrapMode:Text.WordWrap;Layout.fillWidth:true}
            TTextField {id:searchName;objectName:"searchName";Layout.fillWidth:true;onAccepted:saveSearchDialog.accept()}
        }
    }
    LazyDialog {id:guideDialog;Guide {objectName:"guideDialog";backend:controller}}
    LazyDialog {id:tourDialog;QuickTour {objectName:"tourDialog";backend:controller;onGuideRequested:guideDialog.load().openAt(0)}}
    LazyDialog {id:clockDialog;ChessClock {objectName:"clockDialog";backend:controller}}
    LazyDialog {id:openingQuizDialog;OpeningQuiz {objectName:"openingQuizDialog";backend:controller;onExplore:fen=>{controller.setFen(fen);win.page=2}}}
    LazyDialog {id:guessEloDialog;GuessElo {objectName:"guessEloDialog";backend:controller;onOpenGame:id=>controller.loadGame(id)}}
    LazyDialog {id:matesDialog;MatePatterns {objectName:"matesDialog";backend:controller}}
    LazyDialog {id:challengesDialog;BoardChallenges {objectName:"challengesDialog";backend:controller}}
    LazyDialog {id:activityDialog;Activity {objectName:"activityDialog";backend:controller}}
    LazyDialog {id:summaryDialog;GameSummary {objectName:"summaryDialog";backend:controller;onRematch:{controller.rematch();win.page=2}onReviewRequested:reviewDialog.open()}}
    // Au tout premier lancement, une courte visite ; elle reste ensuite dans Aide et dans les
    // paramètres, avec le guide. Les captures et tests (--smoke-test) ne le voient pas.
    Timer {interval:900;running:!Qt.application.arguments.includes("--smoke-test");onTriggered:if(controller.firstLaunch())tourDialog.open()}
    LazyDialog {id:accountsDialog;Accounts {objectName:"accountsDialog";backend:controller}}
    SkillDashboard {id:skillDialog;objectName:"skillDashboardDialog";backend:controller}
    Native.FileDialog {id:polyglotDialog;title:qsTr("Exporter un livre Polyglot");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"bin";nameFilters:[qsTr("Livre Polyglot (*.bin)")];onAccepted:controller.exportPolyglot(selectedFile,2)}
    Native.FileDialog {id:diagramDialog;title:qsTr("Exporter le diagramme");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"png";nameFilters:["Image PNG (*.png)","Image vectorielle SVG (*.svg)"];onAccepted:controller.exportDiagram(selectedFile.toString())}
    Native.FileDialog {id:videoDialog;title:qsTr("Partie en vidéo verticale");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"mp4";nameFilters:[qsTr("Vidéo MP4 (*.mp4)")];onAccepted:controller.exportVideo(selectedFile.toString())}
    Native.FileDialog {id:gifDialog;title:qsTr("Animer la partie en GIF");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"gif";nameFilters:[qsTr("Animation GIF (*.gif)")];onAccepted:controller.exportGif(selectedFile.toString(),80)}
    // Ce que le rapport PDF contient, choisi avant le fichier.
    TDialog {id:voiceDownload;objectName:"voiceDownload";title:qsTr("Jouer à la voix");modal:true;anchors.centerIn:parent;width:Math.min(440,parent.width-32)
        standardButtons:Dialog.Ok|Dialog.Cancel
        onAccepted:controller.installVoice()
        ColumnLayout {anchors.fill:parent
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap
                text:qsTr("La reconnaissance vocale se télécharge une fois (environ 50 Mo). Elle fonctionne ensuite sans connexion : votre voix ne quitte pas l’ordinateur.")}
        }
    }
    TDialog {id:lichessStudyDialog;objectName:"lichessStudyDialog";title:qsTr("Envoyer vers une étude Lichess");modal:true;anchors.centerIn:parent;width:Math.min(420,parent.width-32)
        standardButtons:Dialog.Ok|Dialog.Cancel
        onAccepted:controller.sendToLichessStudy(["unlisted","public","private"][lichessVisibility.currentIndex])
        ColumnLayout {anchors.fill:parent;spacing:8
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;opacity:.75
                text:controller.studyNav.chapters?controller.counted(qsTr("%n chapitre(s) à envoyer ; le lien de l’étude est copié à la fin.","",controller.studyNav.chapters.length)):qsTr("La partie affichée sera envoyée ; le lien de l’étude est copié à la fin.")}
            Label {text:qsTr("Visibilité")}
            TComboBox {id:lichessVisibility;objectName:"lichessVisibility";Layout.fillWidth:true
                model:[qsTr("Non répertoriée (lien seulement)"),qsTr("Publique"),qsTr("Privée")]}
        }
    }
    TDialog {id:pdfOptions;objectName:"pdfOptions";title:qsTr("Rapport PDF de l’étude");modal:true;anchors.centerIn:parent;width:Math.min(420,parent.width-32)
        standardButtons:Dialog.Ok|Dialog.Cancel
        readonly property var options:({headers:pdfHeaders.checked,comments:pdfComments.checked,variations:pdfVariations.checked,diagrams:["none","current","marked","every"][pdfDiagrams.currentIndex]})
        onAccepted:pdfDialog.open()
        ColumnLayout {anchors.fill:parent;spacing:8
            TCheckBox {id:pdfHeaders;text:qsTr("En-têtes de la partie");checked:true}
            TCheckBox {id:pdfComments;text:qsTr("Commentaires");checked:true}
            TCheckBox {id:pdfVariations;text:qsTr("Variantes");checked:true}
            Label {text:qsTr("Diagrammes")}
            TComboBox {id:pdfDiagrams;objectName:"pdfDiagrams";Layout.fillWidth:true;currentIndex:1
                model:[qsTr("Aucun"),qsTr("La position affichée"),qsTr("Aux coups marqués d’un diagramme"),qsTr("Aux coups marqués et tous les dix coups")]}
        }
    }
    Native.FileDialog {id:pdfDialog;title:qsTr("Exporter l’étude en PDF");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"pdf";nameFilters:["PDF (*.pdf)"];onAccepted:controller.exportStudyPdf(selectedFile.toString(),pdfOptions.options)}
    TDialog {id:chess960Dialog;objectName:"chess960Dialog";title:qsTr("Nouvelle étude Chess960");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Ok|Dialog.Cancel
        ColumnLayout {Label {text:qsTr("Numéro de la position (518 = position classique)")} TSpinBox {id:frcNumber;from:0;to:959;value:518;editable:true}}
        onAccepted:controller.newChess960(frcNumber.value)
    }
    LazyDialog {id:appearanceDialog;Appearance {objectName:"appearanceDialog";backend:controller}}
    TDialog {id:settingsDialog;objectName:"settingsDialog";title:qsTr("Paramètres");anchors.centerIn:parent;width:700;height:Math.min(690,win.height-32);modal:true;standardButtons:Dialog.Close
        ScrollView {id:settingsScroll;anchors.fill:parent;contentWidth:availableWidth;clip:true
        ColumnLayout {width:settingsScroll.availableWidth;spacing:18
            RowLayout {Layout.fillWidth:true;spacing:8
                TButton {objectName:"settingsGuide";Layout.minimumWidth:implicitWidth;text:qsTr("Guide d’utilisation");accent:true;onClicked:{settingsDialog.close();guideDialog.load().openAt(0)}}
                TButton {objectName:"settingsTour";Layout.minimumWidth:implicitWidth;text:qsTr("Revoir la visite");onClicked:{settingsDialog.close();tourDialog.open()}}
                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:win.muted;text:qsTr("Tout ce que fait Trait64, par chapitre.")}
            }
            Label {text:qsTr("Ambiance");font.weight:Font.DemiBold}
            AmbiancePicker {Layout.fillWidth:true;backend:controller}
            RowLayout {Layout.fillWidth:true;spacing:8
                Label {text:qsTr("Thème")}
                TComboBox {objectName:"themeMode";Layout.preferredWidth:240*win.textScale;translateOptions:false;readonly property var modes:["manual","system","evening"]
                    model:[qsTr("Thème choisi"),qsTr("Comme l’appareil"),qsTr("Sombre le soir")]
                    currentIndex:Math.max(0,modes.indexOf(controller.preferences.themeMode));onActivated:controller.setPreference("themeMode",modes[currentIndex])}
            }
            InterfaceSettings {win:win;Layout.fillWidth:true}
            Label {text:qsTr("Moteur UCI local");font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale);color:win.muted}
            RowLayout {Layout.fillWidth:true;TTextField {id:enginePathField;Layout.fillWidth:true;text:controller.preferences.enginePath;placeholderText:"/usr/games/stockfish";onEditingFinished:controller.setPreference("enginePath",text)} TButton {objectName:"detectEngine";text:qsTr("Détecter");onClicked:{var found=controller.useDetectedEngine();if(found!=="")enginePathField.text=found}
                         ToolTip.visible:hovered;ToolTip.text:qsTr("Cherche Stockfish et les autres moteurs dans les dossiers du système, dans Téléchargements et dans votre dossier personnel.")}
                TButton {text:qsTr("Parcourir");onClicked:engineFileDialog.open()}}
            TCheckBox {text:qsTr("Sauvegardes automatiques");checked:controller.preferences.autoBackup;onToggled:controller.setPreference("autoBackup",checked)}
            TCheckBox {objectName:"softwareRendering";text:qsTr("Affichage sans la carte graphique");checked:controller.preferences.softwareRendering;onToggled:controller.setPreference("softwareRendering",checked)
                ToolTip.visible:hovered;ToolTip.text:qsTr("Au prochain lancement. Plus lent, mais sûr : à essayer si Trait64 se ferme tout seul, clignote ou reste noir.")}
            TButton {text:qsTr("Créer une sauvegarde automatique maintenant");onClicked:controller.automaticBackup()}
            GridLayout {columns:settingsScroll.availableWidth>700*win.textScale?4:2;columnSpacing:14;rowSpacing:10;Layout.fillWidth:true
                Label {text:qsTr("Fils de calcul");color:win.muted;ToolTip.visible:threadsHover.hovered;ToolTip.text:qsTr("Votre processeur offre %1 cœurs. Trait64 en laisse un libre pour que la machine reste fluide pendant l’analyse.").arg(controller.preferences.cpuCores);HoverHandler {id:threadsHover}}
                TSpinBox {from:1;to:1024;value:controller.preferences.threads;onValueModified:controller.setPreference("threads",value)}
                Label {text:qsTr("Mémoire (Mio)");color:win.muted;ToolTip.visible:hashHover.hovered;ToolTip.text:qsTr("Table de hachage du moteur. Votre machine dispose de %1 Mio.").arg(Math.round(controller.preferences.memoryMb));HoverHandler {id:hashHover}}
                TSpinBox {from:16;to:262144;stepSize:64;value:controller.preferences.hash;onValueModified:controller.setPreference("hash",value)}
                Label {text:qsTr("Variantes");color:win.muted} TSpinBox {objectName:"multiPV";from:1;to:100;editable:true;value:controller.preferences.multiPV;onValueModified:controller.setPreference("multiPV",value)}
                Label {text:qsTr("Niveau de jeu");color:win.muted} TSpinBox {from:0;to:20;value:controller.preferences.skill;onValueModified:controller.setPreference("skill",value)}
                Label {text:qsTr("Réflexion (ms)");color:win.muted} TSpinBox {from:100;to:10000;stepSize:100;value:controller.preferences.moveTime;onValueModified:controller.setPreference("moveTime",value)}
            }
            Label {text:qsTr("Le niveau concerne le jeu contre Stockfish. L’analyse utilise sa pleine force.\nLes réglages sont appliqués au démarrage du moteur.");color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale);wrapMode:Text.WordWrap;Layout.fillWidth:true}
            RowLayout {Label {text:qsTr("Profondeur d’analyse");color:win.muted} TSpinBox {objectName:"analysisDepth";from:0;to:99;value:controller.preferences.analysisDepth;onValueModified:controller.setPreference("analysisDepth",value)
                        // 0 : le moteur creuse tant qu'on regarde la position.
                        // Le texte affiché est une liaison à part : le SpinBox de Qt 6.4 ne
                        // recalcule pas son texte quand la langue change, et « no limit »
                        // restait affiché en français.
                        id:analysisDepthBox
                        textFromValue:function(value){return value===0?qsTr("sans limite"):String(value)}
                        contentItem:Label {text:analysisDepthBox.value===0?qsTr("sans limite"):String(analysisDepthBox.value);font:analysisDepthBox.font
                            horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;color:win.fg}
                        valueFromText:function(text){var n=parseInt(text);return isNaN(n)?0:n}
                        ToolTip.visible:hovered;ToolTip.text:qsTr("Sans limite, le moteur approfondit tant que la position reste affichée. Une profondeur fixe l’arrête dès qu’elle est atteinte.")}}
            RowLayout {Layout.fillWidth:true
                TTextField {Layout.fillWidth:true;text:controller.preferences.syzygyPath;placeholderText:qsTr("Dossier des tablebases Syzygy locales (optionnel)");onEditingFinished:controller.setPreference("syzygyPath",text);selectByMouse:true}
                TButton {text:qsTr("Parcourir");onClicked:syzygyFolder.open()}
                Native.FolderDialog {id:syzygyFolder;title:qsTr("Dossier des tables Syzygy");onAccepted:controller.setPreference("syzygyPath",selectedFolder.toString())}
            }
            Label {objectName:"syzygyStatus";Layout.fillWidth:true;wrapMode:Text.WordWrap;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale);text:(controller.syzygyDownload.running,controller.syzygyStatus(controller.preferences.syzygyPath))}
            // Télécharger les tables : chaque fichier est vérifié par la somme qu'il porte, et
            // un téléchargement interrompu reprend où il s'était arrêté.
            RowLayout {Layout.fillWidth:true;visible:!controller.syzygyDownload.running
                readonly property var pack:(controller.syzygyDownload.running,controller.preferences.syzygyPath,controller.syzygyPack("3-4-5"))
                TButton {objectName:"syzygySmall";text:qsTr("Télécharger 3 à 5 pièces (939 Mio)");onClicked:controller.downloadSyzygy("3-4-5")}
                TButton {text:qsTr("6 pièces (149 Gio)");onClicked:controller.downloadSyzygy("6")
                         ToolTip.visible:hovered;ToolTip.text:qsTr("Plusieurs jours de téléchargement selon la connexion. Les 3 à 5 pièces suffisent à la plupart des finales.")}
                Label {Layout.fillWidth:true;elide:Text.ElideMiddle;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)
                       text:qsTr("%1 Gio libres dans %2").arg((parent.pack.free/1073741824).toFixed(1)).arg(parent.pack.folder)}
            }
            RowLayout {Layout.fillWidth:true;visible:!!controller.syzygyDownload.running
                ProgressBar {Layout.fillWidth:true;from:0;to:Math.max(1,controller.syzygyDownload.total||0);value:controller.syzygyDownload.done||0}
                Label {color:win.muted;text:qsTr("%1 / %2 fichiers · %3 Mio reçus").arg(controller.syzygyDownload.done||0).arg(controller.syzygyDownload.total||0).arg(Math.round((controller.syzygyDownload.received||0)/1048576))}
                TButton {text:qsTr("Interrompre");onClicked:controller.cancelSyzygyDownload()}
            }
            TTextField {objectName:"bookPathField";Layout.fillWidth:true;text:controller.preferences.bookPath;placeholderText:qsTr("Livre d’ouvertures Polyglot .bin, ChessBase .ctg, Arena .abk ou Shredder .bkt (optionnel)");onEditingFinished:controller.setPreference("bookPath",text);selectByMouse:true}
            RowLayout {Layout.fillWidth:true
                TTextField {id:profileName;Layout.fillWidth:true;placeholderText:qsTr("Nom du profil moteur")}
                TButton {text:qsTr("Mémoriser");onClicked:controller.saveEngineProfile(profileName.text)}
            }
            RowLayout {Layout.fillWidth:true
                TComboBox {translateOptions:false;id:profileBox;Layout.fillWidth:true;model:controller.preferences.engineProfiles;textRole:"name"}
                TButton {text:qsTr("Charger");enabled:profileBox.currentIndex>=0;onClicked:controller.loadEngineProfile(profileBox.currentIndex)}
                TButton {text:"×";enabled:profileBox.currentIndex>=0;onClicked:controller.removeEngineProfile(profileBox.currentIndex)}
            }
            RowLayout {TButton {text:qsTr("Démarrer / appliquer");accent:true;onClicked:controller.startEngine()} Label {text:win.systemText(controller.engineStatus);elide:Text.ElideRight;Layout.fillWidth:true;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale);color:win.muted}}
            Rectangle {Layout.fillWidth:true;implicitHeight:1;color:win.line}
            RowLayout {TCheckBox {text:qsTr("Thème clair");checked:controller.preferences.lightTheme;onToggled:controller.setPreference("lightTheme",checked)} TCheckBox {text:qsTr("Coordonnées de l’échiquier");checked:controller.preferences.coordinates;onToggled:controller.setPreference("coordinates",checked)}}
            TButton {text:qsTr("Télécharger d’autres moteurs");onClicked:{settingsDialog.close();downloadsDialog.open()}}
            EngineOptions {backend:controller}
            Label {text:qsTr("Vos données : ")+controller.preferences.dataPath;wrapMode:Text.WordWrap;Layout.fillWidth:true;color:win.muted;font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale)}
        }
    }
    }
    LazyDialog {id:helpDialog;TDialog {id:helpDialog;objectName:"helpDialog";title:qsTr("Bienvenue dans Trait64");anchors.centerIn:parent;width:Math.min(760,win.width-32);height:Math.min(700,win.height-32);modal:true;standardButtons:Dialog.Close
        ScrollView {id:helpScroll;anchors.fill:parent;contentWidth:availableWidth;clip:true
        ColumnLayout {width:helpScroll.availableWidth;spacing:15
            Label {objectName:"helpTitle";Layout.fillWidth:true;Layout.minimumWidth:0;wrapMode:Text.WordWrap;text:qsTr("Un atelier personnel pour vos échecs.");font.pixelSize:Math.round(21*controller.preferences.fontScale*controller.preferences.uiScale);font.weight:Font.DemiBold}
            Label {text:qsTr("• Cliquez une pièce puis sa case, ou glissez-la.\n• Revenez dans une partie et jouez un autre coup pour créer une variante.\n• Clic droit glissé : flèche ; clic droit sur une case : cercle ;\n  double clic, gauche ou droit : effacer toutes les annotations.\n• Ctrl + molette au-dessus de l’échiquier : régler sa taille.\n• Flèches gauche/droite : coups ; haut/bas : variantes ; Espace : lecture automatique.\n• Clic droit sur un coup ou touche Suppr : le supprimer avec sa suite (Ctrl+Z pour annuler).\n• Enregistrez une étude pour l’ajouter à votre bibliothèque.\n• Importez un PGN pour alimenter l’explorateur d’ouvertures.\n• Créez des cartes à partir des lignes que vous souhaitez retenir.");wrapMode:Text.WordWrap;Layout.fillWidth:true;lineHeight:1.5}
            Label {text:qsTr("Ctrl N : nouvelle étude    ·    Ctrl O : importer\nCtrl S : enregistrer    ·    Ctrl K : commandes\n← / → : précédent / suivant    ·    F : retourner\nDébut / Fin : début / fin de la ligne");Layout.fillWidth:true;wrapMode:Text.WordWrap;color:win.muted;lineHeight:1.6}
            Label {text:qsTr("Version %1. Les sauvegardes PGN et SQLite sont recommandées pour vos études importantes. Le format .t64 est expérimental.").arg(Qt.application.version);wrapMode:Text.WordWrap;Layout.fillWidth:true;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale);color:win.muted}
        }}
    }}
    LazyDialog {id:advancedDialog;TDialog {id:advancedDialog;objectName:"advancedDialog";title:qsTr("Recherche avancée");anchors.centerIn:parent;width:Math.min(690,win.width-32);height:Math.min(760,win.height-32);modal:true;standardButtons:Dialog.Ok|Dialog.Cancel
        property var draft:({})
        property int themesPending:0
        onOpened:{draft=Object.assign({},win.advanced);minElo.value=draft.minElo||0;maxElo.value=draft.maxElo||0;maxPlies.value=draft.maxPlies||0;sortBy.currentIndex=["updated","date","players","elo","length"].indexOf(draft.sort||"updated");colourFilter.currentIndex=Math.max(0,["","white","black"].indexOf(draft.colour||""));nagFilter.currentIndex=Math.max(0,[0,3,1,5,6,2,4].indexOf(draft.nag||0));medalFilter.currentIndex=draft.medal?Math.round(Math.log2(draft.medal))+1:0;endgameFilter.currentIndex=Math.max(0,endgameFilter.keys.indexOf(draft.endgame||""));themeFilter.currentIndex=win.themeKeys.indexOf(draft.theme||"")+1;themesPending=controller.gamesWithoutThemes()}
        ScrollView {id:advancedScroll;anchors.fill:parent;contentWidth:availableWidth;clip:true
        GridLayout {width:advancedScroll.availableWidth;columns:2;columnSpacing:12;rowSpacing:10
            Repeater {id:fieldRepeater;property var rows:[{key:"player",label:qsTr("Joueur (selon la couleur ci-dessous)")},{key:"openingName",label:qsTr("Ouverture : Française, Najdorf… → ECO")},{key:"white",label:qsTr("Blancs")},{key:"black",label:qsTr("Noirs")},{key:"event",label:qsTr("Tournoi / événement")},{key:"eco",label:qsTr("Code ECO ou fragment")},{key:"ecoFrom",label:qsTr("ECO de (ex. B20)")},{key:"ecoTo",label:qsTr("ECO à (ex. B99)")},{key:"collection",label:qsTr("Collection personnelle")},{key:"material",label:qsTr("Matériel exact (ex. KRkrp)")},{key:"placement",label:qsTr("Pièces sur des cases (ex. Ke1 Pd4 pd5 ; majuscule = Blancs ; lent : rejoue toutes les parties)")},{key:"dateFrom",label:qsTr("À partir de (AAAA.MM.JJ)")},{key:"dateTo",label:qsTr("Jusqu’au (AAAA.MM.JJ)")},{key:"comment",label:qsTr("Texte dans les commentaires")},{key:"maneuver",label:qsTr("Manœuvre d’une pièce (ex. Cf3-d2-f1)")},{key:"cql",label:qsTr("Requête CQL (ex. « Ra8 kg8 mate » ; lent : rejoue chaque partie, variantes comprises)")}];model:rows.length
                delegate:ColumnLayout {required property int index; readonly property var modelData: fieldRepeater.rows[index];Layout.fillWidth:true
                    Label {text:modelData.label;wrapMode:Text.WordWrap;Layout.fillWidth:true;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                    TTextField {Layout.fillWidth:true;text:advancedDialog.draft[modelData.key]||"";onTextEdited:advancedDialog.draft[modelData.key]=text}
                }
            }
            // Les champs sont en nombre impair : une case vide remet chaque libellé suivant en
            // face de sa liste.
            Item {Layout.fillWidth:true;visible:fieldRepeater.count%2===1}
            // Un système se reconnaît à ses propres pièces, quoi que joue l'adversaire.
            Label {text:qsTr("Système joué, quoi que fasse l’adversaire");wrapMode:Text.WordWrap;Layout.fillWidth:true} TComboBox {id:systemFilter;objectName:"systemFilter";Layout.fillWidth:true
                readonly property var setups:["","Pd4 Pe3 Bf4 Nf3","Pd4 Pe3 Pf4 Bd3","Pd4 Pe3 Pc3 Bd3 Nf3","Pd3 Pe4 Pg3 Bg2 Nf3","Pc4 Pd4 Pg3 Bg2 Nf3","Pb3 Bb2 Pe3 Nf3","Pc4 Pe4 Nc3 -Pd4","Pc4 Pg3 Bg2 Nc3","pd6 pg6 bg7 nf6","pg6 bg7 pd6 pe7 -nf6","pd5 pe6 pf5 pc6","pa6 pb6 pd6 pe6","pd6 pe5 pc5 nf6","pc6 pd5 bf5 pe6"]
                model:[qsTr("Aucun"),qsTr("Londres"),qsTr("Stonewall blanc"),qsTr("Colle"),qsTr("Attaque est-indienne"),qsTr("Catalane"),qsTr("Larsen–Nimzowitsch (b3)"),qsTr("Étau de Maróczy"),qsTr("Anglaise en fianchetto"),qsTr("Est-indienne"),qsTr("Moderne"),qsTr("Stonewall noir"),qsTr("Hérisson"),qsTr("Vieille Benoni"),qsTr("Slave, fou sorti")]
                currentIndex:Math.max(0,setups.indexOf(advancedDialog.draft.placement||""))
                onActivated:{var d=Object.assign({},advancedDialog.draft);d.placement=setups[currentIndex];advancedDialog.draft=d}}
            Label {text:qsTr("Couleur du joueur")} TComboBox {id:colourFilter;Layout.fillWidth:true;model:[qsTr("Les deux couleurs"),qsTr("Blancs"),qsTr("Noirs")]}
            // Les six symboles courants, dans l'ordre du plus fort au plus faible ; la valeur
            // est le NAG du PGN ($3 pour !!).
            Label {text:qsTr("Finale atteinte")} TComboBox {id:endgameFilter;objectName:"endgameFilter";Layout.fillWidth:true
                readonly property var keys:["","pawns","knights","bishops","knightBishop","minor","rooks","rookMinor","rookMinorRook","doubleRooks","queens","queenRook"]
                model:[qsTr("Aucune"),qsTr("Pions seuls"),qsTr("Cavalier contre cavalier"),qsTr("Fou contre fou"),qsTr("Cavalier contre fou"),qsTr("Pièces mineures"),
                    qsTr("Tour contre tour"),qsTr("Tour contre pièce mineure"),qsTr("Tour et pièce mineure contre tour"),qsTr("Deux tours contre deux tours"),qsTr("Dame contre dame"),qsTr("Dame contre tour")]}
            Label {text:qsTr("Clé stratégique")} ColumnLayout {Layout.fillWidth:true;spacing:2
                TComboBox {id:themeFilter;objectName:"themeFilter";Layout.fillWidth:true;model:[qsTr("Aucune")].concat(win.themeNames)}
                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;opacity:.7;visible:advancedDialog.themesPending>0
                    font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)
                    text:controller.counted(qsTr("%1 partie(s) importée(s) avant cette version ne sont pas encore classées : Outils → Réindexer.").arg(advancedDialog.themesPending))}}
            Label {text:qsTr("Médaille")} TComboBox {id:medalFilter;objectName:"medalFilter";Layout.fillWidth:true;model:[qsTr("Aucune")].concat(win.medalNames)}
            Label {text:qsTr("Symbole d’annotation")} TComboBox {id:nagFilter;objectName:"nagFilter";Layout.fillWidth:true;model:[qsTr("Aucun"),"!!","!","!?","?!","?","??"]}
            TCheckBox {text:qsTr("Parties commentées seulement");font.pixelSize:Math.round(12*win.textScale);checked:advancedDialog.draft.annotated||false;Layout.columnSpan:2;onToggled:advancedDialog.draft.annotated=checked}
            Label {text:qsTr("Elo minimal des deux joueurs");wrapMode:Text.WordWrap;Layout.fillWidth:true} TSpinBox {id:minElo;from:0;to:3500;stepSize:100;editable:true}
            Label {text:qsTr("Elo maximal (0 = sans limite)");wrapMode:Text.WordWrap;Layout.fillWidth:true} TSpinBox {id:maxElo;from:0;to:3500;stepSize:100;editable:true}
            Label {text:qsTr("Demi-coups maximum (0 = tous)");wrapMode:Text.WordWrap;Layout.fillWidth:true} TSpinBox {id:maxPlies;from:0;to:2000;editable:true}
            TCheckBox {text:qsTr("Correspondance exacte des champs texte");font.pixelSize:Math.round(12*win.textScale);checked:advancedDialog.draft.exactNames||false;Layout.columnSpan:2;onToggled:advancedDialog.draft.exactNames=checked}
            Label {text:qsTr("Trier par")} TComboBox {id:sortBy;model:["Modification","Date","Joueurs","Elo","Longueur"]}
            Label {text:qsTr("Le nom d’ouverture sélectionne les codes ECO du catalogue Lichess, pas une variante exacte. Pour celle-ci, utilisez la position de l’échiquier. Les filtres Elo excluent les classements inconnus. Le matériel est recherché dans toutes les variantes.");wrapMode:Text.WordWrap;Layout.fillWidth:true;Layout.columnSpan:2;font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale);color:win.muted}
            TButton {text:qsTr("Effacer les filtres");onClicked:{win.advanced={};win.applyAdvanced();advancedDialog.close()}}
        }}
        onAccepted:{draft.minElo=minElo.value;draft.maxElo=maxElo.value;draft.maxPlies=maxPlies.value;draft.colour=["","white","black"][colourFilter.currentIndex];draft.nag=[0,3,1,5,6,2,4][nagFilter.currentIndex];draft.medal=medalFilter.currentIndex>0?1<<(medalFilter.currentIndex-1):0;draft.endgame=endgameFilter.keys[endgameFilter.currentIndex];draft.theme=themeFilter.currentIndex>0?win.themeKeys[themeFilter.currentIndex-1]:"";if(sortBy.currentIndex>=0&&["updated","date","players","elo","length"][sortBy.currentIndex]!==(draft.sort||"updated")){draft.sort=["updated","date","players","elo","length"][sortBy.currentIndex];draft.reverse=false}win.advanced=Object.assign({},draft);win.applyAdvanced()}
    }}
    TDialog {id:commands;objectName:"commandsDialog";title:qsTr("Commandes rapides");anchors.centerIn:parent;width:Math.min(680,win.width-32);height:Math.min(620,win.height-32);modal:true;standardButtons:Dialog.Close
        readonly property var entries:[
            {title:qsTr("Nouvelle étude"),run:function(){controller.newGame()}},
            {title:qsTr("Enregistrer"),run:function(){controller.saveGame()}},
            {title:qsTr("Importer un PGN"),run:function(){importDialog.open()}},
            {title:qsTr("Accueil"),run:function(){win.page=9}},{title:qsTr("Bases"),run:function(){win.page=0}},
            {title:qsTr("Bibliothèque"),run:function(){win.page=1}},
            {title:qsTr("Analyse"),run:function(){win.page=2}},
            {title:qsTr("Ouvertures"),run:function(){win.page=3}},
            {title:qsTr("Entraînement"),run:function(){win.page=4}},
            {title:qsTr("Outils"),run:function(){win.page=5}},
            {title:qsTr("Joueurs"),run:function(){win.page=6}},
            {title:qsTr("Échiquier électronique"),run:function(){electronicDialog.open()}},
            {title:qsTr("Parties par correspondance"),run:function(){correspondenceDialog.open()}},
            {title:qsTr("Extensions"),run:function(){extensionsDialog.open()}},
            {title:qsTr("Marque-pages"),run:function(){bookmarksDialog.open()}},
            {title:qsTr("Compacter la bibliothèque"),run:function(){compactDialog.open()}},
            {title:qsTr("Joueurs suivis"),run:function(){followedDialog.open()}},
            {title:qsTr("Mes répertoires"),run:function(){repertoiresDialog.open()}},
            {title:qsTr("Préparation par position"),run:function(){preparationDialog.open()}},
            {title:qsTr("Moteurs et profils"),run:function(){settingsDialog.open()}},
            {title:qsTr("Comparer les moteurs"),run:function(){compareDialog.open()}},
            {title:qsTr("Tournoi de moteurs"),run:function(){tournamentDialog.open()}},
            {title:qsTr("Puzzles tactiques"),run:function(){puzzlesDialog.open()}},
            {title:qsTr("Exercice de coordonnées"),run:function(){coordinatesDialog.open()}},
            {title:qsTr("Leçons de stratégie et de finales"),run:function(){lessonsDialog.open()}},
            {title:qsTr("Finales à jouer"),run:function(){endgamesDialog.open()}},
            {title:qsTr("Deviner les coups des Blancs"),run:function(){controller.startGuessing(true)}},
            {title:qsTr("Deviner les coups des Noirs"),run:function(){controller.startGuessing(false)}},
            {title:qsTr("Répondre aux questions de l’étude"),run:function(){controller.startQuestions()}},
            {title:qsTr("File d’analyse"),run:function(){analysisQueueDialog.open()}},
            {title:qsTr("Imports PGN reprenables"),run:function(){importsDialog.open()}},
            {title:qsTr("Comptes Lichess et Chess.com"),run:function(){accountsDialog.open()}},
            {title:qsTr("Téléchargements"),run:function(){downloadsDialog.open()}},
            {title:qsTr("Tournois en direct"),run:function(){liveDialog.open()}},
            {title:qsTr("Tournois de la bibliothèque"),run:function(){tournamentFinder.open()}},
            {title:qsTr("Jouer sur Lichess"),run:function(){onlinePlay.open()}},
            {title:qsTr("Ligue"),run:function(){leagueDialog.open()}},
            {title:qsTr("Simultanée"),run:function(){simulDialog.open()}},
            {title:qsTr("Structures de pions"),run:function(){formationsDialog.open()}},
            {title:qsTr("Calculateur Elo et normes"),run:function(){eloDialog.open()}},
            {title:qsTr("Nouveautés de la semaine"),run:function(){noveltiesDialog.open()}},
            {title:qsTr("Mon analyse d’abord"),run:function(){ownDialog.open()}},
            {title:qsTr("Feuille de partie en photo"),run:function(){sheetDialog.open()}},
            {title:qsTr("Incrustation pour le direct"),run:function(){overlayDialog.open()}},
            {title:qsTr("Trait64 sur une clé USB"),run:function(){portableDialog.open()}},
            {title:qsTr("Organiser un tournoi"),run:function(){clubTournament.open()}},
            {title:qsTr("Graphiques de la sélection"),run:function(){libraryCharts.open()}},
            {title:qsTr("Lire un livre à côté de l’échiquier"),run:function(){win.showReader()}},
            {title:qsTr("Analyser à plusieurs"),run:function(){togetherDialog.open()}},
            {title:qsTr("Tournois à venir"),run:function(){upcomingDialog.open()}},
            {title:qsTr("Échiquier partagé"),run:function(){nearbyDialog.open()}},
            {title:qsTr("Parties simulées"),run:function(){playoutsDialog.open()}},
            {title:qsTr("Coups pratiques"),run:function(){practicalDialog.open()}},
            {title:qsTr("Comparer deux joueurs"),run:function(){duelDialog.open()}},
            {title:qsTr("Plans de cette structure"),run:function(){plansDialog.open()}},
            {title:qsTr("Positions semblables"),run:function(){similarDialog.open()}},
            {title:qsTr("Apparence et langue"),run:function(){appearanceDialog.open()}},
            {title:qsTr("Raccourcis clavier"),run:function(){shortcutsDialog.open()}},
            {title:qsTr("Recherche avancée"),run:function(){advancedDialog.open()}},
            {title:qsTr("Lire un échiquier à l’écran…"),run:function(){controller.captureScreen(win)}},
            {title:qsTr("Éditer la position"),run:function(){positionEditor.open()}},
            {title:qsTr("Charger une FEN"),run:function(){fenDialog.open()}},
            {title:qsTr("Coller un PGN"),run:function(){pgnDialog.open()}},
            {title:qsTr("Créer une carte d’entraînement"),run:function(){cardDialog.open()}},
            {title:qsTr("Bilan de l’étude"),run:function(){reviewDialog.open()}},
            {title:qsTr("Jouer une partie"),run:function(){playDialog.open()}},
            {title:qsTr("Ouvrir une base"),run:function(){openDatabaseDialog.open()}},
            {title:qsTr("Sauvegarde complète"),run:function(){backupDialog.open()}},
            {title:qsTr("Restaurer une sauvegarde"),run:function(){backupsDialog.open()}},
            {title:qsTr("Guide de l’utilisateur"),run:function(){guideDialog.load().openAt(0)}},
            {title:qsTr("Exporter cette étude"),run:function(){win.openExport(false)}},
            {title:qsTr("Exporter le diagramme en PNG"),run:function(){diagramDialog.open()}},
            {title:qsTr("Animer la partie en GIF"),run:function(){gifDialog.open()}},
            {title:qsTr("Partie en vidéo verticale"),run:function(){videoDialog.open()}},
            {title:qsTr("Exporter l’étude en PDF"),run:function(){pdfOptions.open()}},
            {title:qsTr("Envoyer vers une étude Lichess"),run:function(){lichessStudyDialog.open()}},
            {title:qsTr("Mises à jour"),run:function(){updatesDialog.open()}},
            {title:qsTr("Aide & raccourcis"),run:function(){helpDialog.open()}},
            {title:qsTr("Visite guidée"),run:function(){tourDialog.open()}},
            {title:qsTr("Pendule d’échecs"),run:function(){clockDialog.open()}},
            {title:qsTr("Mats types"),run:function(){matesDialog.open()}},
            {title:qsTr("Quelle ouverture ?"),run:function(){openingQuizDialog.open()}},
            {title:qsTr("Devinez l’Elo"),run:function(){guessEloDialog.open()}},
            {title:qsTr("Défis de l’échiquier"),run:function(){challengesDialog.open()}},
            {title:qsTr("Mon activité"),run:function(){activityDialog.open()}}
        ]
        function choose(index){if(index>=0&&index<commandResults.count){var action=commandResults.model[index].run;close();action()}}
        onOpened:{commandSearch.clear();commandSearch.forceActiveFocus()}
        ColumnLayout {anchors.fill:parent;spacing:10
            TTextField {id:commandSearch;objectName:"commandSearch";Layout.fillWidth:true;placeholderText:qsTr("Rechercher une commande…");selectByMouse:true;onAccepted:commands.choose(0);Keys.onDownPressed:{commandResults.currentIndex=0;commandResults.forceActiveFocus()}}
            ListView {id:commandResults;objectName:"commandResults";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:4;ScrollBar.vertical:ScrollBar {}
                model:commands.entries.filter(function(entry){return entry.title.toLocaleLowerCase().indexOf(commandSearch.text.toLocaleLowerCase())>=0})
                delegate:ItemDelegate { Accessible.name:text;required property var modelData;required property int index;width:commandResults.width;text:modelData.title;highlighted:ListView.isCurrentItem;onClicked:commands.choose(index)}
                Keys.onReturnPressed:commands.choose(currentIndex)
                Keys.onEnterPressed:commands.choose(currentIndex)
                Label {anchors.centerIn:parent;text:qsTr("Aucune commande trouvée.");visible:commandResults.count===0}
            }
        }
    }

    Shortcut {sequence:win.keyFor("newGame");onActivated:controller.newGame()}
    Shortcut {sequence:win.keyFor("open");onActivated:importDialog.open()}
    Shortcut {sequence:win.keyFor("save");onActivated:controller.saveGame()}
    Shortcut {sequence:win.keyFor("commands");onActivated:commands.open()}
    Shortcut {sequence:"Ctrl+F1";enabled:win.showRibbon;onActivated:ribbon.minimized=!ribbon.minimized}
    Shortcut {sequence:"Ctrl+D";enabled:win.page===2&&!controller.state.training;onActivated:controller.addBookmark()}
    Shortcut {sequence:"Ctrl+Backspace";enabled:controller.state.playing;onActivated:controller.takeBack()}
    // Ce qu'un camp a pris, puis son avance en points s'il en a une.
    // Les chances de gain de celui qui joue, sur 100 (même formule que la précision).
    function moverChances(line,white){
        var chances=line.scoreType==="mate"?(line.winner>0?100:0):50+50*(2/(1+Math.exp(-0.00368208*line.cp))-1)
        return white?chances:100-chances}
    // Les coups qui valent le meilleur ; 0 s'il n'y a pas de quoi comparer.
    function goodMoves(lines,white){
        if(!lines||lines.length<2||lines[0].depth<10)return 0
        var best=moverChances(lines[0],white)
        return lines.filter(l=>moverChances(l,white)>=best-Math.max(5,best*.1)).length}
    // Une fenêtre par son nom, pour les essais.
    function openDialog(name){
        var all={electronicDialog:electronicDialog,opponentPrep:opponentPrep,correspondenceDialog:correspondenceDialog,extensionsDialog:extensionsDialog,bookmarksDialog:bookmarksDialog,
                 followedDialog:followedDialog,eloCalculator:eloDialog,ownAnalysis:ownDialog,simulDialog:simulDialog,leagueDialog:leagueDialog,syncDialog:syncDialog,overlayDialog:overlayDialog,noveltiesDialog:noveltiesDialog,sheetDialog:sheetDialog,portableDialog:portableDialog,formationsDialog:formationsDialog,endgamesDialog:endgamesDialog,mindDialog:mindDialog,folderDialog:folderDialog,passwordDialog:passwordDialog,compactDialog:compactDialog,playDialog:playDialog}
        all[name].open()}
    function takenLine(white){var lead=(controller.state.materialLead||0)*(white?1:-1);return ((white?controller.state.takenByWhite:controller.state.takenByBlack)||"")+(lead>0?" +"+lead:"")}
    // Les raccourcis viennent des réglages ; Raccourcis clavier… permet de les changer.
    function keyFor(action){return (controller.preferences.shortcuts||{})[action]||""}
    function navigationKeys(){return win.page===2&&win.freeKeys()}
    function freeKeys(){var f=win.activeFocusItem;return !(f && (f.cursorPosition!==undefined || f.editable===true))&&!downloadsDialog.shown&&!appearanceDialog.shown&&!shortcutsDialog.shown&&!positionEditor.shown&&!settingsDialog.visible&&!fenDialog.visible&&!tagsDialog.shown&&!cardDialog.shown&&!commands.visible&&!playDialog.shown&&!analysisQueueDialog.shown&&!reviewDialog.shown&&!compareDialog.visible&&!updatesDialog.visible&&!preparationDialog.shown&&!repertoiresDialog.shown&&!importsDialog.shown&&!advancedDialog.shown&&!helpDialog.shown&&!pgnDialog.visible&&!collectionDialog.visible&&!promotionDialog.visible&&!chess960Dialog.visible&&!deleteCardDialog.visible&&!deleteVariationDialog.visible&&!analysisMenu.visible&&!positionMenu.visible}
    // Lecture automatique : un coup toutes les secondes et demie, jusqu'au bout de la
    // variante ; quitter l'analyse ou reprendre la main l'arrête.
    Timer {
        id:autoplay;objectName:"autoplayTimer";interval:1500;repeat:true
        onTriggered:{if(win.page===2&&controller.state.canForward&&!controller.state.training)controller.step(1);else running=false}
    }
    // Espace actionne déjà le bouton ou la liste qui a le focus : on ne le lui prend pas.
    // Passé le 20e coup, les positions ne sont plus indexées une à une : l'arbre se tait,
    // et il vaut mieux le dire que laisser croire que personne n'a joué la suite.
    function pastOpeningIndex(){var f=(controller.state.fen||"").split(" ");return f.length>5&&(parseInt(f[5])-1)*2+(f[1]==="b"?1:0)>=40}
    function spaceIsFree(){var f=win.activeFocusItem;return win.navigationKeys()&&!(f&&f.down!==undefined)}
    Shortcut {sequence:win.keyFor("boardOnly");onActivated:{win.boardOnly=!win.boardOnly;win.page=2}}
    Shortcut {sequence:win.keyFor("fullScreen");onActivated:win.toggleFullScreen()}
    // Présentation : l'échiquier seul, plein écran ; la même touche ou Échap en sort.
    Shortcut {sequence:win.keyFor("presentation");onActivated:win.togglePresentation()}
    Shortcut {sequence:"Escape";enabled:win.presenting;onActivated:win.togglePresentation()}
    Shortcut {sequence:win.keyFor("describe");onActivated:controller.message(controller.describePosition(),false)}
    Shortcut {sequences:[StandardKey.Paste];enabled:win.freeKeys()&&!controller.state.playing;onActivated:{win.page=2;controller.pasteClipboard()}}
    Shortcut {sequence:win.keyFor("typeMove");onActivated:{win.page=2;moveEntry.forceActiveFocus()}}
    Shortcut {sequence:win.keyFor("threat");enabled:win.navigationKeys();onActivated:controller.toggleThreat()}
    Shortcut {sequence:win.keyFor("autoplay");enabled:win.spaceIsFree();onActivated:autoplay.running=!autoplay.running}
    // Haut et bas servent d'abord à la liste ou au menu déroulant qui a le focus.
    function verticalKeysFree(){var f=win.activeFocusItem;return win.navigationKeys()&&!(f&&(f.currentIndex!==undefined||f.down!==undefined))}
    Shortcut {sequence:win.keyFor("previousVariation");enabled:win.verticalKeysFree();onActivated:controller.stepVariation(-1)}
    Shortcut {sequence:win.keyFor("nextVariation");enabled:win.verticalKeysFree();onActivated:controller.stepVariation(1)}
    Shortcut {sequence:win.keyFor("back");enabled:win.navigationKeys();onActivated:controller.step(-1)}
    Shortcut {sequence:win.keyFor("forward");enabled:win.navigationKeys();onActivated:controller.step(1)}
    // Les flèches parcourent les coups, Alt + flèche les parties de la liste.
    Shortcut {sequence:win.keyFor("previousGame");enabled:win.navigationKeys();onActivated:controller.studyNav.chapters?controller.stepStudyChapter(-1):controller.stepGame(-1)}
    Shortcut {sequence:win.keyFor("nextGame");enabled:win.navigationKeys();onActivated:controller.studyNav.chapters?controller.stepStudyChapter(1):controller.stepGame(1)}
    Shortcut {sequence:win.keyFor("start");enabled:win.navigationKeys();onActivated:controller.step(-2)}
    Shortcut {sequence:win.keyFor("end");enabled:win.navigationKeys();onActivated:controller.step(2)}
    Shortcut {sequence:win.keyFor("flip");enabled:win.navigationKeys();onActivated:controller.flip()}
    Shortcut {sequence:win.keyFor("undo");enabled:win.navigationKeys()&&controller.state.canUndo;onActivated:controller.undo()}
    Shortcut {sequence:win.keyFor("deleteMove");enabled:win.navigationKeys()&&controller.state.node>0&&!controller.state.training;onActivated:controller.deleteVariation()}
    Shortcut {sequence:win.keyFor("redo");enabled:win.navigationKeys()&&controller.state.canRedo;onActivated:controller.redo()}
    // Pendant le glisser d'un panneau : son fantôme sous le pointeur, et les bords de
    // l'analyse où il peut ouvrir une nouvelle colonne.
    Item {
        id:dockOverlay;anchors.fill:parent;z:1000;visible:win.dockDragging
        Repeater {
            model:[{zone:"left",where:"start",label:qsTr("Colonne de gauche")},{zone:"right",where:"end",label:qsTr("Colonne de droite")},{zone:"bottom",where:"end",label:qsTr("Sous l’échiquier")}]
            DropArea {
                required property var modelData
                readonly property real edge:Math.round(44*win.uiScale)
                x:modelData.zone==="right"?win.dockArea.x+win.dockArea.width-edge:win.dockArea.x
                y:modelData.zone==="bottom"?win.dockArea.y+win.dockArea.height-edge:win.dockArea.y
                width:modelData.zone==="bottom"?win.dockArea.width:edge
                height:modelData.zone==="bottom"?edge:win.dockArea.height-(modelData.zone==="bottom"?0:edge)
                keys:["t64panel"]
                onDropped:win.dropPanel(modelData.zone,-1,modelData.where)
                Rectangle {anchors.fill:parent;radius:4;color:Qt.rgba(win.accent.r,win.accent.g,win.accent.b,parent.containsDrag?.28:.08)
                           border.color:win.accent;border.width:parent.containsDrag?2:1}
                Label {anchors.centerIn:parent;text:parent.modelData.label;visible:parent.containsDrag;color:win.fg;font.weight:Font.DemiBold
                       rotation:parent.modelData.zone==="bottom"?0:-90}
            }
        }
        Rectangle {
            id:dockGhost
            readonly property point at:win.dockHandler?dockOverlay.mapFromItem(null,win.dockHandler.centroid.scenePosition.x,win.dockHandler.centroid.scenePosition.y):Qt.point(0,0)
            x:at.x-width/2;y:at.y-height/2
            width:ghostLabel.implicitWidth+28;height:Math.round(30*win.uiScale);radius:8
            color:win.raised;border.color:win.accent;border.width:2;opacity:.94
            Drag.active:win.dockDragging;Drag.keys:["t64panel"];Drag.hotSpot.x:width/2;Drag.hotSpot.y:height/2
            Label {id:ghostLabel;anchors.centerIn:parent;text:win.panelTitle(win.dockDragged);font.weight:Font.DemiBold;color:win.fg}
        }
    }
}

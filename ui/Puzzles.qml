// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    readonly property var state: backend.puzzles
    // Lichess theme tags, with French labels.
    readonly property var themes: [
        {tag: "", label: qsTr("Tous les thèmes")},
        {tag: "mateIn1", label: qsTr("Mat en 1")}, {tag: "mateIn2", label: qsTr("Mat en 2")},
        {tag: "mateIn3", label: qsTr("Mat en 3")}, {tag: "mateIn4", label: qsTr("Mat en 4")},
        {tag: "mateIn5", label: qsTr("Mat en 5 ou plus")}, {tag: "mate", label: qsTr("Mat")},
        {tag: "backRankMate", label: qsTr("Mat du couloir")}, {tag: "smotheredMate", label: qsTr("Mat étouffé")},
        {tag: "anastasiaMate", label: qsTr("Mat d’Anastasia")}, {tag: "arabianMate", label: qsTr("Mat arabe")},
        {tag: "bodenMate", label: qsTr("Mat de Boden")}, {tag: "doubleBishopMate", label: qsTr("Mat des deux fous")},
        {tag: "dovetailMate", label: qsTr("Mat en queue d’aronde")}, {tag: "hookMate", label: qsTr("Mat de l’hameçon")},
        {tag: "fork", label: qsTr("Fourchette")}, {tag: "pin", label: qsTr("Clouage")},
        {tag: "skewer", label: qsTr("Enfilade")}, {tag: "discoveredAttack", label: qsTr("Attaque à la découverte")},
        {tag: "doubleCheck", label: qsTr("Échec double")}, {tag: "sacrifice", label: qsTr("Sacrifice")},
        {tag: "deflection", label: qsTr("Déviation")}, {tag: "attraction", label: qsTr("Attraction")},
        {tag: "clearance", label: qsTr("Dégagement")}, {tag: "interference", label: qsTr("Interception")},
        {tag: "intermezzo", label: qsTr("Coup intermédiaire")}, {tag: "xRayAttack", label: qsTr("Rayons X")},
        {tag: "capturingDefender", label: qsTr("Élimination du défenseur")}, {tag: "hangingPiece", label: qsTr("Pièce en prise")},
        {tag: "trappedPiece", label: qsTr("Pièce piégée")}, {tag: "exposedKing", label: qsTr("Roi exposé")},
        {tag: "kingsideAttack", label: qsTr("Attaque à l’aile roi")}, {tag: "queensideAttack", label: qsTr("Attaque à l’aile dame")},
        {tag: "attackingF2F7", label: qsTr("Attaque sur f2/f7")}, {tag: "quietMove", label: qsTr("Coup tranquille")},
        {tag: "defensiveMove", label: qsTr("Coup défensif")}, {tag: "zugzwang", label: qsTr("Zugzwang")},
        {tag: "advancedPawn", label: qsTr("Pion avancé")}, {tag: "promotion", label: qsTr("Promotion")},
        {tag: "underPromotion", label: qsTr("Sous-promotion")}, {tag: "enPassant", label: qsTr("Prise en passant")},
        {tag: "castling", label: qsTr("Roque")}, {tag: "opening", label: qsTr("Ouverture")},
        {tag: "middlegame", label: qsTr("Milieu de partie")}, {tag: "endgame", label: qsTr("Finale")},
        {tag: "pawnEndgame", label: qsTr("Finale de pions")}, {tag: "rookEndgame", label: qsTr("Finale de tours")},
        {tag: "bishopEndgame", label: qsTr("Finale de fous")}, {tag: "knightEndgame", label: qsTr("Finale de cavaliers")},
        {tag: "queenEndgame", label: qsTr("Finale de dames")}, {tag: "queenRookEndgame", label: qsTr("Finale dame et tour")},
        {tag: "crushing", label: qsTr("Écrasant")}, {tag: "advantage", label: qsTr("Avantage")},
        {tag: "equality", label: qsTr("Égalité")}, {tag: "oneMove", label: qsTr("En un coup")},
        {tag: "short", label: qsTr("Court")}, {tag: "long", label: qsTr("Long")}, {tag: "veryLong", label: qsTr("Très long")},
        {tag: "master", label: qsTr("Partie de maître")}, {tag: "masterVsMaster", label: qsTr("Maître contre maître")},
        {tag: "superGM", label: qsTr("Super-GM")}]
    // Les familles d'ouvertures de la base Lichess, lues à l'ouverture du dialogue.
    property var openings: []
    onAboutToShow: openings = backend.puzzleOpenings()
    // Les noms Lichess sont anglais ; les plus courants ont leur nom français.
    readonly property var frenchOpenings: ({
        Sicilian_Defense: "Défense sicilienne", French_Defense: "Défense française", "Caro-Kann_Defense": "Défense Caro-Kann",
        Italian_Game: "Partie italienne", Ruy_Lopez: "Partie espagnole", Queens_Pawn_Game: "Partie du pion dame",
        Queens_Gambit_Declined: "Gambit dame refusé", Queens_Gambit_Accepted: "Gambit dame accepté",
        English_Opening: "Partie anglaise", Scandinavian_Defense: "Défense scandinave", Kings_Indian_Defense: "Défense est-indienne",
        "Nimzo-Indian_Defense": "Défense nimzo-indienne", Slav_Defense: "Défense slave", "Semi-Slav_Defense": "Défense semi-slave",
        Scotch_Game: "Partie écossaise", Kings_Gambit_Accepted: "Gambit du roi accepté", Kings_Gambit_Declined: "Gambit du roi refusé",
        Pirc_Defense: "Défense Pirc", Alekhine_Defense: "Défense Alekhine", Philidor_Defense: "Défense Philidor",
        Petrovs_Defense: "Défense russe", Russian_Game: "Défense russe", Four_Knights_Game: "Partie des quatre cavaliers",
        Three_Knights_Opening: "Partie des trois cavaliers", Vienna_Game: "Partie viennoise", Bishops_Opening: "Ouverture du fou",
        Dutch_Defense: "Défense hollandaise", Grunfeld_Defense: "Défense Grünfeld", Benoni_Defense: "Défense Benoni",
        Modern_Defense: "Défense moderne", Kings_Pawn_Game: "Partie du pion roi", Zukertort_Opening: "Ouverture Zukertort",
        Indian_Defense: "Défense indienne", Queens_Indian_Defense: "Défense ouest-indienne", Catalan_Opening: "Ouverture catalane",
        Center_Game: "Partie du centre", Owen_Defense: "Défense Owen", Englund_Gambit: "Gambit Englund",
        Elephant_Gambit: "Gambit de l’éléphant", Bird_Opening: "Ouverture Bird", Polish_Opening: "Ouverture polonaise",
        Hungarian_Opening: "Ouverture hongroise", Nimzowitsch_Defense: "Défense Nimzowitsch", Horwitz_Defense: "Défense Horwitz",
        Danish_Gambit: "Gambit danois", Ponziani_Opening: "Partie Ponziani", "Blackmar-Diemer_Gambit": "Gambit Blackmar-Diemer",
        Trompowsky_Attack: "Attaque Trompowsky", London_System: "Système de Londres", Kings_Indian_Attack: "Attaque est-indienne",
        Tarrasch_Defense: "Défense Tarrasch", Benko_Gambit: "Gambit Benko", Budapest_Defense: "Gambit de Budapest",
        Latvian_Gambit: "Gambit letton", "Bogo-Indian_Defense": "Défense bogo-indienne", Old_Indian_Defense: "Ancienne défense indienne",
        Rat_Defense: "Défense du rat", Mieses_Opening: "Ouverture Mieses", Van_t_Kruijs_Opening: "Ouverture Van ’t Kruijs",
        Saint_George_Defense: "Défense Saint-Georges", Portuguese_Opening: "Ouverture portugaise", Amar_Opening: "Ouverture Amar",
        Grob_Opening: "Ouverture Grob", Nimzo_Larsen_Attack: "Attaque Nimzo-Larsen"})
    function openingLabel(tag) {
        return uiLanguage === "fr" && frenchOpenings[tag] ? frenchOpenings[tag] : tag.replace(/_/g, " ")
    }
    // Une ouverture choisie l'emporte sur le thème : c'est elle qui tire les puzzles.
    function chosenTheme() {
        return opening.currentIndex > 0 ? "opening:" + openings[opening.currentIndex - 1].tag : themes[theme.currentIndex].tag
    }
    readonly property var workedOpenings: openings.filter(o => o.attempts >= 5).sort((a, b) => a.success - b.success || b.attempts - a.attempts)
    readonly property var daily: state.daily || {}
    // Les thèmes travaillés au moins cinq fois, du moins réussi au mieux réussi : c'est
    // l'ordre dans lequel il vaut la peine de les reprendre.
    readonly property var worked: (state.themes || []).filter(t => t.attempts >= 5 && root.themes.some(k => k.tag === t.tag))
        .sort((a, b) => a.success - b.success || b.attempts - a.attempts)
    function themeLabel(tag) { for (const t of themes) if (t.tag === tag) return t.label; return tag }
    title: qsTr("Puzzles tactiques")
    width: Math.min(820, parent.width - 32)
    height: Math.min(680, parent.height - 32)
    anchors.centerIn: parent
    modal: true
    standardButtons: Dialog.Close
    ScrollView {
        id: viewport; anchors.fill: parent; contentWidth: availableWidth; clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: viewport.availableWidth; spacing: 14
            Flow {
                Layout.fillWidth: true; spacing: 24
                Repeater {
                    model: [{label: qsTr("Classement"), value: root.state.rating},
                            {label: qsTr("Puzzles disponibles"), value: root.state.total || 0},
                            {label: qsTr("Résolus"), value: root.state.solved || 0},
                            {label: qsTr("Aujourd’hui"), value: root.state.today || 0},
                            {label: qsTr("À revoir"), value: root.state.due || 0},
                            {label: qsTr("Réussite récente"), value: (root.state.recentSuccess || 0) + " %"}]
                    ColumnLayout {
                        required property var modelData
                        spacing: 2
                        Label { text: modelData.label; color: palette.placeholderText }
                        Label { text: String(modelData.value); font.pixelSize: Math.round(22 * controller.preferences.textScale); font.bold: true }
                    }
                }
            }
            Rectangle {
                Layout.fillWidth: true; implicitHeight: own.implicitHeight + 24
                color: palette.alternateBase; radius: 4; border.color: palette.mid
                ColumnLayout {
                    id: own; anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
                    spacing: 8
                    readonly property var causes: [
                        {tag: "causeTime", label: qsTr("Le temps"), help: qsTr("Il vous restait moins d’un dixième de votre pendule.")},
                        {tag: "causeCalculation", label: qsTr("Le calcul"), help: qsTr("En milieu de partie, avec du temps pour chercher.")},
                        {tag: "causeOpening", label: qsTr("L’ouverture"), help: qsTr("Dans les premiers coups : à revoir dans votre répertoire.")},
                        {tag: "causeEndgame", label: qsTr("La finale"), help: qsTr("Peu de pièces, et une technique à connaître.")}]
                        .map(c => Object.assign({count: 0, left: 0}, c, (root.state.mistakes || []).find(m => m.tag === c.tag)))
                    Label { text: qsTr("Vos propres fautes"); font.bold: true }
                    Label {
                        Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                        text: (root.state.mine || 0) > 0
                            ? controller.counted(qsTr("%1 position(s) de vos parties où vous aviez mieux. Une faute refaite repasse en tête.").arg(root.state.mine))
                            : qsTr("Trait64 relit les parties de vos profils Lichess et Chess.com, et vous redonne à jouer les positions où vous vous êtes trompé.")
                    }
                    // Pourquoi elles arrivent, avec ce qu'il reste à réussir ; un clic lance l'exercice.
                    RowLayout {
                        objectName: "mistakeCauses"; Layout.fillWidth: true; spacing: 6; visible: own.causes.some(c => c.count > 0)
                        Repeater {
                            model: 4 // fixe : les cartes restent, seul leur texte change
                            Rectangle {
                                id: causeCard
                                required property int index
                                readonly property var cause: own.causes[index]
                                visible: cause.count > 0
                                Layout.fillWidth: true; Layout.preferredWidth: 1; implicitHeight: causeText.implicitHeight + 16
                                radius: 6; color: causeArea.containsMouse || activeFocus ? palette.button : "transparent"; border.color: palette.mid
                                activeFocusOnTab: true
                                Accessible.role: Accessible.Button; Accessible.name: cause.label + " " + cause.count
                                Accessible.onPressAction: practise()
                                Keys.onReturnPressed: practise()
                                Keys.onSpacePressed: practise()
                                function practise() { root.backend.startPuzzle(cause.tag, "mine"); if (root.backend.puzzles.active) root.close() }
                                ColumnLayout {
                                    id: causeText; anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
                                    spacing: 2
                                    Label { text: causeCard.cause.label; elide: Text.ElideRight; Layout.fillWidth: true; color: palette.placeholderText }
                                    Label { text: causeCard.cause.count; font.bold: true }
                                    Label { text: qsTr("%1 à revoir").arg(causeCard.cause.left); elide: Text.ElideRight; Layout.fillWidth: true; color: palette.placeholderText }
                                }
                                MouseArea { id: causeArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: causeCard.practise() }
                                ToolTip.visible: causeArea.containsMouse; ToolTip.text: causeCard.cause.help
                            }
                        }
                    }
                    // Celles que la plupart des joueurs de son niveau évitent : le plus à gagner.
                    TButton {
                        readonly property var easy: (root.state.mistakes || []).find(m => m.tag === "peersFind") || ({count: 0})
                        objectName: "peerMistakes"; visible: easy.count > 0; accent: true
                        text: qsTr("D’abord celles que votre niveau évite · %1").arg(easy.count)
                        ToolTip.visible: hovered || visualFocus; ToolTip.text: qsTr("Plus d’un joueur sur deux de votre niveau trouve le bon coup, d’après Maia-3.")
                        onClicked: { root.backend.startPuzzle("peersFind", "mine"); if (root.backend.puzzles.active) root.close() }
                    }
                    // Où elles se commettent : un clic ne donne que celles-là.
                    Flow {
                        Layout.fillWidth: true; spacing: 6
                        Repeater {
                            model: (root.state.mistakes || []).filter(m => root.themes.some(t => t.tag === m.tag)).slice(0, 8)
                            TChip {
                                required property var modelData
                                checkable: false; text: root.themeLabel(modelData.tag) + " · " + modelData.count
                                onClicked: { root.backend.startPuzzle(modelData.tag, "mine"); if (root.backend.puzzles.active) root.close() }
                            }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true; spacing: 8
                        TButton {
                            objectName: "trainMistakes"; text: qsTr("S’exercer sur mes fautes"); accent: true
                            visible: (root.state.mine || 0) > 0; enabled: !root.backend.busy
                            onClicked: { root.backend.startPuzzle("", "mine"); if (root.backend.puzzles.active) root.close() }
                        }
                        TButton {
                            objectName: "reviewMistakes"; text: qsTr("Relire mes dernières parties"); enabled: !root.state.harvesting
                            onClicked: root.backend.practiseMistakes(true)
                        }
                        TButton {
                            text: qsTr("Exporter en PGN…"); visible: (root.state.mine || 0) > 0; onClicked: mistakesFile.open()
                        }
                        TCheckBox {
                            objectName: "reviewNewGames"; text: qsTr("Relire les nouvelles après chaque synchronisation")
                            checked: !!root.backend.preferences.reviewNewGames
                            onToggled: root.backend.setPreference("reviewNewGames", checked)
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 2
                    Label { text: qsTr("Puzzle du jour"); font.bold: true }
                    Label {
                        Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                        text: (root.daily.done ? (root.daily.success ? qsTr("Résolu aujourd’hui.") : qsTr("Manqué aujourd’hui : revenez demain."))
                                               : qsTr("Le même pour tout le monde, un nouveau chaque jour."))
                              + " " + controller.counted(qsTr("Série : %1 jour(s) · record %2").arg(root.daily.streak || 0).arg(root.daily.best || 0))
                    }
                }
                TButton {
                    objectName: "dailyPuzzle"; text: root.daily.done ? qsTr("Revoir") : qsTr("Jouer"); accent: !root.daily.done
                    enabled: !root.backend.busy
                    onClicked: { root.backend.startDailyPuzzle(); if (root.backend.puzzles.active) root.close() }
                }
            }
            GridLayout {
                columns: 2; columnSpacing: 12; rowSpacing: 8; Layout.fillWidth: true
                Label { text: qsTr("Thème") }
                TComboBox { id: theme; objectName: "puzzleTheme"; Layout.fillWidth: true; model: root.themes.map(t => t.label) }
                Label { text: qsTr("Ouverture") }
                TComboBox {
                    id: opening; objectName: "puzzleOpening"; Layout.fillWidth: true; translateOptions: false
                    model: [qsTr("Toutes les ouvertures")].concat(root.openings.map(o => root.openingLabel(o.tag) + " (" + o.count + ")"))
                    ToolTip.visible: hovered && root.openings.length === 0
                    ToolTip.text: qsTr("Importez (ou réimportez) la base Lichess pour classer ses puzzles par ouverture.")
                }
                Label { text: qsTr("Origine") }
                TComboBox {
                    id: source; objectName: "puzzleSource"; Layout.fillWidth: true
                    model: [qsTr("Toutes"), qsTr("Base Lichess"), qsTr("Mes erreurs (%1)").arg(root.state.mine || 0),
                            qsTr("Mats de la bibliothèque (%1)").arg(root.state.library || 0), qsTr("Parties récentes (%1)").arg(root.state.recent || 0)]
                }
            }
            TCheckBox {
                objectName: "puzzleFade"; text: qsTr("Les pièces s’effacent peu à peu : gardez la position en tête")
                checked: !!root.backend.preferences.puzzleFade; onToggled: root.backend.setPreference("puzzleFade", checked)
            }
            TButton {
                objectName: "startPuzzle"; text: qsTr("Commencer"); accent: true; enabled: !root.backend.busy
                onClicked: {
                    root.backend.startPuzzle(root.chosenTheme(), ["", "lichess", "mine", "library", "recent"][source.currentIndex])
                    if (root.backend.puzzles.active) root.close()
                }
            }
            // La méthode Woodpecker : la même série refaite en cycles, chacun plus vite que le
            // précédent, jusqu'à ce que les motifs viennent d'eux-mêmes.
            // La course : des puzzles de plus en plus durs, contre la montre, trois erreurs au plus.
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid }
            Label { text: qsTr("Course aux puzzles"); font.bold: true }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                readonly property var best: (root.state.rush || {}).best || {}
                text: qsTr("Des puzzles de plus en plus difficiles ; une erreur passe au suivant, la troisième arrête la course. Le classement n’en tient pas compte.")
                      + "\n" + qsTr("Records : 3 min %1 · 5 min %2 · survie %3").arg(best["180"] || 0).arg(best["300"] || 0).arg(best.survival || 0)
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                Repeater {
                    model: [{seconds: 180, label: qsTr("3 minutes")}, {seconds: 300, label: qsTr("5 minutes")}, {seconds: 0, label: qsTr("Survie")}]
                    TButton {
                        required property var modelData
                        objectName: "rush" + modelData.seconds
                        text: modelData.label; accent: modelData.seconds === 180; enabled: !root.backend.busy
                        onClicked: {
                            root.backend.startRush(modelData.seconds)
                            if ((root.backend.puzzles.rush || {}).active) root.close()
                        }
                    }
                }
            }
            Label {
                visible: ((root.state.rush || {}).history || []).length > 0
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Dernières courses : ") + ((root.state.rush || {}).history || []).slice(0, 8)
                      .map(h => (h.mode === "survival" ? qsTr("survie") : (h.mode / 60) + " min") + " " + h.score).join(" · ")
            }
            Label { text: qsTr("Duel à deux"); font.bold: true }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Chacun son tour sur le même écran, les mêmes puzzles dans le même temps : le meilleur score gagne.")
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                TTextField { id: duelFirst; objectName: "duelFirst"; placeholderText: qsTr("Joueur 1"); implicitWidth: 200 }
                TTextField { id: duelSecond; objectName: "duelSecond"; placeholderText: qsTr("Joueur 2"); implicitWidth: 200 }
                Repeater {
                    model: [{seconds: 180, label: qsTr("3 minutes")}, {seconds: 300, label: qsTr("5 minutes")}]
                    TButton {
                        required property var modelData
                        objectName: "duel" + modelData.seconds; text: modelData.label; enabled: !root.backend.busy
                        onClicked: {
                            root.backend.startDuel(modelData.seconds, duelFirst.text, duelSecond.text)
                            if ((root.backend.puzzles.rush || {}).active) root.close()
                        }
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid }
            Label { text: qsTr("Méthode Woodpecker"); font.bold: true }
            readonly property var series: root.state.woodpecker || null
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: parent.series
                      ? qsTr("Cycle %1 · %2/%3 puzzles").arg(parent.series.cycle).arg(parent.series.index).arg(parent.series.count)
                        + (parent.series.cycles || []).map((c, i) => "\n" + qsTr("Cycle %1 : %2/%3 en %4 min").arg(i + 1).arg(c.solved).arg(parent.series.count).arg(Math.round(c.seconds / 60))).join("")
                      : qsTr("Une série fixe, tirée du thème et de l’origine choisis, à refaire en cycles de plus en plus rapides. Le classement n’en tient pas compte.")
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                readonly property var series: parent.series
                TSpinBox { id: seriesSize; objectName: "woodpeckerSize"; from: 10; to: 1000; stepSize: 10; value: 100; editable: true }
                TButton {
                    objectName: "startWoodpecker"; text: parent.series ? qsTr("Nouvelle série") : qsTr("Créer la série"); enabled: !root.backend.busy
                    onClicked: {
                        root.backend.startWoodpecker(seriesSize.value, root.chosenTheme(), ["", "lichess", "mine", "library", "recent"][source.currentIndex])
                        if (root.backend.puzzles.active) root.close()
                    }
                }
                TButton {
                    objectName: "continueWoodpecker"; text: qsTr("Continuer la série"); accent: true; visible: !!parent.series; enabled: !root.backend.busy
                    onClicked: { root.backend.continueWoodpecker(); if (root.backend.puzzles.active) root.close() }
                }
                TButton { text: qsTr("Abandonner la série"); visible: !!parent.series; onClicked: root.backend.stopWoodpecker() }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid }
            TButton {
                objectName: "harvestMates"; text: qsTr("Tirer des mats de la bibliothèque"); enabled: !root.backend.busy
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Les mats en un, deux ou trois coups qui terminent vos parties, quand chaque coup du vainqueur était le seul à forcer le mat.")
                onClicked: root.backend.harvestLibraryMates()
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                readonly property var scout: root.backend.scout
                TButton {
                    objectName: "harvestRecent"; enabled: !root.backend.busy
                    text: parent.scout.running ? qsTr("Arrêter la recherche") : qsTr("Chercher dans les parties récentes")
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Les tactiques des 300 dernières parties entrées dans vos bases, jouées ou manquées. Le moteur vérifie qu’un seul coup gagne.")
                    onClicked: parent.scout.running ? root.backend.stopScout() : root.backend.harvestRecentTactics(300)
                }
                Label {
                    visible: !!parent.scout.running; height: 28 * root.backend.preferences.uiScale; verticalAlignment: Text.AlignVCenter; color: palette.placeholderText
                    text: parent.scout.total ? root.backend.counted(qsTr("%1 position(s) sur %2 · %3 puzzle(s)").arg(parent.scout.seen).arg(parent.scout.total).arg(parent.scout.found)) : qsTr("Lecture des parties…")
                }
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Chaque puzzle est choisi près de votre classement, qui évolue comme un Elo. Au dernier coup, tout mat est accepté. Un indice ou la solution comptent comme un échec. Un puzzle manqué revient le lendemain, puis trois et sept jours après chaque réussite.")
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid; visible: root.worked.length > 0 }
            Label { text: qsTr("Vos résultats par thème"); font.bold: true; visible: root.worked.length > 0 }
            Rows {
                model: root.worked
                RowLayout {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true; spacing: 10
                    Label { text: root.themeLabel(modelData.tag); Layout.preferredWidth: 190; elide: Text.ElideRight }
                    ProgressBar { from: 0; to: 100; value: modelData.success; Layout.fillWidth: true }
                    Label { text: qsTr("%1 % sur %2").arg(modelData.success).arg(modelData.attempts); Layout.preferredWidth: 110; color: palette.placeholderText }
                    TButton {
                        objectName: "trainTheme" + index; text: qsTr("Travailler"); accent: index === 0; enabled: !root.backend.busy
                        onClicked: { root.backend.startPuzzle(modelData.tag, ""); if (root.backend.puzzles.active) root.close() }
                    }
                }
            }
            Label { text: qsTr("Vos résultats par ouverture"); font.bold: true; visible: root.workedOpenings.length > 0 }
            Rows {
                model: root.workedOpenings.slice(0, 12)
                RowLayout {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true; spacing: 10
                    Label { text: root.openingLabel(modelData.tag); Layout.preferredWidth: 190; elide: Text.ElideRight }
                    ProgressBar { from: 0; to: 100; value: modelData.success; Layout.fillWidth: true }
                    Label { text: qsTr("%1 % sur %2").arg(modelData.success).arg(modelData.attempts); Layout.preferredWidth: 110; color: palette.placeholderText }
                    TButton {
                        objectName: "trainOpening" + index; text: qsTr("Travailler"); enabled: !root.backend.busy
                        onClicked: { root.backend.startPuzzle("opening:" + modelData.tag, ""); if (root.backend.puzzles.active) root.close() }
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid }
            Label { text: qsTr("La base complète de Lichess"); font.bold: true }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Dix mille problèmes sont déjà inclus. La base complète en compte plus de cinq millions, sous licence CC0 : environ 300 Mo à télécharger et plusieurs minutes d’import.")
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                TButton {
                    objectName: "downloadPuzzles"; text: qsTr("Télécharger la base complète"); accent: true
                    enabled: !root.backend.busy && !root.backend.content.busy
                    onClicked: root.backend.content.install("lichess-puzzles")
                }
                TButton { text: qsTr("Annuler le téléchargement"); visible: root.backend.content.busy; onClicked: root.backend.content.cancel() }
                RowLayout {
                    Label { text: qsTr("Nombre max.") }
                    TSpinBox { id: maxPuzzles; from: 1000; to: 6000000; stepSize: 50000; value: 300000; editable: true }
                }
                RowLayout {
                    Label { text: qsTr("Classement") }
                    TSpinBox { id: minRating; from: 400; to: 3000; stepSize: 100; value: 600; editable: true }
                    Label { text: "–" }
                    TSpinBox { id: maxRating; from: 600; to: 3500; stepSize: 100; value: 3000; editable: true }
                }
                TButton { objectName: "importPuzzles"; text: qsTr("Importer le fichier…"); enabled: !root.backend.busy; onClicked: puzzleFile.open() }
                TButton { text: qsTr("Annuler"); visible: root.backend.busy; onClicked: root.backend.cancelTask() }
            }
            ProgressBar {
                Layout.fillWidth: true; visible: root.backend.content.busy
                from: 0; to: Math.max(1, root.backend.content.total); value: root.backend.content.received
            }
            Label { visible: root.backend.content.status !== ""; text: root.backend.content.status; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            Label { visible: root.backend.busy; text: root.backend.taskStatus; Layout.fillWidth: true; wrapMode: Text.WordWrap }
        }
    }
    Native.FileDialog {
        id: mistakesFile; title: qsTr("Exporter en PGN…"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pgn"
        nameFilters: ["PGN (*.pgn)"]; onAccepted: root.backend.exportMistakes(selectedFile.toString())
    }
    Native.FileDialog {
        id: puzzleFile; title: qsTr("Base de puzzles Lichess")
        nameFilters: [qsTr("Puzzles Lichess (*.csv *.csv.zst *.zst)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.importPuzzles(selectedFile, maxPuzzles.value, minRating.value, maxRating.value)
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// L'échiquier du téléphone : une seule page pour analyser, jouer et résoudre. Le bandeau sous
// l'échiquier dit ce qu'on attend de vous et porte les gestes du moment. En largeur, les coups
// passent à droite.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken
Item {
    id: root
    required property var backend
    required property var shell // MobileMain : menus et fenêtres
    readonly property var state: backend.state
    readonly property var prefs: backend.preferences
    readonly property var puzzles: backend.puzzles
    readonly property bool side: width > height * 1.1
    readonly property bool gaming: !!state.playing || !!state.clockRunning
    readonly property bool erred: !!state.training && !!(state.mistake || {}).move
    readonly property real unit: prefs.textScale
    property var hint: ({})
    // Des mesures explicites : des colonnes imbriquées se renvoyaient leur taille, et
    // l'échiquier s'affichait décalé tant que la fenêtre n'avait pas la sienne.
    readonly property bool bar: !!state.analysis && !state.training
    readonly property real room: Math.max(120, side ? Math.min(height - 2 * line, width * .6) : Math.min(width, height * .56))
    readonly property real line: 30 * unit
    TrainingStatus { id: training; backend: root.backend }
    Connections {
        target: root.backend
        function onHintReady(found) { root.hint = found; note.say(qsTr("Indice : regardez la case %1.").arg(found.from)) }
    }

    component PlayerLine: RowLayout {
        property bool white
        spacing: 8
        BoardPortrait { Layout.leftMargin: 10; backend: root.backend; white: parent.white; side: Math.round(root.line - 4) }
        Rectangle { Layout.leftMargin: root.prefs.boardPortraits ? 0 : 10; width: 12; height: 12; radius: 6; color: parent.white ? "#f4f1ea" : "#2a2926"; border.color: root.prefs.muted }
        Label { Layout.maximumWidth: parent.width * .55; elide: Text.ElideRight; font.weight: Font.DemiBold; font.pixelSize: Math.round(14 * root.unit); text: (parent.white ? root.state.whiteName : root.state.blackName) || (parent.white ? qsTr("Blancs") : qsTr("Noirs")) }
        Label { Layout.fillWidth: true; elide: Text.ElideRight; color: root.prefs.muted; font.pixelSize: Math.round(13 * root.unit)
            readonly property int lead: (root.state.materialLead || 0) * (parent.white ? 1 : -1)
            text: ((parent.white ? root.state.takenByWhite : root.state.takenByBlack) || "") + (lead > 0 ? " +" + lead : "") }
        // L'adversaire à règle spéciale : sa force du moment, sur sa ligne en haut.
        Label { visible: root.state.ruleElo > 0 && parent.white === !!root.state.flipped; color: root.prefs.muted; font.pixelSize: Math.round(13 * root.unit); text: qsTr("Adversaire : %1 Elo").arg(root.state.ruleElo || 0) }
        Label { visible: !!root.state.clockRunning; font.weight: Font.DemiBold; font.pixelSize: Math.round(18 * root.unit); text: (parent.white ? root.state.whiteClock : root.state.blackClock) || "" }
    }
    // Chaque onglet a la largeur que demande son nom, serrée ou élargie comme les autres.
    component Tab: TTabButton { width: Math.floor(implicitWidth * tabs.fit) }
    component Tool: TButton { flat: true; Layout.fillWidth: true; Layout.preferredWidth: 1; implicitHeight: 46 }

    Item {
        id: left
        x: root.side ? 0 : (root.width - width) / 2
        width: root.room; height: root.room + 2 * root.line
        PlayerLine { width: parent.width; height: root.line; white: !!root.state.flipped }
        EvalBar { visible: root.bar; y: root.line; width: 14; height: chessboard.height; backend: root.backend; flipped: root.state.flipped }
        Board {
            id: chessboard
            objectName: "mobileBoard"
            backend: root.backend; coordinates: root.prefs.coordinates; hint: root.hint
            pathLine: {
                const line = root.backend.engineLines[0]
                return root.state.analysis && root.prefs.enginePaths && !root.state.threat && !root.state.training && !root.state.playing
                    && line && line.fen === root.backend.engineFen ? line.uci || "" : ""
            }
            x: root.bar ? 14 : 0; y: root.line; width: root.room - x; height: width
        }
        PlayerLine { y: chessboard.y + chessboard.height; width: parent.width; height: root.line; white: !root.state.flipped }
    }

    ColumnLayout {
        x: root.side ? left.width + 10 : 0; y: root.side ? 0 : chessboard.y + chessboard.height + root.line
        width: root.width - x; height: root.height - y; spacing: 0
        // Le bandeau du moment : exercice, partie en cours, ou alerte du coach.
        Rectangle {
            id: note
            objectName: "phoneNote"
            property string said: ""
            property var warning: null
            function say(text) { warning = null; said = text }
            readonly property string fen: root.state.fen || ""
            onFenChanged: { said = ""; if (warning && !root.state.playing) warning = null }
            Connections {
                target: root.backend
                function onCoachWarning(found) { note.warning = found }
            }
            readonly property string line: warning ? qsTr("%1 perd gros : attention à %2.").arg(warning.move).arg(warning.reply)
                : said ? said
                : root.erred ? qsTr("Ce n’est pas le bon coup.")
                : root.state.training && root.state.trainingComplete ? qsTr("Réussi !") + (training.text ? " · " + training.text : "")
                : root.state.training ? ((root.state.coach || {}).text || qsTr("Trouvez le meilleur coup.")) + "\n" + training.text
                : (puzzleDuel ? qsTr("Au tour de %1").arg(puzzleDuel.names[1]) : root.backend.uiText(root.state.clockResult || root.state.status || ""))
            readonly property var puzzleDuel: { const duel = (root.puzzles.rush || {}).duel; return duel && duel.turn === 1 && !root.puzzles.rush.active ? duel : null }
            Layout.fillWidth: true; Layout.margins: 8; implicitHeight: noteColumn.implicitHeight + 16
            visible: !!root.state.training || root.gaming || !!warning || !!said || !!puzzleDuel || !!root.state.clockResult
            radius: 14; color: warning || root.erred ? Qt.rgba(.75, .3, .2, .16) : root.state.training && root.state.trainingComplete ? Qt.rgba(.2, .65, .35, .16) : root.prefs.raised
            ColumnLayout {
                id: noteColumn
                x: 12; y: 8; width: parent.width - 24; spacing: 6
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: note.line; font.pixelSize: Math.round(14 * root.unit) }
                TableNote { backend: root.backend; Layout.fillWidth: true; horizontalAlignment: Text.AlignLeft; font.pixelSize: Math.round(13 * root.unit) }
                Flow {
                    Layout.fillWidth: true; spacing: 6
                    TButton { visible: !!note.warning; accent: true; text: qsTr("Reprendre"); onClicked: { note.warning = null; root.backend.takeBack() } }
                    TButton { visible: !!note.warning; text: qsTr("Continuer"); onClicked: note.warning = null }
                    TButton { objectName: "phoneRetry"; visible: root.erred; accent: true; text: qsTr("Réessayer"); onClicked: root.backend.retryTraining() }
                    TButton { visible: root.erred && !root.state.trainingComplete && !root.state.guessing; text: qsTr("Continuer"); onClicked: root.backend.continueTraining() }
                    TButton { visible: (root.state.coach || {}).points !== undefined; text: qsTr("Indice"); onClicked: root.backend.questionHint() }
                    TButton { objectName: "phonePuzzleHint"; visible: !!root.puzzles.active && !root.state.trainingComplete && !training.rush.active && training.series.kind !== "exam"; text: qsTr("Indice"); onClicked: root.backend.puzzleHint() }
                    TButton { visible: !!root.state.training && !root.state.trainingComplete && !training.rush.active && training.series.kind !== "exam"; text: qsTr("Solution"); onClicked: root.backend.revealCard() }
                    TButton { objectName: "phoneNextPuzzle"; visible: !!root.puzzles.active && root.state.trainingComplete && !training.rush.active; accent: true; text: qsTr("Puzzle suivant"); onClicked: root.backend.nextPuzzle() }
                    TButton { visible: root.state.lessonCount > 0 && root.state.trainingComplete; accent: true; text: root.state.lessonIndex < root.state.lessonCount ? qsTr("Chapitre suivant") : qsTr("Terminer la leçon"); onClicked: root.backend.nextLessonChapter() }
                    TButton { visible: root.state.repertoireTraining > 0 && root.state.trainingComplete && (root.state.repertoireShuffled || root.state.repertoireDue > 0); accent: true; text: qsTr("Position suivante"); onClicked: root.backend.startRepertoireTraining(root.state.repertoireTraining, root.state.repertoireShuffled, root.state.repertoireShuffled) }
                    TButton { visible: !!note.puzzleDuel; accent: true; text: note.puzzleDuel ? qsTr("Au tour de %1").arg(note.puzzleDuel.names[1]) : ""; onClicked: root.backend.continueDuel() }
                    TButton { objectName: "phoneSkip"; visible: training.series.active === true && !root.state.trainingComplete; text: qsTr("Passer"); onClicked: root.backend.skipPuzzle() }
                    TButton { visible: training.series.active === true; text: qsTr("Arrêter la série"); onClicked: root.backend.stopSeries() }
                    TButton { visible: !!root.puzzles.active && !training.rush.active && !(training.series.minutes > 0); text: (root.puzzles.current || {}).own ? qsTr("Votre note") : qsTr("Noter…"); onClicked: root.shell.notePuzzle() }
                    TButton { visible: !!training.rush.active; text: qsTr("Arrêter la course"); onClicked: root.backend.stopRush() }
                    TButton { objectName: "phoneQuit"; visible: !!root.state.training && !training.rush.active; text: qsTr("Quitter"); onClicked: root.backend.finishTraining() }
                    TButton { objectName: "phoneTakeBack"; visible: root.gaming && !note.warning; enabled: root.state.takeBacksLeft !== 0; text: root.state.takeBacksLeft >= 0 ? qsTr("Reprendre") + " (" + root.state.takeBacksLeft + ")" : qsTr("Reprendre"); onClicked: root.backend.takeBack() }
                    TButton { objectName: "phoneHint"; visible: !!root.state.playing && !note.warning; text: qsTr("Indice"); onClicked: root.backend.askHint() }
                    TButton { visible: root.gaming && !note.warning; text: qsTr("Nulle"); onClicked: root.backend.state.engineGame ? root.backend.offerDraw() : root.backend.claimDraw() }
                    TButton { objectName: "phoneResign"; visible: root.gaming && !note.warning; text: qsTr("Abandonner"); onClicked: root.shell.askResign() }
                }
            }
        }
        MaiaBanner { backend: root.backend; Layout.fillWidth: true; Layout.margins: 8 }
        // Le moteur : une ligne quand on regarde les coups, toutes dans son onglet.
        ItemDelegate { Accessible.name:Spoken.inside(contentItem)
            readonly property var best: root.backend.engineLines.length && root.backend.engineLines[0].fen === root.backend.engineFen ? root.backend.engineLines[0] : null
            visible: !!root.state.analysis && !root.state.training && tabs.currentIndex !== 1
            Layout.fillWidth: true; implicitHeight: 36 * root.unit; leftPadding: 14; rightPadding: 14
            font.pixelSize: Math.round(14 * root.unit)
            onClicked: tabs.currentIndex = 1
            contentItem: Label { elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter; color: parent.best ? root.prefs.foreground : root.prefs.muted; textFormat: Text.PlainText
                text: parent.best ? parent.best.eval + "   " + root.backend.moveLabel(parent.best.san) : qsTr("Le moteur réfléchit…") }
        }
        TTabBar {
            id: tabs
            objectName: "phoneBoardTabs"
            visible: !root.state.training && !root.state.playing
            Layout.fillWidth: true; implicitWidth: 0; background: null
            readonly property real fit: {
                let names = 0
                for (let i = 0; i < count; ++i) names += itemAt(i).implicitWidth
                return names ? (width - spacing * (count - 1)) / names : 1
            }
            Tab { text: qsTr("Coups") }
            Tab { text: qsTr("Moteur") }
            Tab { objectName: "phoneHumanTab"; text: qsTr("Humains") }
            Tab { text: qsTr("Livre") }
            Tab { text: qsTr("Notes") }
            Tab { text: qsTr("Courbe") }
        }
        StackLayout {
            Layout.fillWidth: true; Layout.fillHeight: true
            visible: !root.state.training
            currentIndex: tabs.visible ? tabs.currentIndex : 0
            MoveNotebook {
                backend: root.backend; textScale: root.unit * 1.15; foreground: root.prefs.foreground; muted: root.prefs.muted
                accent: root.prefs.accentColor; raised: root.prefs.raised; lineColor: root.prefs.line
            }
            Item {
                ListView {
                    objectName: "phoneEngineLines"
                    anchors.fill: parent; visible: !!root.state.analysis; clip: true; reuseItems: true; model: root.backend.engineLinesModel
                    footer: Label { width: ListView.view.width; padding: 14; wrapMode: Text.WordWrap; color: root.prefs.muted; font.pixelSize: Math.round(12 * root.unit); text: root.backend.uiText(root.backend.engineStatus) }
                    delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                        required property var modelData
                        required property int index
                        width: ListView.view.width; leftPadding: 12; rightPadding: 12; opacity: modelData.fen === root.backend.engineFen ? 1 : .4
                        onClicked: root.backend.addEngineLine(index)
                        contentItem: RowLayout {
                            spacing: 10
                            Rectangle {
                                readonly property bool black: String(modelData.eval).startsWith("-") || String(modelData.eval).startsWith("#-")
                                Layout.preferredWidth: 60 * root.unit; Layout.preferredHeight: 26 * root.unit; radius: 7; color: black ? "#2a2926" : "#f4f1ea"; border.color: root.prefs.line
                                Label { anchors.centerIn: parent; text: modelData.eval; color: parent.black ? "#f4f1ea" : "#2a2926"; font.weight: Font.DemiBold; font.pixelSize: Math.round(13 * root.unit) }
                            }
                            Label { Layout.fillWidth: true; text: root.backend.moveLabel(modelData.san); elide: Text.ElideRight; font.pixelSize: Math.round(14 * root.unit) }
                        }
                    }
                }
                EmptyState {
                    anchors.centerIn: parent; visible: !root.state.analysis
                    title: qsTr("Le moteur est arrêté"); hint: qsTr("Il donne les meilleurs coups de la position affichée. Touchez une ligne pour l’ajouter à la partie.")
                    TButton { accent: true; text: qsTr("Analyser"); onClicked: root.backend.toggleAnalysis() }
                }
            }
            HumanPanel { backend: root.backend; active: root.visible && tabs.visible && tabs.currentIndex === 2 }
            ListView {
                id: book
                clip: true; model: root.backend.openingsModel; reuseItems: true
                header: Label { width: ListView.view.width; padding: 12; bottomPadding: 6; wrapMode: Text.WordWrap; font.weight: Font.DemiBold; text: root.state.opening || qsTr("Joué dans votre bibliothèque") }
                delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                    required property var modelData
                    width: ListView.view.width; leftPadding: 12; rightPadding: 12
                    onClicked: root.backend.move(modelData.uci)
                    contentItem: RowLayout {
                        spacing: 10
                        Label { Layout.preferredWidth: 58 * root.unit; text: modelData.san; font.weight: Font.DemiBold }
                        Label { Layout.preferredWidth: 58 * root.unit; text: modelData.count; color: root.prefs.muted }
                        ResultBar { Layout.fillWidth: true; Layout.preferredHeight: 22; white: modelData.white; draw: modelData.draw; black: modelData.black; line: root.prefs.line; fontSize: Math.round(12 * root.unit) }
                    }
                }
                footer: Column {
                    width: ListView.view.width; padding: 12; spacing: 8
                    Label { width: parent.width - 24; visible: book.count === 0; wrapMode: Text.WordWrap; color: root.prefs.muted; text: qsTr("Aucune partie ne continue depuis cette position.") }
                    TButton { text: qsTr("Voir en ligne : Lichess, maîtres, finales"); onClicked: root.shell.open("online") }
                }
            }
            ColumnLayout {
                spacing: 6
                Flow {
                    Layout.fillWidth: true; Layout.margins: 10; spacing: 6
                    Repeater {
                        model: [{n: 1, t: "!"}, {n: 2, t: "?"}, {n: 3, t: "!!"}, {n: 4, t: "??"}, {n: 5, t: "!?"}, {n: 6, t: "?!"}]
                        TButton { required property var modelData; text: modelData.t; accent: (root.state.nags || []).indexOf(modelData.n) >= 0; enabled: root.state.node > 0; onClicked: root.backend.setNag(modelData.n) }
                    }
                }
                ScrollView {
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.leftMargin: 10; Layout.rightMargin: 10; Layout.bottomMargin: 6
                    TTextArea { objectName: "phoneComment"; wrapMode: TextEdit.Wrap; placeholderText: qsTr("Votre note sur cette position…"); text: root.state.comment || ""; onTextChanged: if (activeFocus && text !== root.state.comment) root.backend.setComment(text) }
                }
            }
            Item {
                EvalGraph { anchors.fill: parent; anchors.margins: 8; visible: root.backend.review.length > 0; backend: root.backend }
                EmptyState {
                    anchors.centerIn: parent; visible: root.backend.review.length === 0
                    title: qsTr("Pas encore de bilan"); hint: qsTr("Le bilan relit toute la partie et trace la courbe de l’évaluation.")
                    TButton { accent: true; text: root.backend.reviewState.running ? qsTr("Bilan en cours…") : qsTr("Faire le bilan"); enabled: !root.backend.reviewState.running && (!!root.state.canForward || !!root.state.canBack); onClicked: root.backend.analyseGame() }
                }
            }
        }
        Item { visible: !!root.state.training; Layout.fillHeight: true; Layout.fillWidth: true }
        RowLayout {
            Layout.fillWidth: true; Layout.leftMargin: 4; Layout.rightMargin: 4; spacing: 2
            visible: !root.state.training
            Tool { text: qsTr("Début"); glyph: "nav-first"; enabled: !!root.state.canBack; onClicked: root.backend.step(-2) }
            Tool { objectName: "mobileBack"; text: qsTr("Précédent"); glyph: "nav-back"; autoRepeat: true; enabled: !!root.state.canBack; onClicked: root.backend.step(-1) }
            Tool { text: qsTr("Lecture"); glyph: autoplay.running ? "nav-pause" : "nav-play"; visible: !root.gaming; enabled: autoplay.running || !!root.state.canForward; onClicked: autoplay.running ? autoplay.stop() : autoplay.start() }
            Tool { objectName: "mobileForward"; text: qsTr("Suivant"); glyph: "nav-forward"; autoRepeat: true; enabled: !!root.state.canForward; onClicked: root.backend.step(1) }
            Tool { text: qsTr("Retourner"); glyph: "flip"; onClicked: root.backend.flip() }
            Tool { objectName: "mobileEngine"; text: qsTr("Moteur"); glyph: "bulb"; visible: !root.gaming; accent: !!root.state.analysis; onClicked: root.backend.toggleAnalysis() }
            Tool { objectName: "phoneMore"; text: qsTr("Plus"); glyph: "menu"; onClicked: root.shell.openBoardMenu() }
        }
    }
    Timer { id: autoplay; interval: 1300; repeat: true; onTriggered: if (root.state.canForward && root.visible) root.backend.step(1); else stop() }
}

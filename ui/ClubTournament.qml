// SPDX-License-Identifier: AGPL-3.0-or-later
// Organiser un tournoi de club : inscrire les joueurs, apparier chaque ronde (suisse ou
// toutes-rondes), saisir les résultats, lire le classement avec ses départages.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
import QtQuick.Window
TDialog {
    id: root
    property var backend
    property int selected: -1 // -1 : formulaire de création
    property int shownRound: 0
    readonly property var all: backend.clubTournaments
    readonly property var current: selected >= 0 && selected < all.length ? all[selected] : null
    readonly property var standings: current ? backend.clubStandings(selected) : []
    readonly property var teams: current ? backend.clubTeams(selected) : []
    readonly property real ui: backend.preferences.uiScale
    readonly property bool narrow: width < 620 // téléphone : tout sur une colonne
    function scoreText(s) { return String(Math.floor(s)) + (s % 1 ? "½" : "") }
    function playerName(i) { return current && i >= 0 ? current.players[i].name + (current.players[i].rating > 0 ? " (" + current.players[i].rating + ")" : "") : "" }
    function select(i) { selected = i; shownRound = i >= 0 && all[i] ? Math.min(all[i].current, all[i].pairings.length - 1) : 0 }
    onAllChanged: if (selected >= all.length) select(all.length - 1)
    title: qsTr("Organiser un tournoi")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(1000, parent.width - 32); height: Math.min(720, parent.height - 32)
    GridLayout {
        anchors.fill: parent; columns: root.narrow ? 1 : 3; columnSpacing: 12; rowSpacing: 8
        // Les tournois enregistrés, et le bouton d'un nouveau.
        ColumnLayout {
            Layout.preferredWidth: 220 * root.ui; Layout.fillWidth: root.narrow; spacing: 6
            Layout.fillHeight: !root.narrow; Layout.preferredHeight: root.narrow ? Math.min(200, 52 + 48 * root.all.length) * root.ui : -1
            TButton { objectName: "newClubTournament"; text: qsTr("Nouveau tournoi"); accent: root.selected < 0; Layout.fillWidth: true; onClicked: root.select(-1) }
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.all
                delegate: ItemDelegate { Accessible.name:text
                    required property var modelData; required property int index
                    width: ListView.view.width; highlighted: index === root.selected
                    height: 48 * root.ui; text: modelData.name
                    contentItem: Column {
                        Label { width: parent.width; elide: Text.ElideRight; text: modelData.name; color: highlighted ? palette.highlightedText : palette.text }
                        Label { width: parent.width; elide: Text.ElideRight; color: highlighted ? palette.highlightedText : palette.placeholderText
                            text: modelData.finished ? qsTr("terminé") : qsTr("ronde %1 sur %2").arg(Math.min(modelData.current + 1, modelData.rounds)).arg(modelData.rounds) }
                    }
                    onClicked: root.select(index)
                }
            }
        }
        Rectangle { visible: !root.narrow; Layout.fillHeight: true; implicitWidth: 1; color: palette.mid; opacity: .5 }
        // Création.
        ColumnLayout {
            visible: root.selected < 0
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            Label { text: qsTr("Nouveau tournoi"); font.bold: true }
            GridLayout {
                columns: 2; columnSpacing: 10; rowSpacing: 6; Layout.fillWidth: true
                Label { text: qsTr("Nom") }
                TTextField { id: name; objectName: "clubName"; Layout.fillWidth: true; placeholderText: qsTr("Open du club, juin") }
                Label { text: qsTr("Système") }
                TComboBox { id: system; objectName: "clubSystem"; Layout.fillWidth: true; model: [qsTr("Suisse"), qsTr("Toutes-rondes")] }
                Label { text: qsTr("Rondes"); visible: system.currentIndex === 0 }
                TSpinBox { id: roundCount; objectName: "clubRounds"; from: 1; to: 15; value: 5; visible: system.currentIndex === 0 }
            }
            Label { text: qsTr("Joueurs : un par ligne, l’Elo à la fin si connu, l’équipe après un point-virgule (« Dupont Marie 1850 ; Échiquier Nord »)"); color: palette.placeholderText; wrapMode: Text.WordWrap; Layout.fillWidth: true }
            ScrollView {
                Layout.fillWidth: true; Layout.fillHeight: true
                TTextArea {
                    id: players; objectName: "clubPlayers"; wrapMode: TextEdit.NoWrap
                    placeholderText: "Dupont Marie 1850\nMartin Paul 1720\nLeroy Anne"
                }
            }
            RowLayout {
                Label { id: error; color: controller.preferences.bad; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                TButton {
                    objectName: "createClubTournament"; text: qsTr("Créer et apparier la ronde 1"); accent: true
                    onClicked: {
                        error.text = root.backend.createClubTournament(name.text, system.currentIndex ? "robin" : "swiss", roundCount.value, players.text)
                        if (!error.text) { name.text = ""; players.text = ""; root.select(0) }
                    }
                }
            }
        }
        // Un tournoi : ses rondes et son classement.
        ColumnLayout {
            visible: !!root.current
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            Label { text: root.current ? root.current.name : ""; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
            Flow {
                Layout.fillWidth: true; spacing: 6
                TButton {
                    objectName: "pairClubRound"
                    visible: !!root.current && root.current.system === "swiss" && root.current.pairings.length < root.current.rounds
                    enabled: !!root.current && root.current.current >= root.current.pairings.length
                    text: qsTr("Apparier la ronde %1").arg(root.current ? root.current.pairings.length + 1 : 0); accent: true
                    onClicked: { const why = root.backend.pairClubRound(root.selected); if (why) root.backend.message(why, true); else root.shownRound = root.current.pairings.length - 1 }
                }
                TButton { objectName: "clubFullScreen"; text: qsTr("Plein écran"); onClicked: display.showFullScreen() }
                TButton { text: qsTr("Imprimer…"); onClicked: pdfDialog.open() }
                TButton { text: qsTr("Exporter…"); onClicked: exportMenu.popup() }
                Menu { id: exportMenu
                    MenuItem { text: qsTr("Parties PGN…"); onTriggered: pgnDialog.open() }
                    MenuItem { text: qsTr("FIDE TRF…"); onTriggered: trfDialog.open() }
                    MenuItem { objectName: "clubSite"; text: qsTr("Site web du tournoi…"); onTriggered: siteDialog.open() }
                }
                TButton { text: qsTr("Supprimer"); onClicked: confirmRemove.open() }
            }
            TabBar {
                id: tabs; Layout.fillWidth: true
                TTabButton { text: qsTr("Rondes") }
                TTabButton { objectName: "clubStandingsTab"; text: qsTr("Classement du tournoi") }
                TTabButton { text: qsTr("Équipes"); visible: root.teams.length > 0; width: visible ? implicitWidth : 0 }
            }
            StackLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; currentIndex: tabs.currentIndex
                ColumnLayout {
                    spacing: 6
                    Flow {
                        Layout.fillWidth: true; spacing: 4
                        Repeater {
                            model: root.current ? root.current.pairings.length : 0
                            TButton { required property int index; text: qsTr("R%1").arg(index + 1); accent: index === root.shownRound; onClicked: root.shownRound = index }
                        }
                    }
                    ListView {
                        objectName: "clubBoards"
                        Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 2
                        model: root.current && root.current.pairings[root.shownRound] ? root.current.pairings[root.shownRound] : []
                        // Un suisse apparie d'après les résultats : une ronde suivie d'une autre est figée.
                        readonly property bool locked: !!root.current && root.current.system === "swiss" && root.shownRound + 1 < root.current.pairings.length
                        delegate: GridLayout {
                            id: board
                            required property var modelData; required property int index
                            width: ListView.view.width; columns: root.narrow ? 1 : 2; columnSpacing: 8; rowSpacing: 2
                            readonly property bool locked: ListView.view.locked
                            RowLayout { Layout.fillWidth: true; spacing: 8
                            Label { text: String(board.index + 1); Layout.preferredWidth: 28 * root.ui; color: palette.placeholderText }
                            Label { text: root.playerName(board.modelData.white); Layout.fillWidth: true; Layout.preferredWidth: 1; elide: Text.ElideRight }
                            Label { visible: board.modelData.black < 0; text: qsTr("exempt · 1 point"); color: palette.placeholderText; Layout.fillWidth: true; Layout.preferredWidth: 1 }
                            Label { visible: board.modelData.black >= 0; text: root.playerName(board.modelData.black); Layout.fillWidth: true; Layout.preferredWidth: 1; elide: Text.ElideRight }
                            }
                            RowLayout { Layout.alignment: Qt.AlignRight; spacing: 8
                            TButton { visible: board.modelData.black >= 0; text: "♞"; flat: true; Accessible.name: ToolTip.text
                                ToolTip.visible: hovered; ToolTip.text: qsTr("Saisir la partie : son résultat sera reporté à l’enregistrement")
                                onClicked: { root.backend.playClubGame(root.selected, root.shownRound, board.index); root.close() } }
                            Repeater {
                                model: board.modelData.black >= 0 ? [{v: 1, t: "1-0"}, {v: 0.5, t: "½-½"}, {v: 0, t: "0-1"}] : []
                                TButton {
                                    required property var modelData
                                    text: modelData.t; accent: board.modelData.result === modelData.v; enabled: !board.locked
                                    onClicked: root.backend.setClubResult(root.selected, root.shownRound, board.index, board.modelData.result === modelData.v ? -1 : modelData.v)
                                }
                            }
                            }
                        }
                    }
                }
                ListView {
                    objectName: "clubStandings"
                    clip: true; model: root.standings
                    header: RowLayout {
                        width: ListView.view.width; spacing: 8
                        Label { text: "#"; Layout.preferredWidth: 28 * root.ui; opacity: .7 }
                        Label { text: qsTr("Joueur"); Layout.fillWidth: true; opacity: .7 }
                        Label { text: qsTr("Points"); Layout.preferredWidth: 56 * root.ui; opacity: .7; horizontalAlignment: Text.AlignRight }
                        Label { text: qsTr("Buchholz"); Layout.preferredWidth: 72 * root.ui; opacity: .7; horizontalAlignment: Text.AlignRight }
                        Label { visible: !root.narrow; text: qsTr("S.-B."); Layout.preferredWidth: 56 * root.ui; opacity: .7; horizontalAlignment: Text.AlignRight }
                        Label { visible: !root.narrow; text: qsTr("Perf."); Layout.preferredWidth: 56 * root.ui; opacity: .7; horizontalAlignment: Text.AlignRight }
                    }
                    delegate: RowLayout {
                        required property var modelData
                        width: ListView.view.width; spacing: 8; height: 26 * root.ui
                        Label { text: modelData.rank; Layout.preferredWidth: 28 * root.ui }
                        Label { text: modelData.name + (modelData.rating > 0 ? " (" + modelData.rating + ")" : ""); Layout.fillWidth: true; elide: Text.ElideRight
                            color: nameArea.containsMouse ? palette.highlight : palette.windowText
                            MouseArea { id: nameArea; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                onClicked: { history.member = modelData.name; history.open() } } }
                        Label { text: root.scoreText(modelData.score); Layout.preferredWidth: 56 * root.ui; horizontalAlignment: Text.AlignRight; font.bold: true }
                        Label { text: root.scoreText(modelData.buchholz); Layout.preferredWidth: 72 * root.ui; horizontalAlignment: Text.AlignRight }
                        Label { visible: !root.narrow; text: modelData.sonneborn.toLocaleString(Qt.locale(), "f", 2); Layout.preferredWidth: 56 * root.ui; horizontalAlignment: Text.AlignRight }
                        Label { visible: !root.narrow; text: modelData.performance > 0 ? modelData.performance : ""; Layout.preferredWidth: 56 * root.ui; horizontalAlignment: Text.AlignRight }
                    }
                }
                ListView {
                    objectName: "clubTeams"; clip: true; model: root.teams
                    delegate: RowLayout {
                        required property var modelData
                        width: ListView.view.width; spacing: 8; height: 26 * root.ui
                        Label { text: modelData.rank; Layout.preferredWidth: 28 * root.ui }
                        Label { text: modelData.team; Layout.fillWidth: true; elide: Text.ElideRight }
                        Label { text: controller.counted(qsTr("%n joueur(s)", "", modelData.players)); opacity: .7 }
                        Label { text: root.scoreText(modelData.score); Layout.preferredWidth: 56 * root.ui; horizontalAlignment: Text.AlignRight; font.bold: true }
                    }
                }
            }
        }
    }
    Native.FileDialog {
        id: pgnDialog; title: qsTr("Exporter le tournoi"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pgn"
        nameFilters: [qsTr("Parties PGN (*.pgn)")]
        onAccepted: root.backend.exportClubTournament(root.selected, selectedFile.toString())
    }
    Native.FileDialog {
        id: pdfDialog; title: qsTr("Imprimer la ronde"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pdf"
        nameFilters: [qsTr("Documents PDF (*.pdf)")]
        onAccepted: root.backend.exportClubPdf(root.selected, root.shownRound, selectedFile.toString())
    }
    Native.FileDialog {
        id: trfDialog; title: qsTr("Exporter pour la FIDE"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "trf"
        nameFilters: [qsTr("Fichiers TRF (*.trf *.txt)")]
        onAccepted: root.backend.exportClubTrf(root.selected, selectedFile.toString())
    }
    Native.FolderDialog {
        id: siteDialog; title: qsTr("Où écrire le site")
        onAccepted: root.backend.exportClubSite(root.selected, selectedFolder.toString())
    }
    // La fiche d'un membre : tous ses tournois du club.
    TDialog {
        id: history; objectName: "clubPlayerHistory"; property string member; anchors.centerIn: parent; modal: true
        title: member; standardButtons: Dialog.Close; width: Math.min(520, root.width - 32)
        ColumnLayout {
            width: history.availableWidth; spacing: 4
            Repeater {
                model: history.visible ? root.backend.clubPlayerHistory(history.member) : []
                Label { required property var modelData; Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: qsTr("%1 (%2) : %3 / %4, %5ᵉ sur %6").arg(modelData.tournament).arg(modelData.date).arg(root.scoreText(modelData.score))
                          .arg(modelData.games).arg(modelData.rank).arg(modelData.entrants) + (modelData.performance > 0 ? qsTr(" · perf. %1").arg(modelData.performance) : "") }
            }
        }
    }
    // L'écran de la salle : les appariements de la ronde en cours, puis le classement, en alternance.
    Window {
        id: display; title: root.current ? root.current.name : ""; color: "#101418"
        property bool showStandings: false
        Timer { running: display.visible; interval: 20000; repeat: true; onTriggered: display.showStandings = !display.showStandings }
        Shortcut { sequences: ["Escape"]; enabled: display.visible; onActivated: display.close() }
        MouseArea { anchors.fill: parent; onClicked: display.showStandings = !display.showStandings }
        Column {
            anchors.fill: parent; anchors.margins: 40; spacing: 12
            readonly property real size: Math.max(16, Math.min(display.height / 26, display.width / 50))
            Text { color: "#e8c46a"; font.pixelSize: parent.size * 1.6; font.bold: true
                text: (root.current ? root.current.name : "") + " — " + (display.showStandings ? qsTr("Classement du tournoi") : qsTr("Ronde %1").arg(root.shownRound + 1)) }
            Repeater {
                model: display.showStandings ? root.standings.slice(0, 20) : (root.current && root.current.pairings[root.shownRound] ? root.current.pairings[root.shownRound] : [])
                Text { required property var modelData; required property int index; color: "white"; font.pixelSize: parent.size
                    width: parent.width; elide: Text.ElideRight
                    text: display.showStandings
                        ? modelData.rank + ".  " + modelData.name + "   " + root.scoreText(modelData.score)
                        : (index + 1) + ".  " + root.playerName(modelData.white) + "  –  " + (modelData.black < 0 ? qsTr("exempt") : root.playerName(modelData.black))
                          + (modelData.result >= 0 && modelData.black >= 0 ? "   " + (modelData.result === 1 ? "1-0" : modelData.result === 0 ? "0-1" : "½-½") : "") }
            }
        }
    }
    TDialog {
        id: confirmRemove; anchors.centerIn: parent; modal: true; title: qsTr("Supprimer ce tournoi ?")
        standardButtons: Dialog.Yes | Dialog.No
        ColumnLayout {
            width: 380
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Ses rondes et ses résultats seront perdus ; exportez-les d’abord en PGN si besoin.") }
        }
        onAccepted: { root.backend.removeClubTournament(root.selected); root.select(-1) }
    }
}

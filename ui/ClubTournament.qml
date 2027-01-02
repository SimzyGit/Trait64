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
            TButton { objectName: "clubRanking"; text: qsTr("Classement du club"); visible: root.all.length > 0; Layout.fillWidth: true; onClicked: ranking.open() }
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
                TComboBox { id: system; objectName: "clubSystem"; Layout.fillWidth: true; model: [qsTr("Suisse"), qsTr("Toutes-rondes"), qsTr("Élimination directe")] }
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
                        error.text = root.backend.createClubTournament(name.text, ["swiss", "robin", "knockout"][system.currentIndex], roundCount.value, players.text)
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
                    visible: !!root.current && root.current.system !== "robin" && root.current.pairings.length < root.current.rounds
                    enabled: !!root.current && root.current.current >= root.current.pairings.length
                    text: qsTr("Apparier la ronde %1").arg(root.current ? root.current.pairings.length + 1 : 0); accent: true
                    onClicked: { const why = root.backend.pairClubRound(root.selected); if (why) root.backend.message(why, true); else root.shownRound = root.current.pairings.length - 1 }
                }
                TButton {
                    objectName: "clubAway"; text: qsTr("Absents…"); onClicked: absences.open()
                    visible: !!root.current && root.current.system === "swiss" && root.current.pairings.length < root.current.rounds
                }
                TButton { objectName: "clubFullScreen"; text: qsTr("Plein écran"); onClicked: display.showFullScreen() }
                TButton { objectName: "clubPrint"; text: qsTr("Imprimer…"); onClicked: printMenu.popup() }
                Menu { id: printMenu
                    MenuItem { text: qsTr("La ronde et le classement…"); onTriggered: pdfDialog.open() }
                    MenuItem { objectName: "clubSlips"; text: qsTr("Les feuilles de résultats…"); enabled: !!root.current && root.current.pairings.length > 0; onTriggered: slipsDialog.open() }
                    MenuItem { objectName: "clubDiplomas"; text: qsTr("Les diplômes…"); onTriggered: diplomas.open() }
                }
                TButton { text: qsTr("Exporter…"); onClicked: exportMenu.popup() }
                Menu { id: exportMenu
                    MenuItem { text: qsTr("Parties PGN…"); onTriggered: pgnDialog.open() }
                    MenuItem { text: qsTr("FIDE TRF…"); onTriggered: trfDialog.open() }
                    MenuItem { objectName: "clubSite"; text: qsTr("Site web du tournoi…"); onTriggered: siteDialog.open() }
                }
                TButton { text: qsTr("Supprimer"); onClicked: confirmRemove.open() }
            }
            TTabBar {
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
                        readonly property bool locked: !!root.current && root.current.system !== "robin" && root.shownRound + 1 < root.current.pairings.length
                        delegate: GridLayout {
                            id: board
                            required property var modelData; required property int index
                            width: ListView.view.width; columns: root.narrow ? 1 : 2; columnSpacing: 8; rowSpacing: 2
                            readonly property bool locked: ListView.view.locked
                            RowLayout { Layout.fillWidth: true; spacing: 8
                            Label { text: String(board.index + 1); Layout.preferredWidth: 28 * root.ui; color: palette.placeholderText }
                            Label { text: root.playerName(board.modelData.white); Layout.fillWidth: true; Layout.preferredWidth: 1; elide: Text.ElideRight }
                            Label { visible: board.modelData.black < 0; text: board.modelData.result === .5 ? qsTr("absent · ½ point") : qsTr("exempt · 1 point"); color: palette.placeholderText; Layout.fillWidth: true; Layout.preferredWidth: 1 }
                            Label { visible: board.modelData.black >= 0; text: root.playerName(board.modelData.black); Layout.fillWidth: true; Layout.preferredWidth: 1; elide: Text.ElideRight }
                            }
                            RowLayout { Layout.alignment: Qt.AlignRight; spacing: 8
                            TButton { visible: board.modelData.black >= 0; text: "♞"; flat: true; Accessible.name: ToolTip.text
                                ToolTip.visible: hovered; ToolTip.text: qsTr("Saisir la partie : son résultat sera reporté à l’enregistrement")
                                onClicked: { root.backend.playClubGame(root.selected, root.shownRound, board.index); root.close() } }
                            Rows {
                                model: board.modelData.black >= 0 ? [{v: 1, t: "1-0"}, {v: 0.5, t: "½-½"}, {v: 0, t: "0-1"}].filter(r => r.v !== .5 || root.current.system !== "knockout") : []
                                TButton {
                                    required property var modelData
                                    text: modelData.t; accent: !board.modelData.forfeit && board.modelData.result === modelData.v; enabled: !board.locked
                                    onClicked: root.backend.setClubResult(root.selected, root.shownRound, board.index, accent ? -1 : modelData.v)
                                }
                            }
                            TButton {
                                visible: board.modelData.black >= 0; flat: !board.modelData.forfeit; accent: !!board.modelData.forfeit; enabled: !board.locked
                                text: board.modelData.forfeit ? (board.modelData.result === 1 ? "+/–" : "–/+") : "F"
                                Accessible.name: ToolTip.text; ToolTip.visible: hovered; ToolTip.text: qsTr("Forfait : les Blancs gagnent, puis les Noirs, puis rien")
                                onClicked: { const now = board.modelData.forfeit ? board.modelData.result : -1
                                    root.backend.setClubResult(root.selected, root.shownRound, board.index, now < 0 ? 1 : now === 1 ? 0 : -1, now !== 0) }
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
        id: slipsDialog; title: qsTr("Imprimer les feuilles de résultats"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pdf"
        nameFilters: [qsTr("Documents PDF (*.pdf)")]
        onAccepted: root.backend.exportResultSlips(root.selected, root.shownRound, selectedFile.toString())
    }
    Native.FileDialog {
        id: diplomaFile; title: qsTr("Imprimer les diplômes"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pdf"
        nameFilters: [qsTr("Documents PDF (*.pdf)")]
        onAccepted: { root.backend.exportDiplomas(root.selected, {first: everyone.checked ? 0 : first.value, signature: signature.text}, selectedFile.toString()); diplomas.close() }
    }
    TDialog {
        id: diplomas; objectName: "clubDiplomaDialog"; anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
        title: qsTr("Diplômes"); width: Math.min(380, root.width - 32)
        ColumnLayout {
            width: parent.width; spacing: 10
            TCheckBox { id: everyone; text: qsTr("Un diplôme pour chaque joueur"); checked: true }
            RowLayout { visible: !everyone.checked; Label { text: qsTr("Seulement les premiers") } TSpinBox { id: first; from: 1; to: 50; value: 3; Accessible.name: qsTr("Seulement les premiers") } }
            TTextField { id: signature; Layout.fillWidth: true; placeholderText: qsTr("Signature (le club, l’arbitre…)") }
            TButton { accent: true; text: qsTr("Créer le PDF…"); onClicked: diplomaFile.open() }
        }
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
    TDialog {
        id: absences; objectName: "clubAbsences"; anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
        title: qsTr("Absents à la ronde %1").arg(root.current ? root.current.pairings.length + 1 : 0)
        width: Math.min(520, root.width - 32); height: Math.min(560, root.height - 32)
        ListView {
            anchors.fill: parent; clip: true; model: root.current && absences.visible ? root.current.players : []; spacing: 4
            ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: member
                required property var modelData; required property int index
                width: ListView.view.width - 12; spacing: 8
                Label { text: member.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                TComboBox {
                    readonly property var kinds: ["", "half", "zero", "out"]
                    Accessible.name: member.modelData.name; Layout.preferredWidth: 190 * root.ui
                    model: [qsTr("Joue"), qsTr("Absent, ½ point"), qsTr("Absent, 0 point"), qsTr("Quitte le tournoi")]
                    currentIndex: Math.max(0, kinds.indexOf(member.modelData.away || ""))
                    onActivated: i => root.backend.setClubAway(root.selected, member.index, kinds[i])
                }
            }
        }
    }
    // L'Elo interne : chaque tournoi du club le fait bouger, comme à la FIDE.
    TDialog {
        id: ranking; objectName: "clubRankingDialog"; anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
        title: qsTr("Classement du club"); width: Math.min(620, root.width - 32); height: Math.min(600, root.height - 32)
        ColumnLayout {
            anchors.fill: parent; spacing: 8
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Un Elo propre au club, calculé sur tous les tournois organisés ici. Chacun part de l’Elo inscrit, ou de 1500. Les forfaits ne comptent pas.") }
            ListView {
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: ranking.visible ? root.backend.clubRanking() : []
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    required property var modelData
                    width: ListView.view.width - 12; height: 28 * root.ui; spacing: 8
                    Label { text: modelData.rank; Layout.preferredWidth: 28 * root.ui; color: palette.placeholderText }
                    Label { text: modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                    Label { visible: !root.narrow; text: modelData.wins + "–" + modelData.draws + "–" + modelData.losses; Layout.preferredWidth: 80 * root.ui; horizontalAlignment: Text.AlignRight; color: palette.placeholderText }
                    Label { text: modelData.change > 0 ? "+" + modelData.change : modelData.change < 0 ? "−" + -modelData.change : "="; Layout.preferredWidth: 48 * root.ui; horizontalAlignment: Text.AlignRight
                        color: modelData.change > 0 ? root.backend.preferences.good : modelData.change < 0 ? root.backend.preferences.bad : palette.placeholderText }
                    Label { text: modelData.rating; Layout.preferredWidth: 52 * root.ui; horizontalAlignment: Text.AlignRight; font.bold: true }
                }
            }
        }
    }
    // La fiche d'un membre : tous ses tournois du club.
    TDialog {
        id: history; objectName: "clubPlayerHistory"; property string member; anchors.centerIn: parent; modal: true
        title: member; standardButtons: Dialog.Close; width: Math.min(520, root.width - 32)
        ColumnLayout {
            width: history.availableWidth; spacing: 4
            Rows {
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
        property int sheet: 0 // vingt lignes à la fois : une grande salle défile page par page
        readonly property var lines: showStandings ? root.standings : (root.current && root.current.pairings[root.shownRound] ? root.current.pairings[root.shownRound] : [])
        function turn() { if ((sheet + 1) * 20 < lines.length) ++sheet; else { sheet = 0; showStandings = !showStandings } }
        onVisibleChanged: { sheet = 0; showStandings = false }
        Timer { running: display.visible; interval: 15000; repeat: true; onTriggered: display.turn() }
        Shortcut { sequences: ["Escape"]; enabled: display.visible; onActivated: display.close() }
        MouseArea { anchors.fill: parent; onClicked: display.turn() }
        Column {
            anchors.fill: parent; anchors.margins: 40; spacing: 12
            readonly property real size: Math.max(16, Math.min(display.height / 26, display.width / 50))
            Text { color: "#e8c46a"; font.pixelSize: parent.size * 1.6; font.bold: true
                text: (root.current ? root.current.name : "") + " — " + (display.showStandings ? qsTr("Classement du tournoi") : qsTr("Ronde %1").arg(root.shownRound + 1)) }
            Repeater {
                model: display.lines.slice(display.sheet * 20, display.sheet * 20 + 20)
                Text { required property var modelData; required property int index; color: "white"; font.pixelSize: parent.size
                    width: parent.width; elide: Text.ElideRight
                    text: display.showStandings
                        ? modelData.rank + ".  " + modelData.name + "   " + root.scoreText(modelData.score)
                        : (display.sheet * 20 + index + 1) + ".  " + root.playerName(modelData.white) + "  –  " + (modelData.black < 0 ? qsTr("exempt") : root.playerName(modelData.black))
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

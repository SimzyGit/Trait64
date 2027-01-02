// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    property var selected: []
    readonly property var tournament: backend.tournament
    readonly property string format: ["roundRobin", "gauntlet", "swiss"][formatBox.currentIndex]
    readonly property int pairs: format === "gauntlet" ? selected.length - 1 : format === "swiss" ? Math.floor(selected.length / 2) * rounds.value : selected.length * (selected.length - 1) / 2
    readonly property var written: lines.text.trim() ? backend.readOpeningLines(lines.text) : ({lines: [], bad: []})
    title: qsTr("Tournoi de moteurs")
    width: Math.min(900, parent.width - 32)
    height: Math.min(720, parent.height - 32)
    anchors.centerIn: parent
    modal: true
    standardButtons: Dialog.Close
    ScrollView {
        id: viewport; anchors.fill: parent; contentWidth: availableWidth; clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: viewport.availableWidth; spacing: 12
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Entre 2 et 8 profils enregistrés. Chaque paire joue les deux couleurs depuis la même ouverture ; les parties sont ajoutées à la bibliothèque.")
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                Repeater {
                    model: root.backend.preferences.engineProfiles
                    TCheckBox {
                        required property int index
                        required property var modelData
                        objectName: "tournamentProfile_" + index
                        text: modelData.name; enabled: !root.tournament.running
                        checked: root.selected.indexOf(index) >= 0
                        onToggled: {
                            let a = root.selected.slice(), n = a.indexOf(index)
                            if (checked && n < 0) a.push(index); else if (!checked && n >= 0) a.splice(n, 1)
                            root.selected = a
                        }
                    }
                }
            }
            Label {
                visible: root.backend.preferences.engineProfiles.length < 2; Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Enregistrez au moins deux profils UCI dans les paramètres pour organiser un tournoi.")
            }
            GridLayout {
                columns: viewport.availableWidth > 640 ? 4 : 2; columnSpacing: 14; rowSpacing: 8; enabled: !root.tournament.running
                Label { text: qsTr("Formule") }
                TComboBox { id: formatBox; objectName: "tournamentFormat"; translateOptions: false; Layout.fillWidth: true; model: [qsTr("Toutes rondes"), qsTr("Le premier contre tous"), qsTr("Système suisse")] }
                Label { visible: root.format === "swiss"; text: qsTr("Rondes") }
                TSpinBox { id: rounds; objectName: "tournamentRounds"; visible: root.format === "swiss"; from: 1; to: 15; value: 3; editable: true }
                Label { text: qsTr("Parties par paire") }
                TSpinBox { id: games; objectName: "tournamentGames"; from: 2; to: 20; stepSize: 2; value: 2; editable: true }
                Label { text: qsTr("Temps par coup (ms)") }
                TSpinBox { id: moveTime; objectName: "tournamentMoveTime"; from: 100; to: 5000; stepSize: 100; value: 300; editable: true }
                Label { text: qsTr("Nulle adjugée après (demi-coups)") }
                TSpinBox { id: maxPlies; from: 40; to: 600; stepSize: 20; value: 300; editable: true }
                Label { text: qsTr("Test SPRT") }
                TComboBox {
                    id: sprt; objectName: "tournamentSprt"; Layout.fillWidth: true
                    enabled: root.selected.length === 2 && root.format === "roundRobin"
                    readonly property int elo: enabled ? [0, 5, 10, 20, 50][currentIndex] : 0
                    model: [qsTr("Aucun : nombre de parties fixé")].concat([5, 10, 20, 50].map(n => qsTr("Gagne-t-il %1 Elo ?").arg(n)))
                    ToolTip.visible: hovered; ToolTip.delay: 500
                    ToolTip.text: qsTr("Avec deux moteurs : le match s’arrête dès que la réponse est sûre à 95 %, que le premier choisi soit plus fort ou non.")
                }
                TCheckBox {
                    id: useBook; Layout.columnSpan: 2
                    text: qsTr("Ouvertures tirées du livre Polyglot")
                    enabled: !!root.backend.preferences.bookPath && !root.written.lines.length; checked: false
                }
            }
            Label { text: qsTr("Mes débuts imposés"); font.weight: Font.DemiBold }
            TTextArea { id: lines; objectName: "tournamentLines"; Layout.fillWidth: true; Layout.preferredHeight: 84 * root.backend.preferences.uiScale; enabled: !root.tournament.running
                        placeholderText: qsTr("Un début par ligne : 1.e4 c5 2.Nf3 d6") }
            Label { visible: lines.text.trim() !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.written.bad.length ? root.backend.preferences.caution : palette.placeholderText
                    text: root.written.bad.length ? qsTr("Illisible : %1").arg(root.written.bad.slice(0, 3).join(" ; ")) : root.backend.counted(qsTr("%1 début(s) compris, joués à tour de rôle avec les deux couleurs.").arg(root.written.lines.length)) }
            Label {
                color: palette.placeholderText; Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: sprt.elo ? qsTr("Le match dure aussi longtemps qu’il le faut : de quelques dizaines de parties pour un grand écart à des milliers pour un petit.") : root.pairs > 0 ? controller.counted(qsTr("%1 partie(s), environ %2 min au maximum.").arg(root.pairs * games.value)
                                          .arg(Math.ceil(root.pairs * games.value * maxPlies.value * moveTime.value / 60000)))
                                     : qsTr("Sélectionnez au moins deux profils.")
            }
            RowLayout {
                TButton {
                    objectName: "startTournament"; text: qsTr("Lancer le tournoi"); accent: true
                    enabled: !root.tournament.running && root.selected.length >= 2 && root.selected.length <= 8
                    onClicked: root.backend.startTournament(root.selected, games.value, moveTime.value, maxPlies.value, useBook.checked, sprt.elo,
                                                             {lines: root.written.lines, format: root.format, rounds: rounds.value})
                }
                TButton { text: qsTr("Arrêter"); enabled: root.tournament.running; onClicked: root.tournament.stop() }
            }
            Label { objectName: "tournamentStatus"; text: controller.counted(root.tournament.status); Layout.fillWidth: true; wrapMode: Text.WordWrap }
            ProgressBar {
                Layout.fillWidth: true; visible: root.tournament.total > 0
                from: 0; to: Math.max(1, root.tournament.total); value: root.tournament.played
            }
            RowLayout {
                visible: root.tournament.running && root.tournament.total === 0 && root.tournament.played > 0
                Layout.fillWidth: true; spacing: 8
                Label { text: qsTr("Rejeté"); color: controller.preferences.bad }
                ProgressBar { Layout.fillWidth: true; from: -1; to: 1; value: root.tournament.sprtProgress; Accessible.name: qsTr("Test SPRT") }
                Label { text: qsTr("Confirmé"); color: controller.preferences.good }
            }
            GridLayout {
                Layout.fillWidth: true; columns: 8; columnSpacing: 12; rowSpacing: 6
                visible: root.tournament.standings.length > 0
                Rows {
                    id: columns
                    property var rows: [qsTr("Rang"), qsTr("Moteur"), qsTr("Points"), "+", "=", "−", qsTr("Elo ±"), qsTr("LOS")]
                    model: rows.length
                    Label { required property int index; readonly property var modelData: columns.rows[index]; text: modelData; font.bold: true }
                }
                Rows {
                    model: root.tournament.standings
                    delegate: Repeater {
                        required property int index
                        required property var modelData
                        model: [index + 1, modelData.name, modelData.points + " / " + modelData.games, modelData.wins,
                                modelData.draws, modelData.losses,
                                (modelData.elo > 0 ? "+" : "") + modelData.elo + (modelData.margin > 0 ? " ± " + modelData.margin : ""),
                                Math.round((modelData.los || .5) * 100) + " %"]
                        Label { required property int index; required property var modelData; text: String(modelData); Layout.fillWidth: index === 1 }
                    }
                }
            }
            Label {
                visible: root.tournament.standings.length > 0; color: palette.placeholderText
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("« Elo ± » est l'écart estimé face au reste du plateau, avec sa marge à 95 %. « LOS » est la probabilité que le moteur soit réellement plus fort, d'après les parties décisives : en dessous de 95 %, le résultat peut encore tenir du hasard.")
            }
        }
    }
}

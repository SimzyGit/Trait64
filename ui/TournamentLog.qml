// SPDX-License-Identifier: AGPL-3.0-or-later
// Le carnet de tournois d'un profil : ses tournois à la pendule, avec score, performance
// et variation Elo estimée, puis ses rondes. Un clic sur une ronde ouvre la partie.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
import "Spoken.js" as Spoken

ScrollView {
    id: root
    required property var backend
    property int profileIndex: 0 // < 0 : des tournois donnés tels quels, ceux d'un adversaire
    signal movesWanted(var event, var round)
    property var events: []
    property bool answered: false // rien à annoncer tant que la lecture n'est pas finie
    property string opened: "" // le tournoi dont on lit les rondes
    readonly property real ui: backend.preferences.uiScale
    function refresh() { if (visible && profileIndex >= 0) backend.requestTournaments(profileIndex) }
    function points(p) { return p < 0 ? "*" : p === 0.5 ? "½" : String(p) }
    function scoreText(s) { return String(Math.floor(s)) + (s % 1 ? "½" : "") }
    onVisibleChanged: refresh()
    onProfileIndexChanged: if (profileIndex >= 0) { events = []; answered = false; refresh() }
    Component.onCompleted: refresh()
    Connections {
        target: root.backend
        function onTournamentsReady(profile, events) { if (profile === root.profileIndex) { root.events = events; root.answered = true } }
        function onLibraryChanged() { root.refresh() }
        function onFideRecordChanged() { if (!root.backend.fideRecord.busy) root.refresh() }
    }
    contentWidth: availableWidth; clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ColumnLayout {
        width: root.availableWidth; spacing: 8
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; Layout.topMargin: 40; running: root.visible && !root.answered; visible: running }
        Label {
            visible: root.answered && root.events.length === 0
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Aucun tournoi à la pendule : ajoutez vos parties depuis le profil (feuille de partie ou fichier PGN) avec le nom du tournoi.")
        }
        Rows {
            objectName: "tournamentLogRows"
            model: root.events
            Rectangle {
                id: card
                required property var modelData
                readonly property string key: modelData.event + modelData.start
                readonly property bool open: root.opened === card.key
                Layout.fillWidth: true
                implicitHeight: body.implicitHeight + 20
                radius: 8; color: palette.base; border.color: palette.mid
                ColumnLayout {
                    id: body
                    anchors.fill: parent; anchors.margins: 10; spacing: 4
                    RowLayout {
                        Layout.fillWidth: true; spacing: 10
                        ColumnLayout {
                            Layout.fillWidth: true; spacing: 0
                            Label { text: card.modelData.event; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.fillWidth: true }
                            Label {
                                color: palette.placeholderText
                                text: [card.modelData.start === card.modelData.end ? card.modelData.start : card.modelData.start + " – " + card.modelData.end,
                                       card.modelData.speed === 1 ? qsTr("Rapide") : card.modelData.speed === 2 ? qsTr("Blitz") : "",
                                       card.modelData.average > 0 ? qsTr("adversaires %1 de moyenne").arg(card.modelData.average) : ""].filter(Boolean).join(" · ")
                            }
                            Label {
                                objectName: "tournamentNorm"
                                visible: (card.modelData.norms || []).length > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: controller.preferences.good
                                text: qsTr("Conditions d’une norme remplies : %1. L’arbitre du tournoi la confirme.").arg((card.modelData.norms || []).join(", "))
                            }
                        }
                        Label {
                            text: root.scoreText(card.modelData.score) + "/" + card.modelData.games
                            font.pixelSize: Math.round(24 * root.backend.preferences.fontScale * root.ui); font.weight: Font.Bold
                            ToolTip.visible: scoreHover.hovered
                            ToolTip.text: qsTr("%1 gains, %2 nulles, %3 pertes").arg(card.modelData.wins).arg(card.modelData.draws).arg(card.modelData.losses)
                            HoverHandler { id: scoreHover }
                        }
                        ColumnLayout {
                            spacing: 0
                            Label { text: card.modelData.performance > 0 ? qsTr("Perf. %1").arg(card.modelData.performance) : ""; Layout.alignment: Qt.AlignRight }
                            Label {
                                visible: card.modelData.change !== 0
                                Layout.alignment: Qt.AlignRight
                                text: (card.modelData.change > 0 ? "▲ +" : "▼ ") + card.modelData.change.toLocaleString(Qt.locale(), "f", 1)
                                color: card.modelData.change > 0 ? controller.preferences.good : controller.preferences.bad
                                ToolTip.visible: changeHover.hovered
                                ToolTip.text: card.modelData.official ? qsTr("Variation publiée par la FIDE (K = %1).").arg(card.modelData.k) : qsTr("Variation Elo estimée à partir de votre Elo de %1 (K = %2) ; la fédération peut appliquer un autre coefficient.")
                                              .arg(card.modelData.elo).arg(card.modelData.k)
                                HoverHandler { id: changeHover }
                            }
                        }
                        TButton { text: card.open ? "▴" : "▾"; flat: true; onClicked: root.opened = card.open ? "" : card.key }
                    }
                    TButton {
                        objectName: "tournamentSheet"; visible: card.open && root.profileIndex >= 0 && card.modelData.games > 0
                        text: qsTr("Fiche du tournoi en PDF…"); onClicked: { saved.event = card.modelData; saved.open() }
                    }
                    Rows {
                        model: card.open ? card.modelData.rounds : []
                        ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                            id: round
                            required property var modelData
                            Layout.fillWidth: true; implicitHeight: 26 * root.ui
                            onClicked: modelData.id > 0 ? root.backend.loadGame(modelData.id) : root.profileIndex >= 0 ? root.movesWanted(card.modelData, modelData) : undefined
                            ToolTip.visible: hovered && !modelData.id; ToolTip.text: root.profileIndex >= 0 ? qsTr("Partie non retransmise : cliquez pour en saisir les coups.") : qsTr("Partie non retransmise, d’après la fiche FIDE")
                            GamePeek { gameId: round.modelData.id; hovered: round.hovered && round.modelData.id > 0 }
                            contentItem: RowLayout {
                                spacing: 8
                                Label { text: round.modelData.round ? qsTr("R%1").arg(round.modelData.round) : "·"; Layout.preferredWidth: 40 * root.ui; color: palette.placeholderText }
                                Label { text: !round.modelData.colored ? " " : round.modelData.white ? "○" : "●" }
                                Label { text: round.modelData.opponent; Layout.fillWidth: true; elide: Text.ElideRight }
                                Label { text: round.modelData.opponentElo > 0 ? round.modelData.opponentElo : ""; color: palette.placeholderText }
                                Label {
                                    text: root.points(round.modelData.points); Layout.preferredWidth: 24 * root.ui; horizontalAlignment: Text.AlignRight
                                    font.weight: Font.DemiBold
                                    color: round.modelData.points === 1 ? controller.preferences.good : round.modelData.points === 0 ? controller.preferences.bad : palette.text
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Native.FileDialog {
        id: saved; property var event: ({})
        title: qsTr("Fiche du tournoi en PDF"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pdf"; nameFilters: ["PDF (*.pdf)"]
        onAccepted: root.backend.exportTournamentSheet(root.profileIndex, event, selectedFile.toString())
    }
}

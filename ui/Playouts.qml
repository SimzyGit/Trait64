// SPDX-License-Identifier: AGPL-3.0-or-later
// Monte-Carlo : les parties éclair s'accumulent, la barre dit qui gagne en pratique.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    readonly property var info: backend.playouts
    readonly property int played: (info.white || 0) + (info.draws || 0) + (info.black || 0)
    title: qsTr("Parties simulées")
    width: Math.min(620, parent.width - 24); height: Math.min((played ? 620 : 230) * backend.preferences.uiScale, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    onClosed: backend.stopPlayouts()
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Le moteur joue des parties éclair contre lui-même depuis cette position. Le score dit ce qu’elle vaut en pratique, là où l’évaluation hésite.")
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            TComboBox { id: count; model: [30, 60, 120, 300].map(n => qsTr("%1 parties").arg(n)); currentIndex: 1; enabled: !root.info.running; Layout.preferredWidth: 150 * root.backend.preferences.uiScale }
            TButton {
                objectName: "playoutsRun"; accent: !root.info.running
                text: root.info.running ? qsTr("Arrêter") : qsTr("Lancer")
                onClicked: root.info.running ? root.backend.stopPlayouts() : root.backend.startPlayouts([30, 60, 120, 300][count.currentIndex])
            }
            Label { objectName: "playoutsCount"; Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; color: palette.placeholderText; visible: !!root.info.target; text: root.played + " / " + (root.info.target || 0) }
        }
        ResultBar {
            visible: root.played > 0; Layout.fillWidth: true
            fontSize: 12 * root.backend.preferences.uiScale
            white: root.info.white || 0; draw: root.info.draws || 0; black: root.info.black || 0
        }
        ListView {
            objectName: "playoutMoves"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.info.moves || []
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width - 10
                enabled: !root.info.running
                onClicked: { root.close(); root.backend.move(modelData.uci) }
                contentItem: ColumnLayout {
                    spacing: 1
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: row.modelData.san; font.weight: Font.DemiBold; Layout.fillWidth: true }
                        Label { text: controller.counted(qsTr("%1 % sur %2 partie(s)").arg(row.modelData.score).arg(row.modelData.games)) }
                    }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText; text: row.modelData.line }
                }
            }
        }
    }
}

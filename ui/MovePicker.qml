// SPDX-License-Identifier: AGPL-3.0-or-later
// Les coups auxquels limiter le moteur, cochés parmi ceux de la position.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    property var chosen: []
    readonly property var moves: opened ? backend.playableMoves() : []
    title: qsTr("Limiter l’analyse à quelques coups")
    width: Math.min(460 * backend.preferences.uiScale, parent.width - 24)
    anchors.centerIn: parent; modal: true
    standardButtons: Dialog.Ok | Dialog.Cancel
    onOpened: chosen = backend.searchMoves.slice()
    onAccepted: backend.limitAnalysis(chosen)
    ColumnLayout {
        width: parent.width; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Le moteur n’examine que les coups cochés, et va plus loin sur chacun. Rien de coché : tous les coups.")
        }
        Flow {
            Layout.fillWidth: true; spacing: 6
            Repeater {
                model: root.moves
                TButton {
                    required property var modelData
                    objectName: "pick_" + modelData.uci
                    text: modelData.san
                    accent: root.chosen.indexOf(modelData.uci) >= 0
                    Accessible.role: Accessible.CheckBox
                    Accessible.checked: accent
                    onClicked: root.chosen = accent ? root.chosen.filter(m => m !== modelData.uci) : root.chosen.concat(modelData.uci)
                }
            }
        }
        TButton { flat: true; text: qsTr("Tout décocher"); enabled: root.chosen.length > 0; onClicked: root.chosen = [] }
    }
}

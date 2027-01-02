// SPDX-License-Identifier: AGPL-3.0-or-later
// « Et si je jouais cela ? » : le coup qu'on a envie de jouer, et la réponse qui le punit.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    readonly property var t: backend.tried || ({})
    readonly property bool done: !!t.uci && !t.running
    readonly property var steps: (better ? t.bestSteps : t.steps) || []
    property bool better: false
    property int at: 0
    readonly property bool narrow: width < 620
    title: qsTr("Et si je jouais cela ?")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(800, parent.width - 24); height: Math.min(narrow ? 720 : 520, parent.height - 24)
    onAboutToShow: { backend.forgetTried(); at = 0; better = false }
    GridLayout {
        anchors.fill: parent; columns: root.narrow ? 1 : 2; columnSpacing: 16; rowSpacing: 10
        ColumnLayout {
            Layout.alignment: Qt.AlignTop; spacing: 6
            MoveBoard {
                objectName: "tryBoard"
                Layout.preferredWidth: Math.min(root.availableHeight - 50, root.narrow ? root.availableWidth : root.availableWidth * .55, 420); Layout.preferredHeight: Layout.preferredWidth
                fen: root.done && root.at > 0 ? (root.steps[root.at - 1] || {}).fen || "" : root.backend.state.fen || ""
                flipped: !!root.backend.state.flipped; interactive: !root.t.uci
                lastMove: root.done && root.at > 0 ? (root.steps[root.at - 1] || {}).uci || "" : ""
                arrow: root.t.uci && root.at === 0 ? root.t.uci : ""
                onMoved: move => root.backend.tryMove(move)
            }
            RowLayout {
                visible: root.done && root.steps.length > 0
                TButton { glyph: "nav-back"; flat: true; Accessible.name: qsTr("Coup précédent"); enabled: root.at > 0; onClicked: --root.at }
                TButton { objectName: "tryNext"; glyph: "nav-forward"; flat: true; Accessible.name: qsTr("Coup suivant"); enabled: root.at < root.steps.length; onClicked: ++root.at }
                Label { Layout.fillWidth: true; elide: Text.ElideRight; text: root.at > 0 ? root.backend.moveLabel((root.steps[root.at - 1] || {}).san || "") : "" }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
            Label { visible: !root.t.uci; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Jouez sur ce plateau le coup auquel vous pensiez. Le moteur montre la réponse, et ce qui cloche s’il y a lieu.") }
            RowLayout { visible: !!root.t.running; BusyIndicator { running: root.visible && !!root.t.running; implicitWidth: 26; implicitHeight: 26 } Label { text: qsTr("Examen de %1…").arg(root.t.san || "") } }
            Label { objectName: "tryVerdict"; visible: root.done && root.t.eval !== undefined; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold
                    text: qsTr("%1 : %2 · le meilleur, %3 : %4").arg(root.t.san || "").arg(root.t.eval || "").arg(root.t.best || "").arg(root.t.bestEval || "") }
            Label { objectName: "tryWhy"; visible: root.done; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.t.why || "" }
            Label { visible: root.done && root.at > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: (root.steps[root.at - 1] || {}).facts || "" }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8; visible: root.done
                TChip { text: qsTr("La réponse"); checkable: true; checked: !root.better; onClicked: { root.better = false; root.at = 0 } }
                TChip { text: qsTr("Le meilleur coup"); checkable: true; checked: root.better; onClicked: { root.better = true; root.at = 0 } }
                TButton { objectName: "tryAgain"; text: qsTr("Essayer un autre coup"); onClicked: { root.backend.forgetTried(); root.at = 0; root.better = false } }
            }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Juste avant la partie : les positions de son répertoire que cet adversaire a le plus de
// chances d'amener, à rejouer une fois chacune.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property double repertoireId: 0
    property bool anyone: false // un tour rapide, sans adversaire particulier
    readonly property var p: backend.preferences
    property var spots: []
    property int at: 0
    property string picked: ""
    property int found: 0
    readonly property var spot: spots[at] || ({})
    readonly property bool answered: picked !== ""
    readonly property bool correct: (spot.answers || []).some(a => a.substring(0, 4) === picked)
    readonly property bool over: spots.length > 0 && at >= spots.length
    readonly property bool narrow: width < 620
    title: anyone ? qsTr("Tour rapide avant la ronde") : qsTr("Avant la partie contre %1").arg(backend.opponent.name || "")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(760, parent.width - 24); height: Math.min(narrow ? 720 : 520, parent.height - 24)
    onAboutToShow: { spots = backend.likelyPositions(repertoireId, anyone); restart() }
    function restart() { at = 0; found = 0; picked = "" }
    GridLayout {
        anchors.fill: parent; columns: root.narrow ? 1 : 2; columnSpacing: 16; rowSpacing: 10
        MoveBoard {
            objectName: "beforeBoard"; visible: !!root.spot.fen
            Layout.preferredWidth: Math.min(root.availableHeight, root.narrow ? root.availableWidth : root.availableWidth * .56, 420); Layout.preferredHeight: Layout.preferredWidth
            Layout.alignment: Qt.AlignTop
            fen: root.spot.fen || ""; flipped: black; interactive: !root.answered
            arrow: root.answered ? (root.spot.answers || [""])[0] : ""; wrong: root.answered && !root.correct ? root.picked : ""
            onMoved: move => { root.picked = move; if (root.correct) ++root.found }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
            Label { visible: !!root.spot.fen; font.weight: Font.DemiBold; text: qsTr("Position %1 sur %2").arg(root.at + 1).arg(root.spots.length) }
            Label { visible: !!root.spot.fen; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.spot.line || "" }
            Label { visible: !!root.spot.fen; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: (root.anyone ? qsTr("Cette position arrive dans %1 % des parties de ce répertoire.") : qsTr("Il y arrive dans %1 % de ses parties contre ce répertoire.")).arg(Math.max(1, Math.round(100 * (root.spot.chance || 0)))) }
            Label {
                objectName: "beforeVerdict"; visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.correct ? root.p.good : root.p.bad
                text: root.correct ? qsTr("Juste !") : qsTr("Votre répertoire prévoit %1.").arg((root.spot.named || []).join(", "))
            }
            TButton { objectName: "beforeNext"; visible: root.answered; accent: true; text: root.at + 1 < root.spots.length ? qsTr("Suivante") : qsTr("Terminer"); onClicked: { root.picked = ""; ++root.at } }
            Label {
                objectName: "beforeEnd"; visible: root.over || !root.spots.length; Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: root.over ? qsTr("%1 sur %2 retrouvées. Bonne partie !").arg(root.found).arg(root.spots.length) : qsTr("Ce répertoire n’a pas encore de ligne que cet adversaire pourrait suivre.")
            }
            TButton { visible: root.over; text: qsTr("Recommencer"); onClicked: root.restart() }
        }
    }
}

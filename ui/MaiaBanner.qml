// SPDX-License-Identifier: AGPL-3.0-or-later
// Le bandeau d'une partie avec Maia : la pièce annoncée, celle à choisir, ou les coups restants.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Rectangle {
    id: root
    required property var backend
    readonly property var prefs: backend.preferences
    readonly property var game: backend.maiaGame
    objectName: "maiaBanner"; visible: !!game.kind
    implicitHeight: body.implicitHeight + 16; radius: 8; color: "transparent"; border.color: prefs.accentColor
    ColumnLayout {
        id: body
        x: 8; y: 8; width: parent.width - 16; spacing: 6
        Label {
            objectName: "maiaSays"; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold
            text: root.game.kind === "rehearse" ? root.backend.counted(qsTr("Répétition : encore %1 coup(s), puis le bilan.").arg(root.game.left))
                : root.game.kind === "hand" ? (root.game.piece ? qsTr("Maia dit : %1").arg(root.game.piece) : qsTr("Maia réfléchit…"))
                : root.game.pieces ? qsTr("Quelle pièce doit jouer ?") : qsTr("L’adversaire réfléchit…")
        }
        Flow {
            Layout.fillWidth: true; spacing: 6; visible: !!root.game.pieces
            Repeater {
                model: root.game.pieces || []
                TButton { required property var modelData; objectName: "brain_" + modelData.piece; text: modelData.name; onClicked: root.backend.choosePiece(modelData.piece) }
            }
        }
    }
}

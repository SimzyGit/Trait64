// SPDX-License-Identifier: AGPL-3.0-or-later
// Le bandeau d'une partie : la pièce que Maia annonce ou attend, les coups restants, à qui le
// tour en équipe, et la note du dernier coup quand on l'a demandée.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Rectangle {
    id: root
    required property var backend
    readonly property var prefs: backend.preferences
    readonly property var game: backend.maiaGame
    objectName: "maiaBanner"; visible: !!game.kind || turn !== "" || !!grade
    readonly property string turn: backend.state.teamTurn || ""
    property var grade: null
    readonly property bool playing: !!backend.state.playing
    onPlayingChanged: grade = null
    Connections { target: root.backend; function onMoveGraded(found) { root.grade = found } }
    implicitHeight: body.implicitHeight + 16; radius: 8; color: "transparent"; border.color: prefs.accentColor
    ColumnLayout {
        id: body
        x: 8; y: 8; width: parent.width - 16; spacing: 6
        Label { objectName: "teamTurn"; visible: root.turn !== ""; Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; font.weight: Font.DemiBold; text: qsTr("Au tour de %1").arg(root.turn) }
        RowLayout {
            objectName: "moveGrade"; visible: !!root.grade; spacing: 8
            readonly property int level: root.grade ? root.grade.grade : 0
            Rectangle { implicitWidth: 12; implicitHeight: 12; radius: 6; color: [root.prefs.bad, root.prefs.caution, root.prefs.good][parent.level] }
            Label { Layout.fillWidth: true; elide: Text.ElideRight; text: (root.grade ? root.grade.move + " : " : "") + [qsTr("mauvais coup"), qsTr("coup moyen"), qsTr("bon coup")][parent.level] }
        }
        Label {
            visible: !!root.game.kind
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

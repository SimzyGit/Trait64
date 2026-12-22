// SPDX-License-Identifier: AGPL-3.0-or-later
// La radiographie de la position, posée sur l'échiquier : cases faibles, colonnes ouvertes,
// contrôle du centre et pression autour des rois. Bleu pour ce qui touche les Blancs,
// orangé pour les Noirs, comme le reste de l'application le fait des deux camps.
import QtQuick
import QtQuick.Controls
Item {
    id: root
    property var backend
    property bool flipped: false
    readonly property real cell: width / 8
    readonly property var scan: { backend.state; return backend.radiography() }
    readonly property var tints: ({white: "#2f6fb0", black: "#c46a1c", open: "#3f8f5a"})
    Repeater {
        model: "abcdefgh".split("")
        Rectangle {
            required property string modelData
            required property int index
            readonly property string kind: root.scan.files[modelData] || ""
            visible: kind !== ""
            x: (root.flipped ? 7 - index : index) * root.cell + root.cell * .06; width: Math.max(2, root.cell * .045)
            height: root.height; color: root.tints[kind] || "transparent"; opacity: kind === "open" ? .85 : .5
        }
    }
    Repeater {
        model: Object.keys(root.scan.squares)
        Item {
            id: mark
            required property string modelData
            readonly property var info: root.scan.squares[modelData] || ({})
            readonly property int file: modelData.charCodeAt(0) - 97
            readonly property int rank: Number(modelData[1]) - 1
            readonly property color tint: root.tints[info.side] || "transparent"
            x: (root.flipped ? 7 - file : file) * root.cell; y: (root.flipped ? rank : 7 - rank) * root.cell
            width: root.cell; height: root.cell
            // Le roi : plus l'adversaire vise la case, plus elle rougit.
            Rectangle { anchors.fill: parent; visible: mark.info.kind === "king"; color: "#d0402f"
                opacity: Math.min(.55, .16 * (mark.info.side === "white" ? mark.info.black : mark.info.white)) }
            // Une case faible : un losange creux, aux couleurs du camp qui en souffre.
            Rectangle { anchors.centerIn: parent; visible: mark.info.kind === "weak"; width: root.cell * .42; height: width; rotation: 45
                color: Qt.rgba(mark.tint.r, mark.tint.g, mark.tint.b, .18); border.color: mark.tint; border.width: Math.max(2, root.cell * .04) }
            // Le centre : qui contrôle la case, et combien de fois.
            Rectangle {
                visible: mark.info.kind === "centre"; anchors.right: parent.right; anchors.bottom: parent.bottom
                width: count.implicitWidth + 6; height: count.implicitHeight + 1; radius: 2
                color: mark.info.white > mark.info.black ? root.tints.white : mark.info.black > mark.info.white ? root.tints.black : "#5d6670"
                Label { id: count; anchors.centerIn: parent; text: mark.info.white + "–" + mark.info.black; color: "#ffffff"; font.pixelSize: Math.max(8, root.cell * .19); font.weight: Font.DemiBold }
            }
        }
    }
}

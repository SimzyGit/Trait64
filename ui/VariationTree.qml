// SPDX-License-Identifier: AGPL-3.0-or-later
// L'arbre des variantes en dessin : la ligne principale en haut, chaque variante sur sa
// ligne, reliée au coup d'où elle part. Un clic sur un coup y amène l'échiquier.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property var tree: ({nodes: [], edges: [], columns: 0, rows: 0})
    readonly property int cellWidth: 74
    readonly property int cellHeight: 34
    title: qsTr("Arbre des variantes")
    anchors.centerIn: parent; modal: false; standardButtons: Dialog.Close
    width: Math.min(1100, parent.width - 32); height: Math.min(560, parent.height - 32)
    function refresh() { if (visible) tree = backend.variationTree() }
    onAboutToShow: tree = backend.variationTree()
    Connections {
        target: root.backend
        function onNotationChanged() { root.refresh() }
    }
    Connections {
        target: root.backend.state
        function onValueChanged(key) { if (key === "node") root.refresh() }
    }
    Label {
        visible: root.tree.nodes.length === 0; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.width - 32); wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; color: palette.placeholderText
        text: qsTr("Jouez quelques coups : l’arbre se dessine ici.")
    }
    Flickable {
        id: view
        anchors.fill: parent; clip: true
        contentWidth: root.tree.columns * root.cellWidth + 20; contentHeight: root.tree.rows * root.cellHeight + 20
        ScrollBar.horizontal: ScrollBar {}
        ScrollBar.vertical: ScrollBar {}
        Canvas {
            id: lines
            width: view.contentWidth; height: view.contentHeight
            property var edges: root.tree.edges
            onEdgesChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                ctx.strokeStyle = palette.mid
                ctx.lineWidth = 1.5
                for (const e of edges) {
                    // Du bord droit du parent au bord gauche de l'enfant, en équerre arrondie.
                    const x1 = e[0] * root.cellWidth + root.cellWidth - 6, y1 = e[1] * root.cellHeight + root.cellHeight / 2
                    const x2 = e[2] * root.cellWidth + 4, y2 = e[3] * root.cellHeight + root.cellHeight / 2
                    ctx.beginPath()
                    ctx.moveTo(x1, y1)
                    if (y1 === y2) ctx.lineTo(x2, y2)
                    else { const mid = (x1 + x2) / 2; ctx.bezierCurveTo(mid, y1, mid, y2, x2, y2) }
                    ctx.stroke()
                }
            }
        }
        Repeater {
            model: root.tree.nodes
            Rectangle {
                required property var modelData
                objectName: "treeNode" + modelData.id
                x: modelData.x * root.cellWidth + 4; y: modelData.y * root.cellHeight + 4
                width: root.cellWidth - 10; height: root.cellHeight - 8; radius: 8
                color: modelData.current ? palette.highlight : modelData.y === 0 ? palette.button : palette.alternateBase
                border.color: palette.mid
                Label {
                    anchors.centerIn: parent; width: parent.width - 6; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
                    text: modelData.text; font.pixelSize: Math.round(11 * controller.preferences.textScale); font.bold: modelData.y === 0
                    color: modelData.current ? palette.highlightedText : palette.windowText
                }
                MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: root.backend.navigate(modelData.id) }
            }
        }
    }
}

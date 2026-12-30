// SPDX-License-Identifier: AGPL-3.0-or-later
// Cartes de chaleur : sur quelles cases partent vos fautes, où vous perdez vos pièces,
// où votre roi se fait mater. Relevées à chaque bilan, couleur par couleur, l'échiquier
// vu de votre côté.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    property var heatmaps: ({})
    property real uiZoom: 1
    property bool white: true
    property string kind: "errors"
    readonly property var side: (white ? heatmaps.white : heatmaps.black) || ({})
    readonly property var grid: side[kind] || []
    readonly property int peak: Math.max(1, Math.max.apply(null, grid.length ? grid : [0]))
    readonly property int total: grid.reduce(function(sum, n) { return sum + n }, 0)
    spacing: 6
    visible: ((heatmaps.white || {}).games || 0) + ((heatmaps.black || {}).games || 0) > 0

    function squareName(index) { return "abcdefgh"[index % 8] + (Math.floor(index / 8) + 1) }
    // Les trois cases les plus touchées, pour le dire en mots et pas seulement en couleur.
    readonly property string hottest: {
        var order = []
        for (var i = 0; i < grid.length; ++i)
            if (grid[i] > 0)
                order.push(i)
        order.sort(function(a, b) { return grid[b] - grid[a] })
        return order.slice(0, 3).map(function(i) { return squareName(i) + " (" + grid[i] + ")" }).join(", ")
    }

    Label { text: qsTr("Cartes de chaleur"); font.bold: true }
    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
        TChip { objectName: "heatWhite"; text: qsTr("Avec les Blancs"); checked: root.white; onToggled: root.white = true }
        TChip { text: qsTr("Avec les Noirs"); checked: !root.white; onToggled: root.white = false }
        Item { width: 12; height: 1 }
        Repeater {
            model: [{key: "errors", label: qsTr("Mes fautes")}, {key: "losses", label: qsTr("Pièces perdues")},
                    {key: "mated", label: qsTr("Roi maté")}]
            TChip {
                required property var modelData
                objectName: "heat-" + modelData.key
                text: modelData.label; checked: root.kind === modelData.key; onToggled: root.kind = modelData.key
            }
        }
    }
    RowLayout {
        Layout.fillWidth: true; spacing: 14
        Grid {
            id: board
            objectName: "heatBoard"
            columns: 8
            readonly property real cell: Math.round(26 * root.uiZoom)
            Repeater {
                model: 64
                Rectangle {
                    required property int index
                    // Vu de son côté : avec les Noirs, h1 en haut à gauche.
                    readonly property int square: root.white ? (7 - Math.floor(index / 8)) * 8 + index % 8
                                                             : Math.floor(index / 8) * 8 + 7 - index % 8
                    readonly property int hits: (root.grid || [])[square] || 0
                    width: board.cell; height: board.cell
                    color: (Math.floor(square / 8) + square % 8) % 2 ? root.backend.preferences.boardLight
                                                                     : root.backend.preferences.boardDark
                    Rectangle {
                        anchors.fill: parent
                        color: "#d4442f"
                        opacity: parent.hits ? .18 + .72 * parent.hits / root.peak : 0
                    }
                    Label {
                        anchors.centerIn: parent; visible: parent.hits > 0
                        text: parent.hits; color: "white"; font.bold: true
                        font.pixelSize: Math.round(10 * root.uiZoom)
                    }
                    ToolTip.visible: hover.hovered && hits > 0
                    ToolTip.text: root.squareName(square) + " : " + hits
                    HoverHandler { id: hover }
                }
            }
        }
        Label {
            Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; wrapMode: Text.WordWrap
            text: (root.kind === "errors" ? qsTr("Case d’arrivée des coups qui vous ont coûté au moins 10 % de chances.")
                  : root.kind === "losses" ? qsTr("Cases où l’adversaire a pris une pièce juste après votre faute.")
                  : qsTr("Case de votre roi quand la partie s’est finie sur un mat."))
                  + "\n\n" + (root.total === 0 ? qsTr("Rien de relevé avec cette couleur.")
                                               : qsTr("Les plus touchées : %1.").arg(root.hottest))
                  + "\n" + controller.counted(qsTr("%1 partie(s) passée(s) au moteur ; un nouveau bilan ajoute les plus anciennes.").arg(root.side.games || 0))
        }
    }
}

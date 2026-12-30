// SPDX-License-Identifier: AGPL-3.0-or-later
// Une suite de coups dont chacun montre, au survol, la position où il mène.
import QtQuick
import QtQuick.Controls

Label {
    id: root
    property string fen   // la position de départ
    property string line  // les coups en UCI, dans l'ordre du texte
    property bool flipped: !!controller.preferences.flipped
    elide: Text.ElideRight
    // Le coup sous la souris : on mesure le texte mot à mot, les numéros ne comptent pas.
    readonly property int ply: {
        if (!hover.hovered || !line) return 0
        const x = hover.point.position.x
        const words = text.split(" ")
        let left = 0, count = 0
        for (const word of words) {
            if (!/^\d+[.…]*$/.test(word)) ++count
            left += metrics.advanceWidth(word + " ")
            if (x < left) return count
        }
        return 0
    }
    readonly property var shown: ply > 0 ? controller.lineFen(fen, line, ply) : ({})
    HoverHandler { id: hover }
    FontMetrics { id: metrics; font: root.font }
    ToolTip {
        id: tip
        visible: !!root.shown.fen
        delay: 150; padding: 6
        x: Math.max(0, Math.min(hover.point.position.x - width / 2, root.width - width))
        y: root.height + 6
        contentItem: MiniBoard {
            readonly property real side: Math.round(190 * controller.preferences.uiScale)
            implicitWidth: side; implicitHeight: side
            fen: root.shown.fen || ""
            lastMove: root.shown.uci || ""
            flipped: root.flipped
        }
    }
}

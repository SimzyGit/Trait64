// SPDX-License-Identifier: AGPL-3.0-or-later
// La position finale d'une partie, au survol prolongé de sa ligne : on la reconnaît d'un coup d'œil.
import QtQuick
import QtQuick.Controls

ToolTip {
    id: root
    property double gameId: 0
    property bool hovered: false
    property var last: ({})
    visible: hovered && gameId > 0
    delay: 650; padding: 6
    x: parent ? Math.max(0, parent.width / 2 - width / 2) : 0
    onAboutToShow: {
        const line = controller.gameLine(gameId)
        last = line.length ? line[line.length - 1] : ({})
    }
    contentItem: Column {
        spacing: 4
        MiniBoard {
            width: Math.round(170 * controller.preferences.uiScale); height: width
            fen: root.last.fen || ""; lastMove: root.last.uci || ""
        }
        Label { visible: root.text.length > 0; text: root.text; width: Math.round(170 * controller.preferences.uiScale); wrapMode: Text.WordWrap }
    }
}

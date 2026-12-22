// SPDX-License-Identifier: AGPL-3.0-or-later
// Gains des Blancs, nulles, gains des Noirs : une barre arrondie, chaque part écrite en
// pourcentage quand elle a la place, comme l'explorateur de Lichess.
import QtQuick

Item {
    id: root
    property real white: 0
    property real draw: 0
    property real black: 0
    property color line: "#c9ccd0"
    property real fontSize: 10
    readonly property real total: Math.max(1, white + draw + black)
    implicitHeight: Math.round(fontSize * 1.6)

    Rectangle {
        id: frame
        anchors.fill: parent
        radius: 3
        // Rien que des parties inachevées : une barre vide, et non une victoire des Noirs.
        color: root.white + root.draw + root.black > 0 ? "#2b2925" : "transparent"
        border.color: root.line
        clip: true
        Row {
            anchors.fill: parent
            anchors.margins: 1
            Repeater {
                model: [{share: root.white, fill: "#f4f1ea", ink: "#2b2925"},
                        {share: root.draw, fill: "#a19c91", ink: "#ffffff"},
                        {share: root.black, fill: "#2b2925", ink: "#f4f1ea"}]
                Rectangle {
                    required property var modelData
                    readonly property int percent: Math.round(100 * modelData.share / root.total)
                    width: parent.width * modelData.share / root.total
                    height: parent.height
                    color: modelData.fill
                    Text {
                        anchors.centerIn: parent
                        visible: parent.percent > 0 && parent.width > implicitWidth + 6
                        text: parent.percent + " %"
                        color: parent.modelData.ink
                        font.pixelSize: root.fontSize
                    }
                }
            }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Les lignes jouées dans une ouverture : chaque ligne suit les coups tant qu'assez de
// parties les partagent, avec sa part des parties, son score, et un clic pour l'ouvrir.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    property int profileIndex: -1 // < 0 : l'adversaire en préparation
    property string eco: ""
    signal opened()
    readonly property var lines: eco ? backend.openingLines(profileIndex, eco) : []
    spacing: 2
    Repeater {
        model: root.lines
        Rectangle {
            required property var modelData
            Layout.fillWidth: true; implicitHeight: row.implicitHeight + 8; radius: 4
            color: lineHover.hovered ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, .15) : "transparent"
            HoverHandler { id: lineHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: { root.backend.loadGameAtPly(modelData.example, modelData.ply); root.opened() } }
            ToolTip.visible: lineHover.hovered; ToolTip.delay: 600
            ToolTip.text: qsTr("Ouvrir une partie de cette ligne, à son dernier coup")
            RowLayout {
                id: row; anchors.fill: parent; anchors.leftMargin: 18; anchors.rightMargin: 4; spacing: 10
                Rectangle { width: 10; height: 10; radius: 4; border.width: 1; border.color: palette.mid
                            color: modelData.white ? "#f4f1ea" : "#3b3a36" }
                Label { text: modelData.text; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(12 * controller.preferences.textScale) }
                Label { text: controller.counted(qsTr("%1 partie(s) · %2 %").arg(modelData.games).arg(modelData.share))
                        color: palette.placeholderText; font.pixelSize: Math.round(11 * controller.preferences.textScale); Layout.preferredWidth: 120
                        horizontalAlignment: Text.AlignRight
                        ToolTip.visible: shareHover.hovered; ToolTip.text: qsTr("Part des parties jouées avec cette couleur dans l’ouverture")
                        HoverHandler { id: shareHover } }
                ProgressBar { from: 0; to: 100; value: Math.max(0, modelData.score); Layout.preferredWidth: 80 }
                Label { text: modelData.score < 0 ? "—" : modelData.score + " %"; Layout.preferredWidth: 44
                        horizontalAlignment: Text.AlignRight; font.pixelSize: Math.round(12 * controller.preferences.textScale) }
            }
        }
    }
    Label {
        visible: root.eco !== "" && root.lines.length === 0
        Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; leftPadding: 18
        text: qsTr("Pas assez de parties pour dégager une ligne.")
    }
}

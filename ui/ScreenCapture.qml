// SPDX-License-Identifier: AGPL-3.0-or-later
// L'image de l'écran, en plein écran : un clic sur un échiquier le lit, une zone tracée autour
// aussi. Échap referme.
import QtQuick
import QtQuick.Controls
import QtQuick.Window

Window {
    id: root
    required property var backend
    property int serial: 0
    property bool missed: false
    title: qsTr("Capture d’écran"); color: "black"
    function start() { missed = false; ++serial; showFullScreen(); requestActivate() }
    onClosing: backend.dropCapture()
    Connections {
        target: root.backend
        function onScreenRead(fen) {
            if (!root.visible) return
            if (fen) root.close(); else root.missed = true
        }
    }
    Item {
        id: sheet
        anchors.fill: parent; focus: true
        Keys.onEscapePressed: root.close()
        Image { id: shot; anchors.fill: parent; fillMode: Image.PreserveAspectFit; cache: false; source: root.serial ? "image://book/screen/" + root.serial : "" }
        Rectangle { anchors.fill: parent; color: "#40000000" }
        MouseArea {
            id: area
            readonly property real marginX: (width - shot.paintedWidth) / 2
            readonly property real marginY: (height - shot.paintedHeight) / 2
            property point from
            anchors.fill: parent; cursorShape: Qt.CrossCursor
            onPressed: mouse => { from = Qt.point(mouse.x, mouse.y); root.missed = false }
            onReleased: mouse => root.backend.readCapture((Math.min(from.x, mouse.x) - marginX) / shot.paintedWidth, (Math.min(from.y, mouse.y) - marginY) / shot.paintedHeight,
                                                          Math.abs(mouse.x - from.x) / shot.paintedWidth, Math.abs(mouse.y - from.y) / shot.paintedHeight)
        }
        Rectangle {
            visible: area.pressed; color: "#30ffffff"; border.color: "white"; border.width: 2
            x: Math.min(area.from.x, area.mouseX); y: Math.min(area.from.y, area.mouseY)
            width: Math.abs(area.mouseX - area.from.x); height: Math.abs(area.mouseY - area.from.y)
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter; y: 24; radius: 8; color: "#e0202020"
            width: hint.implicitWidth + 32; height: hint.implicitHeight + 20
            Label { id: hint; anchors.centerIn: parent; color: "white"; font.pixelSize: Math.round(15 * controller.preferences.textScale)
                text: root.missed ? qsTr("Pas d’échiquier lisible ici : tracez un cadre autour, ou Échap pour fermer.")
                                  : qsTr("Cliquez sur un échiquier, ou tracez un cadre autour. Échap pour fermer.") }
        }
    }
}

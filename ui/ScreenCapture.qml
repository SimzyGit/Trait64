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
    // Plusieurs échiquiers de suite, d'un même écran ou de plusieurs, pour une seule étude.
    property bool series: false
    property bool moves: false // on lit du texte, pas un échiquier
    property bool working: false
    property var kept: []
    signal nextScreen()
    signal gathered(var fens)
    signal movesRead(string text)
    function start() { missed = working = false; ++serial; showFullScreen(); requestActivate() }
    onClosing: backend.dropCapture()
    Connections {
        target: root.backend
        function onScreenRead(fen) {
            if (!root.visible) return
            if (!fen) { root.missed = true; return }
            if (root.series) root.kept = root.kept.concat([fen]); else root.close()
        }
        function onScreenText(text) {
            if (!root.visible) return
            root.working = false
            if (text.trim()) { root.close(); root.movesRead(text) } else root.missed = true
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
            onReleased: mouse => {
                const zone = [(Math.min(from.x, mouse.x) - marginX) / shot.paintedWidth, (Math.min(from.y, mouse.y) - marginY) / shot.paintedHeight,
                              Math.abs(mouse.x - from.x) / shot.paintedWidth, Math.abs(mouse.y - from.y) / shot.paintedHeight]
                if (!root.moves) root.backend.readCapture(...zone)
                else if (!root.working && zone[2] * shot.sourceSize.width > 30 && zone[3] * shot.sourceSize.height > 12) { root.working = true; root.backend.readCaptureText(...zone) }
            }
        }
        Rectangle {
            visible: area.pressed; color: "#30ffffff"; border.color: "white"; border.width: 2
            x: Math.min(area.from.x, area.mouseX); y: Math.min(area.from.y, area.mouseY)
            width: Math.abs(area.mouseX - area.from.x); height: Math.abs(area.mouseY - area.from.y)
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter; y: 24; radius: 8; color: "#e0202020"
            width: bar.implicitWidth + 32; height: bar.implicitHeight + 20
            Column { id: bar; anchors.centerIn: parent; spacing: 8
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 8
                TButton { objectName: "captureOne"; text: qsTr("Un échiquier"); accent: !root.series && !root.moves; onClicked: root.series = root.moves = root.missed = false }
                TButton { objectName: "captureSeries"; text: qsTr("Plusieurs, pour une étude"); accent: root.series; onClicked: { root.series = true; root.moves = root.missed = false } }
                TButton { objectName: "captureMoves"; visible: root.backend.canReadSheets(); text: qsTr("Une liste de coups"); accent: root.moves; onClicked: { root.moves = true; root.series = root.missed = false } }
            }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 8; visible: root.series
                TButton { text: qsTr("Écran suivant"); onClicked: { root.close(); again.start() }
                          ToolTip.visible: hovered; ToolTip.text: qsTr("Vous avez trois secondes pour afficher la suite.") }
                TButton { objectName: "captureStudy"; enabled: root.kept.length > 0; accent: true; text: qsTr("Créer l’étude (%1)").arg(root.kept.length)
                          onClicked: { const fens = root.kept; root.kept = []; root.close(); root.gathered(fens) } }
            }
            Label { id: hint; anchors.horizontalCenter: parent.horizontalCenter; color: "white"; font.pixelSize: Math.round(15 * controller.preferences.textScale)
                text: root.working ? qsTr("Lecture des coups…") : root.moves ? (root.missed ? qsTr("Aucun coup lisible ici : tracez un cadre autour de la liste.") : qsTr("Tracez un cadre autour de la liste de coups. Échap pour fermer.")) : root.missed ? qsTr("Pas d’échiquier lisible ici : tracez un cadre autour, ou Échap pour fermer.")
                                  : qsTr("Cliquez sur un échiquier, ou tracez un cadre autour. Échap pour fermer.") }
            }
        }
    }
    Timer { id: again; interval: 3000; onTriggered: root.nextScreen() }
}

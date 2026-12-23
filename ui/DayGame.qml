// SPDX-License-Identifier: AGPL-3.0-or-later
// La partie du jour : elle se rejoue en vignette, d'un toucher elle s'ouvre sur l'échiquier.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
RowLayout {
    id: root
    property var backend
    property var game: ({})
    property int ply: 0
    property real side: 150
    readonly property var fens: game.fens || []
    signal opened()
    visible: fens.length > 1
    spacing: 14
    function refresh() { const next = backend.gameOfTheDay(); if (next.id !== game.id) { game = next; ply = Math.min(24, (next.fens || []).length - 1) } }
    function open() { root.backend.loadGame(root.game.id); root.opened() }
    Component.onCompleted: refresh()
    Connections { target: root.backend; function onLibraryChanged() { Qt.callLater(root.refresh) } }
    Timer { id: play; interval: 800; repeat: true; running: false; onTriggered: if (root.ply < root.fens.length - 1) ++root.ply; else stop() }
    onVisibleChanged: if (!visible) play.stop()
    MiniBoard {
        Layout.preferredWidth: root.side; Layout.preferredHeight: root.side; Layout.alignment: Qt.AlignTop
        fen: root.fens[root.ply] || ""; lastMove: (root.game.moves || [])[root.ply] || ""
        TapHandler { onTapped: root.open() }
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 4
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight; font.weight: Font.DemiBold; text: (root.game.white || "?") + " – " + (root.game.black || "?") }
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight; color: root.backend.preferences.muted; text: [root.game.event, root.game.date, root.game.result].filter(Boolean).join(" · ") }
        Flow {
            Layout.fillWidth: true; Layout.topMargin: 4; spacing: 6
            TButton { text: "▶"; glyph: play.running ? "nav-pause" : "nav-play"; Accessible.name: play.running ? qsTr("Pause") : qsTr("Lecture"); onClicked: { if (play.running) play.stop(); else { if (root.ply >= root.fens.length - 1) root.ply = 0; play.start() } } }
            TButton { objectName: "openDayGame"; text: qsTr("Ouvrir"); onClicked: root.open() }
        }
    }
}

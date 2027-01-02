// SPDX-License-Identifier: AGPL-3.0-or-later
// La course aux puzzles à deux, sur le même écran : les mêmes positions pour chacun, et le
// premier arrivé au bout gagne. Posé entre les joueurs, le second échiquier se retourne.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    readonly property bool stacked: parent.height > parent.width
    property var puzzles: []
    property int winner: 0 // 1 ou 2
    readonly property bool running: puzzles.length > 0 && !winner
    PuzzleThemes { id: themes }
    title: qsTr("Duel sur le même écran")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(900, parent.width - 16); height: puzzles.length ? Math.min(760, parent.height - 16) : implicitHeight
    function begin() {
        puzzles = backend.homeworkPuzzles(themes.list[theme.currentIndex].tag, count.value, elo.value)
        winner = 0
        one.restart(); two.restart()
    }
    function finished(player) { if (!winner) winner = player }
    component Player: Item {
        id: side
        property int number
        property string name
        property int index: 0
        property int step: 0
        property int mistakes: 0
        property string fen
        property string last
        property bool missed: false
        readonly property var puzzle: root.puzzles[index] || null
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1; Layout.preferredHeight: 1
        rotation: root.stacked && facing.checked && number === 2 ? 180 : 0
        function restart() { index = 0; mistakes = 0; show() }
        function show() { step = 0; last = ""; missed = false; fen = puzzle ? puzzle.fen : "" }
        function play(move) {
            if (!root.running || !puzzle || missed) return
            // Une promotion se joue en dame, sauf quand la solution en veut une autre.
            const line = puzzle.solution.split(" "), wanted = line[step] || ""
            let answer = root.backend.homeworkMove(fen, puzzle.solution, step, wanted.startsWith(move) ? wanted : move)
            if (answer.ok === undefined) answer = root.backend.homeworkMove(fen, puzzle.solution, step, move + "q")
            if (answer.ok === undefined) return // un coup impossible
            if (!answer.ok) { ++mistakes; missed = true; penalty.restart(); return }
            fen = answer.fen; last = answer.last
            if (!answer.done) { step += 2; return }
            if (index + 1 >= root.puzzles.length) { ++index; root.finished(number); return }
            ++index; show()
        }
        // Une faute coûte trois secondes, et la position recommence.
        Timer { id: penalty; interval: 3000; onTriggered: side.show() }
        ColumnLayout {
            anchors.fill: parent; spacing: 4
            RowLayout {
                Layout.fillWidth: true
                Label { Layout.fillWidth: true; text: side.name; font.weight: Font.DemiBold; elide: Text.ElideRight; color: root.winner === side.number ? root.p.good : palette.text }
                Label { text: Math.min(side.index, root.puzzles.length) + " / " + root.puzzles.length + (side.mistakes ? " · " + root.backend.counted(qsTr("%1 faute(s)").arg(side.mistakes)) : "") }
            }
            Rectangle {
                Layout.fillWidth: true; implicitHeight: 5; radius: 2.5; color: root.p.line
                Rectangle { height: parent.height; radius: parent.radius; width: parent.width * side.index / Math.max(1, root.puzzles.length); color: side.number === 1 ? root.p.accentColor : root.p.good }
            }
            Item {
                id: room; Layout.fillWidth: true; Layout.fillHeight: true
                MoveBoard {
                    objectName: "duelBoard" + side.number
                    anchors.centerIn: parent; width: Math.max(80, Math.min(room.width, room.height)); height: width
                    fen: side.fen; lastMove: side.last; opacity: side.missed ? .45 : 1
                    flipped: side.puzzle ? side.puzzle.fen.split(" ")[1] === "b" : false
                    interactive: root.running && !side.missed; onMoved: move => side.play(move)
                }
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TComboBox { id: theme; width: 190 * root.p.uiScale; translateOptions: false; Accessible.name: qsTr("Thème"); model: themes.list.map(t => t.label) }
            Label { text: qsTr("Puzzles"); height: count.height; verticalAlignment: Text.AlignVCenter; color: root.p.muted }
            TSpinBox { id: count; Accessible.name: qsTr("Nombre de puzzles"); from: 3; to: 30; value: 8 }
            Label { text: qsTr("Elo"); height: count.height; verticalAlignment: Text.AlignVCenter; color: root.p.muted }
            TSpinBox { id: elo; Accessible.name: qsTr("Elo"); from: 600; to: 2800; stepSize: 100; value: 1200 }
            TCheckBox { id: facing; visible: root.stacked; text: qsTr("Face à face"); checked: true }
            TButton { objectName: "duelStart"; accent: !root.running; text: root.puzzles.length ? qsTr("Recommencer") : qsTr("Commencer"); onClicked: root.begin() }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; visible: text !== ""; color: root.winner ? root.p.good : palette.placeholderText; font.weight: root.winner ? Font.DemiBold : Font.Normal
            text: root.winner ? qsTr("%1 gagne la course !").arg(root.winner === 1 ? one.name : two.name)
                : root.running ? "" : qsTr("Les mêmes puzzles pour les deux joueurs. Une faute coûte trois secondes ; le premier au bout gagne. Il faut des puzzles sur l’appareil.")
        }
        GridLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; columns: root.stacked ? 1 : 2; columnSpacing: 20; rowSpacing: 12
            visible: root.puzzles.length > 0
            // En haut, le joueur d'en face.
            Player { id: two; number: 2; name: qsTr("Joueur 2") }
            Player { id: one; number: 1; name: qsTr("Joueur 1") }
        }
        Item { Layout.fillHeight: true; visible: !root.puzzles.length }
    }
}

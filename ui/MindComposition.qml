// SPDX-License-Identifier: AGPL-3.0-or-later
// Les problèmes de composition : mat direct, mat aidé où l'on joue les deux camps, mat inverse où
// les Blancs se font mater. Un solveur vérifie chaque coup et répond pour les Noirs.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    property var host
    property var quiz: ({})
    property string fen: ""
    property var played: []
    property int movesLeft: 0
    property string state_: "" // « going », « solved », « failed », « refuted »
    property string last: ""
    property bool shown: false
    property string promoting: ""
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: state_ === "solved" || shown
    readonly property string kind: quiz.stipulation || "#2"
    readonly property bool help: kind[0] === "h"
    readonly property string task: help ? qsTr("Mat aidé en %1 : Blancs et Noirs collaborent pour mater le roi noir. Les Noirs commencent, et vous jouez les deux camps.").arg(quiz.moves)
                                 : kind[0] === "s" ? qsTr("Mat inverse en %1 : les Blancs jouent et forcent les Noirs à les mater, malgré eux.").arg(quiz.moves)
                                 : qsTr("Les Blancs jouent et matent en %1 coups, quoi que fassent les Noirs.").arg(quiz.moves)
    function restart() { fen = quiz.fen || ""; played = []; movesLeft = quiz.moves || 0; state_ = "going"; last = ""; promoting = "" }
    function next() { shown = false; quiz = host.backend.compositionQuiz(host.level); restart() }
    function play(move) {
        const cells = board.cells, index = "abcdefgh".indexOf(move[0]) + 8 * (8 - Number(move[1]))
        if (move.length === 4 && (cells[index] || "")[1] === "P" && (move[3] === "8" || move[3] === "1")) { promoting = move; return }
        promoting = ""
        const white = fen.split(" ")[1] === "w", r = host.backend.compositionMove(fen, move, kind, movesLeft)
        if (r.state === "illegal") return
        played = played.concat(r.reply ? [r.san, r.reply] : [r.san]); last = r.replyUci || move; fen = r.fen
        if (white) movesLeft--
        state_ = r.state
        if (state_ === "solved" && !shown) host.judged(1)
    }
    MoveBoard {
        id: board
        objectName: "compositionBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.fen; lastMove: root.last; interactive: root.ready && root.state_ === "going" && !root.promoting
        onMoved: move => root.play(move)
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; font.bold: true; text: root.ready ? root.task : "" }
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: root.quiz.source ? root.quiz.source : qsTr("Composé et vérifié par l’ordinateur.") }
        Flow {
            visible: root.promoting !== ""; Layout.fillWidth: true; spacing: 6
            Repeater {
                model: ["q", "r", "b", "n"]
                TButton {
                    required property string modelData
                    implicitWidth: 48; implicitHeight: 48
                    contentItem: Piece { code: (root.fen.split(" ")[1] === "b" ? "b" : "w") + parent.modelData.toUpperCase(); width: 36; height: 36 }
                    Accessible.name: root.host.pieceName("w" + modelData.toUpperCase())
                    onClicked: root.play(root.promoting + modelData)
                }
            }
        }
        Label { objectName: "compositionLine"; visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: root.host.moveText({moves: root.played, firstMove: 1, whiteFirst: !root.help}) }
        Label { objectName: "compositionVerdict"; visible: root.state_ !== "going"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.state_ === "solved" ? controller.preferences.good : controller.preferences.bad
                text: root.state_ === "solved" ? qsTr("Résolu !") : root.state_ === "refuted" ? qsTr("Les Noirs ont une parade : %1.").arg(root.played[root.played.length - 1] || "") : qsTr("Il n’y a pas mat dans le nombre de coups demandé.") }
        Label { visible: root.shown; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.shown ? qsTr("La solution : %1").arg(root.host.backend.compositionSolution(root.quiz.fen, root.kind)) : "" }
        Flow {
            Layout.fillWidth: true; spacing: 8
            TButton { objectName: "compositionAgain"; visible: root.played.length > 0 && root.state_ !== "solved"; text: qsTr("Reprendre au début"); onClicked: root.restart() }
            TButton { visible: root.ready && !root.answered; flat: true; text: qsTr("Voir la solution"); onClicked: { root.shown = true; root.host.judged(0) } }
        }
    }
}

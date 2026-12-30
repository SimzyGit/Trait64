// SPDX-License-Identifier: AGPL-3.0-or-later
// Trouver la menace : la position d'un problème, mais c'est à l'autre camp de jouer. On montre
// en douze secondes, case de départ puis case d'arrivée, le coup que l'adversaire prépare.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GridLayout {
    id: root
    property var host
    property var quiz: ({})
    property string from: ""
    property string picked: ""
    property real remaining: 12
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: picked !== ""
    readonly property string answer: (quiz.answer || "").substring(0, 4)
    readonly property bool found: picked === answer
    readonly property bool black: (quiz.fen || "").split(" ")[1] === "b"
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    function next() { picked = ""; from = ""; remaining = 12; quiz = host.backend.threatQuiz() }
    function show(move) { if (answered || !ready) return; picked = move; from = ""; host.judged(move === answer ? 1 : 0) }
    Timer {
        running: root.ready && !root.answered && root.visible && root.host && root.host.visible; repeat: true; interval: 100
        onTriggered: { root.remaining -= .1; if (root.remaining <= 0) root.show("-") }
    }
    MiniBoard {
        objectName: "threatBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; flipped: !!root.quiz.flipped
        interactive: root.ready && !root.answered
        arrow: root.answered ? root.answer : ""
        marks: root.from ? ({[root.from]: controller.preferences.good}) : root.answered && root.picked !== "-" && !root.found
               ? ({[root.picked.substring(0, 2)]: controller.preferences.bad, [root.picked.substring(2, 4)]: controller.preferences.bad}) : ({})
        onSquareClicked: square => {
            const index = "abcdefgh".indexOf(square[0]) + 8 * (8 - Number(square[1]))
            if ((cells[index] || "")[0] === (root.black ? "w" : "b")) root.from = square
            else if (root.from) root.show(root.from + square)
        }
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 8
        Label { font.bold: true; text: root.black ? qsTr("Vous avez les Noirs, et c’est à vous.") : qsTr("Vous avez les Blancs, et c’est à vous.") }
        Label { visible: !root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Quelle est la menace ? Touchez la pièce adverse, puis la case où elle ira.") }
        ProgressBar { Layout.fillWidth: true; value: Math.max(0, root.remaining / 12); visible: root.ready && !root.answered }
        Label { objectName: "threatVerdict"; visible: root.answered; font.bold: true; color: root.found ? controller.preferences.good : controller.preferences.bad; text: root.found ? qsTr("Juste !") : root.picked === "-" ? qsTr("Trop tard.") : qsTr("Non.") }
        Label { visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("La menace : %1").arg(root.quiz.line || "") }
    }
}

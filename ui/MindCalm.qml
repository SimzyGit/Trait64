// SPDX-License-Identifier: AGPL-3.0-or-later
// Tactique ou coup calme : une fois sur deux il y a un coup gagnant, l'autre fois rien. On
// joue le coup sur l'échiquier, ou l'on dit qu'il n'y a rien à trouver, comme en partie.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10
    property var host
    property var quiz: ({})
    property string from: ""
    property string picked: "" // le coup joué, « calm », ou vide tant qu'on cherche
    property bool waiting: false
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: ready && !waiting && picked !== ""
    readonly property bool correct: quiz.tactic ? picked === (quiz.answer || "").substring(0, 4) : picked === "calm"
    readonly property bool black: (quiz.fen || "").split(" ")[1] === "b"
    columnSpacing: 16
    function next() { if (waiting) return; waiting = true; host.backend.requestDrill("calm") }
    function answer(value) { if (picked !== "" || waiting) return; picked = value; from = ""; host.judged(correct) }
    Connections {
        target: root.host ? root.host.backend : null
        function onDrillReady(drill) { if (!root.waiting) return; root.waiting = false; if (drill.kind === "calm") { root.picked = ""; root.from = ""; root.quiz = drill } }
    }
    MiniBoard {
        id: board
        objectName: "calmBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; flipped: root.black; opacity: root.waiting ? .4 : 1
        interactive: root.ready && !root.waiting && !root.answered
        lastMove: root.answered && root.quiz.tactic ? root.quiz.answer : ""
        marks: root.from ? ({[root.from]: controller.preferences.good}) : root.answered && root.picked !== "calm" && !root.correct
               ? ({[root.picked.substring(0, 2)]: controller.preferences.bad, [root.picked.substring(2, 4)]: controller.preferences.bad}) : ({})
        onSquareClicked: square => {
            const index = "abcdefgh".indexOf(square[0]) + 8 * (8 - Number(square[1]))
            if ((cells[index] || "")[0] === (root.black ? "b" : "w")) root.from = square
            else if (root.from) root.answer(root.from + square)
        }
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
        Label { font.bold: true; text: root.black ? qsTr("Trait aux Noirs") : qsTr("Trait aux Blancs") }
        Label { visible: !root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Y a-t-il un coup gagnant ? Jouez-le, ou passez.") }
        TButton { objectName: "calmNothing"; visible: !root.answered; enabled: !root.waiting; text: qsTr("Rien à trouver : un coup calme suffit"); onClicked: root.answer("calm") }
        Label {
            objectName: "calmVerdict"; visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.correct ? controller.preferences.good : controller.preferences.bad
            text: root.correct ? qsTr("Juste !") : root.quiz.tactic && root.picked === "calm" ? qsTr("Il y avait une tactique.") : root.quiz.tactic ? qsTr("Il y avait mieux.") : qsTr("Il n’y avait rien de forcé ici : la position est calme.")
        }
        Label { visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.quiz.tactic ? qsTr("La suite : %1").arg(root.quiz.line || "") : qsTr("Le moteur : %1 — %2").arg(root.quiz.eval || "").arg(root.quiz.line || "") }
    }
}

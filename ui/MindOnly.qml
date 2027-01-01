// SPDX-License-Identifier: AGPL-3.0-or-later
// Sous pression, un seul coup tient : le trouver, comme en partie, sans que rien ne l'annonce.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    property var host
    property var quiz: ({})
    property string picked: ""
    property bool waiting: false
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: ready && !waiting && picked !== ""
    readonly property bool correct: picked === (quiz.answer || "").substring(0, 4)
    function next() { if (waiting) return; waiting = true; host.backend.requestDrill("only") }
    Connections {
        target: root.host ? root.host.backend : null
        function onDrillReady(drill) { if (!root.waiting) return; root.waiting = false; if (drill.kind === "only") { root.picked = ""; root.quiz = drill } }
    }
    MoveBoard {
        objectName: "onlyBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; flipped: black; opacity: root.waiting ? .4 : 1
        interactive: root.ready && !root.waiting && !root.answered
        arrow: root.answered ? root.quiz.answer || "" : ""
        wrong: root.answered && !root.correct ? root.picked : ""
        onMoved: move => { root.picked = move; root.host.judged(root.correct) }
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
        Label { font.bold: true; text: (root.quiz.fen || "").split(" ")[1] === "b" ? qsTr("Trait aux Noirs") : qsTr("Trait aux Blancs") }
        Label { visible: !root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Un seul coup tient la position, tous les autres perdent. Jouez-le sur l’échiquier.") }
        Label { objectName: "onlyVerdict"; visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.correct ? controller.preferences.good : controller.preferences.bad
                text: root.correct ? qsTr("Juste !") : root.quiz.other ? qsTr("Ce coup perd : même le deuxième choix laisse %1.").arg(root.quiz.other) : qsTr("Ce coup perd.") }
        Label { visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("La suite : %1").arg(root.quiz.line || "") }
    }
}

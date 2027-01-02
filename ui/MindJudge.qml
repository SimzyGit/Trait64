// SPDX-License-Identifier: AGPL-3.0-or-later
// Juger la position : qui est mieux, et de combien ? Une réponse voisine de la bonne compte
// pour un demi-point ; le moteur montre ensuite sa note et sa suite.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10
    property var host
    property var quiz: ({})
    property int picked: 9 // de −2 (les Noirs gagnent) à 2 ; 9 tant qu'on cherche
    property bool waiting: false
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: ready && !waiting && picked !== 9
    readonly property int distance: Math.abs(picked - (quiz.answer || 0))
    readonly property var choices: [qsTr("Les Blancs gagnent"), qsTr("Les Blancs sont mieux"), qsTr("Égalité"), qsTr("Les Noirs sont mieux"), qsTr("Les Noirs gagnent")]
    columnSpacing: 16
    // Juger d'instinct : la position s'efface au bout du temps choisi, et l'on répond de mémoire.
    readonly property int limit: [0, 15, 5][clock.currentIndex]
    property int seconds: 0
    readonly property bool hidden: limit > 0 && seconds === 0 && ready && !answered && !waiting
    Timer { interval: 1000; repeat: true; running: root.seconds > 0 && !root.answered && root.visible; onTriggered: --root.seconds }
    function next() { if (waiting) return; waiting = true; host.backend.requestDrill("judge") }
    function answer(value) { if (picked !== 9) return; picked = value; host.judged(distance === 0 ? 1 : distance === 1 ? .5 : 0) }
    Connections {
        target: root.host ? root.host.backend : null
        function onDrillReady(drill) { if (!root.waiting) return; root.waiting = false; if (drill.kind === "judge") { root.picked = 9; root.quiz = drill; root.seconds = root.limit } }
    }
    MiniBoard {
        objectName: "judgeBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; opacity: root.hidden ? 0 : root.waiting ? .4 : 1
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 8
        RowLayout {
            Label { text: qsTr("Temps") }
            TComboBox { id: clock; objectName: "judgeClock"; translateOptions: false; Accessible.name: qsTr("Temps"); model: [qsTr("Sans limite"), qsTr("15 secondes"), qsTr("5 secondes")]; onActivated: root.seconds = root.answered ? 0 : root.limit }
            Label { visible: root.seconds > 0 && !root.answered; text: root.seconds; font.weight: Font.DemiBold; color: root.seconds < 4 ? controller.preferences.caution : palette.text }
            Label { visible: root.hidden; text: qsTr("Votre impression ?"); color: palette.placeholderText }
        }
        Label { font.bold: true; text: (root.quiz.fen || "").split(" ")[1] === "b" ? qsTr("Trait aux Noirs") : qsTr("Trait aux Blancs") }
        Rows {
            model: root.choices
            TButton {
                required property string modelData
                required property int index
                readonly property int value: 2 - index
                objectName: "judge" + index; Layout.fillWidth: true; text: modelData
                enabled: !root.waiting && root.picked === 9; accent: root.answered && value === root.quiz.answer
                onClicked: root.answer(value)
            }
        }
        Label {
            objectName: "judgeVerdict"; visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap
            color: root.distance === 0 ? controller.preferences.good : root.distance === 1 ? controller.preferences.caution : controller.preferences.bad
            text: root.distance === 0 ? qsTr("Juste !") : root.distance === 1 ? qsTr("Presque : la bonne réponse est juste à côté.") : qsTr("Non.")
        }
        Label { visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Le moteur : %1 — %2").arg(root.quiz.eval || "").arg(root.quiz.line || "") }
    }
}

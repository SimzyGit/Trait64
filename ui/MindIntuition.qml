// SPDX-License-Identifier: AGPL-3.0-or-later
// L'intuition : deux coups, dix secondes, un seul gagne. On répond avant de calculer.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GridLayout {
    id: root
    property var host
    property var quiz: ({})
    property string picked: ""
    property real remaining: 10
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: picked !== ""
    readonly property bool found: picked === quiz.answer
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    function next() { picked = ""; remaining = 10; quiz = host.backend.intuitionQuiz() }
    function answer(uci) { if (answered || !ready) return; picked = uci; host.judged(uci === quiz.answer ? 1 : 0) }
    Timer {
        running: root.ready && !root.answered && root.visible && root.host && root.host.visible; repeat: true; interval: 100
        onTriggered: { root.remaining -= .1; if (root.remaining <= 0) root.answer("-") }
    }
    MiniBoard {
        objectName: "intuitionBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; flipped: !!root.quiz.flipped
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 8
        Label { font.bold: true; text: (root.quiz.fen || "").split(" ")[1] === "b" ? qsTr("Trait aux Noirs") : qsTr("Trait aux Blancs") }
        ProgressBar { Layout.fillWidth: true; value: Math.max(0, root.remaining / 10); visible: root.ready && !root.answered }
        Repeater {
            model: root.quiz.choices || []
            TButton {
                required property var modelData
                required property int index
                objectName: "intuition" + index; Layout.fillWidth: true; text: modelData.san
                enabled: !root.answered; accent: root.answered && modelData.uci === root.quiz.answer
                onClicked: root.answer(modelData.uci)
            }
        }
        Label { objectName: "intuitionVerdict"; visible: root.answered; font.bold: true; color: root.found ? controller.preferences.good : controller.preferences.bad; text: root.found ? qsTr("Juste !") : root.picked === "-" ? qsTr("Trop tard.") : qsTr("Non.") }
        Label { visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.quiz.line || "" }
    }
}

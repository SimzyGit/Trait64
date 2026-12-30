// SPDX-License-Identifier: AGPL-3.0-or-later
// Puzzle à distance : on ne voit que la position d'avant ; les coups écrits mènent au puzzle,
// et la solution se tape sans l'avoir vu.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10
    property var host
    property var quiz: ({})
    property bool answered: false
    property bool correct: false
    property bool unread: false // le coup tapé ne se lit pas
    readonly property bool ready: !!quiz.fen
    columnSpacing: 16
    function next() { answered = false; correct = false; unread = false; typed.text = ""; quiz = host.backend.stepsQuiz(host.level); typed.forceActiveFocus() }
    function check(give) {
        if (answered || !ready) return
        const verdict = give ? 0 : host.backend.judgeTyped(quiz.target, typed.text, quiz.answer)
        unread = verdict < 0
        if (unread) return
        correct = verdict === 1; answered = true
        host.judged(correct)
    }
    MiniBoard {
        objectName: "stepsBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: (root.answered ? root.quiz.target : root.quiz.fen) || ""; flipped: !!root.quiz.flipped
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10; visible: root.ready
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(17 * controller.preferences.textScale); text: root.host.moveText(root.quiz) }
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; font.bold: true
                text: root.quiz.flipped ? qsTr("Après ces coups, trouvez le meilleur coup des Noirs.") : qsTr("Après ces coups, trouvez le meilleur coup des Blancs.") }
        RowLayout {
            visible: !root.answered; spacing: 8
            TTextField { id: typed; objectName: "stepsTyped"; Layout.preferredWidth: 140; placeholderText: qsTr("Votre coup"); onAccepted: root.check(false) }
            TButton { objectName: "stepsCheck"; text: qsTr("Vérifier"); accent: true; enabled: typed.text.trim() !== ""; onClicked: root.check(false) }
            TButton { text: qsTr("Voir la solution"); onClicked: root.check(true) }
        }
        Label { visible: root.unread; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: controller.preferences.bad; text: qsTr("Ce coup ne se joue pas dans la position d’arrivée, ou plusieurs pièces le peuvent.") }
        Label {
            visible: root.answered; objectName: "stepsVerdict"; Layout.fillWidth: true; wrapMode: Text.WordWrap
            color: root.correct ? controller.preferences.good : controller.preferences.bad
            text: (root.correct ? qsTr("Juste !") : qsTr("Non.")) + " " + qsTr("La suite : %1").arg(root.quiz.line || "")
        }
    }
}

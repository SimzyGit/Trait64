// SPDX-License-Identifier: AGPL-3.0-or-later
// Mat en un et demi : trouver le coup après lequel chaque défense se fait mater. La réponse
// montre le filet entier, défense par défense.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    property var host
    property var quiz: ({})
    property string picked: ""
    property var net: []
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: ready && picked !== ""
    readonly property string key: (quiz.answers || []).find(a => a.substring(0, 4) === picked) || ""
    readonly property bool correct: key !== ""
    readonly property var flaw: net.find(n => !n.mate) || null
    function next() { picked = ""; net = []; quiz = host.backend.mateNetQuiz() }
    function play(move) {
        picked = move
        // Le coup choisi s'il est jouable ; sinon le bon, pour montrer ce qu'il fallait voir.
        const own = correct ? key : host.backend.homeworkTargets(quiz.fen, move).find(u => u.substring(0, 4) === move)
        net = host.backend.mateNet(quiz.fen, own || quiz.answers[0])
        host.judged(correct)
    }
    MoveBoard {
        objectName: "netBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; flipped: !!root.quiz.flipped; interactive: root.ready && !root.answered
        arrow: root.answered ? (root.correct ? root.key : root.quiz.answers[0]) : ""; wrong: root.answered && !root.correct ? root.picked : ""
        onMoved: move => root.play(move)
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 8
        Label { font.bold: true; text: root.quiz.flipped ? qsTr("Trait aux Noirs") : qsTr("Trait aux Blancs") }
        Label { visible: !root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Jouez le coup après lequel il y a mat au suivant, quoi que réponde l’adversaire.") }
        Label { objectName: "netVerdict"; visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.bold: true; color: root.correct ? controller.preferences.good : controller.preferences.bad
                text: root.correct ? qsTr("Juste !") : root.flaw ? qsTr("Non : %1 échappe au mat.").arg(root.flaw.reply) : qsTr("Non.") }
        ScrollView {
            visible: root.correct; Layout.fillWidth: true; Layout.preferredHeight: Math.min(contentHeight, root.host.boardSize * .6); contentWidth: availableWidth; clip: true
            Column { spacing: 3; Repeater { model: root.correct ? root.net : []; Label { required property var modelData; text: modelData.reply + "  →  " + modelData.mate } } }
        }
    }
}

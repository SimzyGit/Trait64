// SPDX-License-Identifier: AGPL-3.0-or-later
// Une position au hasard dans ses répertoires, sans date ni ordre : sait-on encore la jouer
// quand on ne s'y attend pas ? Rien n'est compté dans les révisions.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property var quiz: ({})
    property bool waiting: false
    property string answer: "" // le coup proposé, « e2e4 »
    property int asked: 0
    property int found: 0
    readonly property bool answered: answer !== ""
    readonly property bool right: answered && (quiz.answers || []).some(a => a.uci.startsWith(answer))
    signal positionOpened()
    title: qsTr("Test surprise")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(420, parent.width - 24)
    function ask() { asked = 0; found = 0; open(); next() }
    function next() { waiting = true; answer = ""; backend.requestSurprise() }
    function propose(move) { if (answered || waiting) return; answer = move; ++asked; if (right) ++found }
    Connections {
        target: root.backend; enabled: root.visible
        function onSurpriseReady(position) { root.waiting = false; root.quiz = position }
    }
    ColumnLayout {
        width: parent.width; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; visible: !root.waiting && !root.quiz.fen
            text: qsTr("Aucune position à demander : ajoutez d’abord quelques lignes à un répertoire.")
        }
        MoveBoard {
            objectName: "surpriseBoard"; visible: !!root.quiz.fen
            Layout.alignment: Qt.AlignHCenter; Layout.preferredWidth: Math.min(360, root.availableWidth); Layout.preferredHeight: Layout.preferredWidth
            fen: root.quiz.fen || ""; flipped: root.quiz.white === false; opacity: root.waiting ? .4 : 1
            interactive: !root.answered && !root.waiting
            wrong: root.answered && !root.right ? root.answer : ""
            arrows: root.answered ? (root.quiz.answers || []).map(a => ({move: a.uci, color: prefs.good})) : []
            onMoved: move => root.propose(move)
        }
        Label {
            objectName: "surpriseVerdict"; visible: !!root.quiz.fen; Layout.fillWidth: true; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
            color: !root.answered ? palette.text : root.right ? controller.preferences.good : controller.preferences.bad
            text: !root.answered ? qsTr("Quel coup avez-vous préparé ici ?")
                : (root.right ? qsTr("Juste !") : qsTr("Non.")) + " " + qsTr("Votre répertoire joue %1.").arg(root.quiz.answers.map(a => a.san).join(qsTr(" ou ")))
        }
        Label {
            visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; color: palette.placeholderText; textFormat: Text.PlainText
            text: [root.quiz.name, root.quiz.opening, root.asked > 1 ? qsTr("%1 sur %2").arg(root.found).arg(root.asked) : ""].filter(t => t).join(" · ")
        }
        Flow {
            visible: !!root.quiz.fen; Layout.alignment: Qt.AlignHCenter; spacing: 8
            TButton { text: qsTr("Je ne sais plus"); visible: !root.answered; enabled: !root.waiting; onClicked: root.propose("0000") }
            TButton { objectName: "surpriseNext"; accent: true; text: qsTr("Une autre"); visible: root.answered; onClicked: root.next() }
            TButton { text: qsTr("Ouvrir la position"); visible: root.answered; onClicked: { root.backend.openRepertoirePosition(root.quiz.id, root.quiz.fen); root.close(); root.positionOpened() } }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Nommer l'ouverture : une position du catalogue, quatre noms. La série compte les bonnes
// réponses d'affilée.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property var question: ({})
    property string answer: ""
    property int streak: 0
    property int found: 0
    property int asked: 0
    signal explore(string fen)
    title: qsTr("Quelle est cette ouverture ?")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(460, parent.width - 32); height: Math.min(720, parent.height - 32)
    function next() { answer = ""; question = root.backend.openingQuiz() }
    function choose(name) {
        if (answer) return
        answer = name; ++asked
        if (name === question.name) { ++found; ++streak } else streak = 0
    }
    onAboutToShow: { streak = found = asked = 0; next() }
    ScrollView {
        id: page
        anchors.fill: parent; contentWidth: availableWidth; clip: true
        ColumnLayout {
            width: page.availableWidth; spacing: 10
            Item {
                Layout.fillWidth: true; Layout.preferredHeight: Math.min(width, root.height * .46)
                MiniBoard { anchors.horizontalCenter: parent.horizontalCenter; width: parent.height; height: width; fen: root.question.fen || ""; flipped: (root.question.fen || "").split(" ")[1] === "b" }
            }
            Repeater {
                model: (root.question.choices || []).length
                TButton {
                    required property int index
                    readonly property string modelData: root.question.choices[index] || ""
                    objectName: "openingChoice"
                    Layout.fillWidth: true; text: modelData
                    readonly property bool good: !!root.answer && modelData === root.question.name
                    readonly property bool wrong: root.answer === modelData && !good
                    accent: good || wrong; accentColor: good ? "#2e7d4f" : wrong ? "#b3402f" : root.accent
                    onClicked: root.choose(modelData)
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.appearance.muted; text: root.asked ? qsTr("%1 sur %2 · série de %3").arg(root.found).arg(root.asked).arg(root.streak) : qsTr("Les réponses sont proches : regardez les pions.") }
                TButton { visible: !!root.answer; text: qsTr("Explorer"); onClicked: { root.close(); root.explore(root.question.fen) } }
                TButton { objectName: "openingNext"; visible: !!root.answer; accent: true; text: qsTr("Suivante"); onClicked: root.next() }
            }
        }
    }
}

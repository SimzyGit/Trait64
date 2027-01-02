// SPDX-License-Identifier: AGPL-3.0-or-later
// Le rapport d'un problème : ce que l'on raconte, ce que le logiciel y ajoute, relu et modifiable
// avant d'être copié, enregistré ou ouvert sur GitHub. Trait64 n'envoie rien de lui-même.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    readonly property string report: text.text
    readonly property bool phone: Qt.platform.os === "android"
    signal saveWanted()
    function rewrite() { text.text = backend.problemReport(story.text) }
    title: qsTr("Signaler un problème")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(700, parent.width - 24); height: Math.min(680, parent.height - 24)
    onOpened: {story.clear(); rewrite(); story.forceActiveFocus()}
    ColumnLayout {
        anchors.fill: parent; spacing: 8
        Label {text: qsTr("Que faisiez-vous, et que s’est-il passé ?"); font.bold: true; Layout.fillWidth: true; wrapMode: Text.WordWrap}
        ScrollView {
            Layout.fillWidth: true; Layout.preferredHeight: 90 * root.p.uiScale
            TTextArea {id: story; objectName: "problemStory"; wrapMode: TextEdit.Wrap; placeholderText: qsTr("J’ai ouvert…, cliqué sur…, et…"); onTextChanged: later.restart()}
        }
        Timer {id: later; interval: 300; onTriggered: root.rewrite()}
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
            text: qsTr("Voici le rapport entier : relisez-le, retirez ce que vous voulez. Vos noms, vos comptes et vos dossiers n’y sont pas. Rien ne part sans vous.")
        }
        ScrollView {
            Layout.fillWidth: true; Layout.fillHeight: true
            TTextArea {id: text; objectName: "problemReport"; wrapMode: TextEdit.WrapAnywhere; textFormat: TextEdit.PlainText; font.family: "monospace"; Accessible.name: qsTr("Le rapport")}
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TButton {
                objectName: "problemSend"; accent: true; text: qsTr("Ouvrir GitHub avec ce rapport")
                onClicked: {text.selectAll(); text.copy(); text.deselect(); root.backend.openLink(root.backend.problemUrl(root.report)); root.backend.message(qsTr("Rapport copié : collez-le s’il n’est pas entier dans la page."), false)}
            }
            TButton {text: qsTr("Copier"); onClicked: {text.selectAll(); text.copy(); text.deselect(); root.backend.message(qsTr("Rapport copié."), false)}}
            TButton {visible: !root.phone; text: qsTr("Enregistrer…"); onClicked: root.saveWanted()}
        }
    }
}

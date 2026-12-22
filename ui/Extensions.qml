// SPDX-License-Identifier: AGPL-3.0-or-later
// Les extensions écrites par les utilisateurs : les lancer sur la partie affichée.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    title: qsTr("Extensions")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(640, parent.width - 32); height: Math.min(600, parent.height - 32)
    onOpened: {answer.text = ""; backend.extensionsChanged()}
    Connections {target: root.backend; function onExtensionAnswered(id, text) {answer.text = text}}
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
            text: qsTr("Une extension est un petit script qui lit la partie affichée et rend un texte, des commentaires ou des flèches. Il n’a accès ni à vos fichiers ni à Internet, et s’arrête après dix secondes.")
        }
        ListView {
            id: list; objectName: "extensionRows"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
            model: root.backend.extensions; ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: row
                required property var modelData
                width: list.width; spacing: 8
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 0
                    Label {Layout.fillWidth: true; elide: Text.ElideRight; font.bold: true; textFormat: Text.PlainText; text: row.modelData.name + (row.modelData.author ? " · " + row.modelData.author : "")}
                    Label {Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; textFormat: Text.PlainText; visible: text.length > 0
                           text: row.modelData.usable ? row.modelData.description : qsTr("Il manque extension.json ou main.js.")}
                }
                TButton {accent: true; enabled: row.modelData.usable && !root.backend.extensionRunning && !root.backend.state.training; text: qsTr("Lancer"); onClicked: {answer.text = ""; root.backend.runExtension(row.modelData.id)}}
            }
            Label {anchors.centerIn: parent; visible: list.count === 0; color: root.p.muted; text: qsTr("Aucune extension.")}
        }
        ScrollView {
            visible: answer.text.length > 0; Layout.fillWidth: true; Layout.preferredHeight: 160
            TextArea {id: answer; objectName: "extensionAnswer"; readOnly: true; selectByMouse: true; wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText}
        }
        RowLayout {
            TTextField {id: name; objectName: "extensionName"; Layout.fillWidth: true; maximumLength: 60; placeholderText: qsTr("Nom d’une nouvelle extension"); onAccepted: create.clicked()}
            TButton {id: create; objectName: "extensionCreate"; text: qsTr("Créer un modèle"); enabled: name.text.trim().length > 0; onClicked: {root.backend.createExtension(name.text); name.clear()}}
            TButton {text: qsTr("Ouvrir le dossier"); onClicked: Qt.openUrlExternally("file://" + root.backend.extensionsFolder())}
        }
    }
}

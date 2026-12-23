// SPDX-License-Identifier: AGPL-3.0-or-later
// La fiche d'avant-match : ce que l'adversaire joue, ce que l'on a prévu, ce qu'il ne faut pas
// oublier, sur une page à emporter.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    property var backend
    property bool white: true
    readonly property var choices: [{id: 0, name: qsTr("Aucun répertoire")}].concat(backend.repertoires.filter(r => r.white === undefined || r.white === white))
    readonly property var repertoire: (choices[pick.currentIndex] || choices[0]).id
    property string sheet: ""
    title: qsTr("Fiche d’avant-match")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(820, parent.width - 32); height: Math.min(720, parent.height - 32)
    onAboutToShow: refresh()
    onWhiteChanged: refresh()
    function refresh() { sheet = backend.matchSheet(white, repertoire, reminders.text) }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TChip { objectName: "sheetWhite"; text: qsTr("J’ai les Blancs"); checked: root.white; onToggled: root.white = true }
            TChip { text: qsTr("J’ai les Noirs"); checked: !root.white; onToggled: root.white = false }
            TComboBox { id: pick; implicitWidth: 240 * root.backend.preferences.uiScale; model: root.choices.map(r => r.name); onActivated: Qt.callLater(root.refresh) }
        }
        ScrollView {
            Layout.fillWidth: true; Layout.preferredHeight: 74 * root.backend.preferences.uiScale
            TTextArea { id: reminders; objectName: "sheetReminders"; wrapMode: TextEdit.Wrap; placeholderText: qsTr("Vos rappels, un par ligne : arriver tôt, ne pas jouer trop vite, noter la pendule…"); onEditingFinished: root.refresh() }
        }
        Rectangle {
            Layout.fillWidth: true; Layout.fillHeight: true; color: "#ffffff"; border.color: palette.mid
            ScrollView {
                id: paper
                anchors.fill: parent; anchors.margins: 14; clip: true; contentWidth: availableWidth
                Text { objectName: "sheetPreview"; width: paper.availableWidth; textFormat: Text.RichText; wrapMode: Text.WordWrap; color: "#1b1f23"; text: root.sheet || qsTr("Préparez d’abord un joueur.")
                    font.pixelSize: Math.round(13 * root.backend.preferences.fontScale * root.backend.preferences.uiScale) }
            }
        }
        RowLayout {
            Item { Layout.fillWidth: true }
            TButton { objectName: "sheetPdf"; text: qsTr("Enregistrer en PDF…"); accent: true; enabled: root.sheet !== ""; onClicked: file.open() }
        }
    }
    Native.FileDialog {
        id: file; title: qsTr("Enregistrer la fiche"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pdf"; nameFilters: ["PDF (*.pdf)"]
        onAccepted: root.backend.exportMatchSheet(selectedFile.toString(), root.white, root.repertoire, reminders.text)
    }
}

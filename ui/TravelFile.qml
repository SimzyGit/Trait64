// SPDX-License-Identifier: AGPL-3.0-or-later
// Le dossier à emporter au tournoi : horaires, grille des rondes, adversaires possibles et ses
// propres lignes, en un seul PDF.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    property var backend
    property var tournament: ({})
    property var chosen: [] // les répertoires à joindre
    title: qsTr("Dossier à emporter")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(520, parent.width - 24); height: Math.min(660, parent.height - 24)
    function prepare(wanted) {
        tournament = wanted || {}
        name.text = tournament.name || ""
        const next = backend.preferences.nextRound || {}
        opponents.text = next.opponent || ""
        chosen = []
        open()
    }
    Native.FileDialog {
        id: target; title: qsTr("Enregistrer le dossier"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pdf"; nameFilters: ["PDF (*.pdf)"]
        onAccepted: root.backend.exportTravelFile(selectedFile.toString(), {name: name.text, city: root.tournament.city || "", from: root.tournament.from, to: root.tournament.to,
            schedule: schedule.text, rounds: rounds.value, opponents: opponents.text.split("\n"), repertoires: root.chosen})
    }
    ScrollView {
        id: view; anchors.fill: parent; clip: true; contentWidth: availableWidth
        ColumnLayout {
            width: view.availableWidth - 8; spacing: 10
            TTextField { id: name; objectName: "travelName"; Layout.fillWidth: true; placeholderText: qsTr("Nom du tournoi") }
            Label { text: qsTr("Horaires") }
            TTextArea { id: schedule; objectName: "travelSchedule"; Layout.fillWidth: true; Layout.minimumHeight: 84; wrapMode: TextArea.Wrap; placeholderText: qsTr("Samedi 9 h : pointage\n10 h : ronde 1…") }
            RowLayout {
                Label { text: qsTr("Nombre de rondes") }
                TSpinBox { id: rounds; from: 1; to: 15; value: 7; Accessible.name: qsTr("Nombre de rondes") }
            }
            Label { text: qsTr("Adversaires possibles, un par ligne") }
            TTextArea { id: opponents; objectName: "travelOpponents"; Layout.fillWidth: true; Layout.minimumHeight: 84; wrapMode: TextArea.Wrap; placeholderText: qsTr("Nom, Prénom") }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: qsTr("Pour chacun : ses ouvertures dans votre bibliothèque, vos rencontres, et les notes et la ligne prévue de sa fiche.") }
            Label { visible: root.backend.repertoires.length > 0; text: qsTr("Joindre mes lignes") }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                Repeater {
                    model: root.backend.repertoires
                    TCheckBox { required property var modelData; text: modelData.name; checked: root.chosen.includes(modelData.id)
                                onToggled: root.chosen = checked ? root.chosen.concat(modelData.id) : root.chosen.filter(id => id !== modelData.id) }
                }
            }
            TButton { objectName: "travelPrint"; accent: true; text: qsTr("Créer le PDF…"); onClicked: target.open() }
        }
    }
}

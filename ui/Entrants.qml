// SPDX-License-Identifier: AGPL-3.0-or-later
// Les inscrits d'un tournoi : on dépose l'export Excel de Chess-Results, et chaque joueur se
// prépare d'un clic. Le nombre de parties dit de qui la bibliothèque sait déjà quelque chose.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    readonly property var info: backend.entrantList
    readonly property var players: (info.players || []).filter(p => p.name.toLowerCase().includes(filter.text.trim().toLowerCase()))
    signal chosen(var player)
    title: qsTr("Inscrits d’un tournoi")
    width: Math.min(680, parent.width - 32); height: Math.min((info.players ? 680 : 220) * backend.preferences.uiScale, parent.height - 32)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    onOpened: backend.reloadEntrants()
    Native.FileDialog {
        id: files
        title: qsTr("Liste des inscrits")
        nameFilters: [qsTr("Tableaux (*.xlsx *.csv *.txt)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.readEntrants(selectedFile.toString())
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 8
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.info.error ? controller.preferences.bad : palette.placeholderText
            text: root.info.error || (root.info.running ? qsTr("Lecture de la liste…")
                : root.info.title ? root.info.title
                : qsTr("Sur la page du tournoi chez Chess-Results, choisissez la liste de départ puis « Exporter vers Excel » : ouvrez ici ce fichier."))
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            TButton { objectName: "readEntrants"; accent: !root.info.title; text: qsTr("Ouvrir une liste…"); enabled: !root.info.running; onClicked: files.open() }
            TButton {
                objectName: "reviewEntrants"; visible: (root.info.players || []).some(p => p.games > 0); text: qsTr("Analyser leurs parties")
                ToolTip.visible: hovered; ToolTip.text: qsTr("Les vingt dernières parties de chacun passent au moteur : à lancer le soir, tout est prêt le matin.")
                onClicked: root.backend.reviewEntrants()
            }
            TTextField { id: filter; objectName: "entrantFilter"; Layout.fillWidth: true; visible: (root.info.players || []).length > 0; placeholderText: qsTr("Chercher un joueur") }
        }
        ListView {
            id: list; objectName: "entrantList"
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.players
            ScrollBar.vertical: ScrollBar {}
            delegate: Item {
                id: row
                required property var modelData
                width: list.width - 10; implicitHeight: line.implicitHeight + 12
                RowLayout {
                    id: line; anchors.fill: parent; spacing: 10
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 1
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; font.weight: Font.DemiBold; text: row.modelData.name }
                        Label {
                            Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText
                            text: [row.modelData.elo || "", row.modelData.federation, row.modelData.club,
                                   row.modelData.games ? controller.counted(qsTr("%1 partie(s) chez vous").arg(row.modelData.games)) : ""].filter(Boolean).join(" · ")
                        }
                    }
                    TButton { text: qsTr("Préparer"); enabled: !root.backend.busy; onClicked: { root.close(); root.chosen(row.modelData) } }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: palette.mid; opacity: .6 }
            }
        }
    }
}

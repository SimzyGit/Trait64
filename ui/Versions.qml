// SPDX-License-Identifier: AGPL-3.0-or-later
// Les états passés d'une étude : on regarde à quoi elle ressemblait, et l'on y revient si l'on veut.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    property var rows: []
    title: qsTr("Versions de l’étude")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(460, parent.width - 32); height: Math.min(480, parent.height - 32)
    onAboutToShow: rows = backend.gameVersions()
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: root.rows.length ? qsTr("Trait64 garde l’état de l’étude au début de chaque séance de travail. Une version ouverte remplace l’étude à l’écran : enregistrez pour la garder, annulez pour revenir.")
                                       : qsTr("Pas encore de version : la première est gardée quand vous modifiez une étude enregistrée depuis plus de dix minutes.") }
        ListView {
            objectName: "versionList"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.rows; ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                required property var modelData
                width: ListView.view.width - 10; height: 40
                Label { Layout.fillWidth: true; text: new Date(modelData.saved).toLocaleString(Qt.locale(root.backend.preferences.language), Locale.ShortFormat) }
                TButton { text: qsTr("Ouvrir"); onClicked: { root.backend.restoreVersion(modelData.id); root.close() } }
            }
        }
    }
}

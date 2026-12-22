// SPDX-License-Identifier: AGPL-3.0-or-later
// L'incrustation pour le direct : une adresse à donner à OBS, et ce qu'elle montre.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property bool on: backend.overlayUrl !== ""
    readonly property string address: {
        if (!on) return ""
        const hidden = [[board, "board"], [names, "names"], [clocks, "clocks"], [evaluation, "eval"]].filter(p => !p[0].checked).map(p => p[1] + "=0")
        return backend.overlayUrl + (hidden.length ? "?" + hidden.join("&") : "")
    }
    title: qsTr("Incrustation pour le direct")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close; width: Math.min(560, parent.width - 32)
    ColumnLayout {
        width: root.availableWidth; spacing: 12
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Dans OBS, ajoutez une « source navigateur » avec cette adresse, en 520 × 600. Elle suit l’échiquier affiché dans Trait64, sur fond transparent, et ne s’ouvre que depuis cet ordinateur.") }
        TCheckBox { objectName: "overlayOn"; text: qsTr("Diffuser l’échiquier"); checked: root.on; onToggled: root.backend.setOverlay(checked) }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 10; enabled: root.on
            TCheckBox { id: board; text: qsTr("Échiquier"); checked: true }
            TCheckBox { id: names; text: qsTr("Noms"); checked: true }
            TCheckBox { id: clocks; text: qsTr("Pendules"); checked: true }
            TCheckBox { id: evaluation; text: qsTr("Barre d’évaluation"); checked: true }
        }
        RowLayout {
            Layout.fillWidth: true; enabled: root.on
            TTextField { id: field; objectName: "overlayAddress"; Layout.fillWidth: true; readOnly: true; text: root.address; placeholderText: qsTr("L’adresse apparaît ici") }
            TButton { text: qsTr("Copier"); onClicked: { field.selectAll(); field.copy(); field.deselect() } }
            TButton { text: qsTr("Voir"); onClicked: Qt.openUrlExternally(root.address) }
        }
    }
}

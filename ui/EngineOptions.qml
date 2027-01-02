// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    Layout.fillWidth: true
    spacing: 8
    Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Options déclarées par le moteur"); font.bold: true }
    Label {
        Layout.fillWidth: true
        wrapMode: Text.WordWrap
        text: root.backend.engineOptions.length === 0
              ? qsTr("Démarrez le moteur pour lire ses options.")
              : qsTr("Appliquez les changements avec « Démarrer / appliquer », puis mémorisez le profil. La limitation de force est réservée au jeu.")
        font.pixelSize:Math.round(11*controller.preferences.textScale)
    }
    Rows {
        model: root.backend.engineOptions
        delegate: RowLayout {
            id: row
            required property var modelData
            property string kind: modelData.type
            property var saved: root.backend.preferences.uciOptions || ({})
            property string current: saved[modelData.name] === undefined ? String(modelData.default || "") : String(saved[modelData.name])
            visible: ["Threads", "Hash", "MultiPV", "Skill Level", "SyzygyPath", "UCI_Chess960"].indexOf(modelData.name) < 0
            Layout.fillWidth: true
            Label { text: row.modelData.name; Layout.preferredWidth: 170; wrapMode: Text.WrapAnywhere }
            TCheckBox {
                visible: row.kind === "check"; Accessible.name: row.modelData.name
                checked: row.current === "true" || row.current === "1"
                onToggled: root.backend.setEngineOption(row.modelData.name, checked)
            }
            TTextField {
                Layout.fillWidth: true
                visible: row.kind === "spin" || row.kind === "string"; Accessible.name: row.modelData.name
                text: row.current
                selectByMouse: true
                placeholderText: row.kind === "spin" ? row.modelData.min + " … " + row.modelData.max : qsTr("Valeur vide")
                onEditingFinished: root.backend.setEngineOption(row.modelData.name, text)
            }
            TComboBox {
                translateOptions: false
                Layout.fillWidth: true
                visible: row.kind === "combo"
                model: row.modelData.choices
                currentIndex: model.indexOf(row.current)
                onActivated: root.backend.setEngineOption(row.modelData.name, currentText)
            }
            TButton {
                visible: row.kind === "button"
                text: qsTr("Exécuter")
                onClicked: root.backend.pressEngineOption(row.modelData.name)
            }
        }
    }
}

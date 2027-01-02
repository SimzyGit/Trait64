// SPDX-License-Identifier: AGPL-3.0-or-later
// Une page du panneau des paramètres, et les lignes dont elles sont toutes faites : un titre,
// une case, un nombre. Chaque ligne lit et écrit sa préférence par son nom.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ColumnLayout {
    property var panel // SettingsDialog : les autres fenêtres s'ouvrent par lui
    readonly property var p: controller.preferences
    spacing: 12
    component Heading: Label { Layout.fillWidth: true; Layout.topMargin: 8; wrapMode: Text.Wrap; font.weight: Font.DemiBold; font.pixelSize: Math.round(15 * controller.preferences.textScale) }
    component Hint: Label { Layout.fillWidth: true; wrapMode: Text.Wrap; color: controller.preferences.muted; font.pixelSize: Math.round(12 * controller.preferences.textScale) }
    // Le nom d'un réglage à côté de son champ : sa largeur naturelle, et il passe à la ligne s'il manque de place.
    component Name: Label { Layout.fillWidth: true; Layout.maximumWidth: implicitWidth; wrapMode: Text.Wrap; color: controller.preferences.muted }
    component Toggle: TCheckBox {
        property string key
        property string hint
        wrap: true
        objectName: "pref_" + key
        Layout.fillWidth: true; Layout.preferredWidth: 0
        checked: !!controller.preferences[key]; onToggled: controller.setPreference(key, checked)
        ToolTip.visible: hovered && hint !== ""; ToolTip.text: hint
    }
    component Number: RowLayout {
        id: number
        property string key
        property string label
        property string hint
        property alias from: box.from
        property alias to: box.to
        property alias stepSize: box.stepSize
        property alias textFromValue: box.textFromValue
        property alias valueFromText: box.valueFromText
        Layout.fillWidth: true; spacing: 12
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: number.label; HoverHandler { id: over } ToolTip.visible: over.hovered && number.hint !== ""; ToolTip.text: number.hint }
        TSpinBox { id: box; objectName: "pref_" + number.key; Accessible.name: number.label; editable: true; value: Math.round(controller.preferences[number.key] || 0); onValueModified: controller.setPreference(number.key, value) }
    }
}

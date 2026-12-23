// SPDX-License-Identifier: AGPL-3.0-or-later
// Des tuiles rangées en deux colonnes, davantage sur une tablette.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ColumnLayout {
    id: root
    property string heading
    property var tools: []
    readonly property var prefs: controller.preferences
    visible: tools.length > 0
    spacing: 10
    Label { visible: !!root.heading; Layout.fillWidth: true; Layout.topMargin: 6; wrapMode: Text.WordWrap; text: root.heading; font.weight: Font.DemiBold; font.pixelSize: Math.round(17 * root.prefs.fontScale * root.prefs.uiScale) }
    GridLayout {
        Layout.fillWidth: true
        columns: Math.max(2, Math.min(root.tools.length === 4 ? 4 : 6, Math.floor(root.width / (root.tools.length === 4 ? 150 : 210)))); columnSpacing: 10; rowSpacing: 10
        Repeater {
            // Un nombre et non la liste : reconstruire les tuiles au changement de langue
            // laissait Qt mettre en page des tuiles déjà détruites, et l'application tombait.
            model: root.tools.length
            PhoneTile {
                required property int index
                readonly property var modelData: root.tools[index] || ({})
                objectName: "phoneTool_" + modelData.key
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1
                glyph: modelData.icon || ""; title: modelData.title || ""; detail: modelData.detail || ""
                onClicked: modelData.run()
            }
        }
    }
}

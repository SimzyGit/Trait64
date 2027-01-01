// SPDX-License-Identifier: AGPL-3.0-or-later
// Les cinq pages du téléphone : en bas de l'écran, ou à gauche quand il est couché.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Rectangle {
    id: root
    required property var win
    property bool rail: false
    readonly property var tabs: [{icon: "home", text: qsTr("Accueil")}, {icon: "play", text: qsTr("Jouer")}, {icon: "board", text: qsTr("Échiquier")}, {icon: "library", text: qsTr("Parties")}, {icon: "training", text: qsTr("S’entraîner")}]
    implicitWidth: 76; implicitHeight: 58 * Math.max(1, win.textScale); color: win.prefs.panel
    Rectangle { width: root.rail ? 1 : parent.width; height: root.rail ? parent.height : 1; x: root.rail ? parent.width - 1 : 0; color: root.win.prefs.line }
    GridLayout {
        anchors.fill: parent; rowSpacing: 0; columnSpacing: 0; columns: root.rail ? 1 : 6
        Rows {
            model: root.tabs.length
            AbstractButton {
                id: tab
                required property int index
                readonly property var modelData: root.tabs[index]
                readonly property bool here: root.win.page === index
                readonly property color ink: here ? root.win.accent : root.win.prefs.muted
                objectName: "phoneTab" + index
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1; Layout.preferredHeight: 1
                Accessible.name: modelData.text; Accessible.role: Accessible.PageTab; checked: here
                onClicked: root.win.page = index
                contentItem: Item {
                    Column {
                        anchors.verticalCenter: parent.verticalCenter; width: parent.width; spacing: 3
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter; width: 52; height: 26; radius: 13
                            color: tab.here ? Qt.rgba(root.win.accent.r, root.win.accent.g, root.win.accent.b, .16) : "transparent"
                            T64Icon { anchors.centerIn: parent; width: 21; height: 21; source: "qrc:/assets/icons/" + tab.modelData.icon + ".svg"; color: tab.ink }
                        }
                        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: tab.modelData.text; color: tab.ink; font.weight: tab.here ? Font.DemiBold : Font.Normal; font.pixelSize: Math.round(11 * root.win.textScale) }
                    }
                }
            }
        }
        // Couché, le bandeau du haut s'efface : la recherche vient ici.
        TButton { visible: root.win.lying; flat: true; Layout.fillWidth: true; implicitHeight: 44; glyph: "search"; text: qsTr("Rechercher une fonction"); onClicked: root.win.openSearch() }
    }
}

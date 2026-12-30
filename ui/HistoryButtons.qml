// SPDX-License-Identifier: AGPL-3.0-or-later
// Revenir à la page précédente, ou repartir en avant.
import QtQuick
import QtQuick.Controls

Row {
    id: root
    required property var win
    spacing: 0
    TButton {
        objectName: "pageBack"
        flat: true; text: "‹"
        enabled: root.win.trailAt > 0
        Accessible.name: qsTr("Page précédente")
        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: Accessible.name + "  (Alt+←)"
        onClicked: root.win.travel(-1)
    }
    TButton {
        objectName: "pageForward"
        flat: true; text: "›"
        enabled: root.win.trailAt < root.win.trail.length - 1
        Accessible.name: qsTr("Page suivante")
        ToolTip.visible: hovered; ToolTip.delay: 500; ToolTip.text: Accessible.name + "  (Alt+→)"
        onClicked: root.win.travel(1)
    }
}

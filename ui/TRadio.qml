// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
// Bouton rond aux proportions de TCheckBox.
RadioButton {
    id: control
    Accessible.name: text
    readonly property real unit: controller.preferences.uiScale
    readonly property bool touch: !!controller.preferences.touch
    spacing: 8 * unit
    padding: (touch ? 9 : 4) * unit
    font.pixelSize: Math.round((touch ? 14 : 12) * controller.preferences.fontScale * unit)
    indicator: Rectangle {
        implicitWidth: (control.touch ? 22 : 16) * control.unit; implicitHeight: implicitWidth; radius: width / 2
        x: control.leftPadding; y: control.topPadding + (control.availableHeight - height) / 2
        color: control.palette.base
        border.width: control.checked ? width * .3 : control.visualFocus ? 2 : 1
        border.color: control.checked || control.visualFocus ? control.palette.highlight
                    : control.hovered ? Qt.darker(control.palette.mid, 1.2) : control.palette.mid
        opacity: control.enabled ? 1 : .5
    }
    contentItem: Text {
        text: control.text; font: control.font; color: control.palette.windowText
        opacity: control.enabled ? 1 : .5
        verticalAlignment: Text.AlignVCenter; wrapMode: Text.WordWrap; leftPadding: control.indicator.width + control.spacing
    }
}

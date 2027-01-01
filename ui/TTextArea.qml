// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import "Spoken.js" as Spoken
// Zone de texte bordée comme les champs : sans filet, on ne voyait pas où écrire.
TextArea {
    id: control
    Accessible.name: placeholderText || Spoken.before(control)
    readonly property real unit: controller.preferences.uiScale
    leftPadding: 8 * unit; rightPadding: 8 * unit; topPadding: 6 * unit; bottomPadding: 6 * unit
    font.pixelSize: Math.round(13 * controller.preferences.fontScale * unit)
    selectByMouse: true
    // Tab passe au champ suivant au lieu de s'écrire : sans souris, on n'en sortait plus.
    Keys.onTabPressed: nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason)
    Keys.onBacktabPressed: nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason)
    color: palette.text
    placeholderTextColor: palette.placeholderText
    selectionColor: Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, .35)
    selectedTextColor: palette.text
    background: Rectangle {
        radius: 4
        color: control.palette.base
        border.width: control.activeFocus ? 2 : 1
        border.color: control.activeFocus ? control.palette.highlight : control.palette.mid
        opacity: control.enabled ? 1 : .55
    }
}

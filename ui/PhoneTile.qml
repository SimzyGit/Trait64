// SPDX-License-Identifier: AGPL-3.0-or-later
// Une tuile de l'interface téléphone : une icône, un titre, une ligne d'explication.
import QtQuick
import QtQuick.Controls
AbstractButton {
    id: root
    property string glyph
    property string title
    property string detail
    property bool accent: false
    property bool wide: false // sur toute la largeur, l'icône à gauche
    readonly property var prefs: controller.preferences
    readonly property color tint: prefs.accentColor
    readonly property real unit: prefs.fontScale * prefs.uiScale
    readonly property color ink: accent ? (tint.hslLightness > .62 ? "#141a20" : "#ffffff") : prefs.foreground
    implicitHeight: wide ? Math.max(60 * unit, words.implicitHeight + 24) : badge.height + words.implicitHeight + 38
    text: title
    Accessible.name: title + (detail ? ", " + detail : "")
    background: Rectangle {
        radius: 16
        color: root.accent ? (root.down ? Qt.darker(root.tint, 1.15) : root.tint) : root.down ? root.prefs.raised : root.prefs.panel
        border.color: root.visualFocus ? root.tint : root.accent ? "transparent" : root.prefs.line
        border.width: root.visualFocus ? 2 : 1
    }
    contentItem: Item {
        opacity: root.enabled ? 1 : .45
        Rectangle {
            id: badge
            x: 14; y: root.wide ? (parent.height - height) / 2 : 14
            width: 38 * root.unit; height: width; radius: 12
            color: root.accent ? Qt.rgba(1, 1, 1, .2) : Qt.rgba(root.tint.r, root.tint.g, root.tint.b, .13)
            T64Icon { anchors.centerIn: parent; width: parent.width * .55; height: width; source: root.glyph ? "qrc:/assets/icons/" + root.glyph + ".svg" : ""; color: root.accent ? root.ink : root.tint }
        }
        Column {
            id: words
            x: root.wide ? badge.x + badge.width + 12 : 14
            y: root.wide ? (parent.height - height) / 2 : badge.y + badge.height + 10
            width: parent.width - x - 14; spacing: 2
            Label { width: parent.width; text: root.title; color: root.ink; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; font.weight: Font.DemiBold; font.pixelSize: Math.round(15 * root.unit) }
            Label { width: parent.width; visible: text.length > 0; text: root.detail; color: root.accent ? root.ink : root.prefs.muted; opacity: root.accent ? .85 : 1; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; font.pixelSize: Math.round(12 * root.unit) }
        }
    }
}

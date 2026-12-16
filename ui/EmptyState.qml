// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Une liste vide dit ce qu'elle attend et comment la remplir : une icône, une phrase,
// une aide et, au besoin, les boutons qui la remplissent (posés comme enfants).
ColumnLayout {
    id: root
    property string icon
    property alias title: heading.text
    property alias hint: help.text
    property color accent: palette.highlight
    property color muted: palette.placeholderText
    default property alias actions: row.data
    width: Math.min(parent ? parent.width - 40 : 420, 420)
    spacing: 8
    T64Icon {
        id: glyph
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: 44; Layout.preferredHeight: 44
        source: root.icon
        visible: root.icon !== ""
        color: root.accent; opacity: .7
    }
    Label {
        id: heading
        Layout.fillWidth: true
        visible: text !== ""
        horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
        font.pixelSize: Math.round(help.font.pixelSize * 1.15); font.weight: Font.DemiBold
    }
    Label {
        id: help
        Layout.fillWidth: true
        visible: text !== ""
        horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
        color: root.muted
    }
    RowLayout {
        id: row
        Layout.alignment: Qt.AlignHCenter
        Layout.topMargin: 4
        visible: children.length > 0
        spacing: 8
    }
}

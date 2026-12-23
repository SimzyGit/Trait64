// SPDX-License-Identifier: AGPL-3.0-or-later
// Une page qui défile, centrée et bornée en largeur sur une tablette.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Flickable {
    id: root
    default property alias content: column.data
    property real gap: 14
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    contentWidth: width
    contentHeight: column.implicitHeight + 2 * gap
    ScrollBar.vertical: ScrollBar { }
    ColumnLayout {
        id: column
        width: Math.min(root.width - 2 * root.gap, 880); x: (root.width - width) / 2; y: root.gap
        spacing: 12
    }
}

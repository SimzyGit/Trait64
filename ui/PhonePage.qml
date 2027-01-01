// SPDX-License-Identifier: AGPL-3.0-or-later
// Une page qui défile, centrée et bornée en largeur sur une tablette, où elle peut passer à
// deux colonnes.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Flickable {
    id: root
    default property alias content: column.data
    property real gap: 14
    property int columns: 1
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    contentWidth: width
    contentHeight: column.implicitHeight + 2 * gap
    ScrollBar.vertical: ScrollBar { }
    GridLayout {
        id: column
        columns: root.columns
        width: Math.min(root.width - 2 * root.gap, root.columns > 1 ? 1240 : 880); x: (root.width - width) / 2; y: root.gap
        rowSpacing: 12; columnSpacing: 12
    }
}

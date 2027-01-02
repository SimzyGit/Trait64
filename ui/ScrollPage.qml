// SPDX-License-Identifier: AGPL-3.0-or-later
// Une colonne qui remplit la fenêtre quand elle tient, et défile quand elle ne tient pas.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: page
    default property alias content: column.data
    clip: true; contentWidth: availableWidth; contentHeight: column.height
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ColumnLayout {
        id: column
        width: page.availableWidth; spacing: 10
        // « delayed » : changer la hauteur recalcule la mise en page, donc implicitHeight.
        Binding on height { delayed: true; value: Math.max(column.implicitHeight, page.availableHeight) }
    }
}

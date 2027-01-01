// SPDX-License-Identifier: AGPL-3.0-or-later
// Les onglets se partagent la place qui reste. S'il n'y en a pas, chacun garde son nom entier
// et la barre défile.
import QtQuick
import QtQuick.Controls
TabBar {
    readonly property real spare: Math.max(0, availableWidth - contentWidth) / Math.max(1, count)
    contentWidth: {
        let sum = spacing * (count - 1)
        for (let i = 0; i < count; ++i) { const tab = itemAt(i); if (tab) sum += tab.implicitWidth }
        return sum
    }
    Component.onCompleted: contentItem.flickableDirection = Flickable.HorizontalFlick
}

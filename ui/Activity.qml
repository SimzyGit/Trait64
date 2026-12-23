// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
TDialog {
    id: root
    property var backend
    title: qsTr("Mon activité")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(860, parent.width - 32); height: Math.min(implicitHeight, parent.height - 32)
    ScrollView {
        id: page
        anchors.fill: parent; contentWidth: availableWidth; clip: true
        ActivityPanel { width: page.availableWidth; backend: root.backend }
    }
}

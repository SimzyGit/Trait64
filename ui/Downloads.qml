// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls

TDialog {
    id: root
    required property var backend
    property bool engines: false
    signal configureEngines()
    title: engines ? qsTr("Télécharger un moteur") : qsTr("Télécharger une base")
    width: Math.min(980, parent.width - 32)
    height: Math.min(780, parent.height - 32)
    anchors.centerIn: parent
    modal: true
    standardButtons: Dialog.Close
    Catalog {
        anchors.fill: parent
        backend: root.backend; engines: root.engines
        onConfigureEngines: { root.close(); root.configureEngines() }
    }
}

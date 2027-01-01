// SPDX-License-Identifier: AGPL-3.0-or-later
// Changer le moteur de l'analyse affichée sans passer par les paramètres.
import QtQuick
import QtQuick.Controls

Menu {
    id: root
    property var backend: controller
    property var choices: []
    signal more()
    signal settings()
    objectName: "engineMenu"
    onAboutToShow: choices = backend.engineChoices()
    Repeater {
        model: root.choices
        MenuItem {
            required property var modelData
            text: modelData.name
            checkable: true; checked: modelData.current
            onTriggered: root.backend.useEngine(modelData.key)
        }
    }
    MenuSeparator { visible: root.choices.length > 0; height: visible ? implicitHeight : 0 }
    MenuItem { text: qsTr("Télécharger un moteur…"); onTriggered: root.more() }
    MenuItem { text: qsTr("Moteurs et profils"); onTriggered: root.settings() }
}

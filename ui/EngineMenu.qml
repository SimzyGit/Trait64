// SPDX-License-Identifier: AGPL-3.0-or-later
// Changer le moteur de l'analyse affichée sans passer par les paramètres.
import QtQuick
import QtQuick.Controls

Menu {
    id: root
    property var backend: controller
    property var choices: []
    signal more()
    signal depths()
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
    // Un second moteur suit l'analyse sur un seul fil et signale ses désaccords.
    Menu {
        id: witnesses
        title: qsTr("Moteur témoin")
        enabled: root.choices.length > 1
        MenuItem { text: qsTr("Aucun"); checkable: true; checked: !root.backend.preferences.witnessEngine; onTriggered: root.backend.setPreference("witnessEngine", "") }
        Repeater {
            model: root.choices.filter(e => !e.current)
            MenuItem {
                required property var modelData
                text: modelData.name
                checkable: true; checked: root.backend.preferences.witnessEngine === modelData.key
                onTriggered: root.backend.setPreference("witnessEngine", modelData.key)
            }
        }
    }
    MenuItem { text: qsTr("L’avis selon la profondeur"); onTriggered: root.depths() }
    MenuItem { text: qsTr("Télécharger un moteur…"); onTriggered: root.more() }
    MenuItem { text: qsTr("Mes moteurs…"); onTriggered: root.settings() }
}

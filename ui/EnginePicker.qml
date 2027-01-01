// SPDX-License-Identifier: AGPL-3.0-or-later
// Le moteur des bilans, choisi parmi les profils et les moteurs trouvés sur la machine. Un
// seul choix pour tous les bilans, retenu d'une fois sur l'autre.
import QtQuick
import QtQuick.Controls

TComboBox {
    id: root
    property var backend: controller
    property var choices: []
    readonly property bool useful: choices.length > 1 || choices.some(e => !e.current)
    objectName: "enginePicker"
    visible: useful
    translateOptions: false
    Accessible.name: qsTr("Moteur") + ", " + displayText
    function refresh() {
        choices = backend.engineChoices()
        const own = choices.find(e => e.current)
        const names = [qsTr("Moteur courant") + (own ? " · " + own.name : "")].concat(choices.map(e => e.name))
        // Remplacer la liste ramène au premier rang : seulement si elle a changé.
        if (JSON.stringify(names) !== JSON.stringify(model)) model = names
        currentIndex = 1 + choices.findIndex(e => e.key === backend.preferences.reviewEngine)
    }
    model: []
    onActivated: index => backend.setPreference("reviewEngine", index > 0 ? choices[index - 1].key : "")
    Component.onCompleted: refresh()
    Connections { target: root.backend; function onPreferencesChanged() { root.refresh() } }
    ToolTip.visible: hovered && !popup.visible
    ToolTip.text: qsTr("Le moteur qui juge les parties. Maia et Lc0 raisonnent autrement : pour repérer les fautes, Stockfish reste le plus sûr.")
}

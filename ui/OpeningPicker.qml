// SPDX-License-Identifier: AGPL-3.0-or-later
// Choisir une ouverture par son nom ou son code : la partie partira du bout de la ligne.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken
ColumnLayout {
    id: root
    property var backend
    property var chosen: null
    readonly property var p: backend.preferences
    spacing: 6
    function clear() { chosen = null; field.clear() }
    // Vrai si la partie peut commencer : aucune ouverture demandée, ou bien placée.
    function apply() { return !chosen || backend.openOpening(chosen.eco, chosen.name, chosen.moves) }
    RowLayout {
        Layout.fillWidth: true; spacing: 6
        TTextField {
            id: field; objectName: "openingField"; Layout.fillWidth: true; visible: !root.chosen; selectByMouse: true
            placeholderText: qsTr("Partir d’une ouverture : nom ou code ECO (facultatif)")
            onTextChanged: typing.restart()
        }
        Label {
            Layout.fillWidth: true; visible: !!root.chosen; wrapMode: Text.WordWrap; font.bold: true
            text: root.chosen ? root.chosen.eco + " · " + root.chosen.name : ""
        }
        TButton {visible: !!root.chosen; text: qsTr("Changer"); onClicked: root.clear()}
    }
    Timer {id: typing; interval: 120; onTriggered: list.model = field.text.trim().length > 1 ? root.backend.openingChoices(field.text) : []}
    ListView {
        id: list; objectName: "openingChoices"; clip: true
        Layout.fillWidth: true; Layout.preferredHeight: visible ? Math.min(contentHeight, 180 * root.p.uiScale) : 0
        visible: !root.chosen && count > 0; model: []
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
            required property var modelData
            width: list.width; height: 40 * root.p.uiScale
            onClicked: root.chosen = modelData
            contentItem: Column {
                Label {width: parent.width; elide: Text.ElideRight; text: modelData.eco + " · " + modelData.name}
                Label {width: parent.width; elide: Text.ElideRight; text: modelData.moves; color: root.p.muted; font.pixelSize: Math.round(11 * root.p.fontScale * root.p.uiScale)}
            }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Les ambiances : échiquier, pièces, fond et accent choisis ensemble, d'un geste.
import QtQuick
import QtQuick.Controls
Flow {
    id: root
    property var backend
    readonly property var prefs: backend.preferences
    spacing: 10
    Repeater {
        model: root.backend.ambiances()
        AbstractButton {
            id: card
            required property var modelData
            readonly property bool chosen: root.prefs.boardDark === modelData.dark && root.prefs.accentColor === modelData.accent
            objectName: "ambiance"
            width: 88 * root.prefs.uiScale; height: width * .72 + name.height + 6
            Accessible.name: name.text
            onClicked: root.backend.applyAmbiance(modelData.name)
            Rectangle {
                id: sample
                width: parent.width; height: width * .72; radius: 10; color: card.modelData.background
                border.width: card.chosen || card.visualFocus ? 2 : 1; border.color: card.chosen || card.visualFocus ? root.prefs.accentColor : root.prefs.line
                Grid {
                    anchors.centerIn: parent; columns: 4
                    Repeater { model: 12
                        Rectangle { required property int index; width: Math.floor(sample.width * .17); height: width; color: (index + Math.floor(index / 4)) % 2 ? card.modelData.dark : card.modelData.light } }
                }
                Rectangle { anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 5; width: 12; height: 12; radius: 6; color: card.modelData.accent }
            }
            Label { id: name; anchors.top: sample.bottom; anchors.topMargin: 4; width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: root.prefs.language ? root.backend.uiText(card.modelData.name) : card.modelData.name; color: root.prefs.foreground; font.pixelSize: Math.round((root.prefs.touch ? 13 : 11) * root.prefs.fontScale * root.prefs.uiScale) }
        }
    }
}

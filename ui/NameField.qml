// SPDX-License-Identifier: AGPL-3.0-or-later
// Un champ qui propose les noms déjà employés dans la base (et, pour un joueur, ceux des
// maîtres connus) : on tape trois lettres, ↓ et Entrée ou un clic font le reste.
import QtQuick
import QtQuick.Controls
import "Spoken.js" as Spoken

TTextField {
    id: root
    required property var backend
    // « player », « event », « site » ou « annotator ».
    property string field: "player"
    property var found: []
    property int at: -1
    signal chosen()
    selectByMouse: true
    onActiveFocusChanged: if (activeFocus) backend.loadNames(); else list.close()
    onTextEdited: search()
    function search() {
        at = -1
        found = text.trim().length > 1 ? backend.suggestNames(field, text) : []
        if (found.length) list.open(); else list.close()
    }
    function take(name) {
        text = name
        list.close()
        chosen()
    }
    Keys.onPressed: event => {
        if (!list.opened) return
        if (event.key === Qt.Key_Down) at = Math.min(found.length - 1, at + 1)
        else if (event.key === Qt.Key_Up) at = Math.max(-1, at - 1)
        else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Tab) && at >= 0) take(found[at])
        else if (event.key === Qt.Key_Escape) list.close()
        else return
        event.accepted = event.key !== Qt.Key_Tab
    }
    Popup {
        id: list
        objectName: "nameSuggestions"
        y: root.height + 2; width: root.width; padding: 2
        focus: false
        closePolicy: Popup.CloseOnPressOutsideParent
        background: Rectangle { color: root.palette.base; border.color: root.palette.mid; radius: 4 }
        contentItem: Column {
            Repeater {
                model: root.found
                ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                    required property string modelData
                    required property int index
                    width: parent.width; height: root.implicitHeight
                    padding: 4; leftPadding: 8
                    focusPolicy: Qt.NoFocus
                    highlighted: index === root.at
                    contentItem: Label { text: parent.modelData; elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter; font: root.font }
                    onClicked: root.take(modelData)
                }
            }
        }
    }
}

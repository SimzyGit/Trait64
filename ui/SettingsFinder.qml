// SPDX-License-Identifier: AGPL-3.0-or-later
// Chercher un réglage dans une page qui défile : les libellés qui contiennent les mots tapés
// sont proposés, un clic y mène et les montre un instant.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var view // le ScrollView à fouiller
    property var hits: []
    property alias text: field.text
    readonly property bool lost: field.text.trim().length > 1 && hits.length === 0
    spacing: 6
    function plain(text) { return String(text).toLocaleLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "") }
    function search() {
        const words = plain(field.text).split(/\s+/).filter(w => w), found = [], seen = {}
        if (words.join("").length > 1) {
            const walk = item => {
                if (!item || !item.visible || item === root || found.length > 9) return
                const label = typeof item.text === "string" && item.text.length < 200 ? item.text : ""
                const all = plain(label), key = label.trim()
                if (key && !seen[key] && words.every(w => all.indexOf(w) >= 0)) { seen[key] = true; found.push({item: item, label: key.split("\n")[0].slice(0, 70)}) }
                for (let i = 0; i < item.children.length; ++i) walk(item.children[i])
            }
            walk(view.contentItem)
        }
        hits = found
    }
    function go(item) {
        const flick = view.contentItem, at = item.mapToItem(flick.contentItem, 0, 0)
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, at.y - flick.height / 3))
        mark.parent = item
        flash.restart()
        if (item.activeFocusOnTab) item.forceActiveFocus(Qt.TabFocusReason)
    }
    TTextField { id: field; objectName: "settingsSearch"; Layout.fillWidth: true; placeholderText: qsTr("Chercher un réglage…"); onTextChanged: wait.restart()
                 onAccepted: if (root.hits.length) root.go(root.hits[0].item) }
    Timer { id: wait; interval: 150; onTriggered: root.search() }
    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6; visible: root.hits.length > 0
        Repeater { model: root.hits.length; TButton { required property int index; objectName: "settingsHit_" + index; readonly property var hit: root.hits[index] || ({label: "", item: null}); text: hit.label; onClicked: root.go(hit.item) } }
    }
    // Le cadre vit à part : il se pose sur le réglage trouvé, hors de toute mise en page.
    Item {
        visible: false
        Rectangle {
            id: mark
            anchors { fill: parent; margins: -4 }
            visible: flash.running; radius: 6; color: "transparent"; border.width: 2; border.color: controller.preferences.accentColor; z: 10
            SequentialAnimation { id: flash; NumberAnimation { target: mark; property: "opacity"; from: 1; to: 1; duration: 1200 } NumberAnimation { target: mark; property: "opacity"; to: 0; duration: 400 } }
        }
    }
}

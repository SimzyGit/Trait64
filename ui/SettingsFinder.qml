// SPDX-License-Identifier: AGPL-3.0-or-later
// Chercher un réglage dans toutes les pages du panneau : les libellés qui contiennent les mots
// tapés sont proposés avec leur rubrique, un clic y mène et les montre un instant.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var view // le ScrollView qui montre la page ouverte
    required property var pages // les Loader des pages, dans un Repeater
    property var titles: []
    property int tab: 0
    property Item target: null
    property int probing: -1 // la page que l'on fouille : elle se montre le temps d'être lue
    signal picked(int index)
    property var hits: []
    spacing: 6
    function plain(text) { return String(text).toLocaleLowerCase().normalize("NFD").replace(/[\u0300-\u036f]/g, "") }
    function search() {
        const words = plain(field.text).split(/\s+/).filter(w => w), found = [], seen = {}
        if (words.join("").length > 1) {
            const walk = item => {
                if (!item || !item.visible || item === root || found.length > 60) return
                const label = typeof item.text === "string" && item.text.length < 200 ? item.text : ""
                const all = plain(label), key = label.trim()
                if (key && !seen[key] && words.every(w => all.indexOf(w) >= 0)) { seen[key] = true; found.push({item: item, label: key.split("\n")[0].slice(0, 70)}) }
                for (let i = 0; i < item.children.length; ++i) walk(item.children[i])
            }
            for (let page = 0; page < pages.count; ++page) {
                probing = page
                const before = found.length
                walk(pages.itemAt(page).item)
                for (let i = before; i < found.length; ++i) found[i].page = page
            }
            probing = -1
        }
        // La page ouverte d'abord : c'est souvent là qu'on croyait le trouver.
        hits = found.sort((a, b) => (b.page === tab) - (a.page === tab)).slice(0, 10)
    }
    function go(hit) {
        picked(hit.page)
        target = hit.item
        settle.restart()
    }
    function reveal(item) {
        const flick = view.contentItem, at = item.mapToItem(flick.contentItem, 0, 0)
        flick.contentY = Math.max(0, Math.min(flick.contentHeight - flick.height, at.y - flick.height / 3))
        mark.parent = item
        flash.restart()
        if (item.activeFocusOnTab) item.forceActiveFocus(Qt.TabFocusReason)
    }
    TTextField { id: field; objectName: "settingsSearch"; Layout.fillWidth: true; placeholderText: qsTr("Chercher un réglage…"); onTextChanged: wait.restart()
                 onAccepted: if (root.hits.length) root.go(root.hits[0]) }
    // La page doit d'abord avoir pris sa place avant qu'on y défile.
    Timer { id: settle; interval: 60; onTriggered: if (root.target) root.reveal(root.target) }
    Timer { id: wait; interval: 150; onTriggered: root.search() }
    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6; visible: root.hits.length > 0
        Repeater { model: root.hits.length; TButton { required property int index; objectName: "settingsHit_" + index; readonly property var hit: root.hits[index] || ({label: "", item: null, page: 0}); text: hit.label + (hit.page !== root.tab ? "  ·  " + root.titles[hit.page] : ""); onClicked: root.go(hit) } }
    }
    Label { visible: field.text.trim().length > 1 && !root.hits.length && !wait.running; text: qsTr("Aucun réglage de ce nom."); color: controller.preferences.muted }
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

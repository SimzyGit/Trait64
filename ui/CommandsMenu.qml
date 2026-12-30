// SPDX-License-Identifier: AGPL-3.0-or-later
// Toutes les commandes, dans un menu : un sous-menu par onglet du ruban.
import QtQuick
import QtQuick.Controls

Menu {
    id: root
    required property var tabs
    required property var prefs
    signal chosen()
    Instantiator {
        model: root.tabs.length
        delegate: Menu {
            id: section
            required property int index
            readonly property var rows: root.tabs[index].groups.reduce((all, g, i) => all.concat(i ? [{line: true}] : [], g.items), [])
            title: root.tabs[index].title
            width: Math.round(300 * root.prefs.textScale)
            Instantiator {
                model: section.rows
                delegate: MenuItem {
                    required property var modelData
                    readonly property bool line: !!modelData.line
                    text: modelData.text || ""
                    height: line ? 7 : implicitHeight
                    enabled: !line && (modelData.on ? !!modelData.on() : true)
                    checkable: !!modelData.checked
                    checked: modelData.checked ? !!modelData.checked() : false
                    icon.source: line || modelData.checked ? "" : "qrc:/assets/icons/" + modelData.icon + ".svg"
                    icon.width: 16; icon.height: 16
                    icon.color: root.prefs.accentColor
                    onTriggered: { root.chosen(); modelData.run() }
                    Rectangle { visible: parent.line; anchors.centerIn: parent; width: parent.width - 16; height: 1; color: root.prefs.line }
                }
                onObjectAdded: (index, object) => section.insertItem(index, object)
                onObjectRemoved: (index, object) => section.removeItem(object)
            }
        }
        onObjectAdded: (index, object) => root.insertMenu(index, object)
        onObjectRemoved: (index, object) => root.removeMenu(object)
    }
}

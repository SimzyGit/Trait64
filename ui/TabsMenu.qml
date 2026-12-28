// SPDX-License-Identifier: AGPL-3.0-or-later
// Les onglets à garder sous la main : on décoche ceux dont on ne se sert pas. Leurs pages
// restent accessibles par Ctrl K.
import QtQuick
import QtQuick.Controls

Menu {
    id: root
    required property var backend
    required property var names
    readonly property var hiddenTabs: (backend.preferences.hiddenTabs || []).map(Number)
    title: qsTr("Onglets visibles")
    function shown(page) { return hiddenTabs.indexOf(page) < 0 }
    function toggle(page) {
        backend.setPreference("hiddenTabs", shown(page) ? hiddenTabs.concat([page]) : hiddenTabs.filter(p => p !== page))
    }
    Repeater {
        model: [0, 1, 3, 8, 4, 6, 7, 5]
        MenuItem {
            required property int modelData
            objectName: "showTab" + modelData
            text: root.names[modelData] || ""
            checkable: true
            checked: root.shown(modelData)
            onTriggered: { root.toggle(modelData); checked = Qt.binding(() => root.shown(modelData)) }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Fusionner des bases : une nouvelle base réunit celles que l'on coche. Les bases d'origine
// restent telles quelles, une partie pouvant appartenir à plusieurs bases.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    readonly property real textScale: backend.preferences.fontScale * backend.preferences.uiScale
    property var chosen: []
    title: qsTr("Fusionner des bases")
    width: Math.min(560 * Math.max(1, textScale), parent.width - 32)
    height: Math.min(560 * Math.max(1, textScale), parent.height - 32)
    anchors.centerIn: parent
    modal: true
    standardButtons: Dialog.Ok | Dialog.Cancel

    function ask(ids) {
        chosen = (ids || []).map(Number)
        name.text = chosen.length > 1 ? suggestion() : ""
        open()
        name.forceActiveFocus()
    }
    function titleOf(id) {
        var base = backend.sources.find(function(b) { return Number(b.id) === id })
        return base ? base.title : ""
    }
    function suggestion() { return chosen.slice(0, 3).map(titleOf).join(" + ") + (chosen.length > 3 ? "…" : "") }
    function toggle(id, on) {
        var automatic = name.text === "" || name.text === suggestion()
        chosen = chosen.filter(function(other) { return other !== id }).concat(on ? [id] : [])
        if (automatic) name.text = chosen.length > 1 ? suggestion() : ""
    }
    readonly property bool ready: chosen.length > 1 && name.text.trim() !== "" && !backend.busy
    onReadyChanged: if (standardButton(Dialog.Ok)) standardButton(Dialog.Ok).enabled = ready
    onOpened: standardButton(Dialog.Ok).enabled = ready
    onAccepted: backend.mergeBases(name.text, chosen, unique.checked)

    ColumnLayout {
        anchors.fill: parent
        spacing: 8
        Label {
            Layout.fillWidth: true
            wrapMode: Text.WordWrap
            color: root.backend.preferences.muted
            text: qsTr("Une nouvelle base réunit les bases cochées. Celles-ci restent intactes, et les parties ne prennent pas de place une seconde fois.")
        }
        TTextField { id: name; objectName: "mergeName"; Layout.fillWidth: true; maximumLength: 300; placeholderText: qsTr("Nom de la nouvelle base") }
        TCheckBox {
            id: unique
            objectName: "mergeUnique"
            Layout.fillWidth: true
            checked: true
            text: qsTr("Ne garder qu’un exemplaire des parties présentes dans plusieurs bases")
        }
        ListView {
            id: list
            objectName: "mergeList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 120
            clip: true
            model: root.backend.sources
            ScrollBar.vertical: ScrollBar {}
            delegate: TCheckBox {
                required property var modelData
                width: list.width
                checked: root.chosen.indexOf(Number(modelData.id)) >= 0
                text: modelData.title + "  ·  " + (Number(modelData.games) === 1 ? qsTr("1 partie") : qsTr("%L1 parties").arg(modelData.games || 0))
                onToggled: root.toggle(Number(modelData.id), checked)
            }
        }
    }
}

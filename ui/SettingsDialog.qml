// SPDX-License-Identifier: AGPL-3.0-or-later
// Tous les paramètres, dans une seule fenêtre : un onglet par sujet, et une recherche qui les
// fouille tous. La même sert à l'ordinateur et au téléphone.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var shell
    property bool phone: false
    property int tab: 0
    readonly property var p: controller.preferences
    readonly property bool wide: width > 620 * p.uiScale
    readonly property var tabs: [
        {key: "general", icon: "settings", title: qsTr("Général"), page: generalPage},
        {key: "look", icon: "layout", title: qsTr("Interface"), page: lookPage},
        {key: "board", icon: "board", title: qsTr("Échiquier"), page: boardPage},
        {key: "sounds", icon: "sound", title: qsTr("Sons et gestes"), page: soundsPage},
        {key: "engine", icon: "engine", title: qsTr("Moteur"), page: enginePage},
        {key: "analysis", icon: "review", title: qsTr("Analyse"), page: analysisPage},
        {key: "practice", icon: "training", title: qsTr("Jeu et entraînement"), page: practicePage},
        {key: "data", icon: "database", title: qsTr("Comptes et données"), page: dataPage}]
    signal asked(string what) // une autre fenêtre : « guide », « backups », « engines »…
    title: qsTr("Paramètres")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(900, parent.width - (phone ? 16 : 32)); height: Math.min(760, parent.height - (phone ? 16 : 32))
    function ask(what) { close(); asked(what) }
    function show(key) { tab = Math.max(0, tabs.findIndex(t => t.key === key)); open() }
    onTabChanged: page.contentItem.contentY = 0
    Component { id: generalPage; SettingsGeneral { panel: root } }
    Component { id: lookPage; SettingsLook { panel: root } }
    Component { id: boardPage; SettingsBoard { panel: root } }
    Component { id: soundsPage; SettingsSounds { panel: root } }
    Component { id: enginePage; SettingsEngine { panel: root } }
    Component { id: analysisPage; SettingsAnalysis { panel: root } }
    Component { id: practicePage; SettingsPractice { panel: root } }
    Component { id: dataPage; SettingsData { panel: root } }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        SettingsFinder { id: finder; Layout.fillWidth: true; view: page; pages: loaders; titles: root.tabs.map(t => t.title); tab: root.tab; onPicked: index => root.tab = index }
        TComboBox {
            objectName: "settingsTabs"; visible: !root.wide; Layout.fillWidth: true; translateOptions: false; Accessible.name: qsTr("Rubrique")
            model: root.tabs.map(t => t.title); currentIndex: root.tab; onActivated: root.tab = currentIndex
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 16
            ColumnLayout {
                visible: root.wide; Layout.alignment: Qt.AlignTop; Layout.preferredWidth: 190 * root.p.uiScale; Layout.minimumWidth: 190 * root.p.uiScale; Layout.maximumWidth: 190 * root.p.uiScale; spacing: 2
                Rows {
                    model: root.tabs.length
                    AbstractButton {
                        id: entry
                        required property int index
                        readonly property var info: root.tabs[index]
                        readonly property bool on: root.tab === index
                        objectName: "settingsTab_" + info.key
                        Layout.fillWidth: true; implicitHeight: Math.round(36 * root.p.uiScale); hoverEnabled: true
                        Accessible.role: Accessible.PageTab; Accessible.name: info.title; Accessible.selected: on
                        onClicked: root.tab = index
                        background: Rectangle {
                            readonly property color accent: root.p.accentColor
                            radius: 6; border.width: entry.visualFocus ? 2 : 0; border.color: accent
                            color: entry.on ? Qt.rgba(accent.r, accent.g, accent.b, .16) : entry.hovered ? root.p.raised : "transparent"
                        }
                        contentItem: RowLayout {
                            spacing: 10
                            T64Icon { Layout.leftMargin: 8; Layout.preferredWidth: 17; Layout.preferredHeight: 17; source: "qrc:/assets/icons/" + entry.info.icon + ".svg"; color: entry.on ? root.p.accentColor : root.p.muted }
                            Label { Layout.fillWidth: true; text: entry.info.title; elide: Text.ElideRight; font.weight: entry.on ? Font.DemiBold : Font.Normal }
                        }
                    }
                }
            }
            ScrollView {
                id: page; objectName: "settingsPage"
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth; ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ColumnLayout {
                    width: page.availableWidth - 10
                    // Une page ne se construit qu'à sa première visite, ou quand on cherche partout.
                    Rows {
                        id: loaders
                        model: root.tabs.length
                        Loader {
                            required property int index
                            property bool seen: false
                            Layout.fillWidth: true
                            visible: index === (finder.probing < 0 ? root.tab : finder.probing); onVisibleChanged: if (visible) seen = true
                            Component.onCompleted: if (visible) seen = true
                            active: seen || finder.probing >= 0 || root.shell.preloadDialogs
                            sourceComponent: root.tabs[index].page
                        }
                    }
                }
            }
        }
    }
}

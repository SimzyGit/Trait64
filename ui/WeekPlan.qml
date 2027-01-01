// SPDX-License-Identifier: AGPL-3.0-or-later
// La semaine de travail : le temps libre de chaque jour, réparti selon ce que disent vos
// parties. Rien n'est figé : changez un nombre, le plan se refait.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    required property var plan // DayPlan
    readonly property var p: backend.preferences
    readonly property var kept: p.week || ({})
    readonly property var minutes: (kept.minutes || []).length === 7 ? kept.minutes : [20, 20, 20, 20, 20, 60, 0]
    readonly property var done: kept.done || []
    property var leak: null // l'ouverture qui coûte le plus de points
    property var days: []
    property Item now: null
    readonly property int today: (new Date().getDay() + 6) % 7
    title: qsTr("Plan de la semaine")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(640, parent.width - 24); height: Math.min(700, parent.height - 24)
    function dateOf(day) { const d = new Date(); d.setHours(12, 0, 0, 0); d.setDate(d.getDate() - today + day); return d }
    function key(day, work) { return Qt.formatDate(dateOf(day), "yyyy-MM-dd") + ":" + work }
    function keep(change) {
        // Les coches des semaines passées ne servent plus.
        const monday = Qt.formatDate(dateOf(0), "yyyy-MM-dd")
        const all = Object.assign({minutes: minutes, done: done}, change)
        all.done = all.done.filter(d => d >= monday)
        backend.setPreference("week", all)
    }
    function build() { days = plan.week(minutes, leak) }
    onAboutToShow: { leak = null; build(); if (backend.profiles.length) backend.requestStats(0, {}) }
    onMinutesChanged: if (visible) build()
    // La semaine s'ouvre sur aujourd'hui, une fois sa hauteur connue ; les jours passés restent au-dessus.
    Timer {
        interval: 60; running: root.opened
        onTriggered: if (root.now) page.contentItem.contentY = Math.max(0, Math.min(root.now.y, page.contentHeight - page.availableHeight))
    }
    Connections {
        target: root.backend; enabled: root.visible
        function onStatsReady(profile, stats) { if (profile === 0) { root.leak = (stats.leaks || [])[0] || null; root.build() } }
    }
    ScrollView {
        id: page
        anchors.fill: parent; clip: true; contentWidth: availableWidth
        ColumnLayout {
            width: page.availableWidth - 10; spacing: 4
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Indiquez le temps dont vous disposez chaque jour. Le plan le répartit entre vos fautes, vos ouvertures et votre domaine le plus faible.")
            }
            Rows {
                model: 7
                ColumnLayout {
                    id: day
                    required property int index
                    readonly property var works: root.days[index] || []
                    objectName: "weekDay" + index
                    Layout.fillWidth: true; Layout.topMargin: 8; spacing: 2
                    opacity: index < root.today ? .6 : 1
                    Component.onCompleted: if (index === root.today) root.now = day
                    RowLayout {
                        Layout.fillWidth: true; spacing: 8
                        Label {
                            Layout.fillWidth: true; elide: Text.ElideRight; font.weight: Font.DemiBold
                            color: day.index === root.today ? root.p.accentColor : palette.windowText
                            text: root.dateOf(day.index).toLocaleDateString(Qt.locale(root.p.language), "dddd d MMMM")
                        }
                        TSpinBox {
                            objectName: "weekMinutes" + day.index
                            Accessible.name: qsTr("Minutes ce jour-là")
                            from: 0; to: 240; stepSize: 10; value: root.minutes[day.index]
                            textFromValue: v => v ? qsTr("%1 min").arg(v) : qsTr("repos"); valueFromText: t => parseInt(t) || 0
                            onValueModified: { const all = root.minutes.slice(); all[day.index] = value; root.keep({minutes: all}) }
                        }
                    }
                    Rows {
                        model: day.works.length
                        RowLayout {
                            id: line
                            required property int index
                            readonly property var work: day.works[index] || ({})
                            readonly property string key: root.key(day.index, work.key || "")
                            Layout.fillWidth: true; spacing: 8
                            TCheckBox { Accessible.name: line.work.name || ""; checked: root.done.includes(line.key)
                                onToggled: root.keep({done: checked ? root.done.concat(line.key) : root.done.filter(d => d !== line.key)}) }
                            ColumnLayout {
                                Layout.fillWidth: true; spacing: 0
                                Label { Layout.fillWidth: true; elide: Text.ElideRight; text: line.work.name || ""; font.strikeout: root.done.includes(line.key) }
                                Label { Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText; font.pixelSize: Math.round(12 * root.p.textScale); text: line.work.why || "" }
                            }
                            Label { text: qsTr("%1 min").arg(line.work.minutes || 0); color: palette.placeholderText }
                            TButton { objectName: "weekRun" + day.index + "_" + line.index; visible: day.index === root.today; text: qsTr("Commencer"); accent: true
                                enabled: !root.backend.busy && !root.backend.state.training
                                onClicked: { const run = line.work.run; root.close(); run() } }
                        }
                    }
                    Rectangle { Layout.fillWidth: true; Layout.topMargin: 6; implicitHeight: 1; color: palette.mid; opacity: .5 }
                }
            }
        }
    }
}

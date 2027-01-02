// SPDX-License-Identifier: AGPL-3.0-or-later
// Ses records par exercice, avec leur courbe, et le temps de travail semaine par semaine.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    property var records: []
    property var weeks: []
    readonly property var areas: [
        {key: "tactics", name: qsTr("Tactique"), tint: "#4f7fb8"}, {key: "openings", name: qsTr("Ouvertures"), tint: "#b5853c"},
        {key: "endgames", name: qsTr("Finales"), tint: "#6b9a5b"}, {key: "strategy", name: qsTr("Stratégie"), tint: "#8a6bab"},
        {key: "play", name: qsTr("Parties jouées"), tint: "#b3605c"}, {key: "analysis", name: qsTr("Analyse"), tint: "#4d9a97"}]
    readonly property var names: ({
        "series:custom": qsTr("Séries composées"), "series:exam": qsTr("Examen blanc"), "series:twins": qsTr("Erreurs jumelles"), "series:defence": qsTr("Défenseur"), "series:challenge": qsTr("Défi du club"),
        "mind:0": qsTr("Visualisation"), "mind:1": qsTr("Trouver le plan"), "mind:MindMemory": qsTr("Mémoire"), "mind:MindDefence": qsTr("Qui défend quoi"), "mind:MindFollow": qsTr("Partie à l’aveugle"),
        "mind:MindSteps": qsTr("Puzzle à distance"), "mind:MindJudge": qsTr("Juger la position"), "mind:MindCalm": qsTr("Tactique ou coup calme ?"), "mind:MindIntuition": qsTr("Intuition"),
        "mind:MindThreat": qsTr("Trouver la menace"), "mind:MindBlunder": qsTr("Gaffe ou bon coup ?"), "mind:MindVoice": qsTr("À l’oreille"), "mind:MindLadder": qsTr("Calcul progressif"),
        "mind:MindOnly": qsTr("Le seul coup qui tient"), "mind:MindClock": qsTr("Gérer son temps"), "mind:MindComposition": qsTr("Composition"), "mind:MindHurry": qsTr("Dans l’urgence"),
        "mind:MindNet": qsTr("Mat en un et demi"), "mind:MindOrder": qsTr("Remettre dans l’ordre")})
    readonly property int goal: p.workGoal || 0
    readonly property int spent: weeks.length ? Math.round(weeks[weeks.length - 1].seconds / 60) : 0
    readonly property real most: Math.max(3600, goal * 60, ...weeks.map(w => w.seconds))
    title: qsTr("Records et temps de travail")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(740, parent.width - 24); height: Math.min(640, parent.height - 24)
    function hours(minutes) { return minutes < 60 ? qsTr("%1 min").arg(minutes) : qsTr("%1 h %2").arg(Math.floor(minutes / 60)).arg(String(minutes % 60).padStart(2, "0")) }
    function refresh() { records = backend.exerciseRecords(); weeks = backend.workWeeks(12) }
    onAboutToShow: refresh()
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        TTabBar {
            id: tabs; objectName: "recordsTabs"; Layout.fillWidth: true
            TTabButton { text: qsTr("Records") }
            TTabButton { text: qsTr("Temps de travail") }
        }
        Label {
            visible: tabs.currentIndex === 0 && !root.records.length; Layout.fillWidth: true; Layout.fillHeight: true; wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter; color: root.p.muted
            text: qsTr("Faites un exercice de calcul ou une série : vos records apparaîtront ici.")
        }
        ListView {
            id: list; objectName: "recordsList"; visible: tabs.currentIndex === 0 && root.records.length > 0; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 12
            model: root.records.length
            ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: row
                required property int index
                readonly property var one: root.records[index] || ({rows: []})
                width: list.width - 14; spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true; Layout.preferredWidth: 3; spacing: 1
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; font.weight: Font.DemiBold; text: root.names[row.one.kind] || "" }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                            text: root.backend.counted(qsTr("%1 séance(s)").arg(row.one.count || 0)) + " · " + qsTr("record %1 %").arg(row.one.best || 0)
                                + (row.one.pace > 0 ? " · " + qsTr("%1 s par position").arg(Math.round(row.one.pace)) : "") }
                }
                // Une barre par séance ; la meilleure ressort.
                Row {
                    Layout.preferredWidth: Math.min(210, root.width * .36); Layout.preferredHeight: 34; spacing: 2; layoutDirection: Qt.RightToLeft
                    Repeater {
                        model: row.one.rows.length
                        Item {
                            id: bar
                            required property int index
                            readonly property var seance: row.one.rows[row.one.rows.length - 1 - index] || ({})
                            width: 5; height: parent.height
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; radius: 2; height: Math.max(2, parent.height * (bar.seance.percent || 0) / 100); color: root.p.accentColor; opacity: bar.seance.percent === row.one.best ? 1 : .45 }
                            HoverHandler { id: over }
                            ToolTip.visible: over.hovered; ToolTip.text: (bar.seance.date || "") + " · " + (bar.seance.percent || 0) + " %"
                        }
                    }
                }
            }
        }
        ColumnLayout {
            visible: tabs.currentIndex === 1; Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12
            RowLayout {
                Layout.fillWidth: true; spacing: 10
                Label { objectName: "workWeek"; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(16 * root.p.textScale)
                        text: root.goal ? qsTr("%1 cette semaine, sur %2 visées").arg(root.hours(root.spent)).arg(root.hours(root.goal)) : qsTr("%1 cette semaine").arg(root.hours(root.spent)) }
                Label { text: qsTr("Objectif") }
                TSpinBox { objectName: "workGoal"; Accessible.name: qsTr("Objectif"); from: 0; to: 3000; stepSize: 30; value: root.goal; editable: true; textFromValue: v => v ? root.hours(v) : qsTr("aucun")
                           valueFromText: t => { const n = t.match(/\d+/g) || [0]; return n.length > 1 ? Number(n[0]) * 60 + Number(n[1]) : Number(n[0]) }
                           onValueModified: root.backend.setPreference("workGoal", value) }
            }
            Row {
                id: chart; objectName: "workChart"; Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 120; spacing: 6
                Repeater {
                    model: root.weeks.length
                    Item {
                        id: week
                        required property int index
                        readonly property var one: root.weeks[index] || ({areas: {}})
                        width: (chart.width - 6 * 11) / 12; height: chart.height
                        Column {
                            anchors.bottom: day.top; anchors.bottomMargin: 4; width: parent.width
                            Repeater {
                                model: root.areas.length
                                Rectangle {
                                    required property int index
                                    readonly property var area: root.areas[root.areas.length - 1 - index]
                                    width: week.width; color: area.tint; height: (week.height - day.height - 4) * ((week.one.areas || {})[area.key] || 0) / root.most
                                }
                            }
                        }
                        Label { id: day; anchors.bottom: parent.bottom; width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; color: root.p.muted; font.pixelSize: Math.round(10 * root.p.textScale)
                                text: week.one.monday ? week.one.monday.slice(8) + "/" + week.one.monday.slice(5, 7) : "" }
                        HoverHandler { id: over }
                        ToolTip.visible: over.hovered && (week.one.seconds || 0) > 0
                        ToolTip.text: root.areas.filter(a => (week.one.areas || {})[a.key]).map(a => a.name + " : " + root.hours(Math.round(week.one.areas[a.key] / 60))).join("\n")
                    }
                }
            }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 14
                Repeater {
                    model: root.areas
                    Row { required property var modelData; spacing: 5; Rectangle { width: 10; height: 10; radius: 2; color: modelData.tint; anchors.verticalCenter: parent.verticalCenter } Label { text: modelData.name } }
                }
            }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Seules comptent les minutes où vous vous servez de Trait64. Rien ne quitte votre appareil.") }
        }
    }
}

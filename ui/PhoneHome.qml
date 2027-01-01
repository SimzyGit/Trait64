// SPDX-License-Identifier: AGPL-3.0-or-later
// L'accueil du téléphone : ce qui attend aujourd'hui, la partie du jour, où l'on en était.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
PhonePage {
    id: root
    columns: width >= 860 ? 2 : 1
    required property var backend
    required property var shell
    readonly property var prefs: backend.preferences
    readonly property real unit: prefs.textScale
    readonly property var daily: (backend.puzzles || {}).daily || ({})
    component Card: Rectangle {
        default property alias content: body.data
        property string heading
        Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop; implicitHeight: body.implicitHeight + 28
        radius: 18; color: root.prefs.panel; border.color: root.prefs.line
        ColumnLayout {
            id: body
            x: 14; y: 14; width: parent.width - 28; spacing: 10
            Label { visible: text.length > 0; text: parent.parent.heading; font.weight: Font.DemiBold; font.pixelSize: Math.round(16 * root.unit) }
        }
    }
    PhoneTile {
        objectName: "mobileDaily"
        Layout.fillWidth: true; Layout.preferredWidth: 1; wide: true; accent: !root.daily.done; glyph: root.daily.done ? "check" : "puzzle"
        title: root.daily.done ? qsTr("Puzzle du jour résolu") : qsTr("Puzzle du jour")
        detail: root.daily.streak > 0 ? controller.counted(qsTr("Série de %1 jour(s)").arg(root.daily.streak)) : qsTr("Deux minutes pour s’y mettre.")
        onClicked: root.shell.daily()
    }
    PhoneTile {
        objectName: "mobileRound"
        readonly property var next: { root.prefs.nextRound; return root.backend.nextRoundText() }
        visible: next.length > 0; Layout.fillWidth: true; Layout.preferredWidth: 1; wide: true; glyph: "trophy"
        title: next[0] || ""; detail: next[1] || ""; onClicked: root.shell.open("round")
    }
    PhoneTile {
        objectName: "mobileMistakes"; visible: ((root.backend.puzzles || {}).mine || 0) > 0
        Layout.fillWidth: true; Layout.preferredWidth: 1; wide: true; glyph: "training"; title: qsTr("Vos propres fautes")
        detail: qsTr("S’exercer sur mes fautes"); onClicked: root.backend.startPuzzle("", "mine")
    }
    PhoneTile {
        Layout.fillWidth: true; Layout.preferredWidth: 1; wide: true; visible: root.backend.state.title !== undefined && (root.backend.state.canBack || root.backend.state.canForward)
        glyph: "resume"; title: root.backend.state.playing ? qsTr("Reprendre la partie") : qsTr("Reprendre l’étude"); detail: root.backend.state.title || ""
        onClicked: root.shell.page = 2
    }
    PhoneTools { Layout.fillWidth: true; Layout.columnSpan: root.columns; tools: root.shell.homeBar }
    Card {
        heading: qsTr("Aujourd’hui"); visible: plan.items.length > 0
        Repeater {
            model: root.today.length
            RowLayout {
                required property int index
                readonly property var modelData: root.today[index] || ({})
                Layout.fillWidth: true; spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 1
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: modelData.title || "" }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: modelData.detail || ""; color: root.prefs.muted; font.pixelSize: Math.round(12 * root.unit) }
                }
                TButton { text: qsTr("Commencer"); enabled: !root.backend.busy && !root.backend.state.training; onClicked: modelData.run() }
            }
        }
    }
    readonly property var plan: shell.plan
    readonly property var today: plan.items.filter(item => item.title !== qsTr("Puzzle du jour")).slice(0, 3)
    Card {
        heading: qsTr("La partie du jour"); visible: day.fens.length > 1
        DayGame { id: day; Layout.fillWidth: true; backend: root.backend; side: Math.min(170, root.width * .4); onOpened: root.shell.page = 2 }
    }
    Card {
        heading: qsTr("Mon activité")
        ActivityPanel { Layout.fillWidth: true; backend: root.backend; steps: false }
        TButton { text: qsTr("Mes étapes"); onClicked: root.shell.open("activity") }
    }
}

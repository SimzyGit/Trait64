// SPDX-License-Identifier: AGPL-3.0-or-later
// L'avis du moteur à mesure qu'il creuse : on voit à quelle profondeur il change de coup.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    property var rows: []
    readonly property var turns: rows.filter(r => r.changed)
    title: qsTr("L’avis selon la profondeur")
    anchors.centerIn: parent; modal: false; standardButtons: Dialog.Close
    width: Math.min(560, parent.width - 24); height: Math.min(560, parent.height - 24)
    onAboutToShow: { rows = backend.depthTrail(); if (!backend.state.analysis && p.enginePath) backend.toggleAnalysis() }
    Connections { target: root.backend; enabled: root.visible; function onEngineChanged() { if (!pace.running) pace.start() } function onChanged() { root.rows = root.backend.depthTrail() } }
    Timer { id: pace; interval: 300; onTriggered: root.rows = root.backend.depthTrail() }
    ColumnLayout {
        anchors.fill: parent; spacing: 8
        Label {
            objectName: "depthSummary"; Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: !root.rows.length ? qsTr("Lancez l’analyse : chaque profondeur s’inscrira ici.")
                : !root.turns.length ? qsTr("Même coup depuis la profondeur %1 : %2.").arg(root.rows[0].depth).arg(root.rows[0].san)
                : qsTr("%1 depuis la profondeur %2 ; avant, le moteur préférait autre chose.").arg(root.rows[root.rows.length - 1].san).arg(root.turns[root.turns.length - 1].depth)
        }
        ListView {
            id: list; objectName: "depthRows"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.rows
            ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: row
                required property var modelData
                width: list.width - 12; spacing: 12
                Label { text: row.modelData.depth; horizontalAlignment: Text.AlignRight; color: palette.placeholderText; Layout.preferredWidth: 30 * root.p.uiScale }
                Label { text: row.modelData.san; font.weight: row.modelData.changed ? Font.Bold : Font.Normal; color: row.modelData.changed ? root.p.caution : palette.text; Layout.preferredWidth: 70 * root.p.uiScale }
                // Le trait du milieu est l'égalité ; cinq pions remplissent la moitié.
                Item {
                    id: bar; Layout.fillWidth: true; implicitHeight: 12 * root.p.uiScale
                    readonly property real part: Math.max(-1, Math.min(1, row.modelData.score / 5))
                    Rectangle { width: 1; height: parent.height; x: parent.width / 2; color: palette.placeholderText }
                    Rectangle { height: parent.height; radius: 2; color: root.p.accentColor; opacity: .7; width: Math.abs(bar.part) * bar.width / 2; x: bar.part < 0 ? bar.width / 2 - width : bar.width / 2 }
                }
                Label { text: row.modelData.eval; horizontalAlignment: Text.AlignRight; Layout.preferredWidth: 60 * root.p.uiScale }
            }
        }
    }
}

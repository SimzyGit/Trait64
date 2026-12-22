// SPDX-License-Identifier: AGPL-3.0-or-later
// La séance du jour : vingt minutes découpées en étapes d'après ses points faibles. Un bandeau
// en haut de la fenêtre donne l'étape et le temps ; on passe à la suivante quand on veut.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
Rectangle {
    id: root
    property var steps: [] // [{title, minutes, run}]
    property int step: -1
    property int remaining: 0 // secondes de l'étape en cours
    property int spent: 0
    readonly property bool running: step >= 0
    readonly property var current: steps[step] || ({})
    signal finished(int minutes)
    visible: running
    implicitHeight: running ? row.implicitHeight + 10 : 0
    color: palette.alternateBase
    function begin(list) { if (!list.length) return; steps = list; spent = 0; open(0) }
    function open(index) { step = index; remaining = Math.round(steps[index].minutes * 60); steps[index].run() }
    function next() { if (step + 1 < steps.length) open(step + 1); else end() }
    function end() { step = -1; finished(Math.max(1, Math.round(spent / 60))) }
    Timer { interval: 1000; repeat: true; running: root.running; onTriggered: { ++root.spent; if (root.remaining > 0) --root.remaining } }
    RowLayout {
        id: row
        anchors.verticalCenter: parent.verticalCenter; x: 14; width: parent.width - 28; spacing: 12
        Label { objectName: "sessionStep"; text: qsTr("Séance · étape %1 sur %2").arg(root.step + 1).arg(root.steps.length); color: palette.placeholderText }
        Label { text: root.current.title || ""; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
        Label { text: root.remaining > 0 ? Math.floor(root.remaining / 60) + ":" + String(root.remaining % 60).padStart(2, "0") : qsTr("temps écoulé"); font.weight: Font.DemiBold; color: root.remaining > 0 ? palette.text : palette.highlight }
        TButton { text: qsTr("Rouvrir"); flat: true; onClicked: root.current.run() }
        TButton { objectName: "sessionNext"; text: root.step + 1 < root.steps.length ? qsTr("Étape suivante") : qsTr("Terminer la séance"); accent: true; onClicked: root.next() }
        TButton { flat: true; text: "×"; Accessible.name: qsTr("Arrêter la séance"); onClicked: root.end() }
    }
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: palette.mid }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// L'activité des derniers mois, un carré par jour, et les étapes franchies. Se pose dans une
// page ou dans une fenêtre.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ColumnLayout {
    id: root
    property var backend
    property bool steps: true
    property var prefs: backend.preferences
    property var report: ({days: []})
    property var milestones: []
    property int picked: -1
    readonly property int weeks: Math.max(8, Math.min(53, Math.floor((width + 3) / (cell + 3))))
    readonly property real cell: 14 * (prefs.touch ? 1.15 : 1)
    readonly property int busiest: Math.max(4, ...report.days)
    readonly property var names: ({
        puzzles: qsTr("Puzzles résolus"), rush: qsTr("Meilleure course"), reviews: qsTr("Cartes révisées"),
        played: qsTr("Parties jouées ici"), analysed: qsTr("Parties passées au bilan"), games: qsTr("Parties dans la bibliothèque"),
        coordinates: qsTr("Coordonnées en 30 s"), streak: qsTr("Jours d’affilée")})
    spacing: 10
    function refresh() { report = backend.activity(weeks); if (steps) milestones = backend.milestones(); picked = -1 }
    function dayText(index) {
        const day = new Date(report.first + "T12:00:00")
        day.setDate(day.getDate() + index)
        return day.toLocaleDateString(Qt.locale(prefs.language === "auto" ? "" : prefs.language), Locale.LongFormat) + " · " + controller.counted(qsTr("%1 exercice(s)").arg(report.days[index]))
    }
    onWeeksChanged: if (visible) Qt.callLater(refresh)
    onVisibleChanged: if (visible) Qt.callLater(refresh)
    Component.onCompleted: refresh()
    // Un seul dessin plutôt que trois cent soixante-dix carrés.
    Canvas {
        id: calendar
        objectName: "activityCalendar"
        Layout.fillWidth: true; implicitHeight: 7 * (root.cell + 3)
        readonly property var days: root.report.days
        onDaysChanged: requestPaint()
        onWidthChanged: requestPaint()
        Connections { target: root.backend; function onPreferencesChanged() { calendar.requestPaint() } }
        onPaint: {
            const ctx = getContext("2d"), pitch = root.cell + 3, tint = Qt.color(root.prefs.accentColor), empty = Qt.color(root.prefs.line)
            ctx.reset()
            for (let i = 0; i < days.length; ++i) {
                const count = days[i]
                ctx.fillStyle = count ? Qt.rgba(tint.r, tint.g, tint.b, .3 + .7 * Math.min(1, Math.sqrt(count / root.busiest))) : Qt.rgba(empty.r, empty.g, empty.b, .55)
                ctx.beginPath(); ctx.roundedRect(Math.floor(i / 7) * pitch, i % 7 * pitch, root.cell, root.cell, 3, 3); ctx.fill()
            }
        }
        MouseArea {
            anchors.fill: parent; hoverEnabled: true
            function at(x, y) { const index = Math.floor(x / (root.cell + 3)) * 7 + Math.min(6, Math.floor(y / (root.cell + 3))); return index >= 0 && index < root.report.days.length ? index : -1 }
            onPositionChanged: mouse => root.picked = at(mouse.x, mouse.y)
            onClicked: mouse => root.picked = at(mouse.x, mouse.y)
            onExited: root.picked = -1
        }
    }
    Label {
        Layout.fillWidth: true; elide: Text.ElideRight; color: root.prefs.muted
        text: root.picked >= 0 ? root.dayText(root.picked)
             : root.report.total ? controller.counted(qsTr("%1 exercice(s) · série de %2 jour(s)").arg(root.report.total).arg(root.report.streak))
                                 : qsTr("Un puzzle, une révision, une partie : chaque jour actif se colore.")
    }
    GridLayout {
        visible: root.steps; Layout.fillWidth: true
        columns: Math.max(1, Math.floor(root.width / 230)); columnSpacing: 14; rowSpacing: 10
        Repeater {
            model: root.steps ? root.milestones.length : 0
            ColumnLayout {
                id: row
                required property int index
                readonly property var modelData: root.milestones[index]
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 4
                RowLayout {
                    Layout.fillWidth: true
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: root.names[row.modelData.key] }
                    Label { font.weight: Font.DemiBold; text: Number(row.modelData.value).toLocaleString(Qt.locale(), "f", 0) + (row.modelData.next ? " / " + Number(row.modelData.next).toLocaleString(Qt.locale(), "f", 0) : "") }
                }
                // Une barre par palier : pleine s'il est franchi, en cours pour le suivant.
                RowLayout {
                    Layout.fillWidth: true; spacing: 3
                    Repeater {
                        model: row.modelData.levels
                        Rectangle {
                            id: bar
                            required property int index
                            Layout.fillWidth: true; implicitHeight: 5; radius: 2.5; color: root.prefs.line
                            Rectangle {
                                height: parent.height; radius: parent.radius; color: root.prefs.accentColor
                                width: parent.width * (bar.index < row.modelData.level ? 1 : bar.index > row.modelData.level ? 0
                                       : Math.max(0, (row.modelData.value - row.modelData.reached) / Math.max(1, row.modelData.next - row.modelData.reached)))
                            }
                        }
                    }
                }
            }
        }
    }
}

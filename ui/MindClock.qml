// SPDX-License-Identifier: AGPL-3.0-or-later
// Gérer son temps : huit positions, faciles et dures mêlées, une seule pendule. À la fin, où
// sont passées les secondes, et si elles étaient bien placées.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    property var host
    property var quiz: ({}) // le cadre la vide en changeant d'exercice
    property var series: []
    property var times: []
    property var hits: []
    property real remaining: 0
    property real since: 0
    readonly property int at: times.length
    readonly property real budget: [300, 180, 100][host ? host.level - 1 : 1] || 180
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: ready && (at >= series.length || remaining <= 0)
    readonly property var order: series.map((s, i) => i).sort((a, b) => series[a].rating - series[b].rating)
    // La moitié la plus facile a-t-elle mangé le temps ? Les dures ont-elles été bâclées ?
    readonly property string advice: {
        if (!answered || !times.length) return ""
        const spent = times.reduce((a, b) => a + b, 0), half = order.slice(0, Math.floor(series.length / 2))
        const easy = half.reduce((sum, i) => sum + (times[i] || 0), 0), hurried = order.slice(-3).filter(i => i < times.length && !hits[i] && times[i] < budget / series.length * .6)
        if (times.length < series.length) return controller.counted(qsTr("Le temps est tombé avant la fin : %1 position(s) jamais vue(s). Une position qui résiste ne mérite pas plus du tiers de ce qui reste.").arg(series.length - times.length))
        if (spent > 0 && easy / spent > .5) return qsTr("%1 % du temps est parti sur la moitié la plus facile : décidez plus vite quand le coup se voit.").arg(Math.round(100 * easy / spent))
        if (hurried.length) return controller.counted(qsTr("%1 position(s) difficile(s) décidée(s) trop vite : il vous restait de quoi vérifier.").arg(hurried.length))
        return remaining > budget * .3 ? qsTr("Il restait %1 secondes : vous pouviez en donner aux positions manquées.").arg(Math.round(remaining)) : qsTr("Votre temps était bien réparti.")
    }
    function next() { const all = host.backend.clockSeries(); series = all; times = []; hits = []; remaining = budget; since = 0; quiz = all[0] || {} }
    function play(move) {
        const good = move === series[at].answer.substring(0, 4)
        hits = hits.concat([good]); times = times.concat([since]); since = 0
        if (at < series.length) quiz = series[at]
        host.judged(good)
    }
    Timer {
        running: root.ready && !root.answered && root.visible && root.host && root.host.visible; repeat: true; interval: 100
        onTriggered: { root.remaining = Math.max(0, root.remaining - .1); root.since += .1 }
    }
    MoveBoard {
        objectName: "clockBoard"; visible: !root.answered
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; flipped: !!root.quiz.flipped; interactive: root.ready && !root.answered
        onMoved: move => root.play(move)
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; Layout.columnSpan: root.answered ? 2 : 1; spacing: 8
        Label { objectName: "clockLeft"; visible: !root.answered; font.pixelSize: Math.round(30 * controller.preferences.textScale); font.weight: Font.DemiBold;
                color: root.remaining < 20 ? controller.preferences.bad : palette.windowText; text: Math.floor(root.remaining / 60) + ":" + String(Math.floor(root.remaining % 60)).padStart(2, "0") }
        Label { visible: !root.answered; text: qsTr("Position %1 sur %2").arg(root.at + 1).arg(root.series.length) }
        Label { visible: !root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Jouez le meilleur premier coup. Certaines positions se décident en cinq secondes, d’autres en méritent trente.") }
        Label { objectName: "clockAdvice"; visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold; text: root.advice }
        // De la plus facile à la plus dure : la barre dit le temps, la couleur la réponse.
        Rows {
            model: root.answered ? root.order.length : 0
            RowLayout {
                id: bar
                required property int index
                readonly property int which: root.order[index] ?? 0
                readonly property real time: root.times[which] ?? 0
                readonly property bool seen: which < root.times.length
                Layout.fillWidth: true; spacing: 8
                Label { Layout.preferredWidth: 44 * controller.preferences.uiScale; text: (root.series[bar.which] || {}).rating || ""; color: palette.placeholderText }
                Item {
                    Layout.fillWidth: true; implicitHeight: 14
                    Rectangle { height: parent.height; radius: 4; width: Math.max(3, parent.width * bar.time / Math.max(1, ...root.times)); visible: bar.seen; color: root.hits[bar.which] ? controller.preferences.good : controller.preferences.bad }
                }
                Label { Layout.preferredWidth: 110 * controller.preferences.uiScale; horizontalAlignment: Text.AlignRight; elide: Text.ElideRight
                        text: !bar.seen ? qsTr("jamais vue") : qsTr("%1 s · %2").arg(Math.round(bar.time)).arg((root.series[bar.which] || {}).san || "") }
            }
        }
    }
}

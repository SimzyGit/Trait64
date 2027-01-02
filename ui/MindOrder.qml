// SPDX-License-Identifier: AGPL-3.0-or-later
// Remettre dans l'ordre : huit demi-coups d'une vraie partie, mélangés. On les pose un à un, et
// l'échiquier suit.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    property var host
    property var quiz: ({}) // {title, from, steps: [{san, fen}]}
    property var order: []  // l'ordre mélangé : rangs dans `steps`
    property int done: 0
    property int slips: 0
    property int wrong: -1
    readonly property var steps: quiz.steps || []
    readonly property bool ready: steps.length > 0
    readonly property bool answered: ready && done >= steps.length
    function next() {
        const game = host.backend.followQuiz(), all = game.steps || [], size = [6, 8, 12][host.level - 1] || 8
        if (all.length < size + 8) { quiz = {}; return }
        // Après l'ouverture : avant, la mémoire suffirait.
        const from = 8 + Math.floor(Math.random() * (all.length - size - 8)), some = all.slice(from, from + size), mixed = some.map((s, i) => i)
        for (let i = mixed.length - 1; i > 0; --i) { const j = Math.floor(Math.random() * (i + 1)); [mixed[i], mixed[j]] = [mixed[j], mixed[i]] }
        done = 0; slips = 0; wrong = -1; order = mixed
        quiz = {fen: all[from - 1].fen, title: game.title, from: from, steps: some}
    }
    // Deux coups identiques ne se distinguent pas : l'un vaut l'autre.
    function place(rank) {
        if (answered || steps[rank].san !== steps[done].san) { if (!answered) { wrong = rank; ++slips } return }
        if (rank !== done) { const swapped = order.slice(), a = swapped.indexOf(rank), b = swapped.indexOf(done); [swapped[a], swapped[b]] = [swapped[b], swapped[a]]; order = swapped }
        wrong = -1; ++done
        if (answered) host.judged(slips === 0 ? 1 : slips <= 2 ? .5 : 0)
    }
    function numbered(i) { const ply = quiz.from + i; return (ply % 2 === 0 ? (ply / 2 + 1) + "." : i === 0 ? Math.floor(ply / 2 + 1) + "… " : "") + steps[i].san }
    MiniBoard {
        objectName: "orderBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.done ? root.steps[root.done - 1].fen : root.quiz.fen || ""
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
        Label { Layout.fillWidth: true; elide: Text.ElideRight; font.bold: true; text: root.quiz.title || "" }
        Label { visible: !root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Touchez les coups dans l’ordre où ils ont été joués.") }
        Label { visible: root.done > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(17 * controller.preferences.textScale)
                text: root.steps.slice(0, root.done).map((s, i) => root.numbered(i)).join(" ") }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6; visible: !root.answered
            Repeater {
                model: root.order.length
                TButton {
                    required property int index
                    readonly property int rank: root.order[index] ?? -1
                    objectName: "orderMove" + rank
                    visible: rank >= root.done; text: (root.steps[rank] || {}).san || ""
                    palette.buttonText: rank === root.wrong ? controller.preferences.bad : root.palette.buttonText
                    onClicked: root.place(rank)
                }
            }
        }
        Label { objectName: "orderVerdict"; visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.slips ? controller.preferences.caution : controller.preferences.good
                text: root.slips ? controller.counted(qsTr("Retrouvé, avec %1 erreur(s).").arg(root.slips)) : qsTr("Juste, du premier au dernier !") }
    }
}

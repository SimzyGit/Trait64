// SPDX-License-Identifier: AGPL-3.0-or-later
// Qui défend quoi : désigner les pièces sans défense, les pièces en prise, ou les défenseurs
// d'une case.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10
    property var host
    property var quiz: ({})
    property var picked: []
    property bool answered: false
    readonly property bool ready: !!quiz.fen
    readonly property bool correct: (quiz.answer || []).length === picked.length && picked.every(s => quiz.answer.includes(s))
    readonly property string question: {
        const side = quiz.white ? qsTr("Blancs") : qsTr("Noirs")
        if (quiz.kind === "undefended") return qsTr("Désignez toutes les pièces des %1 qu’aucune autre ne défend (roi exclu).").arg(side)
        if (quiz.kind === "hanging") return qsTr("Désignez les pièces des %1 en prise : celles que l’adversaire gagnerait à prendre, échanges compris.").arg(side)
        return qsTr("Désignez toutes les pièces des %1 qui défendent %2.").arg(side).arg(quiz.square || "")
    }
    columnSpacing: 16
    function next() { answered = false; picked = []; quiz = host.backend.defenceQuiz() }
    function check() { answered = true; host.judged(correct) }

    MiniBoard {
        objectName: "defenceBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; interactive: root.ready && !root.answered
        marks: {
            const out = {}
            if (root.quiz.square) out[root.quiz.square] = "#1565c0"
            for (const s of root.picked) out[s] = root.answered && !root.quiz.answer.includes(s) ? controller.preferences.bad : controller.preferences.good
            if (root.answered) for (const s of root.quiz.answer) if (!root.picked.includes(s)) out[s] = "#ef6c00"
            return out
        }
        onSquareClicked: square => root.picked = root.picked.includes(square) ? root.picked.filter(s => s !== square) : root.picked.concat([square])
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
        Label { visible: root.ready; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.bold: true; text: root.question }
        TButton { visible: root.ready && !root.answered; objectName: "defenceCheck"; text: qsTr("Vérifier"); accent: true; onClicked: root.check() }
        Label {
            visible: root.answered; objectName: "defenceVerdict"; Layout.fillWidth: true; wrapMode: Text.WordWrap
            color: root.correct ? controller.preferences.good : controller.preferences.bad
            text: root.correct ? qsTr("Juste !") : qsTr("Il fallait : %1. En orange, les oubliées ; en rouge, les pièces de trop.").arg((root.quiz.answer || []).join(", "))
        }
    }
}

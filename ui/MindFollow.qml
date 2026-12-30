// SPDX-License-Identifier: AGPL-3.0-or-later
// Suivre à l'aveugle : une partie se déroule coup par coup, les pièces s'effacent peu à peu,
// et tous les dix demi-coups une question vérifie qu'on la voit encore.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10
    property var host
    property var quiz: ({})
    property int ply: 0
    property string picked: ""
    property bool asking: false
    readonly property var steps: quiz.steps || []
    readonly property var question: (quiz.questions || {})[ply] || ({})
    readonly property bool ready: steps.length > 0
    readonly property bool answered: ready && ply === steps.length && !asking
    // Le niveau dit à quelle vitesse les pièces disparaissent : aux trois quarts de la partie,
    // à la moitié, ou au quart.
    readonly property real fade: Math.max(0, 1 - ply / (steps.length * [.75, .5, .25][host.level - 1] || 1))
    columnSpacing: 16
    function next() { quiz = host.backend.followQuiz(); ply = 0; asking = false; picked = "" }
    function advance() {
        if (asking || ply >= steps.length) return
        ++ply; picked = ""
        asking = !!question.square
    }
    function answer(code) { if (picked !== "" || !asking) return; picked = code || "-"; asking = false; host.judged(question.answer === code) }
    function numbered(i) { return (i % 2 === 0 ? (i / 2 + 1) + ". " : "") + steps[i].san }

    MiniBoard {
        objectName: "followBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.ply > 0 ? root.steps[root.ply - 1].fen : root.quiz.fen || ""
        pieceOpacity: root.picked !== "" || root.answered ? 1 : root.fade
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
        Label { visible: root.ready; text: root.quiz.title || ""; font.bold: true; elide: Text.ElideRight; Layout.fillWidth: true }
        Label {
            visible: root.ply > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(17 * controller.preferences.textScale)
            text: { const from = Math.max(0, root.ply - 6 - root.ply % 2), out = []; for (let i = from; i < root.ply; ++i) out.push(root.numbered(i)); return out.join(" ") }
        }
        TButton { visible: root.ready && !root.asking && !root.answered; objectName: "followNext"; text: qsTr("Coup suivant"); accent: true; onClicked: root.advance() }
        Label { visible: root.asking; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.bold: true; text: qsTr("Qu’y a-t-il maintenant en %1 ?").arg(root.question.square || "") }
        GridLayout {
            visible: root.asking; columns: 6; columnSpacing: 6; rowSpacing: 6
            Repeater {
                model: 12
                TButton {
                    required property int index
                    readonly property string code: root.host.pieces[Math.floor(index / 6)][index % 6]
                    objectName: "followPiece" + code; implicitWidth: 44; implicitHeight: 44
                    contentItem: Piece { code: parent.code; width: 32; height: 32 }
                    Accessible.name: root.host.pieceName(code); onClicked: root.answer(code)
                }
            }
        }
        TButton { visible: root.asking; objectName: "followEmpty"; text: qsTr("Case vide"); onClicked: root.answer("") }
        Label {
            visible: root.picked !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap
            readonly property bool correct: (root.picked === "-" ? "" : root.picked) === root.question.answer
            color: correct ? controller.preferences.good : controller.preferences.bad
            text: (correct ? qsTr("Juste !") : qsTr("Non.")) + " " + qsTr("En %1 : %2.").arg(root.question.square || "").arg(root.host.pieceName(root.question.answer))
        }
    }
}

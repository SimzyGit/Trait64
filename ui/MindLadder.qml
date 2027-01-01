// SPDX-License-Identifier: AGPL-3.0-or-later
// Calcul progressif : toute la combinaison, d'un coup à cinq, sans qu'une pièce bouge. Les
// réponses adverses s'écrivent ; l'échiquier reste sur la position de départ.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    property var host
    property var quiz: ({})
    property int done: 0 // demi-coups trouvés ou répondus
    property string wrong: ""
    property bool revealed: false
    readonly property var line: quiz.line || []
    readonly property bool ready: !!quiz.fen
    readonly property bool found: ready && done >= line.length
    readonly property bool answered: found || revealed
    readonly property int own: Math.ceil(line.length / 2)
    readonly property int found_: Math.ceil(done / 2)
    function next() { done = 0; wrong = ""; revealed = false; quiz = host.backend.ladderQuiz(host.level) }
    function play(move) {
        if (move === line[done].substring(0, 4)) { wrong = ""; done = Math.min(line.length, done + 2); if (found) host.judged(1) }
        else { wrong = move; revealed = true; host.judged(0) }
    }
    MoveBoard {
        id: board
        objectName: "ladderBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; flipped: !!root.quiz.flipped; free: root.done > 0
        interactive: root.ready && !root.answered; wrong: root.wrong
        onMoved: move => root.play(move)
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
        Label { font.bold: true; text: root.quiz.flipped ? qsTr("Trait aux Noirs") : qsTr("Trait aux Blancs") }
        Label { visible: !root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: root.own > 1 ? qsTr("Coup %1 sur %2. Les pièces ne bougent pas : touchez la case d’où part la pièce, puis celle où elle va.").arg(root.found_ + 1).arg(root.own) : qsTr("Un seul coup à trouver. Touchez la pièce, puis sa case d’arrivée.") }
        Label { objectName: "ladderLine"; visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(17 * controller.preferences.textScale)
                text: root.host.moveText({moves: (root.quiz.sans || []).slice(0, root.answered ? undefined : root.done), firstMove: Number((root.quiz.fen || "").split(" ")[5] || 1), whiteFirst: !root.quiz.flipped}) }
        Label { objectName: "ladderVerdict"; visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.found ? controller.preferences.good : controller.preferences.bad
                text: root.found ? qsTr("Juste, jusqu’au bout !") : qsTr("Non : il fallait %1 au coup %2.").arg((root.quiz.sans || [])[root.done] || "").arg(root.found_ + 1) }
        TButton { visible: root.ready && !root.answered; flat: true; text: qsTr("Voir la suite"); onClicked: { root.revealed = true; root.host.judged(0) } }
    }
}

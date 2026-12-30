// SPDX-License-Identifier: AGPL-3.0-or-later
// Gaffe ou bon coup ? Un coup réellement joué, montré avant d'être posé sur l'échiquier. On
// se prononce, puis le bilan de la partie dit ce qu'il a coûté.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

GridLayout {
    id: root
    property var host
    property var quiz: ({})
    property int picked: -1 // 1 : gaffe, 0 : bon coup
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: picked >= 0
    readonly property bool found: (picked === 1) === !!quiz.blunder
    readonly property bool black: (quiz.fen || "").split(" ")[1] === "b"
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    function next() { picked = -1; quiz = host.backend.blunderQuiz() }
    function answer(blunder) { if (answered || !ready) return; picked = blunder; host.judged(found ? 1 : 0) }
    MiniBoard {
        objectName: "blunderBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; flipped: root.black; arrow: root.quiz.uci || ""
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 8
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(17 * controller.preferences.textScale); font.bold: true
            text: (root.black ? qsTr("Les Noirs ont joué %1") : qsTr("Les Blancs ont joué %1")).arg(root.quiz.san || "")
        }
        TButton { objectName: "blunderGood"; Layout.fillWidth: true; text: qsTr("Bon coup"); enabled: !root.answered; accent: root.answered && !root.quiz.blunder; onClicked: root.answer(0) }
        TButton { objectName: "blunderBad"; Layout.fillWidth: true; text: qsTr("Gaffe"); enabled: !root.answered; accent: root.answered && !!root.quiz.blunder; onClicked: root.answer(1) }
        Label { objectName: "blunderVerdict"; visible: root.answered; font.bold: true; color: root.found ? controller.preferences.good : controller.preferences.bad; text: root.found ? qsTr("Juste !") : qsTr("Non.") }
        Label {
            visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: root.quiz.blunder ? qsTr("Les chances de gain passent de %1 % à %2 %. Il fallait jouer %3.").arg(root.quiz.before).arg(root.quiz.after).arg(root.quiz.best || "")
                                    : qsTr("Les chances de gain restent autour de %1 %.").arg(root.quiz.after || 0)
        }
        Label {
            visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: [(root.quiz.white || "?") + " – " + (root.quiz.black || "?"), root.quiz.date || ""].filter(t => t).join(", ")
        }
        TButton { visible: root.answered; text: qsTr("Ouvrir la partie"); onClicked: { root.host.backend.loadGameAtPly(root.quiz.game, root.quiz.ply); root.host.close() } }
    }
}

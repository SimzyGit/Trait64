// SPDX-License-Identifier: AGPL-3.0-or-later
// Dans l'urgence : une faute de vos parties, commise presque sans temps. La même position, et
// les mêmes secondes qu'alors.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10; columnSpacing: 16
    property var host
    property var quiz: ({})
    property string picked: ""
    property real left_: 0
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: ready && (picked !== "" || left_ <= 0)
    readonly property bool correct: picked !== "" && picked === (quiz.answer || "").substring(0, 4)
    function next() { picked = ""; const one = host.backend.hurriedQuiz(); left_ = one.seconds || 0; quiz = one }
    Timer {
        interval: 100; repeat: true; running: root.ready && !root.answered && root.visible && root.host && root.host.visible
        onTriggered: { root.left_ = Math.max(0, root.left_ - .1); if (root.left_ <= 0) root.host.judged(0) }
    }
    MoveBoard {
        objectName: "hurryBoard"
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""; flipped: black; interactive: root.ready && !root.answered
        arrow: root.answered ? root.quiz.answer || "" : ""; wrong: root.answered && !root.correct ? root.picked : ""
        onMoved: move => { root.picked = move; root.host.judged(root.correct) }
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
        Label { objectName: "hurryLeft"; font.pixelSize: Math.round(30 * controller.preferences.textScale); font.weight: Font.DemiBold; color: root.left_ < 10 ? controller.preferences.bad : palette.windowText; text: qsTr("%1 s").arg(Math.ceil(root.left_)) }
        Label { visible: !root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("C’est tout ce qu’il vous restait dans cette partie. Trouvez mieux, dans le même temps.") }
        Label { objectName: "hurryVerdict"; visible: root.answered; font.bold: true; color: root.correct ? controller.preferences.good : controller.preferences.bad; text: root.correct ? qsTr("Juste !") : root.picked === "" ? qsTr("Temps écoulé !") : qsTr("Non.") }
        Label { visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("La suite : %1").arg(root.quiz.line || "") + "\n" + qsTr("Vous aviez joué %1.").arg(root.quiz.played || "") }
        Label { visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: (root.quiz.white || "?") + " – " + (root.quiz.black || "?") + ", " + (root.quiz.date || "") }
        TButton { visible: root.answered; text: qsTr("Ouvrir la partie"); onClicked: { root.host.backend.loadGameAtPly(root.quiz.game, root.quiz.ply); root.host.close() } }
    }
}

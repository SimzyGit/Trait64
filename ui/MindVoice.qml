// SPDX-License-Identifier: AGPL-3.0-or-later
// À l'oreille : la position est dite à voix haute, on la garde en tête et l'on annonce le coup,
// au micro ou au clavier. L'échiquier n'apparaît qu'avec la réponse.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ColumnLayout {
    id: root
    property var host
    property var quiz: ({})
    property bool answered: false
    property bool correct: false
    property string heard: ""
    readonly property bool ready: !!quiz.fen
    readonly property bool listening: host?.backend.voice?.state === "listening"
    spacing: 12
    function next() {
        answered = correct = false; heard = ""; typed.text = ""
        quiz = host.backend.voiceQuiz(host.level)
        host.backend.listenFor(quiz.fen || "")
        if (quiz.spoken) host.backend.say(quiz.spoken)
    }
    function judge(right) {
        if (answered || !ready) return
        correct = right; answered = true
        host.judged(right)
        host.backend.say((right ? qsTr("Juste !") : qsTr("Non.")) + " " + quiz.line)
        if (listening) following.restart()
    }
    function check() {
        const verdict = host.backend.judgeTyped(quiz.fen, typed.text, quiz.answer)
        heard = verdict < 0 ? typed.text : ""
        if (verdict >= 0) judge(verdict === 1)
    }
    // Le micro ouvert, les mains restent libres : la position suivante vient toute seule.
    Timer { id: following; interval: 5000; onTriggered: if (root.visible && root.answered) root.next() }
    Connections {
        target: root.host ? root.host.backend : null
        function onSpokenAnswer(uci, text) { if (!root.visible) return; root.heard = uci ? "" : text; if (uci) root.judge(uci === root.quiz.answer) }
    }
    onVisibleChanged: if (!visible && host) { following.stop(); host.backend.listenFor("") }
    Component.onDestruction: if (host) host.backend.listenFor("")

    Label { visible: root.ready && !root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(17 * controller.preferences.textScale)
            text: shown.checked ? root.quiz.spoken || "" : qsTr("Écoutez, puis annoncez le meilleur coup.") }
    Flow {
        visible: root.ready && !root.answered; Layout.fillWidth: true; spacing: 8
        TButton { text: qsTr("Répéter"); onClicked: root.host.backend.say(root.quiz.spoken) }
        TButton { objectName: "voiceListen"; accent: root.listening; text: root.listening ? qsTr("Couper le micro") : qsTr("Répondre à la voix"); onClicked: root.host.backend.toggleVoiceInput() }
        TCheckBox { id: shown; text: qsTr("Lire le texte") }
    }
    RowLayout {
        visible: root.ready && !root.answered; spacing: 8
        TTextField { id: typed; objectName: "voiceTyped"; Layout.preferredWidth: 140; placeholderText: qsTr("Votre coup"); onAccepted: root.check() }
        TButton { text: qsTr("Vérifier"); accent: true; enabled: typed.text.trim() !== ""; onClicked: root.check() }
        TButton { text: qsTr("Voir la solution"); onClicked: root.judge(false) }
    }
    Label { visible: root.heard !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: controller.preferences.bad; text: qsTr("Coup non compris : « %1 »").arg(root.heard) }
    Label {
        objectName: "voiceVerdict"; visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap
        color: root.correct ? controller.preferences.good : controller.preferences.bad
        text: (root.correct ? qsTr("Juste !") : qsTr("Non.")) + " " + qsTr("La suite : %1").arg(root.quiz.line || "")
    }
    MiniBoard {
        visible: root.answered; Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: Math.min(root.host ? root.host.boardSize : 300, root.height * .75); Layout.preferredHeight: Layout.preferredWidth
        fen: root.answered ? root.quiz.fen || "" : ""; flipped: !!root.quiz.flipped; arrow: root.quiz.answer || ""
    }
    Item { Layout.fillHeight: true }
}

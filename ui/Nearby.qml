// SPDX-License-Identifier: AGPL-3.0-or-later
// L'échiquier partagé : on choisit ce que l'autre pourra faire, il scanne le code avec son
// téléphone relié au même réseau, et l'échiquier s'ouvre dans son navigateur.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    readonly property var info: backend.nearby
    readonly property var guests: info.guests || []
    readonly property var modes: ["play", "ask", "watch", "duel", "vote", "quiz"]
    signal screenRequested()
    readonly property var seated: guests.find(g => g.seat)
    title: qsTr("Échiquier partagé")
    width: Math.min(560, parent.width - 24); height: Math.min(info.on ? 720 * backend.preferences.uiScale : choices.implicitHeight + implicitHeaderHeight + implicitFooterHeight + 48, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    ScrollView {
        id: page
        anchors.fill: parent; clip: true; contentWidth: availableWidth
        ColumnLayout {
            id: choices
            width: page.availableWidth - 8; spacing: 12
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("L’autre ouvre l’échiquier dans le navigateur de son téléphone ou de son ordinateur, sans rien installer. Il doit être relié au même réseau Wi-Fi que cet appareil.")
            }
            Rows {
                model: [qsTr("Jouer une partie contre moi"), qsTr("Proposer un coup, que vous seul verrez"), qsTr("Regarder l’échiquier"), qsTr("Course de puzzles, chacun sur son écran"), qsTr("Voter pour le coup du club"), qsTr("Répondre à un quiz, avec un classement")]
                TRadio {
                    required property string modelData
                    required property int index
                    objectName: "nearbyMode" + index; Layout.fillWidth: true; text: modelData
                    checked: root.info.on ? root.info.mode === root.modes[index] : false
                    onClicked: root.backend.openNearby(root.modes[index])
                }
            }
            Image {
                objectName: "nearbyCode"; visible: !!root.info.on; Layout.alignment: Qt.AlignHCenter
                source: root.info.image || ""; smooth: false; fillMode: Image.PreserveAspectFit
                Layout.preferredWidth: (["vote", "quiz", "duel"].includes(root.info.mode) ? 150 : 220) * root.backend.preferences.uiScale; Layout.preferredHeight: Layout.preferredWidth
            }
            TTextField { id: address; visible: !!root.info.on; Layout.fillWidth: true; readOnly: true; selectByMouse: true; text: root.info.url || ""; horizontalAlignment: Text.AlignHCenter }
            Label {
                visible: !!root.info.on; Layout.fillWidth: true; font.weight: Font.DemiBold; wrapMode: Text.WordWrap
                text: root.guests.length ? controller.counted(qsTr("%1 personne(s) connectée(s)").arg(root.guests.length)) : qsTr("En attente d’une connexion…")
            }
            Rows {
                model: root.guests
                RowLayout {
                    required property var modelData
                    Layout.fillWidth: true; spacing: 8
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: modelData.name }
                    Label { visible: root.info.mode !== "vote"; text: modelData.seat ? qsTr("prêt à jouer") : modelData.move; font.weight: Font.DemiBold; textFormat: Text.PlainText }
                }
            }
            Flow {
                visible: root.info.mode === "play" && !!root.seated && !root.backend.state.playing
                Layout.fillWidth: true; spacing: 8
                TSpinBox { id: minutes; from: 1; to: 180; value: 10; textFromValue: v => qsTr("%1 min").arg(v); valueFromText: t => parseInt(t) || 10 }
                TSpinBox { id: increment; from: 0; to: 60; value: 5; textFromValue: v => qsTr("+ %1 s").arg(v); valueFromText: t => parseInt(t.replace("+", "")) || 0 }
                TComboBox { id: side; model: [qsTr("J’ai les Blancs"), qsTr("J’ai les Noirs"), qsTr("Au hasard")]; width: 170 * root.backend.preferences.uiScale }
                TButton {
                    objectName: "nearbyStart"; accent: true; text: qsTr("Commencer la partie")
                    onClicked: { root.close(); root.backend.startNearbyGame(minutes.value, increment.value, side.currentIndex === 2 ? Math.random() < .5 : side.currentIndex === 0) }
                }
            }
            // Le vote : le club joue un camp, contre le moteur ou contre celui qui tient l'écran.
            Flow {
                visible: root.info.mode === "vote" && !root.backend.state.playing
                Layout.fillWidth: true; spacing: 8
                TComboBox { id: voteRival; objectName: "voteRival"; model: [qsTr("Contre le moteur"), qsTr("Contre vous")]; width: 190 * root.backend.preferences.uiScale }
                TComboBox { id: voteSide; model: [qsTr("Le club a les Blancs"), qsTr("Le club a les Noirs")]; width: 210 * root.backend.preferences.uiScale }
                TSpinBox { id: voteTime; from: 10; to: 600; stepSize: 10; value: 60; textFromValue: v => qsTr("%1 s par coup").arg(v); valueFromText: t => parseInt(t) || 60; width: 170 * root.backend.preferences.uiScale }
                TButton { objectName: "nearbyVote"; accent: true; enabled: root.guests.length > 0; text: qsTr("Commencer la partie"); onClicked: { root.close(); root.backend.startVote(voteSide.currentIndex === 0, voteRival.currentIndex === 0, voteTime.value) } }
            }
            Label { visible: !!root.info.voting; Layout.fillWidth: true; text: qsTr("Le club vote : encore %1 s").arg(root.info.left || 0); font.weight: Font.DemiBold }
            Rows {
                model: root.info.votes || []
                RowLayout {
                    required property var modelData
                    Layout.fillWidth: true; spacing: 8
                    Label { Layout.fillWidth: true; text: modelData.move; font.weight: Font.DemiBold }
                    Label { text: qsTr("%1 voix").arg(modelData.count) }
                }
            }
            Flow {
                visible: root.info.mode === "duel" && !root.backend.puzzles.rush?.active && !root.info.racing
                Layout.fillWidth: true; spacing: 8
                TComboBox { id: duelTime; model: [qsTr("Trois minutes"), qsTr("Cinq minutes"), qsTr("Dix minutes")]; width: 170 * root.backend.preferences.uiScale }
                TButton {
                    objectName: "nearbyDuel"; accent: true; enabled: root.guests.length > 0; text: qsTr("Lancer la course")
                    onClicked: { if (hostRuns.checked) root.close(); root.backend.startNearbyDuel([180, 300, 600][duelTime.currentIndex], hostRuns.checked) }
                }
                TCheckBox { id: hostRuns; objectName: "nearbyHostRuns"; checked: true; text: qsTr("Je cours aussi") }
            }
            Flow {
                visible: root.info.mode === "quiz"; Layout.fillWidth: true; spacing: 8
                TComboBox { id: quizFrom; objectName: "quizFrom"; model: [qsTr("Un puzzle"), qsTr("La position de l’échiquier")]; width: 220 * root.backend.preferences.uiScale }
                TSpinBox { id: quizLevel; visible: quizFrom.currentIndex === 0; from: 600; to: 2800; stepSize: 100; value: 1300; textFromValue: v => qsTr("Niveau %1").arg(v); valueFromText: t => parseInt(t.replace(/\D/g, "")) || 1300; width: 170 * root.backend.preferences.uiScale }
                TSpinBox { id: quizTime; from: 10; to: 300; stepSize: 10; value: 40; textFromValue: v => qsTr("%1 s").arg(v); valueFromText: t => parseInt(t) || 40; width: 120 * root.backend.preferences.uiScale }
                TButton {
                    objectName: "quizAsk"; accent: true; enabled: root.guests.length > 0
                    text: root.info.quiz?.open ? qsTr("Clore la question") : qsTr("Poser la question")
                    onClicked: root.info.quiz?.open ? root.backend.closeQuiz() : root.backend.askQuiz(quizFrom.currentIndex === 1, quizTime.value, quizLevel.value)
                }
            }
            Label {
                visible: !!root.info.quiz?.number; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold
                text: root.info.quiz?.open ? controller.counted(qsTr("%1 réponse(s) sur %2").arg(root.info.quiz.answered).arg(root.guests.length)) : qsTr("La réponse : %1").arg(root.info.quiz?.answer || "")
            }
            TButton { objectName: "nearbyScreen"; visible: !!root.info.on && Qt.platform.os !== "android" && ["duel", "quiz", "vote"].includes(root.info.mode); text: qsTr("Ouvrir l’écran pour la salle"); onClicked: root.screenRequested() }
            Rows {
                model: root.info.race || []
                RowLayout {
                    required property var modelData
                    Layout.fillWidth: true; spacing: 8
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: modelData.name }
                    Label { text: root.info.mode === "quiz" ? root.backend.counted(qsTr("%1 point(s)").arg(modelData.score)) : root.backend.counted(qsTr("%1 résolu(s) · %2 erreur(s)").arg(modelData.score).arg(modelData.errors)) }
                }
            }
            TButton { objectName: "nearbyStop"; visible: !!root.info.on; text: qsTr("Arrêter le partage"); onClicked: root.backend.closeNearby() }
        }
    }
}

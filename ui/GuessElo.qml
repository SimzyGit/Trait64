// SPDX-License-Identifier: AGPL-3.0-or-later
// Deviner l'Elo : une partie de la bibliothèque défile, noms cachés ; à quel niveau est-elle
// jouée ? On apprend à reconnaître ce qui distingue un coup de club d'un coup de maître.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property var game: ({})
    property int ply: 0
    property bool answered: false
    property int points: 0
    property int rounds: 0
    readonly property var fens: game.fens || []
    readonly property int gap: Math.abs(guess.value - (game.elo || 0))
    signal openGame(int id)
    title: qsTr("Devinez l’Elo")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(460, parent.width - 32); height: Math.min(720, parent.height - 32)
    function next() { answered = false; ply = 0; game = root.backend.eloQuiz(); play.restart() }
    function score() { return Math.max(0, 100 - Math.round(gap / 8)) }
    onAboutToShow: { points = rounds = 0; next() }
    onClosed: play.stop()
    Timer { id: play; interval: 700; repeat: true; onTriggered: if (root.ply < root.fens.length - 1) ++root.ply; else stop() }
    EmptyState {
        anchors.centerIn: parent; visible: !root.fens.length
        icon: "qrc:/assets/icons/library.svg"; title: qsTr("Il faut des parties avec un Elo")
        hint: qsTr("Importez vos parties en ligne ou une base, puis revenez.")
    }
    ScrollView {
        id: page
        anchors.fill: parent; visible: root.fens.length > 0; contentWidth: availableWidth; clip: true
        ColumnLayout {
            width: page.availableWidth; spacing: 10
            Item {
                Layout.fillWidth: true; Layout.preferredHeight: Math.min(width, root.height * .5)
                MiniBoard { anchors.horizontalCenter: parent.horizontalCenter; width: parent.height; height: width; fen: root.fens[root.ply] || ""; lastMove: (root.game.moves || [])[root.ply] || "" }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                TButton { text: "◀"; glyph: "nav-back"; Accessible.name: qsTr("Coup précédent"); enabled: root.ply > 0; onClicked: { play.stop(); --root.ply } }
                TButton { text: "▶"; glyph: play.running ? "nav-pause" : "nav-play"; Accessible.name: play.running ? qsTr("Pause") : qsTr("Lecture"); onClicked: play.running ? play.stop() : play.start() }
                TButton { text: "▶"; glyph: "nav-forward"; Accessible.name: qsTr("Coup suivant"); enabled: root.ply < root.fens.length - 1; onClicked: { play.stop(); ++root.ply } }
                Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; color: root.appearance.muted; text: root.ply ? Math.ceil(root.ply / 2) + (root.ply % 2 ? ". " : "… ") + ((root.game.sans || [])[root.ply] || "") : "" }
            }
            Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: guess.value; font.pixelSize: Math.round(root.font.pixelSize * 2); font.weight: Font.DemiBold }
            Slider { id: guess; objectName: "eloGuess"; Layout.fillWidth: true; from: 600; to: 2900; stepSize: 50; value: 1700; enabled: !root.answered; Accessible.name: qsTr("Elo") }
            Label {
                visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: controller.counted(qsTr("Elo moyen : %1 · écart de %2 · %3 point(s)").arg(root.game.elo || 0).arg(root.gap).arg(root.score())) + "\n" + (root.game.white || "?") + " – " + (root.game.black || "?") + " · " + [root.game.event, root.game.date].filter(Boolean).join(", ")
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                Label { Layout.fillWidth: true; color: root.appearance.muted; text: root.rounds ? controller.counted(qsTr("Moyenne : %1 point(s)").arg(Math.round(root.points / root.rounds))) : "" }
                TButton { visible: root.answered; text: qsTr("Ouvrir la partie"); onClicked: { root.close(); root.openGame(root.game.id) } }
                TButton { objectName: "eloAnswer"; accent: true; text: root.answered ? qsTr("Suivante") : qsTr("Valider"); onClicked: if (root.answered) root.next(); else { root.answered = true; root.points += root.score(); ++root.rounds } }
            }
        }
    }
}

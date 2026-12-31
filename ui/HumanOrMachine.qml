// SPDX-License-Identifier: AGPL-3.0-or-later
// Humain ou machine : deux suites de la même position, l'une jouée dans une vraie partie de
// la bibliothèque, l'autre par le moteur. Laquelle vient des humains ?
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property var game: ({})
    property int ply: 0
    property int chosen: -1
    property int won: 0
    property int rounds: 0
    readonly property var lines: game.lines || []
    readonly property bool answered: chosen >= 0
    signal openGame(int id)
    title: qsTr("Humain ou machine ?")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(820, parent.width - 32); height: Math.min(660, parent.height - 32)
    function next() { chosen = -1; ply = 0; game = ({}); waiting.running = true; root.backend.askTuring() }
    function answer(side) { chosen = side; ++rounds; if (side === game.human) ++won }
    onAboutToShow: { won = rounds = 0; next() }
    onClosed: play.stop()
    Connections {
        target: root.backend; enabled: root.visible
        function onTuringReady(found) { waiting.running = false; root.game = found; play.restart() }
    }
    Timer { id: play; interval: 900; repeat: true; onTriggered: if (root.lines.length && root.ply < root.lines[0].fens.length - 1) ++root.ply; else stop() }
    BusyIndicator { id: waiting; anchors.centerIn: parent; visible: running }
    EmptyState {
        anchors.centerIn: parent; visible: !waiting.running && !root.lines.length
        icon: "qrc:/assets/icons/library.svg"; title: qsTr("Il faut des parties et un moteur"); hint: root.game.error || qsTr("Importez vos parties ou une base, puis revenez.")
    }
    ScrollView {
        id: page
        anchors.fill: parent; visible: root.lines.length > 0; contentWidth: availableWidth; clip: true
        ColumnLayout {
            width: page.availableWidth; spacing: 10
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Les deux suites partent de la même position. L’une vient d’une vraie partie, l’autre du moteur : touchez celle des humains.") }
            GridLayout {
                Layout.fillWidth: true; columns: page.availableWidth < 480 ? 1 : 2; columnSpacing: 16; rowSpacing: 12
                Repeater {
                    model: root.lines
                    ColumnLayout {
                        id: side
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
                        Item {
                            Layout.fillWidth: true; Layout.preferredHeight: Math.min(width, 340)
                            MiniBoard { anchors.horizontalCenter: parent.horizontalCenter; width: parent.height; height: width; fen: side.modelData.fens[root.ply] || ""; lastMove: side.modelData.moves[root.ply] || "" }
                        }
                        Label { Layout.fillWidth: true; Layout.minimumHeight: implicitHeight; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: root.appearance.muted; text: side.modelData.sans.slice(1, root.ply + 1).join("  ") || " " }
                        TButton {
                            objectName: "turing" + side.index; Layout.alignment: Qt.AlignHCenter; enabled: !root.answered; accent: root.answered && side.index === root.game.human
                            text: !root.answered ? (side.index ? qsTr("Les humains, à droite") : qsTr("Les humains, à gauche")) : side.index === root.game.human ? qsTr("Les humains") : qsTr("Le moteur")
                            onClicked: root.answer(side.index)
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                TButton { text: "◀"; glyph: "nav-back"; Accessible.name: qsTr("Coup précédent"); enabled: root.ply > 0; onClicked: { play.stop(); --root.ply } }
                TButton { text: "▶"; glyph: play.running ? "nav-pause" : "nav-play"; Accessible.name: play.running ? qsTr("Pause") : qsTr("Lecture"); onClicked: play.running ? play.stop() : play.start() }
                TButton { text: "▶"; glyph: "nav-forward"; Accessible.name: qsTr("Coup suivant"); enabled: root.lines.length > 0 && root.ply < root.lines[0].fens.length - 1; onClicked: { play.stop(); ++root.ply } }
                Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignRight; color: root.appearance.muted; text: root.rounds ? qsTr("Bonnes réponses : %1 sur %2").arg(root.won).arg(root.rounds) : "" }
            }
            Label {
                visible: root.answered; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold
                color: root.chosen === root.game.human ? root.appearance.good : root.appearance.bad
                text: (root.chosen === root.game.human ? qsTr("Bien vu.") : qsTr("Raté.")) + " " + (root.game.white || "?") + " – " + (root.game.black || "?") + (root.game.date ? " · " + root.game.date : "")
            }
            RowLayout {
                visible: root.answered; Layout.fillWidth: true; spacing: 8
                Item { Layout.fillWidth: true }
                TButton { text: qsTr("Ouvrir la partie"); onClicked: { root.close(); root.openGame(root.game.id) } }
                TButton { objectName: "turingNext"; accent: true; text: qsTr("Suivante"); onClicked: root.next() }
            }
        }
    }
}

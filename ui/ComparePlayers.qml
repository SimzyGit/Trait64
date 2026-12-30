// SPDX-License-Identifier: AGPL-3.0-or-later
// Deux joueurs face à face, d'après les parties de la bibliothèque.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    readonly property var info: backend.duel
    readonly property bool ready: !!info.first
    readonly property bool narrow: width < 560 * backend.preferences.uiScale
    title: qsTr("Comparer deux joueurs")
    width: Math.min(760, parent.width - 24); height: Math.min(ready ? 720 : 260 * backend.preferences.uiScale, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    function compare() { backend.comparePlayers(first.text, second.text) }
    function span(p) { return p.from === p.to ? p.from || "—" : p.from + "–" + p.to }
    function share(p) { return p < 0 ? "—" : p + " %" }
    function points(w, d) { return Math.floor(w + d / 2) + (d % 2 ? "½" : "") }
    readonly property var lines: ready ? [
        [qsTr("Parties"), info.first.games, info.second.games],
        [qsTr("Années"), span(info.first), span(info.second)],
        [qsTr("Elo le plus haut"), info.first.peak || "—", info.second.peak || "—"],
        [qsTr("Gains, nulles, pertes"), [info.first.wins, info.first.draws, info.first.losses].join(" · "), [info.second.wins, info.second.draws, info.second.losses].join(" · ")],
        [qsTr("Score avec les Blancs"), share(info.first.white), share(info.second.white)],
        [qsTr("Score avec les Noirs"), share(info.first.black), share(info.second.black)]] : []
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        GridLayout {
            Layout.fillWidth: true; columns: root.narrow ? 1 : 3; columnSpacing: 8; rowSpacing: 8
            NameField { id: first; objectName: "duelFirst"; backend: root.backend; field: "player"; Layout.fillWidth: true; placeholderText: qsTr("Premier joueur"); onAccepted: second.forceActiveFocus() }
            NameField { id: second; objectName: "duelSecond"; backend: root.backend; field: "player"; Layout.fillWidth: true; placeholderText: qsTr("Second joueur"); onAccepted: root.compare() }
            TButton { objectName: "duelRun"; accent: true; text: qsTr("Comparer"); enabled: !root.info.running && !!first.text.trim() && !!second.text.trim(); onClicked: root.compare() }
        }
        Label { visible: !!root.info.error; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.info.error ? root.backend.uiText(root.info.error) : ""; color: "#b3261e" }
        BusyIndicator { visible: !!root.info.running; running: visible; Layout.alignment: Qt.AlignHCenter }
        ScrollView {
            id: page
            visible: root.ready; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth
            ColumnLayout {
                width: page.availableWidth - 8; spacing: 6
                Label {
                    objectName: "duelScore"; Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                    font.pixelSize: Math.round(18 * root.backend.preferences.fontScale * root.backend.preferences.uiScale); font.weight: Font.DemiBold
                    text: !root.ready ? "" : (root.info.meetings || []).length === 0 ? qsTr("Ils ne se sont jamais rencontrés dans vos parties")
                        : root.info.first.name + "  " + root.points(root.info.wins, root.info.draws) + " – " + root.points(root.info.losses, root.info.draws) + "  " + root.info.second.name
                }
                Repeater {
                    model: root.lines.length
                    RowLayout {
                        required property int index
                        readonly property var line: root.lines[index] || ["", "", ""]
                        Layout.fillWidth: true
                        Label { Layout.fillWidth: true; Layout.preferredWidth: 1; horizontalAlignment: Text.AlignRight; text: line[1] }
                        Label { Layout.preferredWidth: 190 * root.backend.preferences.uiScale; horizontalAlignment: Text.AlignHCenter; color: palette.placeholderText; text: line[0]; wrapMode: Text.WordWrap }
                        Label { Layout.fillWidth: true; Layout.preferredWidth: 1; text: line[2] }
                    }
                }
                Label { visible: (root.info.openings || []).length > 0; Layout.topMargin: 10; text: qsTr("Où leurs répertoires se croisent"); font.weight: Font.DemiBold }
                Repeater {
                    model: root.info.openings || []
                    Label {
                        required property var modelData
                        Layout.fillWidth: true; wrapMode: Text.WordWrap
                        text: modelData.eco + " " + modelData.name + " · " + qsTr("%1 avec les Blancs : %2 % sur %3 · avec les Noirs, l’autre : %4 % sur %5")
                              .arg(modelData.firstWhite ? root.info.first.name : root.info.second.name).arg(modelData.whiteScore).arg(modelData.whiteGames).arg(modelData.blackScore).arg(modelData.blackGames)
                    }
                }
                Label { visible: (root.info.meetings || []).length > 0; Layout.topMargin: 10; text: qsTr("Leurs parties"); font.weight: Font.DemiBold }
                Repeater {
                    model: (root.info.meetings || []).slice(0, 60)
                    ItemDelegate { Accessible.name:text
                        required property var modelData
                        Layout.fillWidth: true
                        text: [modelData.date, modelData.white + " – " + modelData.black, modelData.result, modelData.eco, modelData.event].filter(Boolean).join(" · ")
                        onClicked: { root.close(); root.backend.loadGame(modelData.id) }
                    }
                }
            }
        }
        Item { visible: !root.ready; Layout.fillHeight: true }
    }
}

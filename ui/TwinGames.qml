// SPDX-License-Identifier: AGPL-3.0-or-later
// Deux parties de la même ouverture côte à côte : où elles se séparent, et ce que chacune est
// devenue. On les fait avancer ensemble.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    readonly property double gameId: backend.state.savedId || 0
    property var rows: []
    property bool reading: false
    property var chosen: null
    property var first: []
    property var second: []
    property int at: 0
    // Le premier coup qui diffère : au-delà, ce sont deux parties.
    readonly property int split: { let n = 1; while (n < first.length && n < second.length && first[n].uci === second[n].uci) ++n; return n }
    readonly property int last: Math.max(first.length, second.length) - 1
    title: qsTr("Comparer deux de mes parties")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(760, parent.width - 24); height: rows.length ? Math.min(700, parent.height - 24) : implicitHeight
    onAboutToShow: { rows = []; chosen = null; if (gameId > 0) { reading = true; backend.requestTwins(gameId) } }
    function pick(row) { chosen = row; first = backend.gameLine(gameId); second = backend.gameLine(row.id); at = Math.min(split, last) }
    function go(ply) { at = Math.max(0, Math.min(last, ply)) }
    function moveText(line, ply) { const step = line[ply]; return !step ? qsTr("partie finie") : ply === 0 ? qsTr("position de départ") : Math.ceil(ply / 2) + (ply % 2 ? "." : "…") + controller.moveLabel(step.san) }
    Connections {
        target: root.backend; enabled: root.visible
        function onTwinsReady(found) { if (Number(found.game) !== Number(root.gameId)) return; root.reading = false; root.rows = found.rows || [] }
    }
    component Side: ColumnLayout {
        id: side
        property string label
        property var line: []
        readonly property var step: line[Math.min(root.at, line.length - 1)] || ({})
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 4
        Label { text: side.label; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText }
        MiniBoard {
            Layout.preferredWidth: Math.min(320, (root.availableWidth - 16) / 2); Layout.preferredHeight: Layout.preferredWidth
            fen: side.step.fen || ""; lastMove: side.step.uci || ""; flipped: !!root.backend.state.flipped
        }
        Label { text: root.moveText(side.line, root.at); font.weight: root.at === root.split ? Font.DemiBold : Font.Normal; color: root.at === root.split ? root.p.accentColor : palette.text }
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: root.gameId <= 0 ? qsTr("Ouvrez d’abord une partie de votre bibliothèque.") : root.reading ? qsTr("Recherche de parties au même début…")
                : !root.rows.length ? qsTr("Aucune autre partie ne commence comme celle-ci.")
                : !root.chosen ? qsTr("Choisissez une partie : celles qui suivent le plus longtemps la même route sont en tête.")
                : root.split > root.last ? qsTr("Ces deux parties ont les mêmes coups.")
                : qsTr("Elles se séparent au coup %1 : %2 ou %3.").arg(Math.ceil(root.split / 2)).arg(root.moveText(root.first, root.split)).arg(root.moveText(root.second, root.split))
        }
        RowLayout {
            visible: !!root.chosen; Layout.fillWidth: true; spacing: 16
            Side { label: root.backend.state.title || ""; line: root.first }
            Side { label: root.chosen ? root.chosen.white + " — " + root.chosen.black : ""; line: root.second }
        }
        RowLayout {
            visible: !!root.chosen; Layout.fillWidth: true
            TButton { glyph: "nav-back"; flat: true; enabled: root.at > 0; Accessible.name: qsTr("Coup précédent"); onClicked: root.go(root.at - 1) }
            Slider { objectName: "twinSlider"; Layout.fillWidth: true; from: 0; to: Math.max(1, root.last); stepSize: 1; value: root.at; Accessible.name: qsTr("Coup"); onMoved: root.go(Math.round(value)) }
            TButton { glyph: "nav-forward"; flat: true; enabled: root.at < root.last; Accessible.name: qsTr("Coup suivant"); onClicked: root.go(root.at + 1) }
            TButton { text: qsTr("Bifurcation"); flat: true; onClicked: root.go(root.split) }
        }
        ListView {
            id: list; objectName: "twinList"; visible: root.rows.length > 0; Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 120; clip: true; model: root.rows
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: list.width - 12
                readonly property bool on: !!root.chosen && root.chosen.id === modelData.id
                text: [modelData.date, modelData.white + " – " + modelData.black, modelData.result].join(" · ")
                onClicked: root.pick(modelData)
                contentItem: RowLayout {
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: row.text; textFormat: Text.PlainText; font.weight: row.on ? Font.DemiBold : Font.Normal }
                    Label { color: palette.placeholderText; text: root.backend.counted(qsTr("%1 coup(s) en commun").arg(Math.ceil(row.modelData.shared / 2))) }
                }
            }
        }
        TButton { visible: !!root.chosen; text: qsTr("Ouvrir l’autre partie"); onClicked: { root.close(); root.backend.loadGame(root.chosen.id) } }
    }
}

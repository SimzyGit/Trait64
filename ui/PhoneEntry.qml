// SPDX-License-Identifier: AGPL-3.0-or-later
// Recopier une partie d'une seule main : tout se joue en bas de l'écran. La pièce, puis la
// case ; une pièce qui n'a qu'un coup part aussitôt. Un appui suffit pour les coups déjà
// connus de la bibliothèque.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    readonly property var state: backend.state
    readonly property var legal: visible && state.fen ? backend.legalMoves() : []
    property string piece: "" // la pièce ou la colonne de pion choisie
    readonly property var keys: {
        const count = {}
        for (const m of legal) count[m.key] = (count[m.key] || 0) + 1
        return ["K", "Q", "R", "B", "N", "a", "b", "c", "d", "e", "f", "g", "h"].filter(k => count[k]).map(k => ({key: k, count: count[k]}))
    }
    readonly property var choices: legal.filter(m => m.key === piece)
    signal saveRequested()
    title: qsTr("Saisie rapide")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.NoButton
    width: Math.min(520, parent.width - 12); height: parent.height - 12; padding: 10
    function choose(key) {
        const moves = legal.filter(m => m.key === key)
        if (moves.length === 1) play(moves[0].uci)
        else piece = piece === key ? "" : key
    }
    function play(uci) { piece = ""; backend.move(uci) }
    onLegalChanged: piece = ""
    component Key: TButton { implicitHeight: 50 * root.p.textScale; implicitWidth: 50 * root.p.textScale }
    ColumnLayout {
        anchors.fill: parent; spacing: 8
        MiniBoard {
            id: board
            Layout.alignment: Qt.AlignHCenter
            readonly property real side: Math.max(120, Math.min(root.availableWidth, root.availableHeight - pad.implicitHeight - line.implicitHeight - 24))
            Layout.preferredWidth: side; Layout.preferredHeight: side
            fen: root.state.fen || ""; flipped: !!root.state.flipped
            marks: { const all = {}; for (const m of root.choices) all[m.uci.slice(2, 4)] = root.p.good; return all }
            onSquareClicked: square => { const hit = root.choices.filter(m => m.uci.slice(2, 4) === square); if (hit.length === 1) root.play(hit[0].uci) }
        }
        Label { id: line; objectName: "entryLine"; Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideLeft; font.weight: Font.DemiBold
                text: root.visible ? root.backend.playedLine(6) || qsTr("Touchez la pièce, puis la case.") : "" }
        Item { Layout.fillHeight: true }
        ColumnLayout {
            id: pad
            Layout.fillWidth: true; spacing: 8
            Flow {
                Layout.fillWidth: true; spacing: 6; visible: !root.piece && known.count > 0
                Repeater {
                    id: known
                    model: Math.min(4, (root.backend.openings || []).length)
                    TButton { required property int index
                        readonly property var hit: root.backend.openings[index] || ({})
                        text: hit.san || ""; accent: index === 0; onClicked: root.play(hit.uci) }
                }
            }
            Flow {
                Layout.fillWidth: true; spacing: 6; visible: !!root.piece
                Repeater {
                    model: root.choices.length
                    Key { required property int index
                        readonly property var hit: root.choices[index] || ({})
                        objectName: "entryMove" + index; implicitWidth: Math.max(50 * root.p.textScale, contentItem.implicitWidth + 20)
                        text: hit.san || ""; onClicked: root.play(hit.uci) }
                }
            }
            Flow {
                Layout.fillWidth: true; spacing: 6
                Repeater {
                    model: root.keys.length
                    Key { required property int index
                        readonly property string key: (root.keys[index] || {}).key || ""
                        objectName: "entryKey_" + key; text: key ? root.backend.pieceLetter(key) : ""
                        accent: root.piece === key; onClicked: root.choose(key) }
                }
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 6
                TButton { text: qsTr("Retourner"); glyph: "flip"; onClicked: root.backend.flip() }
                Item { Layout.fillWidth: true }
                TButton { objectName: "entryUndo"; text: qsTr("Corriger"); glyph: "undo"; enabled: !!root.state.canBack; onClicked: root.backend.dropLast() }
                TButton { objectName: "entryDone"; accent: true; text: qsTr("Terminer"); enabled: !!root.state.canBack; onClicked: { root.close(); root.saveRequested() } }
                TButton { text: qsTr("Fermer"); onClicked: root.close() }
            }
        }
    }
}

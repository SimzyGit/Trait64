// SPDX-License-Identifier: AGPL-3.0-or-later
// Les mats types : seize images à reconnaître d'un coup d'œil. On joue le mat soi-même ; ceux
// déjà trouvés gardent leur coche.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property int current: -1
    property string from: ""
    property string shownFen: ""
    property string lastMove: ""
    property string note: ""
    property bool solved: false
    readonly property var patterns: root.backend.matePatterns()
    readonly property var known: root.appearance.matesFound || []
    readonly property var names: ({
        backRank: [qsTr("Mat du couloir"), qsTr("Le roi est enfermé par ses propres pions.")],
        ladder: [qsTr("Mat de l’échelle"), qsTr("Deux tours se relaient, rangée après rangée.")],
        kiss: [qsTr("Baiser de la dame"), qsTr("La dame se colle au roi, protégée par le sien.")],
        scholar: [qsTr("Mat du berger"), qsTr("Dame et fou visent f7, que seul le roi défend.")],
        smothered: [qsTr("Mat à l’étouffée"), qsTr("Un cavalier suffit quand le roi n’a plus une case.")],
        epaulette: [qsTr("Mat des épaulettes"), qsTr("Ses deux tours empêchent le roi de fuir.")],
        swallow: [qsTr("Queue d’aronde"), qsTr("Les deux cases du fond sont prises par ses pièces.")],
        arabian: [qsTr("Mat arabe"), qsTr("Tour et cavalier, dans le coin.")],
        anastasia: [qsTr("Mat d’Anastasie"), qsTr("Le cavalier ferme g8 et g6, la tour frappe sur la bande.")],
        damiano: [qsTr("Mat de Damiano"), qsTr("Un pion en g6 soutient la dame en h7.")],
        lolli: [qsTr("Mat de Lolli"), qsTr("Un pion en f6 soutient la dame en g7.")],
        greco: [qsTr("Mat de Greco"), qsTr("Le fou garde g8, la colonne h est ouverte.")],
        opera: [qsTr("Mat de l’opéra"), qsTr("Tour et fou, comme Morphy à l’opéra de Paris.")],
        boden: [qsTr("Mat de Boden"), qsTr("Deux fous se croisent sur le grand roque.")],
        morphy: [qsTr("Mat de Morphy"), qsTr("La tour garde la colonne g, le fou la grande diagonale.")],
        legal: [qsTr("Mat de Légal"), qsTr("La dame est donnée, trois pièces légères matent.")]})
    title: current < 0 ? qsTr("Les mats types") : names[patterns[current].key][0]
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(620, parent.width - 32); height: Math.min(720, parent.height - 32)
    onAboutToShow: current = -1
    function show(index) { current = index; from = ""; lastMove = ""; solved = false; shownFen = patterns[index].fen; note = names[patterns[index].key][1] }
    function click(square, given) {
        if (solved) return
        const cell = board.cells["abcdefgh".indexOf(square[0]) + (8 - Number(square[1])) * 8]
        if (!from || cell[0] === "w") { from = cell[0] === "w" ? square : ""; return }
        const uci = from + square, result = root.backend.tryMate(shownFen, uci)
        from = ""
        if (!result.san) return
        if (!result.mate) { note = qsTr("%1 ne mate pas : le roi trouve une issue.").arg(result.san); return }
        shownFen = result.fen; lastMove = uci; solved = true
        note = result.san + " — " + names[patterns[current].key][1]
        if (!given && known.indexOf(patterns[current].key) < 0) root.backend.setPreference("matesFound", known.concat([patterns[current].key]))
    }
    GridView {
        id: grid
        anchors.fill: parent; visible: root.current < 0; clip: true; model: root.patterns
        cellWidth: Math.floor(width / Math.max(2, Math.floor(width / 140))); cellHeight: cellWidth + root.font.pixelSize * 2.6
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate {
            id: tile
            required property var modelData
            required property int index
            objectName: "matePattern"
            width: grid.cellWidth; height: grid.cellHeight; padding: 6
            Accessible.name: root.names[modelData.key][0]
            onClicked: root.show(index)
            background: Rectangle { radius: 8; color: tile.down || tile.hovered ? root.appearance.raised : "transparent" }
            contentItem: Column {
                spacing: 4
                MiniBoard { width: parent.width; height: width; fen: tile.modelData.fen }
                Label { width: parent.width; elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter; font.pixelSize: root.font.pixelSize - 1
                    text: (root.known.indexOf(tile.modelData.key) >= 0 ? "✓ " : "") + root.names[tile.modelData.key][0] }
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent; visible: root.current >= 0; spacing: 10
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.note; color: root.solved ? root.appearance.foreground : root.appearance.muted; font.weight: root.solved ? Font.DemiBold : Font.Normal }
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            MiniBoard {
                id: board
                objectName: "mateBoard"
                anchors.centerIn: parent; width: Math.min(parent.width, parent.height); height: width
                fen: root.shownFen; lastMove: root.lastMove; interactive: true
                marks: root.from ? ({[root.from]: String(root.accent)}) : ({})
                onSquareClicked: square => root.click(square)
            }
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            TButton { text: qsTr("Tous les mats"); onClicked: root.current = -1 }
            Item { Layout.fillWidth: true }
            TButton { visible: !root.solved; text: qsTr("Montrer"); onClicked: { if (root.current < 0) return; const move = root.patterns[root.current].move; root.from = move.slice(0, 2); root.click(move.slice(2, 4), true) } }
            TButton { accent: root.solved; text: qsTr("Suivant"); onClicked: root.show((root.current + 1) % root.patterns.length) }
        }
    }
}

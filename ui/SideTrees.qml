// SPDX-License-Identifier: AGPL-3.0-or-later
// La même position vue par trois groupes de joueurs : vous, un adversaire, les maîtres. Les
// coups sont alignés d'une colonne à l'autre : ce que l'un joue et que l'autre ignore se voit.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    readonly property var trees: backend.sideTrees || ({})
    readonly property var columns: trees.columns || []
    readonly property bool white: side.currentIndex === 0
    // Tous les coups joués par l'un ou l'autre, les plus courants chez vous d'abord.
    readonly property var moves: {
        const seen = {}, out = []
        columns.forEach((column, i) => (column.moves || []).forEach(move => {
            if (!seen[move.uci]) { seen[move.uci] = {uci: move.uci, san: move.san, cells: [null, null, null]}; out.push(seen[move.uci]) }
            seen[move.uci].cells[i] = move
        }))
        const share = (row, i) => row.cells[i] ? row.cells[i].count / Math.max(1, columns[i].total) : 0
        return out.sort((a, b) => (share(b, 0) + share(b, 1) + share(b, 2)) - (share(a, 0) + share(a, 1) + share(a, 2))).slice(0, 24)
    }
    title: qsTr("Trois arbres côte à côte"); modal: false; standardButtons: Dialog.Close
    anchors.centerIn: parent
    width: Math.min(820, parent ? parent.width - 32 : 820); height: Math.min(600, parent ? parent.height - 32 : 600)

    function load() {
        if (!opened && !visible) return
        const other = opponent.text.trim()
        backend.compareTrees([
            {mine: true, white: root.white},
            // L'adversaire a l'autre couleur : c'est contre vous qu'il jouerait.
            {names: other ? [other] : [], white: !root.white},
            {eloMin: 2400, eloMax: 0}])
    }
    function score(move) {
        const n = move.white + move.draw + move.black
        return n ? Math.round(100 * (root.white ? move.white + move.draw / 2 : move.black + move.draw / 2) / n) : 50
    }
    onOpened: load()
    Connections {
        target: root.backend; enabled: root.visible
        function onChanged() { if (root.backend.state.fen !== root.trees.fen) pause.restart() }
    }
    Timer { id: pause; interval: 120; onTriggered: root.load() }

    ColumnLayout {
        anchors.fill: parent; spacing: 10
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            TComboBox { id: side; objectName: "sideTreesColour"; Layout.preferredWidth: 190 * root.p.uiScale
                        model: [qsTr("J’ai les Blancs"), qsTr("J’ai les Noirs")]; onActivated: root.load() }
            TTextField { id: opponent; objectName: "sideTreesOpponent"; Layout.fillWidth: true
                         placeholderText: qsTr("Nom de l’adversaire dans la bibliothèque"); onEditingFinished: root.load() }
            BusyIndicator { running: !!root.trees.running; visible: running; implicitWidth: 22; implicitHeight: 22 }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8; spacing: 12
            Label { text: qsTr("Coup"); color: palette.placeholderText; Layout.preferredWidth: 70 * root.p.uiScale }
            // Un nombre fixe, et non la liste des titres : recréer ces éléments au changement de
            // langue, fenêtre fermée, laissait à Qt un élément détruit dans la rangée.
            Repeater {
                model: 3
                ColumnLayout {
                    id: head
                    required property int index
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 0
                    Label { text: [qsTr("Vous"), opponent.text.trim() || qsTr("Adversaire"), qsTr("Joueurs de 2400 et plus")][head.index]; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.fillWidth: true }
                    Label { color: palette.placeholderText; Layout.fillWidth: true; elide: Text.ElideRight
                            text: root.backend.counted(qsTr("%1 partie(s)").arg((root.columns[head.index] || {}).total || 0)) }
                }
            }
        }
        ListView {
            objectName: "sideTreesMoves"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true
            model: root.moves; boundsBehavior: Flickable.StopAtBounds; ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width; implicitHeight: 34 * root.p.uiScale
                leftPadding: 8; rightPadding: 8
                Accessible.name: modelData.san
                onClicked: root.backend.move(modelData.uci)
                contentItem: RowLayout {
                    spacing: 12
                    Label { text: row.modelData.san; font.weight: Font.DemiBold; Layout.preferredWidth: 70 * root.p.uiScale }
                    Repeater {
                        model: 3
                        Item {
                            id: cell
                            required property int index
                            readonly property var move: row.modelData.cells[index]
                            readonly property real part: move ? move.count / Math.max(1, root.columns[index].total) : 0
                            Layout.fillWidth: true; Layout.preferredWidth: 1; implicitHeight: 24 * root.p.uiScale
                            Rectangle { width: parent.width * cell.part; height: parent.height; radius: 3; color: root.p.accentColor; opacity: .22 }
                            Label { anchors.verticalCenter: parent.verticalCenter; leftPadding: 6
                                    text: cell.move ? Math.round(100 * cell.part) + " %" : "—"; color: cell.move ? palette.text : palette.placeholderText }
                            Label { anchors.verticalCenter: parent.verticalCenter; anchors.right: parent.right; rightPadding: 6
                                    visible: !!cell.move; text: cell.move ? qsTr("score %1 %").arg(root.score(cell.move)) : ""; color: palette.placeholderText }
                        }
                    }
                }
            }
            Label {
                anchors.centerIn: parent; width: parent.width - 40; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                visible: !root.trees.running && root.moves.length === 0; color: palette.placeholderText
                text: root.trees.error || qsTr("Aucune partie de ces joueurs ne passe par cette position.")
            }
        }
    }
}

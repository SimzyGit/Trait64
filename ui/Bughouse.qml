// SPDX-License-Identifier: AGPL-3.0-or-later
// Le blitz à quatre : deux échiquiers côte à côte, chaque siège à une personne ou au moteur.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var match: backend.bughouse
    readonly property var game: match.state
    readonly property var p: backend.preferences
    readonly property bool narrow: width < 640
    readonly property var seats: [qsTr("Table 1, Blancs"), qsTr("Table 1, Noirs"), qsTr("Table 2, Blancs"), qsTr("Table 2, Noirs")]
    property int table: -1
    property int picked: -100 // case, ou -1 à -5 pour une pièce de la réserve
    property var targets: []
    title: qsTr("Blitz à quatre")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(980, parent.width - 24); height: Math.min(720, parent.height - 24)
    onClosed: match.stop()
    function clear() { table = -1; picked = -100; targets = [] }
    function time(seconds) { return Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0") }
    function choose(t, square) { table = t; picked = square; targets = match.targets(t, square) }
    function press(t, square) {
        if (table === t && targets.includes(square)) {
            const name = sq => "abcdefgh"[sq % 8] + (Math.floor(sq / 8) + 1), code = picked >= 0 ? game.tables[t].cells[(7 - Math.floor(picked / 8)) * 8 + picked % 8] : ""
            // En blitz, on prend la dame sans demander.
            match.move(t, (picked < 0 ? "PNBRQ"[-picked - 1] + "@" : name(picked)) + name(square) + (code[1] === "P" && square % 56 < 8 ? "q" : ""))
            clear()
        } else choose(t, square)
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label { Layout.fillWidth: true; visible: !root.game.started; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Deux équipes de deux. Les Blancs d’une table font équipe avec les Noirs de l’autre : chaque pièce prise passe au partenaire, qui peut la parachuter. Le premier mat, ou la première pendule à zéro, arrête tout.") }
        // L'installation : qui joue où.
        ColumnLayout {
            visible: !root.game.started; Layout.fillWidth: true; spacing: 12
            GridLayout {
                columns: root.narrow ? 1 : 2; columnSpacing: 20; rowSpacing: 6
                Repeater {
                    id: people
                    model: 4
                    TCheckBox { required property int index; objectName: "bugSeat" + index; text: qsTr("%1 : une personne").arg(root.seats[index]); checked: index === 0 }
                }
            }
            GridLayout {
                columns: 2; columnSpacing: 12; rowSpacing: 8
                Label { text: qsTr("Minutes") }
                TSpinBox { id: minutes; Accessible.name: qsTr("Minutes"); from: 1; to: 30; value: 5 }
                Label { text: qsTr("Niveau du moteur") }
                TSpinBox { id: level; Accessible.name: qsTr("Niveau du moteur"); from: 1; to: 8; value: 3 }
            }
            TButton { objectName: "bugStart"; accent: true; text: qsTr("Commencer"); onClicked: { root.clear(); root.backend.startBughouse([0, 1, 2, 3].map(i => people.itemAt(i).checked), level.value, minutes.value) } }
            Item { Layout.fillHeight: true }
        }
        ScrollView {
            id: page; visible: root.game.started; Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
            GridLayout {
                width: page.availableWidth; columns: root.narrow ? 1 : 2; columnSpacing: 20; rowSpacing: 18
                Repeater {
                    model: 2
                    ColumnLayout {
                        id: side
                        required property int index
                        readonly property var one: root.game.tables[index]
                        // Votre équipe est en bas des deux côtés : Blancs à la première table, Noirs à la seconde.
                        readonly property bool flipped: index === 1
                        readonly property real board: Math.min((page.availableWidth - (root.narrow ? 0 : 20)) / (root.narrow ? 1 : 2), root.height - 250 * root.p.uiScale)
                        Layout.fillWidth: true; spacing: 5
                        component Seat: RowLayout {
                            id: seat
                            property bool white
                            readonly property int chair: 2 * side.index + (white ? 0 : 1)
                            Layout.preferredWidth: side.board; spacing: 4
                            Repeater {
                                model: 5
                                Rectangle {
                                    id: held
                                    required property int index
                                    readonly property int count: side.one.pockets[(seat.white ? 0 : 5) + index]
                                    implicitWidth: 34 * root.p.uiScale; implicitHeight: 32 * root.p.uiScale; radius: 6; opacity: count ? 1 : .3
                                    color: root.table === side.index && root.picked === -index - 1 && side.one.whiteToMove === seat.white ? root.p.accentColor : root.p.raised
                                    Piece { code: (seat.white ? "w" : "b") + "PNBRQ"[held.index]; width: parent.height - 8; height: width; anchors { left: parent.left; leftMargin: 2; verticalCenter: parent.verticalCenter } }
                                    Label { anchors { right: parent.right; rightMargin: 3; bottom: parent.bottom } text: held.count; font.pixelSize: Math.round(11 * root.p.textScale) }
                                    TapHandler { enabled: held.count > 0 && side.one.whiteToMove === seat.white; onTapped: root.choose(side.index, -held.index - 1) }
                                }
                            }
                            Item { Layout.fillWidth: true }
                            Label { text: root.time(root.match.clocks[seat.chair]); font.weight: side.one.whiteToMove === seat.white ? Font.DemiBold : Font.Normal; font.pixelSize: Math.round(18 * root.p.textScale)
                                    color: root.match.clocks[seat.chair] < 20 ? root.p.bad : palette.windowText }
                        }
                        Seat { white: side.flipped }
                        Grid {
                            objectName: "bugBoard" + side.index; columns: 8
                            Repeater {
                                model: 64
                                Rectangle {
                                    required property int index
                                    readonly property int square: side.flipped ? Math.floor(index / 8) * 8 + 7 - index % 8 : (7 - Math.floor(index / 8)) * 8 + index % 8
                                    readonly property string code: side.one.cells[(7 - Math.floor(square / 8)) * 8 + square % 8]
                                    readonly property bool target: root.table === side.index && root.targets.includes(square)
                                    width: Math.floor(side.board / 8); height: width
                                    color: root.table === side.index && root.picked === square || square === side.one.from || square === side.one.to ? root.p.boardHighlight : (Math.floor(square / 8) + square) % 2 ? root.p.boardLight : root.p.boardDark
                                    Piece { anchors.fill: parent; anchors.margins: 2; code: parent.code }
                                    Rectangle { visible: parent.target; anchors.centerIn: parent; width: parent.width * (parent.code ? .9 : .3); height: width; radius: width / 2; color: parent.code ? "transparent" : "#5520302a"; border.width: parent.code ? 4 : 0; border.color: "#5520302a" }
                                    TapHandler { onTapped: root.press(side.index, parent.square) }
                                }
                            }
                        }
                        Seat { white: !side.flipped }
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.muted; text: side.one.last ? qsTr("Dernier coup : %1").arg(side.one.last) : "" }
                    }
                }
            }
        }
        RowLayout {
            visible: root.game.started; Layout.fillWidth: true; spacing: 10
            Label { objectName: "bugResult"; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold
                    text: root.game.winner ? (root.game.winner === 1 ? qsTr("L’équipe du bas gagne : %1.") : qsTr("L’équipe du haut gagne : %1.")).arg(root.game.reason) : "" }
            TButton { text: root.game.active ? qsTr("Arrêter") : qsTr("Nouvelle partie"); onClicked: { root.clear(); root.match.stop() } }
        }
    }
}

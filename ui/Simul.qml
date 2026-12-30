// SPDX-License-Identifier: AGPL-3.0-or-later
// La simultanée : on fait le tour des tables. Contre des moteurs, chaque adversaire répond
// pendant qu'on joue ailleurs ; au club, on note les parties ou seulement les résultats.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var simul: backend.simul
    readonly property var boards: simul.boards
    readonly property real ui: backend.preferences.uiScale
    property int current: 0
    property string from: ""
    readonly property var table: boards[current] || ({})
    readonly property var targets: from ? simul.targets(current, from) : []
    title: qsTr("Simultanée")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(simul.active ? 1080 : 560, parent.width - 32); height: Math.min(simul.active ? 720 : 440, parent.height - 32)
    function go(index) { if (index < 0) return; current = index; from = "" }
    function points(value) { return (Math.floor(value) || value % 1 === 0 ? String(Math.floor(value)) : "") + (value % 1 ? "½" : "") }
    function click(square) {
        const moves = targets.filter(uci => uci.substring(2, 4) === square)
        if (!from || !moves.length) { from = simul.targets(current, square).length ? square : ""; return }
        // Une promotion : la pièce choisie sous l'échiquier.
        const uci = moves.length === 1 ? moves[0] : moves.find(m => m[4] === (promotion.currentIndex ? "n" : "q"))
        const played = simul.play(current, uci)
        from = ""
        if (played && follow.checked) go(simul.nextBoard(current))
    }
    // Avant de commencer.
    ColumnLayout {
        anchors.fill: parent; spacing: 10; visible: !root.simul.active
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Jouez plusieurs parties à la fois contre le moteur, ou tenez la table de marque d’une simultanée du club.") }
        GridLayout {
            columns: 2; columnSpacing: 12; rowSpacing: 8
            Label { text: qsTr("Adversaires") }
            TComboBox { id: kind; objectName: "simulKind"; Layout.fillWidth: true; Layout.maximumWidth: 260 * root.ui; model: [qsTr("Le moteur, à chaque table"), qsTr("Les joueurs du club")]; currentIndex: root.backend.preferences.enginePath ? 0 : 1 }
            Label { text: qsTr("Tables"); visible: kind.currentIndex === 0 }
            TSpinBox { id: count; objectName: "simulCount"; from: 2; to: 40; value: 8; visible: kind.currentIndex === 0 }
            Label { text: qsTr("Force"); visible: kind.currentIndex === 0 }
            TComboBox { id: strength; visible: kind.currentIndex === 0; readonly property var elos: [1350, 1500, 1700, 1900, 2100, 2300, 0]; model: elos.map(e => e ? qsTr("Elo %1").arg(e) : qsTr("Sans retenue")); currentIndex: 1 }
            Label { text: qsTr("Votre couleur") }
            TComboBox { id: colour; Layout.fillWidth: true; Layout.maximumWidth: 260 * root.ui; model: [qsTr("Les Blancs partout"), qsTr("Les Noirs partout"), qsTr("Une table sur deux")] }
        }
        Label { visible: kind.currentIndex === 1; text: qsTr("Un joueur par ligne") }
        ScrollView {
            visible: kind.currentIndex === 1; Layout.fillWidth: true; Layout.fillHeight: true
            TTextArea { id: names; objectName: "simulNames"; placeholderText: "Dupont Marie\nMartin Paul" }
        }
        Item { visible: kind.currentIndex === 0; Layout.fillHeight: true }
        RowLayout {
            Label { id: error; color: controller.preferences.bad; Layout.fillWidth: true; wrapMode: Text.WordWrap }
            TButton {
                objectName: "simulStart"; text: qsTr("Commencer"); accent: true
                onClicked: {
                    const list = kind.currentIndex ? names.text.split("\n") : Array.from({length: count.value}, (_, i) => qsTr("Table %1").arg(i + 1))
                    error.text = root.backend.startSimul(list, colour.currentIndex, kind.currentIndex === 0, strength.elos[strength.currentIndex])
                    if (!error.text) root.go(0)
                }
            }
        }
    }
    // Pendant la simultanée : la table en cours en grand, les autres autour.
    GridLayout {
        anchors.fill: parent; columnSpacing: 16; rowSpacing: 10; visible: root.simul.active; columns: root.width < 620 ? 1 : 2
        ColumnLayout {
            Layout.alignment: Qt.AlignTop; Layout.fillWidth: false; spacing: 8
            RowLayout {
                Label { text: qsTr("Table %1 · %2").arg(root.current + 1).arg(root.table.name || ""); font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                Label { text: root.table.result ? root.table.result : root.table.waiting ? qsTr("à vous") : qsTr("réfléchit…"); color: palette.placeholderText }
            }
            MiniBoard {
                objectName: "simulBoard"
                Layout.preferredWidth: root.width < 620 ? Math.min(root.availableWidth, root.availableHeight * .5) : Math.min(440 * root.ui, root.availableHeight - 120 * root.ui); Layout.preferredHeight: Layout.preferredWidth
                fen: root.table.fen || ""; lastMove: root.table.last || ""; flipped: root.table.masterWhite === false
                interactive: !!root.table.waiting
                marks: { const all = {}; root.targets.forEach(uci => all[uci.substring(2, 4)] = "#5a9c6a"); if (root.from) all[root.from] = controller.preferences.good; return all }
                onSquareClicked: square => root.click(square)
            }
            RowLayout {
                spacing: 6
                TButton { objectName: "simulNext"; text: qsTr("Table suivante"); accent: true; enabled: root.simul.nextBoard(root.current) >= 0; onClicked: root.go(root.simul.nextBoard(root.current)) }
                TButton { text: qsTr("Reprendre le coup"); onClicked: root.simul.takeBack(root.current) }
                TComboBox { id: promotion; implicitWidth: 170 * root.ui; model: [qsTr("Promotion en dame"), qsTr("Promotion en cavalier")] }
            }
            RowLayout {
                spacing: 6
                Label { text: qsTr("Résultat"); color: palette.placeholderText }
                Repeater { model: ["1-0", "1/2-1/2", "0-1"]
                    TButton { required property string modelData; text: modelData === "1/2-1/2" ? "½-½" : modelData; accent: root.table.result === modelData
                        onClicked: root.simul.setResult(root.current, root.table.result === modelData ? "" : modelData) } }
                TCheckBox { id: follow; text: qsTr("Passer à la suivante après mon coup"); checked: true }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
            RowLayout {
                Label { objectName: "simulScore"; text: controller.counted(qsTr("%1 sur %2 partie(s) finie(s), %3 en tout").arg(root.points(root.simul.score.points)).arg(root.simul.score.finished).arg(root.simul.score.total)); font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
                TButton { text: qsTr("Enregistrer les parties"); onClicked: root.backend.saveSimul() }
                TButton { objectName: "simulStop"; text: stop.sure ? qsTr("Vraiment terminer ?") : qsTr("Terminer"); id: stop; property bool sure: false
                    onClicked: { if (!sure) { sure = true; return } sure = false; root.simul.stop() } onActiveFocusChanged: if (!activeFocus) sure = false }
            }
            GridView {
                id: grid
                objectName: "simulGrid"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                cellWidth: Math.floor(width / Math.max(1, Math.floor(width / (128 * root.ui)))); cellHeight: cellWidth + 22 * root.ui
                model: root.boards.length; ScrollBar.vertical: ScrollBar {}
                delegate: Item {
                    id: cell
                    required property int index
                    readonly property var info: root.boards[index] || ({})
                    width: grid.cellWidth; height: grid.cellHeight
                    Rectangle { anchors.fill: parent; anchors.margins: 2; color: "transparent"; border.color: root.current === cell.index ? palette.highlight : cell.info.waiting ? palette.mid : "transparent"; border.width: root.current === cell.index ? 2 : 1 }
                    MiniBoard { x: 6; y: 6; width: parent.width - 12; height: width; fen: cell.info.fen || ""; lastMove: cell.info.last || ""; flipped: cell.info.masterWhite === false; opacity: cell.info.result ? .45 : 1 }
                    Label { anchors.bottom: parent.bottom; anchors.bottomMargin: 4; x: 7; width: parent.width - 14; elide: Text.ElideRight; font.pixelSize: Math.round(11 * root.ui * root.backend.preferences.fontScale)
                        text: (cell.index + 1) + ". " + (cell.info.result ? cell.info.result.replace("1/2-1/2", "½-½") : cell.info.name); font.weight: cell.info.waiting ? Font.DemiBold : Font.Normal }
                    TapHandler { onTapped: root.go(cell.index) }
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// La pendule : l'appareil posé à côté de l'échiquier, une moitié par joueur. On touche la sienne
// après avoir joué. L'heure se lit sur l'horloge et non au compte des battements : un appareil
// qui ralentit ne donne de temps à personne.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property bool started: false
    property int turn: -1 // 0 en bas, 1 en haut, -1 tant que personne n'a commencé
    property bool paused: false
    property var left: [300000, 300000]
    property var moves: [0, 0]
    property real since: 0
    property real spent: 0 // le temps du coup en cours, pour le délai et Bronstein
    readonly property bool over: started && (left[0] <= 0 || left[1] <= 0)
    readonly property var presets: [{m: 1, i: 0}, {m: 3, i: 2}, {m: 5, i: 0}, {m: 10, i: 5}, {m: 15, i: 10}, {m: 25, i: 10}, {m: 60, i: 30}, {m: 90, i: 30}]
    title: started ? "" : qsTr("Pendule d’échecs")
    anchors.centerIn: parent; modal: true; standardButtons: started ? Dialog.NoButton : Dialog.Close
    width: Math.min(520, parent.width - 32); height: started ? parent.height - 32 : Math.min(620, parent.height - 32)
    closePolicy: started && !over ? Popup.NoAutoClose : Popup.CloseOnEscape
    onClosed: { started = false; root.backend.keepAwake(false) }
    function begin() {
        left = [bottomMinutes.value * 60000, topMinutes.value * 60000]
        moves = [0, 0]; turn = -1; paused = false; spent = 0; started = true
        root.backend.keepAwake(true)
    }
    function tick() {
        const now = Date.now(), gone = now - since
        since = now
        if (turn < 0 || paused || over) return
        const free = mode.currentIndex === 2 ? increment.value * 1000 : 0
        const charged = Math.max(0, spent + gone - free) - Math.max(0, spent - free)
        spent += gone
        const next = left.slice()
        next[turn] = Math.max(0, next[turn] - charged)
        left = next
    }
    // `side` vient de jouer : son temps s'arrête, celui d'en face part.
    function press(side) {
        if (!started || paused || over || (turn >= 0 && turn !== side)) return
        tick()
        if (over) return
        if (turn >= 0) {
            const next = left.slice(), count = moves.slice()
            next[side] += mode.currentIndex === 0 ? increment.value * 1000 : mode.currentIndex === 1 ? Math.min(increment.value * 1000, spent) : 0
            ++count[side]
            left = next; moves = count
        }
        spent = 0; since = Date.now(); turn = 1 - side
    }
    function pause() { tick(); paused = !paused; since = Date.now() }
    function shown(ms) {
        if (ms < 20000) return (Math.floor(ms / 100) / 10).toLocaleString(Qt.locale(), "f", 1)
        const s = Math.ceil(ms / 1000), h = Math.floor(s / 3600)
        return (h ? h + ":" + String(Math.floor(s % 3600 / 60)).padStart(2, "0") : Math.floor(s / 60)) + ":" + String(s % 60).padStart(2, "0")
    }
    Timer { interval: root.turn >= 0 && root.left[root.turn] < 20000 ? 50 : 200; repeat: true; running: root.visible && root.started && root.turn >= 0 && !root.paused && !root.over; onTriggered: root.tick() }
    component Half: Rectangle {
        id: half
        property int side: 0
        readonly property bool mine: root.turn === side
        readonly property bool fell: root.left[side] <= 0
        Layout.fillWidth: true; Layout.fillHeight: true; radius: 12
        color: fell ? "#b3402f" : mine ? root.accent : root.appearance.raised
        rotation: side === 1 ? 180 : 0
        readonly property color ink: fell ? "#ffffff" : mine ? root.contrast(root.accent) : root.appearance.foreground
        Accessible.role: Accessible.Button; Accessible.name: qsTr("Pendule") + " " + time.text
        Column {
            anchors.centerIn: parent; spacing: 4
            Label { id: time; objectName: "clockHalf" + half.side; anchors.horizontalCenter: parent.horizontalCenter; text: root.shown(root.left[half.side]); color: half.ink; font.weight: Font.DemiBold; font.pixelSize: Math.min(half.width / 4.2, half.height * .45) }
            Label { anchors.horizontalCenter: parent.horizontalCenter; color: half.ink; opacity: .75; text: half.fell ? qsTr("Temps écoulé") : root.turn < 0 ? qsTr("Touchez votre côté après avoir joué") : controller.counted(qsTr("%1 coup(s)").arg(root.moves[half.side])) }
        }
        // À l'appui, pas au relâchement : c'est ainsi que se frappe une pendule.
        MouseArea { anchors.fill: parent; onPressed: root.press(half.side) }
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10; visible: root.started
        Half { side: 1 }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter; spacing: 10
            TButton { text: root.paused ? qsTr("Reprendre") : qsTr("Pause"); accent: root.paused; enabled: root.turn >= 0 && !root.over; onClicked: root.pause() }
            TButton { text: qsTr("Remettre à zéro"); enabled: root.paused || root.over || root.turn < 0; onClicked: root.begin() }
            TButton { text: qsTr("Quitter"); enabled: root.paused || root.over || root.turn < 0; onClicked: root.close() }
        }
        Half { side: 0 }
    }
    ScrollView {
        id: setup
        anchors.fill: parent; visible: !root.started; contentWidth: availableWidth; clip: true
        ColumnLayout {
            width: setup.availableWidth; spacing: 12
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.appearance.muted; text: qsTr("Pour une partie sur un vrai échiquier. Posez l’appareil entre vous : chacun touche sa moitié après son coup.") }
            Flow {
                Layout.fillWidth: true; spacing: 6
                Repeater {
                    model: root.presets
                    TButton {
                        required property var modelData
                        text: modelData.m + " + " + modelData.i
                        accent: bottomMinutes.value === modelData.m && topMinutes.value === modelData.m && increment.value === modelData.i
                        onClicked: { bottomMinutes.value = topMinutes.value = modelData.m; increment.value = modelData.i }
                    }
                }
            }
            GridLayout {
                columns: 2; columnSpacing: 12; rowSpacing: 8; Layout.fillWidth: true
                Label { text: qsTr("Minutes, en bas") }
                TSpinBox { id: bottomMinutes; from: 1; to: 300; value: 5; editable: true }
                Label { text: qsTr("Minutes, en haut") }
                TSpinBox { id: topMinutes; from: 1; to: 300; value: 5; editable: true }
                Label { text: qsTr("Secondes par coup") }
                TSpinBox { id: increment; from: 0; to: 120; value: 0; editable: true }
                Label { text: qsTr("Pendule") }
                TComboBox { id: mode; Layout.fillWidth: true; Layout.minimumWidth: 0; model: [qsTr("Incrément (Fischer)"), qsTr("Bronstein : le temps pris est rendu"), qsTr("Délai simple : le décompte attend")] }
            }
            TButton { objectName: "clockBegin"; Layout.fillWidth: true; accent: true; text: qsTr("Prêt"); onClicked: root.begin() }
        }
    }
}

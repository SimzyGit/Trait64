// SPDX-License-Identifier: AGPL-3.0-or-later
// Apprendre une ligne de son répertoire : on la lit coup par coup, puis on la récite. Le même
// échiquier reprend, ensuite, les coups que l'on manque toujours.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    property real repertoireId: 0
    property bool fromHere: false
    property bool hard: false // les coups difficiles, tous répertoires mêlés
    property var line: ({})
    property var steps: []
    property int at: 0
    property string phase: "read" // read, recite, done
    property bool missed: false // ce coup-ci
    property bool solved: false
    property string wrong: ""
    property int good: 0
    property int asked: 0
    readonly property var p: backend.preferences
    readonly property var step: steps[at] || ({})
    readonly property bool mine: phase === "recite" && !!step.mine
    title: hard ? qsTr("Coups difficiles") : qsTr("Apprendre une ligne")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(760, parent.width - 24); height: Math.min(600, parent.height - 24)

    function start(id, here) {
        repertoireId = id; fromHere = here; hard = false
        line = backend.learnLine(id, here)
        begin(line.steps || [], "read")
        open()
    }
    function startHard() {
        hard = true
        begin(backend.hardMoves().map(h => ({fen: h.fen, repertoire: h.repertoire, name: h.name, white: h.white, mine: true, missed: h.missed, reviews: h.reviews,
            uci: h.answers.map(a => a.uci), text: h.moves.join(", "), after: h.answers[0].targetFen, note: h.answers[0].note})), "recite")
        open()
    }
    function begin(list, first) { steps = list; at = 0; good = 0; asked = 0; phase = list.length ? first : "done"; face() }
    // Devant une nouvelle position : à l'adversaire, son coup se joue seul.
    function face() {
        missed = false; solved = false; wrong = ""
        reply.stop()
        if (phase === "recite" && at < steps.length && !step.mine) reply.restart()
    }
    function forward() {
        if (at + 1 < steps.length) { ++at; face() }
        else if (phase === "read") { at = 0; phase = "recite"; face() }
        else phase = "done"
    }
    function answer(move) {
        const expected = hard ? step.uci : [step.uci]
        if (!expected.some(u => u.slice(0, 4) === move.slice(0, 4))) { missed = true; wrong = move; return }
        ++asked; if (!missed) ++good
        wrong = ""; solved = true
        backend.learnedMove(hard ? step.repertoire : repertoireId, step.fen, !missed)
        if (!missed && !hard) reply.restart()
    }
    onClosed: reply.stop()
    Timer { id: reply; interval: 650; onTriggered: if (root.visible) root.forward() }

    GridLayout {
        anchors.fill: parent
        columns: root.width > 560 ? 2 : 1
        columnSpacing: 18; rowSpacing: 10
        MoveBoard {
            objectName: "learnBoard"
            readonly property real side: Math.min(root.availableHeight, parent.columns > 1 ? root.availableWidth * .6 : Math.min(root.availableWidth, root.availableHeight * .6))
            Layout.preferredWidth: side; Layout.preferredHeight: side; Layout.alignment: Qt.AlignTop | Qt.AlignHCenter
            visible: root.steps.length > 0
            flipped: !(root.hard ? root.step.white : root.line.white)
            fen: (root.phase === "recite" && !root.solved ? root.step.fen : root.step.after) || ""
            lastMove: root.phase === "recite" && !root.solved ? "" : root.hard ? (root.step.uci || [""])[0] : root.step.uci || ""
            interactive: root.mine && !root.solved
            wrong: root.wrong
            arrow: root.missed && !root.solved ? (root.hard ? root.step.uci[0] : root.step.uci) : ""
            onMoved: move => root.answer(move)
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1; Layout.minimumWidth: 170; spacing: 10
            Label { Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.muted; text: root.hard ? root.step.name || "" : root.line.name || ""; visible: text !== "" }
            Label {
                objectName: "learnState"
                Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold; font.pixelSize: Math.round(18 * root.p.textScale)
                text: !root.steps.length ? (root.hard ? qsTr("Aucun coup ne vous échappe") : qsTr("Rien à apprendre ici"))
                    : root.phase === "done" ? qsTr("%1 sur %2 du premier coup").arg(root.good).arg(root.asked)
                    : root.phase === "read" || root.solved ? root.step.text || "" : root.mine ? (root.missed ? qsTr("Pas celui-là") : qsTr("Votre coup ?")) : "…"
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                text: !root.steps.length ? (root.hard ? qsTr("Un coup manqué deux fois ou plus, et plus d’une fois sur quatre, se retrouve ici.") : qsTr("Le répertoire ne contient aucune suite depuis cette position."))
                    : root.phase === "done" ? (root.good === root.asked ? qsTr("La ligne est sue : elle reviendra d’elle-même au bon moment.") : qsTr("Les coups manqués reviendront demain."))
                    : root.phase === "read" ? qsTr("Coup %1 sur %2. Lisez, puis vous réciterez.").arg(root.at + 1).arg(root.steps.length)
                    : root.missed && !root.solved ? qsTr("La flèche montre le coup prévu : jouez-le.")
                    : root.hard ? controller.counted(qsTr("Manqué %1 fois sur %2.").arg(root.step.missed).arg(root.step.reviews)) : ""
                visible: text !== ""
            }
            ScrollView {
                id: notes
                Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
                Label { width: notes.availableWidth; wrapMode: Text.WordWrap; text: (root.phase === "read" || root.solved) && root.step.note || "" }
            }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                TButton { text: qsTr("Précédent"); visible: root.steps.length > 0 && root.phase === "read"; enabled: root.at > 0; onClicked: { --root.at; root.face() } }
                TButton {
                    objectName: "learnNext"; accent: true
                    visible: root.steps.length > 0 && root.phase === "read" || (root.phase === "recite" && root.solved && (root.hard || root.missed))
                    text: root.phase === "read" && root.at + 1 >= root.steps.length ? qsTr("Réciter") : qsTr("Suivant")
                    onClicked: root.forward()
                }
                TButton { text: qsTr("Réciter tout de suite"); visible: root.phase === "read" && root.at + 1 < root.steps.length; onClicked: { root.at = 0; root.phase = "recite"; root.face() } }
                TButton { text: qsTr("Recommencer"); visible: root.phase === "done" && root.steps.length > 0; onClicked: root.begin(root.steps, root.hard ? "recite" : "read") }
                TButton { objectName: "learnAnother"; accent: true; text: qsTr("Ligne suivante"); visible: root.phase === "done" && !root.hard && root.steps.length > 0 && !root.fromHere; onClicked: root.start(root.repertoireId, false) }
            }
        }
    }
}

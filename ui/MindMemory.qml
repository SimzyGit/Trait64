// SPDX-License-Identifier: AGPL-3.0-or-later
// Mémoire : une position montrée quelques secondes, puis à reconstituer pièce par pièce.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
GridLayout {
    id: root
    columns: host && host.narrow ? 1 : 2; rowSpacing: 10
    property var host // MindTraining : backend, level, pieces, pieceName, judged()
    property var quiz: ({})
    property int remaining: 0 // secondes d'observation restantes
    property bool checked: false
    property string brush: "wP" // la pièce à poser ; vide pour effacer
    property var placed: ({}) // case → pièce
    readonly property bool watching: remaining > 0
    readonly property bool ready: !!quiz.fen
    readonly property bool answered: checked
    readonly property var truth: {
        const out = {}
        target.cells.forEach((code, i) => { if (code) out[target.squareName(i)] = code })
        return out
    }
    readonly property int good: Object.keys(truth).filter(s => placed[s] === truth[s]).length
    columnSpacing: 16

    function next() {
        checked = false; placed = {}
        quiz = host.backend.memoryQuiz(host.level)
        remaining = quiz.seconds || 0
    }
    function put(square) {
        const now = Object.assign({}, placed)
        if (!brush || now[square] === brush) delete now[square]
        else now[square] = brush
        placed = now
    }
    function check() {
        checked = true
        host.judged(good === Object.keys(truth).length && Object.keys(placed).length === good)
    }
    function placement() {
        let rows = []
        for (let r = 8; r >= 1; --r) {
            let row = "", empty = 0
            for (const f of "abcdefgh") {
                const code = placed[f + r]
                if (!code) { ++empty; continue }
                row += (empty || "") + (code[0] === "w" ? code[1] : code[1].toLowerCase()); empty = 0
            }
            rows.push(row + (empty || ""))
        }
        return rows.join("/")
    }
    Timer { interval: 1000; repeat: true; running: root.watching && root.visible; onTriggered: --root.remaining }

    MiniBoard {
        id: target
        visible: root.watching || root.checked
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.quiz.fen || ""
        marks: {
            const out = {}
            if (root.checked) for (const s in root.truth) if (root.placed[s] !== root.truth[s]) out[s] = controller.preferences.bad
            return out
        }
    }
    MiniBoard {
        objectName: "memoryBoard"
        visible: !root.watching && !root.checked
        Layout.preferredWidth: root.host.boardSize; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
        fen: root.placement(); interactive: true
        onSquareClicked: square => root.put(square)
    }
    ColumnLayout {
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; font.bold: true
            text: root.watching ? qsTr("Retenez la position : %1 s").arg(root.remaining)
                : root.checked ? qsTr("%1 pièces bien placées sur %2.").arg(root.good).arg(root.quiz.pieces || 0)
                               : qsTr("Reposez les %1 pièces : choisissez une pièce, puis sa case.").arg(root.quiz.pieces || 0)
        }
        TButton { visible: root.watching; objectName: "memoryHide"; text: qsTr("Je suis prêt"); onClicked: root.remaining = 0 }
        GridLayout {
            visible: !root.watching && !root.checked; columns: 6; columnSpacing: 6; rowSpacing: 6
            Repeater {
                model: 12
                TButton {
                    required property int index
                    readonly property string code: root.host.pieces[Math.floor(index / 6)][index % 6]
                    objectName: "memoryPiece" + code; implicitWidth: 44; implicitHeight: 44
                    contentItem: Piece { code: parent.code; width: 32; height: 32 }
                    accent: root.brush === code; Accessible.name: root.host.pieceName(code)
                    onClicked: root.brush = code
                }
            }
        }
        RowLayout {
            visible: !root.watching && !root.checked; spacing: 8
            TButton { text: qsTr("Gomme"); accent: root.brush === ""; onClicked: root.brush = "" }
            TButton { objectName: "memoryCheck"; text: qsTr("Vérifier"); accent: true; onClicked: root.check() }
        }
        Label {
            visible: root.checked && root.good < (root.quiz.pieces || 0); Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: qsTr("En rouge, les cases oubliées ou mal remplies.")
        }
    }
}

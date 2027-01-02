// SPDX-License-Identifier: AGPL-3.0-or-later
// Trois défis sur l'échiquier vide : le tour du cavalier, les huit dames, et la course du
// cavalier entre les cases gardées. On y apprivoise la géométrie des pièces.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property int kind: 0
    property var path: [] // tour et course : les cases parcourues
    property var queens: []
    property int goal: -1
    property int shortest: 0
    property var guarded: ({})
    property var guards: ({}) // case → pièce noire
    property string note: ""
    readonly property var best: root.appearance.challengeBest || ({})
    title: qsTr("Défis de l’échiquier")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(520, parent.width - 32); height: Math.min(720, parent.height - 32)
    onAboutToShow: restart()
    function knight(at) {
        const out = [], x = at % 8, y = at >> 3
        for (const [dx, dy] of [[1, 2], [2, 1], [2, -1], [1, -2], [-1, -2], [-2, -1], [-2, 1], [-1, 2]])
            if (x + dx >= 0 && x + dx < 8 && y + dy >= 0 && y + dy < 8) out.push(at + dx + 8 * dy)
        return out
    }
    // Les cases qu'une pièce de la course garde, arrêtée par les autres.
    function rays(at, piece, blocks) {
        const out = [], steps = piece === "bR" ? [[1, 0], [-1, 0], [0, 1], [0, -1]] : [[1, 1], [1, -1], [-1, 1], [-1, -1]]
        for (const [dx, dy] of steps)
            for (let x = at % 8 + dx, y = (at >> 3) + dy; x >= 0 && x < 8 && y >= 0 && y < 8; x += dx, y += dy) {
                out.push(x + 8 * y)
                if (blocks[x + 8 * y]) break
            }
        return out
    }
    function distance(from, to, closed) {
        const seen = {[from]: 0}, queue = [from]
        while (queue.length) {
            const at = queue.shift()
            if (at === to) return seen[at]
            for (const next of knight(at)) if (seen[next] === undefined && !closed[next]) { seen[next] = seen[at] + 1; queue.push(next) }
        }
        return -1
    }
    function restart() {
        path = []; queens = []; guarded = {}; guards = {}; goal = -1
        if (kind === 0) note = qsTr("Posez le cavalier où vous voulez, puis visitez les 64 cases sans repasser.")
        else if (kind === 1) note = qsTr("Posez huit dames sans qu’aucune n’en attaque une autre.")
        else {
            // Un départ, une arrivée, trois gardes : on retire jusqu'à ce qu'un chemin existe.
            for (let attempt = 0; attempt < 200; ++attempt) {
                const spots = []
                while (spots.length < 5) { const at = Math.floor(Math.random() * 64); if (spots.indexOf(at) < 0) spots.push(at) }
                const pieces = {[spots[2]]: "bR", [spots[3]]: "bB", [spots[4]]: "bB"}, closed = {}
                for (const at in pieces) { closed[at] = true; for (const square of rays(Number(at), pieces[at], pieces)) closed[square] = true }
                if (closed[spots[0]] || closed[spots[1]]) continue
                const length = distance(spots[0], spots[1], closed)
                if (length < 3) continue
                guards = pieces; guarded = closed; path = [spots[0]]; goal = spots[1]; shortest = length
                break
            }
            note = qsTr("Menez le cavalier à la case dorée sans vous arrêter sur une case gardée.")
        }
    }
    function record(key, value, lower) {
        if (best[key] === undefined || (lower ? value < best[key] : value > best[key]))
            root.backend.setPreference("challengeBest", Object.assign({}, best, {[key]: value}))
    }
    function attacks(a, b) { return a % 8 === b % 8 || a >> 3 === b >> 3 || Math.abs(a % 8 - b % 8) === Math.abs((a >> 3) - (b >> 3)) }
    function clash(at) { return queens.some(q => q !== at && attacks(q, at)) }
    function click(at) {
        if (kind === 1) {
            queens = queens.indexOf(at) >= 0 ? queens.filter(q => q !== at) : queens.length < 8 ? queens.concat([at]) : queens
            const good = queens.length === 8 && !queens.some(q => clash(q))
            if (good) record("queens", 1)
            note = good ? qsTr("Bravo : une des 92 solutions !") : controller.counted(qsTr("%1 dame(s) sur 8").arg(queens.length))
            return
        }
        const here = path.length ? path[path.length - 1] : -1
        if (kind === 0) {
            if (here >= 0 && (knight(here).indexOf(at) < 0 || path.indexOf(at) >= 0)) return
            path = path.concat([at])
            record("tour", path.length)
            note = path.length === 64 ? qsTr("Tour complet, bravo !")
                 : knight(at).every(n => path.indexOf(n) >= 0) ? qsTr("Bloqué après %1 cases. Astuce : allez d’abord là où il reste le moins d’issues.").arg(path.length)
                 : qsTr("%1 cases sur 64").arg(path.length)
            return
        }
        if (here === goal || goal < 0 || knight(here).indexOf(at) < 0) return
        if (guarded[at]) { note = qsTr("Cette case est gardée."); return }
        path = path.concat([at])
        note = at === goal ? (path.length - 1 === shortest ? qsTr("Arrivé en %1 coups, le plus court !").arg(shortest) : qsTr("Arrivé en %1 coups ; %2 suffisaient.").arg(path.length - 1).arg(shortest))
                           : controller.counted(qsTr("%1 coup(s)").arg(path.length - 1))
        if (at === goal && path.length - 1 === shortest) record("race", (best.race || 0) + 1)
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        TTabBar {
            Layout.fillWidth: true; currentIndex: root.kind; background: null
            onCurrentIndexChanged: if (currentIndex !== root.kind) { root.kind = currentIndex; root.restart() }
            TTabButton { text: qsTr("Cavalier") }
            TTabButton { text: qsTr("Huit dames") }
            TTabButton { text: qsTr("Course") }
        }
        Label { Layout.fillWidth: true; Layout.minimumHeight: root.font.pixelSize * 2.6; wrapMode: Text.WordWrap; text: root.note }
        Item {
            id: area
            Layout.fillWidth: true; Layout.fillHeight: true
            Grid {
                anchors.centerIn: parent; columns: 8
                readonly property real cell: Math.floor(Math.min(area.width, area.height) / 8)
                id: grid
                Repeater {
                    model: 64
                    Rectangle {
                        id: tile
                        required property int index
                        readonly property int visit: root.path.indexOf(index)
                        readonly property bool here: root.path.length > 0 && root.path[root.path.length - 1] === index
                        readonly property bool queen: root.queens.indexOf(index) >= 0
                        width: grid.cell; height: grid.cell
                        color: index === root.goal ? "#d6b23c" : (index + (index >> 3)) % 2 ? root.appearance.boardDark : root.appearance.boardLight
                        Accessible.role: Accessible.Button; Accessible.name: "abcdefgh"[index % 8] + (8 - (index >> 3))
                        Rectangle { anchors.fill: parent; visible: tile.visit >= 0 && !tile.here; color: root.accent; opacity: .55 }
                        Label { anchors.centerIn: parent; visible: tile.visit >= 0 && !tile.here; text: tile.visit + 1; color: "#ffffff"; font.pixelSize: grid.cell * .34 }
                        Rectangle { anchors.fill: parent; visible: tile.queen && root.clash(tile.index); color: controller.preferences.bad; opacity: .7 }
                        Piece {
                            anchors.fill: parent; anchors.margins: grid.cell * .05
                            code: tile.here ? "wN" : tile.queen ? "wQ" : root.guards[tile.index] || ""
                            visible: code.length > 0
                            pieceStyle: root.appearance.pieceStyle === "unicode" ? "cburnett" : root.appearance.pieceStyle; customPath: root.appearance.customPiecePath
                        }
                        MouseArea { anchors.fill: parent; onClicked: root.click(tile.index) }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            TButton { text: root.kind === 2 ? qsTr("Autre parcours") : qsTr("Recommencer"); onClicked: root.restart() }
            TButton { visible: root.kind === 0; enabled: root.path.length > 0; text: qsTr("Reculer"); onClicked: { root.path = root.path.slice(0, -1); root.note = qsTr("%1 cases sur 64").arg(root.path.length) } }
            Item { Layout.fillWidth: true }
            Label { color: root.appearance.muted; text: root.kind === 0 && root.best.tour ? qsTr("Record : %1").arg(root.best.tour) : root.kind === 1 && root.best.queens ? qsTr("Réussi") : root.kind === 2 && root.best.race ? controller.counted(qsTr("%1 réussie(s)").arg(root.best.race)) : "" }
        }
    }
}

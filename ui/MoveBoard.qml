// SPDX-License-Identifier: AGPL-3.0-or-later
// Un échiquier où l'on propose un coup : la pièce, puis sa case d'arrivée.
import QtQuick
MiniBoard {
    id: root
    property bool black: (fen || "").split(" ")[1] === "b"
    property bool free: false // de tête : n'importe quelle case de départ, la pièce a pu y venir
    property string from: ""
    property string wrong: "" // un coup refusé, à montrer
    signal moved(string move)
    onFenChanged: from = ""
    onInteractiveChanged: from = ""
    marks: from ? ({[from]: prefs.good}) : wrong.length >= 4 ? ({[wrong.slice(0, 2)]: prefs.bad, [wrong.slice(2, 4)]: prefs.bad}) : ({})
    onSquareClicked: square => {
        const index = "abcdefgh".indexOf(square[0]) + 8 * (8 - Number(square[1]))
        const own = (cells[index] || "")[0] === (black ? "b" : "w")
        if (square === from) from = ""
        else if (free ? !from : own) from = square
        else if (from) { const move = from + square; from = ""; moved(move) }
    }
}

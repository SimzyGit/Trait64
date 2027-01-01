// SPDX-License-Identifier: AGPL-3.0-or-later
// L'échiquier au clavier : la case sous le curseur, son nom pour le lecteur d'écran, et les
// touches qui le déplacent ou qui choisissent.
import QtQuick
QtObject {
    property bool flipped: false
    property int cursor: 12 // e2 ; 0 est a1
    readonly property string square: "abcdefgh"[cursor % 8] + (1 + Math.floor(cursor / 8))
    readonly property string help: qsTr("Flèches pour changer de case, Entrée pour choisir une pièce puis sa case d’arrivée.")
    signal chosen(string square)
    function pieceName(code) {
        if (!code) return qsTr("vide")
        const names = {P: qsTr("pion"), N: qsTr("cavalier"), B: qsTr("fou"), R: qsTr("tour"), Q: qsTr("dame"), K: qsTr("roi")}
        return (names[code[1]] || code) + " " + (code[0] === "w" ? qsTr("blanc") : qsTr("noir"))
    }
    function told(code) { return qsTr("%1, %2").arg(square).arg(pieceName(code)) }
    function chooses(key) { return key === Qt.Key_Return || key === Qt.Key_Enter || key === Qt.Key_Space }
    function wants(key) { return chooses(key) || [Qt.Key_Left, Qt.Key_Right, Qt.Key_Up, Qt.Key_Down].indexOf(key) >= 0 }
    // Les flèches suivent l'échiquier tel qu'il est affiché.
    function press(event) {
        if (!wants(event.key)) return
        event.accepted = true
        if (chooses(event.key)) { chosen(square); return }
        const step = flipped ? -1 : 1, clamp = x => Math.max(0, Math.min(7, x))
        const across = event.key === Qt.Key_Left ? -step : event.key === Qt.Key_Right ? step : 0
        const up = event.key === Qt.Key_Up ? step : event.key === Qt.Key_Down ? -step : 0
        cursor = clamp(Math.floor(cursor / 8) + up) * 8 + clamp(cursor % 8 + across)
    }
}

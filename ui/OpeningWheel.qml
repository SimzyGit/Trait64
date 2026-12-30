// SPDX-License-Identifier: AGPL-3.0-or-later
// Le répertoire d'un coup d'œil : un anneau par coup, un secteur par choix, large comme le
// nombre de lignes qui en partent. Un clic s'approche, un clic au centre recule.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    property var repertoireId: 0
    property string repertoireName: ""
    property var sectors: []
    property string middle: ""      // la suite de coups au centre
    property int hovered: -1
    readonly property int rings: 6
    readonly property var centre: sectors.find(s => s.line === middle) || ({depth: 0, from: 0, span: 1, san: "", line: ""})
    readonly property var shown: hovered >= 0 && hovered < sectors.length ? sectors[hovered] : centre
    readonly property bool dark: Qt.color(backend.preferences.background).hslLightness < .5
    signal lineOpened()
    title: qsTr("Roue des ouvertures")
    width: Math.min(760, parent.width - 24); height: Math.min(780, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    onOpened: { sectors = backend.repertoireWheel(repertoireId); middle = ""; hovered = -1; wheel.requestPaint() }
    onFocusChanged: wheel.requestPaint()
    function movesOf(line) {
        const words = line.split(" ").filter(Boolean), sans = []
        for (let i = 1; i <= words.length; ++i) {
            const s = sectors.find(x => x.line === words.slice(0, i).join(" "))
            if (s) sans.push((i % 2 ? (i + 1) / 2 + ". " : "") + s.san)
        }
        return sans.join(" ")
    }
    function openLine(line) { close(); lineOpened(); backend.openRepertoireLine(repertoireId, line) }
    // Une teinte par premier coup sous le centre, de plus en plus claire vers le bord.
    function tint(s) {
        const place = (s.from + s.span / 2 - centre.from) / centre.span, deep = s.depth - centre.depth
        return Qt.hsla(place * .82 + .55 - Math.floor(place * .82 + .55), dark ? .34 : .42, dark ? .36 + deep * .035 : .52 + deep * .05, 1)
    }

    ColumnLayout {
        anchors.fill: parent; spacing: 8
        Label { Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText; text: root.repertoireName }
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            Canvas {
                id: wheel; objectName: "openingWheel"
                anchors.centerIn: parent
                width: Math.floor(Math.min(parent.width, parent.height)); height: width
                readonly property real ring: width / 2 / (root.rings + 1)
                onWidthChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d"), c = width / 2
                    ctx.reset()
                    ctx.textAlign = "center"; ctx.textBaseline = "middle"
                    ctx.font = Math.round(Math.max(10, ring * .26)) + "px sans-serif"
                    ctx.strokeStyle = String(root.palette.window); ctx.lineWidth = 1.5
                    for (let i = 0; i < root.sectors.length; ++i) {
                        const s = root.sectors[i], level = s.depth - root.centre.depth
                        if (level < 1 || level > root.rings || !inside(s)) continue
                        const a = angle(s.from), b = angle(s.from + s.span), r = ring * level
                        if ((b - a) * r < .6) continue
                        ctx.fillStyle = String(i === root.hovered ? root.palette.highlight : root.tint(s))
                        ctx.beginPath(); ctx.arc(c, c, r + ring, a, b); ctx.arc(c, c, r, b, a, true); ctx.closePath()
                        ctx.fill(); ctx.stroke()
                        // Le nom du coup, quand il tient dans son secteur.
                        const room = Math.min((b - a) * (r + ring / 2), ring * 2)
                        if (room < ctx.measureText(s.san).width + 6) continue
                        const m = (a + b) / 2
                        ctx.fillStyle = root.dark ? "#ffffff" : "#1b1b1b"
                        ctx.fillText(s.san, c + Math.cos(m) * (r + ring / 2), c + Math.sin(m) * (r + ring / 2))
                    }
                    ctx.fillStyle = String(root.palette.windowText)
                    ctx.fillText(root.middle ? "↩" : (root.sectors.length ? "●" : ""), c, c)
                }
                function inside(s) { return !root.middle || s.line.startsWith(root.middle + " ") }
                function angle(x) { return ((x - root.centre.from) / root.centre.span) * 2 * Math.PI - Math.PI / 2 }
                function at(x, y) {
                    const dx = x - width / 2, dy = y - height / 2, level = Math.floor(Math.hypot(dx, dy) / ring)
                    if (level < 1) return -1
                    let turn = (Math.atan2(dy, dx) + Math.PI / 2) / (2 * Math.PI)
                    if (turn < 0) turn += 1
                    const place = root.centre.from + turn * root.centre.span
                    return root.sectors.findIndex(s => s.depth - root.centre.depth === level && inside(s) && place >= s.from && place < s.from + s.span)
                }
                MouseArea {
                    objectName: "wheelArea"
                    anchors.fill: parent; hoverEnabled: true
                    function point(event) {
                        const now = wheel.at(event.x, event.y)
                        if (now !== root.hovered) { root.hovered = now; wheel.requestPaint() }
                    }
                    onPositionChanged: event => point(event)
                    onExited: { root.hovered = -1; wheel.requestPaint() }
                    onClicked: event => {
                        const i = wheel.at(event.x, event.y)
                        if (i >= 0) { root.middle = root.sectors[i].line; root.hovered = -1 }
                        else if (Math.hypot(event.x - width / 2, event.y - height / 2) < wheel.ring) root.middle = root.middle.split(" ").slice(0, -1).join(" ")
                    }
                }
            }
        }
        Label {
            objectName: "wheelLine"; Layout.fillWidth: true; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter
            text: root.sectors.length === 0 ? qsTr("Ce répertoire n’a pas encore de coups.")
                : root.shown.line ? root.movesOf(root.shown.line) + " · " + controller.counted(qsTr("%1 ligne(s)").arg(root.shown.lines)) + (root.shown.due > 0 ? " · " + qsTr("%1 % à revoir").arg(Math.round(root.shown.due * 100)) : "")
                : qsTr("Touchez un secteur pour vous en approcher, le centre pour reculer.")
        }
        TButton {
            objectName: "openWheelLine"; Layout.alignment: Qt.AlignHCenter
            text: qsTr("Ouvrir sur l’échiquier"); enabled: !!root.middle && !root.backend.busy
            onClicked: root.openLine(root.middle)
        }
    }
}

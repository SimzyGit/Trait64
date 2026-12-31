// SPDX-License-Identifier: AGPL-3.0-or-later
// La carte des adversaires : plus un pays a donné de joueurs, plus sa teinte est soutenue.
import QtQuick
import QtQuick.Controls
import "World.js" as World
Item {
    id: root
    required property var backend
    property var countries: [] // [{country, players, games, score}]
    readonly property var prefs: backend.preferences
    // Les nations du Royaume-Uni partagent un contour : on additionne.
    readonly property var byShape: {
        const out = {}
        countries.forEach(c => {
            const code = String(c.country).startsWith("GB") ? "GB" : c.country, at = out[code] || {players: 0, games: 0, points: 0}
            out[code] = {players: at.players + c.players, games: at.games + c.games, points: at.points + c.games * (c.score || 0) / 100}
        })
        return out
    }
    readonly property int most: Math.max(1, ...Object.values(byShape).map(c => c.players))
    property string hovered: ""
    implicitHeight: width * 282 / 720
    onByShapeChanged: map.requestPaint()
    Accessible.role: Accessible.Graphic; Accessible.name: qsTr("Carte du monde de vos adversaires")
    Canvas {
        id: map
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onPaint: {
            const c = getContext("2d"), scale = width / 720, tint = Qt.color(root.prefs.accentColor)
            c.reset(); c.scale(scale, scale); c.lineWidth = .7 / scale; c.strokeStyle = root.prefs.panel
            for (const code in World.shapes) {
                const here = root.byShape[code]
                c.path = World.shapes[code]
                // Le logarithme laisse voir les pays croisés une fois à côté du sien.
                c.fillStyle = here ? Qt.rgba(tint.r, tint.g, tint.b, .3 + .7 * Math.log(1 + here.players) / Math.log(1 + root.most)) : root.prefs.line
                c.fill(); c.stroke()
            }
        }
        Connections { target: root.backend; function onPreferencesChanged() { map.requestPaint() } }
    }
    MouseArea {
        anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.LeftButton
        function look(mouse) {
            const c = map.getContext("2d")
            root.hovered = c ? Object.keys(root.byShape).find(code => {
                if (!World.shapes[code]) return false
                c.path = World.shapes[code]
                return c.isPointInPath(mouse.x * 720 / root.width, mouse.y * 720 / root.width)
            }) || "" : ""
        }
        onPositionChanged: mouse => look(mouse)
        onClicked: mouse => look(mouse)
        onExited: root.hovered = ""
    }
    Label {
        readonly property var here: root.byShape[root.hovered]
        visible: !!here; anchors.left: parent.left; anchors.bottom: parent.bottom; padding: 6
        background: Rectangle { radius: 4; color: root.prefs.panel; border.color: root.prefs.line }
        text: here ? root.backend.countryName(root.hovered) + " · " + root.backend.counted(qsTr("%n joueur(s)", "", here.players)) + " · " + Math.round(100 * here.points / Math.max(1, here.games)) + " %" : ""
    }
}

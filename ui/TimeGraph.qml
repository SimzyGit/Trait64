// SPDX-License-Identifier: AGPL-3.0-or-later
// Le temps passé sur chaque coup, sous la courbe du bilan et à la même échelle : les Blancs
// au-dessus de l'axe, les Noirs au-dessous, les fautes en couleur.
import QtQuick
import QtQuick.Controls

Item {
    id: root
    required property var backend
    property var clock: ({})
    readonly property var rows: clock.rows || []
    readonly property var prefs: backend.preferences
    visible: rows.length > 0
    implicitHeight: 84 + notes.implicitHeight
    function refresh() { clock = backend.moveClock() }
    function shown(seconds) {
        const s = Math.round(seconds)
        return s < 60 ? qsTr("%1 s").arg(s) : qsTr("%1 min %2 s").arg(Math.floor(s / 60)).arg(s % 60)
    }
    function verdict(side, name) {
        if (!side || !side.faults) return ""
        return backend.counted(qsTr("%1 : %2 faute(s) sur %3 jouée(s) plus vite que d’habitude (%4 par coup).")
                               .arg(name).arg(side.hasty).arg(side.faults).arg(shown(side.usual)))
    }
    onVisibleChanged: plot.requestPaint()
    onRowsChanged: plot.requestPaint()
    Component.onCompleted: refresh()
    Connections { target: root.backend; function onReviewChanged() { if (!root.backend.reviewState.running) root.refresh() } }

    Rectangle {
        anchors.left: parent.left; anchors.right: parent.right; height: 78; radius: 8; color: root.prefs.panel
        Canvas {
            id: plot
            anchors.fill: parent; anchors.margins: 8
            onWidthChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d"), n = root.rows.length, middle = height / 2
                ctx.clearRect(0, 0, width, height)
                if (!n) return
                // La racine carrée garde lisibles les coups de deux secondes à côté d'une longue réflexion.
                const most = Math.sqrt(root.rows.reduce((m, r) => Math.max(m, r.seconds || 0), 1))
                const step = width / n
                for (let i = 0; i < n; ++i) {
                    const r = root.rows[i]
                    if (r.seconds === undefined || r.seconds === null) continue
                    const h = Math.max(1, (middle - 2) * Math.sqrt(r.seconds) / most)
                    ctx.fillStyle = r.loss >= 250 ? "#d0574a" : r.loss >= 100 ? "#d39a3f" : root.prefs.muted
                    ctx.globalAlpha = r.loss >= 100 ? 1 : .55
                    ctx.fillRect(i * step, r.white ? middle - h : middle, Math.max(1, step - 1), h)
                }
                ctx.globalAlpha = 1
                ctx.fillStyle = root.prefs.line
                ctx.fillRect(0, middle, width, 1)
            }
        }
        MouseArea {
            id: mouse
            anchors.fill: plot; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
            readonly property var under: containsMouse ? root.rows[Math.min(root.rows.length - 1, Math.floor(mouseX / width * root.rows.length))] : undefined
            onClicked: if (under) root.backend.navigate(under.node)
            ToolTip.visible: !!under && under.seconds !== undefined
            ToolTip.text: under ? under.move + " · " + root.shown(under.seconds || 0) : ""
        }
    }
    Label {
        id: notes
        objectName: "hasteNote"
        y: 82; width: parent.width; wrapMode: Text.WordWrap; color: root.prefs.muted; font.pixelSize: Math.round(11 * root.prefs.textScale)
        text: [root.verdict(root.clock.white, qsTr("Blancs")), root.verdict(root.clock.black, qsTr("Noirs"))].filter(t => t).join("\n")
              || qsTr("Temps par coup : les Blancs en haut, les Noirs en bas.")
    }
}

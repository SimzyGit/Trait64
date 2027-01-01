// SPDX-License-Identifier: AGPL-3.0-or-later
// Le classement officiel au fil d'une carrière, avec la performance de chaque tournoi à sa
// date. Survoler la courbe dit le mois et les tournois qui s'y sont finis.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    property var months: []      // [{month (« 2026-12 »), rating}]
    property var tournaments: [] // [{date, event, elo, performance, games}]
    readonly property real ui: backend.preferences.uiScale
    readonly property real first: months.length ? stamp(months[0].month) : 0
    readonly property real last: months.length ? stamp(months[months.length - 1].month) : 0
    readonly property var hovered: hover.hovered && months.length ? nearest(hover.point.position.x) : null
    visible: months.length > 1; spacing: 4
    Layout.fillWidth: true; Layout.topMargin: 6
    // Un mois en nombre : années × 12 + mois, avec la fraction du jour.
    function stamp(date) { const p = date.split(/[-.]/).map(Number); return p[0] * 12 + (p[1] || 1) - 1 + ((p[2] || 1) - 1) / 31 }
    function nearest(x) {
        const wanted = first + (x - canvas.margin) / Math.max(1, canvas.width - canvas.margin - 10) * (last - first)
        return months.reduce((best, m) => Math.abs(stamp(m.month) - wanted) < Math.abs(stamp(best.month) - wanted) ? m : best)
    }
    Canvas {
        id: canvas
        readonly property real margin: 38 * root.ui
        readonly property var months: root.months
        readonly property var tournaments: root.tournaments
        readonly property var hovered: root.hovered
        Layout.fillWidth: true; implicitHeight: 170 * root.ui
        onMonthsChanged: requestPaint()
        onTournamentsChanged: requestPaint()
        onHoveredChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (months.length < 2 || root.last <= root.first) return
            const played = tournaments.filter(t => t.performance > 0 && root.stamp(t.date) >= root.first)
            const ratings = months.map(m => m.rating)
            // L'échelle suit le classement ; une performance hors cadre se colle au bord.
            const room = Math.max(50, (Math.max(...ratings) - Math.min(...ratings)) * .15)
            const step = Math.max(50, Math.ceil((Math.max(...ratings) - Math.min(...ratings) + 2 * room) / 200) * 50)
            const low = Math.floor((Math.min(...ratings) - room) / step) * step, high = Math.ceil((Math.max(...ratings) + room) / step) * step
            const bottom = height - 18 * root.ui
            const x = s => margin + (width - margin - 10) * Math.min(1, (s - root.first) / (root.last - root.first))
            const y = v => bottom - (bottom - 8) * (Math.max(low, Math.min(high, v)) - low) / (high - low)
            ctx.font = Math.round(10 * root.ui * root.backend.preferences.fontScale) + "px '" + root.backend.preferences.fontFamily + "'"
            for (let v = low; v <= high; v += step) {
                ctx.strokeStyle = Qt.rgba(palette.mid.r, palette.mid.g, palette.mid.b, .5); ctx.lineWidth = 1
                ctx.beginPath(); ctx.moveTo(margin, Math.round(y(v)) + .5); ctx.lineTo(width - 10, Math.round(y(v)) + .5); ctx.stroke()
                ctx.fillStyle = palette.placeholderText; ctx.fillText(v, 0, y(v) + 4)
            }
            played.forEach(t => {
                ctx.fillStyle = t.performance >= t.elo ? controller.preferences.good : controller.preferences.bad
                ctx.globalAlpha = .55
                ctx.beginPath(); ctx.arc(x(root.stamp(t.date)), y(t.performance), 2.5, 0, 2 * Math.PI); ctx.fill()
            })
            ctx.globalAlpha = 1
            ctx.strokeStyle = palette.highlight; ctx.lineWidth = 2; ctx.beginPath()
            months.forEach((m, i) => i ? ctx.lineTo(x(root.stamp(m.month)), y(m.rating)) : ctx.moveTo(x(root.stamp(m.month)), y(m.rating)))
            ctx.stroke()
            if (hovered) {
                ctx.fillStyle = palette.highlight
                ctx.beginPath(); ctx.arc(x(root.stamp(hovered.month)), y(hovered.rating), 5, 0, 2 * Math.PI); ctx.fill()
            }
            ctx.fillStyle = palette.placeholderText
            const end = months[months.length - 1].month
            ctx.fillText(months[0].month, margin, height - 3)
            ctx.fillText(end, width - 10 - ctx.measureText(end).width, height - 3)
        }
        HoverHandler { id: hover }
    }
    Label {
        Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText
        font.pixelSize: Math.round(11 * root.ui * root.backend.preferences.fontScale)
        readonly property int peak: Math.max(0, ...root.months.map(m => m.rating))
        text: root.hovered ? [root.hovered.month, qsTr("Elo %1").arg(root.hovered.rating)].concat(root.tournaments.filter(t => t.date.substring(0, 7).replace(".", "-") === root.hovered.month).map(t => t.event)).join(" · ")
            : qsTr("Record : %1 (%2). Points : la performance de chaque tournoi.").arg(peak).arg((root.months.find(m => m.rating === peak) || {}).month || "")
    }
}

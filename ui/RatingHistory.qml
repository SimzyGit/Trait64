// SPDX-License-Identifier: AGPL-3.0-or-later
// La courbe d'un classement, mois par mois (le dernier classement inscrit de chaque mois),
// avec le record marqué d'un point.
import QtQuick
import QtQuick.Controls

Canvas {
    id: root
    property var points: [] // [{month, rating}]
    property int peak: 0
    implicitHeight: 90
    onPointsChanged: requestPaint()
    onWidthChanged: requestPaint()
    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        if (points.length < 2) return
        const values = points.map(p => p.rating)
        const low = Math.min(...values), high = Math.max(...values), span = Math.max(1, high - low)
        const x = i => 4 + (width - 8) * i / (points.length - 1)
        const y = v => height - 14 - (height - 24) * (v - low) / span
        ctx.strokeStyle = palette.highlight; ctx.lineWidth = 2
        ctx.beginPath()
        values.forEach((v, i) => i ? ctx.lineTo(x(i), y(v)) : ctx.moveTo(x(i), y(v)))
        ctx.stroke()
        const top = values.indexOf(high)
        ctx.fillStyle = controller.preferences.good
        ctx.beginPath(); ctx.arc(x(top), y(high), 4, 0, 2 * Math.PI); ctx.fill()
        ctx.fillStyle = palette.placeholderText; ctx.font = "10px sans-serif"
        ctx.fillText(points[0].month, 2, height - 2)
        const last = points[points.length - 1].month
        ctx.fillText(last, width - ctx.measureText(last).width - 2, height - 2)
        ctx.fillText(high, Math.min(width - 30, x(top) + 6), Math.max(10, y(high) - 4))
    }
}

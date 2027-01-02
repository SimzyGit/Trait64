// SPDX-License-Identifier: AGPL-3.0-or-later
// Le classement au fil d'une carrière : la courbe FIDE, l'Elo national à côté, les parties
// jouées chaque mois en dessous. L'autre vue montre, tournoi par tournoi, de combien la
// performance dépasse l'Elo. Survoler dit le mois et les tournois qui s'y sont finis.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    property var months: []      // [{month (« 2026-12 »), rating}]
    property var national: []    // le même relevé, pour l'Elo national
    property var tournaments: [] // [{date, event, elo, performance, games}]
    property var volume: []      // [{month, games}]
    property bool gaps: false
    readonly property real ui: backend.preferences.uiScale
    readonly property var main: months.length > 1 ? months : national
    readonly property var second: months.length > 1 && national.length > 1 ? national : []
    readonly property var ends: main.concat(second).map(m => m.month).sort()
    readonly property real first: ends.length ? stamp(ends[0]) : 0
    readonly property real last: ends.length ? stamp(ends[ends.length - 1]) : 0
    readonly property var compared: tournaments.filter(t => t.performance > 0 && t.elo > 0).slice(-40)
    readonly property var hovered: !hover.hovered || !main.length ? null : gaps ? barAt(hover.point.position.x) : nearest(hover.point.position.x)
    // Ce que l'Elo national a de plus ou de moins, sur les mois connus des deux.
    readonly property var offset: {
        const fide = {}
        months.forEach(m => fide[m.month] = m.rating)
        const both = national.filter(m => fide[m.month]).slice(-12)
        return both.length ? Math.round(both.reduce((sum, m) => sum + m.rating - fide[m.month], 0) / both.length) : null
    }
    visible: main.length > 1; spacing: 4
    Layout.fillWidth: true; Layout.topMargin: 6
    // Un mois en nombre : années × 12 + mois, avec la fraction du jour.
    function stamp(date) { const p = date.split(/[-.]/).map(Number); return p[0] * 12 + (p[1] || 1) - 1 + ((p[2] || 1) - 1) / 31 }
    function nearest(x) {
        const wanted = first + (x - canvas.margin) / Math.max(1, canvas.width - canvas.margin - 10) * (last - first)
        return main.reduce((best, m) => Math.abs(stamp(m.month) - wanted) < Math.abs(stamp(best.month) - wanted) ? m : best)
    }
    function barAt(x) { return compared[Math.max(0, Math.min(compared.length - 1, Math.floor((x - canvas.margin) / Math.max(1, canvas.width - canvas.margin - 10) * compared.length)))] || null }
    function signed(n) { return (n > 0 ? "+" : n < 0 ? "−" : "") + Math.abs(n) }

    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6; visible: root.compared.length > 1
        TChip { text: qsTr("Courbe"); checked: !root.gaps; onClicked: root.gaps = false }
        TChip { objectName: "careerGaps"; text: qsTr("Performance moins Elo"); checked: root.gaps; onClicked: root.gaps = true }
    }
    Canvas {
        id: canvas
        readonly property real margin: 38 * root.ui
        readonly property var inputs: [root.months, root.national, root.tournaments, root.volume, root.hovered, root.gaps, palette.text]
        Layout.fillWidth: true; implicitHeight: 180 * root.ui
        onInputsChanged: requestPaint()
        onWidthChanged: requestPaint()
        function prepared() {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.font = Math.round(10 * root.ui * root.backend.preferences.fontScale) + "px '" + root.backend.preferences.fontFamily + "'"
            return ctx
        }
        function grid(ctx, low, high, step, y, label) {
            for (let v = low; v <= high; v += step) {
                ctx.strokeStyle = Qt.rgba(palette.mid.r, palette.mid.g, palette.mid.b, .5); ctx.lineWidth = 1
                ctx.beginPath(); ctx.moveTo(margin, Math.round(y(v)) + .5); ctx.lineTo(width - 10, Math.round(y(v)) + .5); ctx.stroke()
                ctx.fillStyle = palette.placeholderText; ctx.fillText(label(v), 0, y(v) + 4)
            }
        }
        function caption(ctx, from, to) {
            ctx.fillStyle = palette.placeholderText
            ctx.fillText(from, margin, height - 3)
            ctx.fillText(to, width - 10 - ctx.measureText(to).width, height - 3)
        }
        function paintGaps(ctx) {
            const rows = root.compared, values = rows.map(t => t.performance - t.elo)
            const most = Math.max(100, Math.ceil(Math.min(600, Math.max(...values.map(Math.abs))) / 100) * 100)
            const bottom = height - 18 * root.ui, middle = (bottom + 8) / 2
            const y = v => middle - (middle - 8) * Math.max(-most, Math.min(most, v)) / most
            grid(ctx, -most, most, most > 300 ? 200 : 100, y, root.signed)
            const slot = (width - margin - 10) / rows.length
            values.forEach((v, i) => {
                ctx.fillStyle = v >= 0 ? root.backend.preferences.good : root.backend.preferences.bad
                ctx.globalAlpha = rows[i] === root.hovered ? 1 : .7
                const top = Math.min(y(v), y(0))
                ctx.fillRect(margin + slot * i + slot * .15, top, Math.max(1, Math.min(slot * .7, 26 * root.ui)), Math.max(1, Math.abs(y(v) - y(0))))
            })
            ctx.globalAlpha = 1
            caption(ctx, rows[0].date.substring(0, 7), rows[rows.length - 1].date.substring(0, 7))
        }
        onPaint: {
            const ctx = prepared()
            if (root.gaps && root.compared.length > 1) { paintGaps(ctx); return }
            if (root.main.length < 2 || root.last <= root.first) return
            const played = root.tournaments.filter(t => t.performance > 0 && root.stamp(t.date) >= root.first)
            const ratings = root.main.concat(root.second).map(m => m.rating)
            // L'échelle suit le classement ; une performance hors cadre se colle au bord.
            const room = Math.max(50, (Math.max(...ratings) - Math.min(...ratings)) * .15)
            const step = Math.max(50, Math.ceil((Math.max(...ratings) - Math.min(...ratings) + 2 * room) / 200) * 50)
            const low = Math.floor((Math.min(...ratings) - room) / step) * step, high = Math.ceil((Math.max(...ratings) + room) / step) * step
            const bottom = height - 18 * root.ui
            const x = s => margin + (width - margin - 10) * Math.max(0, Math.min(1, (s - root.first) / (root.last - root.first)))
            const y = v => bottom - (bottom - 8) * (Math.max(low, Math.min(high, v)) - low) / (high - low)
            // Le nombre de parties du mois, au pied de la courbe.
            const counts = root.volume.filter(v => root.stamp(v.month) >= root.first && root.stamp(v.month) <= root.last)
            const busiest = Math.max(1, ...counts.map(v => v.games)), thick = Math.max(1, (width - margin - 10) / Math.max(12, root.last - root.first) * .6)
            ctx.fillStyle = Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, .18)
            counts.forEach(v => { const tall = (bottom - 8) * .28 * v.games / busiest; ctx.fillRect(x(root.stamp(v.month)) - thick / 2, bottom - tall, thick, tall) })
            grid(ctx, low, high, step, y, v => v)
            played.forEach(t => {
                ctx.fillStyle = t.performance >= t.elo ? root.backend.preferences.good : root.backend.preferences.bad
                ctx.globalAlpha = .55
                ctx.beginPath(); ctx.arc(x(root.stamp(t.date)), y(t.performance), 2.5, 0, 2 * Math.PI); ctx.fill()
            })
            ctx.globalAlpha = 1
            const line = (rows, colour, wide) => {
                ctx.strokeStyle = colour; ctx.lineWidth = wide; ctx.beginPath()
                rows.forEach((m, i) => i ? ctx.lineTo(x(root.stamp(m.month)), y(m.rating)) : ctx.moveTo(x(root.stamp(m.month)), y(m.rating)))
                ctx.stroke()
            }
            if (root.second.length) line(root.second, Qt.rgba(palette.text.r, palette.text.g, palette.text.b, .45), 1.5)
            line(root.main, palette.highlight, 2)
            if (root.hovered) {
                ctx.fillStyle = palette.highlight
                ctx.beginPath(); ctx.arc(x(root.stamp(root.hovered.month)), y(root.hovered.rating), 5, 0, 2 * Math.PI); ctx.fill()
            }
            caption(ctx, root.ends[0], root.ends[root.ends.length - 1])
        }
        HoverHandler { id: hover }
    }
    Flow {
        visible: root.second.length > 0 && !root.gaps; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 14
        Repeater {
            model: [{name: "FIDE", tint: palette.highlight}, {name: qsTr("Elo national"), tint: Qt.rgba(palette.text.r, palette.text.g, palette.text.b, .45)}]
            Row {
                required property var modelData
                spacing: 6
                Rectangle { width: 14; height: 3; radius: 1.5; color: parent.modelData.tint; anchors.verticalCenter: parent.verticalCenter }
                Label { text: parent.modelData.name; font.pixelSize: Math.round(11 * root.ui * root.backend.preferences.fontScale) }
            }
        }
        Label {
            visible: root.offset !== null; color: palette.placeholderText; font.pixelSize: Math.round(11 * root.ui * root.backend.preferences.fontScale)
            text: root.offset === null ? "" : qsTr("Écart moyen : %1 points par rapport à la FIDE").arg(root.signed(root.offset))
        }
    }
    Label {
        Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText
        font.pixelSize: Math.round(11 * root.ui * root.backend.preferences.fontScale)
        readonly property int peak: Math.max(0, ...root.main.map(m => m.rating))
        text: root.gaps ? (root.hovered ? [root.hovered.date, root.hovered.event, qsTr("Elo %1").arg(root.hovered.elo), root.signed(root.hovered.performance - root.hovered.elo)].join(" · ")
                                        : qsTr("Au-dessus de la ligne, le tournoi valait mieux que votre Elo."))
            : root.hovered ? [root.hovered.month, qsTr("Elo %1").arg(root.hovered.rating)].concat(root.tournaments.filter(t => t.date.substring(0, 7).replace(".", "-") === root.hovered.month).map(t => t.event)).join(" · ")
            : qsTr("Record : %1 (%2). Points : la performance de chaque tournoi.").arg(peak).arg((root.main.find(m => m.rating === peak) || {}).month || "")
    }
}

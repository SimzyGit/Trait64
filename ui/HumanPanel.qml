// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que jouerait un humain de votre niveau, d'après Maia-3 : ses coups les plus probables, la
// difficulté de la position, l'issue entre joueurs de cette force, et la courbe par niveau.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Chances.js" as Chances
import "Spoken.js" as Spoken

Flickable {
    id: root
    required property var backend
    property bool active: false
    readonly property var prefs: backend.preferences
    readonly property var state: backend.state
    readonly property var view: backend.human.fen === state.fen ? backend.human : ({})
    readonly property var moves: view.moves || []
    readonly property var curve: view.curve || []
    // Les lignes du moteur, si elles parlent bien de cette position.
    readonly property var lines: state.analysis && backend.engineLines.length && backend.engineLines[0].fen === state.fen ? backend.engineLines : []
    readonly property var good: Chances.good(lines, !!state.whiteTurn).map(Chances.first)
    // Quand toutes les lignes montrées sont bonnes, d'autres coups peuvent l'être aussi.
    readonly property bool sure: good.length > 0 && (good.length < lines.length || lines.length >= moves.length)
    readonly property string best: lines.length ? Chances.first(lines[0]) : ""
    readonly property string likely: moves.length ? moves[0].uci : ""
    // La part des joueurs qui trouvent un bon coup, à un niveau donné.
    function found(shares) { return good.reduce((sum, uci) => sum + (shares[uci] || 0), 0) }
    readonly property real ease: {
        var shares = {}
        moves.forEach(m => shares[m.uci] = m.share)
        return found(shares)
    }
    readonly property bool trap: sure && moves.length > 0 && moves[0].share >= .3 && good.indexOf(likely) < 0
    readonly property int majority: {
        for (var i = 0; sure && i < curve.length; ++i)
            if (found(curve[i].shares) >= .5) return curve[i].elo
        return 0
    }
    readonly property string verdict: {
        const percent = Math.round(100 * ease)
        return !moves.length ? "" : !lines.length ? qsTr("Lancez l’analyse : la difficulté compare les humains au moteur.")
             : !good.length ? qsTr("Le moteur réfléchit…")
             : !sure ? qsTr("Position ouverte : au moins %1 coups se valent.").arg(good.length)
             : trap ? qsTr("Piège : %1 % jouent %2, qui est une faute.").arg(Math.round(100 * moves[0].share)).arg(moves[0].san)
             : ease >= .75 ? qsTr("Facile : %1 % trouvent un bon coup.").arg(percent)
             : ease >= .45 ? qsTr("À la portée de ce niveau : %1 % trouvent un bon coup.").arg(percent)
             : ease >= .2 ? qsTr("Difficile : %1 % seulement trouvent un bon coup.").arg(percent)
             : qsTr("Très difficile : %1 % seulement trouvent un bon coup.").arg(percent)
    }
    function s(base) { return Math.round(base * prefs.textScale) }
    clip: true; contentHeight: column.implicitHeight + 12; boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    // On parcourt une partie vite : attendre un souffle évite un calcul par coup.
    Timer { id: settle; interval: 120; onTriggered: if (root.active) root.backend.lookHuman() }
    onActiveChanged: settle.restart()
    readonly property string wanted: state.fen + (state.playing ? "p" : "") + prefs.humanElo
    onWantedChanged: settle.restart()

    ColumnLayout {
        id: column
        x: 8; y: 4; width: root.width - 16; spacing: 3
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            Label { text: qsTr("Joueurs de"); color: root.prefs.muted; font.pixelSize: root.s(12) }
            TSpinBox {
                objectName: "humanElo"; from: 600; to: 2600; stepSize: 100; editable: true
                value: (root.prefs.humanElo, root.view.elo || root.backend.humanLevel())
                Accessible.name: qsTr("Niveau des joueurs")
                onValueModified: root.backend.setPreference("humanElo", value)
            }
            Label { text: qsTr("Elo"); color: root.prefs.muted; font.pixelSize: root.s(12) }
            Item { Layout.fillWidth: true }
            TButton {
                visible: root.prefs.humanElo > 0; flat: true; text: qsTr("Mon niveau"); onClicked: root.backend.setPreference("humanElo", 0)
                ToolTip.visible: hovered || visualFocus; ToolTip.text: qsTr("D’après vos dernières parties classées ; 1500 si vous n’en avez pas.")
            }
        }
        Label {
            objectName: "humanVerdict"; visible: text.length > 0; text: root.verdict; Layout.fillWidth: true; wrapMode: Text.WordWrap
            font.weight: Font.DemiBold; color: root.trap ? root.prefs.bad : root.good.length ? root.prefs.foreground : root.prefs.muted; font.pixelSize: root.s(12)
        }
        Label {
            visible: !!root.state.playing || !!root.state.training || !!root.view.error; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.muted; font.pixelSize: root.s(12)
            text: root.view.error || qsTr("L’avis des humains revient après la partie ou l’exercice.")
        }
        Repeater {
            model: root.moves.filter((m, i) => i < 6 && m.share >= .01)
            ItemDelegate {
                id: row
                required property var modelData
                required property int index
                readonly property bool fine: root.good.indexOf(modelData.uci) >= 0
                objectName: "humanMove" + index; Accessible.name: Spoken.inside(contentItem)
                Layout.fillWidth: true; implicitHeight: root.s(root.prefs.touch ? 32 : 24); leftPadding: 4; rightPadding: 4; topPadding: 0; bottomPadding: 0
                onClicked: root.backend.move(modelData.uci)
                contentItem: RowLayout {
                    spacing: 8
                    Label { Layout.preferredWidth: root.s(58); text: row.modelData.san; font.weight: Font.DemiBold; font.pixelSize: root.s(13) }
                    Rectangle {
                        Layout.fillWidth: true; Layout.preferredHeight: root.s(10); radius: 3; color: root.prefs.raised
                        Rectangle {
                            width: Math.max(3, parent.width * row.modelData.share); height: parent.height; radius: 3
                            color: !root.good.length ? root.prefs.accentColor : row.fine ? root.prefs.good : root.sure ? root.prefs.bad : root.prefs.muted
                        }
                    }
                    Label { Layout.preferredWidth: root.s(40); horizontalAlignment: Text.AlignRight; text: Math.round(100 * row.modelData.share) + " %"; font.pixelSize: root.s(12) }
                }
            }
        }
        // L'issue entre humains : une position égale pour le moteur peut être gagnée d'avance.
        ColumnLayout {
            visible: root.view.white !== undefined; Layout.fillWidth: true; Layout.topMargin: 4; spacing: 3
            Label { text: qsTr("Issue probable entre joueurs de ce niveau"); color: root.prefs.muted; font.pixelSize: root.s(11); Layout.fillWidth: true; elide: Text.ElideRight }
            ResultBar { objectName: "humanOdds"; Layout.fillWidth: true; Layout.preferredHeight: root.s(18); white: 100 * (root.view.white || 0); draw: 100 * (root.view.draw || 0); black: 100 * (root.view.black || 0); line: root.prefs.line; fontSize: root.s(11) }
        }
        // Le bon coup et le coup naturel, niveau par niveau.
        ColumnLayout {
            visible: root.curve.length > 1; Layout.fillWidth: true; Layout.topMargin: 4; spacing: 2
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.muted; font.pixelSize: root.s(11)
                text: root.majority ? qsTr("La plupart trouvent un bon coup à partir de %1 Elo.").arg(root.majority)
                    : root.sure ? qsTr("Même à 2600, la plupart ne trouvent pas de bon coup.") : qsTr("Le coup le plus joué, selon le niveau.")
            }
            Canvas {
                id: plot
                objectName: "humanCurve"; Layout.fillWidth: true; Layout.preferredHeight: root.s(84)
                readonly property var series: {
                    const name = uci => (root.moves.find(m => m.uci === uci) || {}).san || uci
                    var list = []
                    if (root.sure) list.push({text: qsTr("bons coups"), color: root.prefs.good, at: shares => root.found(shares)})
                    if (root.likely && (!root.sure || root.good.indexOf(root.likely) < 0))
                        list.push({text: name(root.likely), color: root.sure ? root.prefs.bad : root.prefs.accentColor, at: shares => shares[root.likely] || 0})
                    return list
                }
                onSeriesChanged: requestPaint()
                onWidthChanged: requestPaint()
                onPaint: {
                    const c = getContext("2d"), left = root.s(4), base = height - root.s(16), top = root.s(6), points = root.curve
                    c.reset()
                    if (points.length < 2) return
                    const x = i => left + i * (width - 2 * left) / (points.length - 1), y = v => base - v * (base - top)
                    c.font = root.s(10) + "px sans-serif"; c.lineWidth = 1; c.strokeStyle = root.prefs.line; c.fillStyle = root.prefs.muted
                    for (const v of [0, .5, 1]) { c.beginPath(); c.moveTo(left, y(v)); c.lineTo(width - left, y(v)); c.stroke() }
                    c.textAlign = "left"; c.fillText("600", left, height - 3)
                    c.textAlign = "center"; c.fillText("1600", x(5), height - 3)
                    c.textAlign = "right"; c.fillText("2600", width - left, height - 3)
                    const here = x((root.view.elo - 600) / 200)
                    c.setLineDash([3, 3]); c.beginPath(); c.moveTo(here, top); c.lineTo(here, base); c.stroke(); c.setLineDash([])
                    c.lineWidth = 2
                    for (const serie of series) {
                        c.strokeStyle = serie.color; c.beginPath()
                        points.forEach((p, i) => i ? c.lineTo(x(i), y(serie.at(p.shares))) : c.moveTo(x(i), y(serie.at(p.shares))))
                        c.stroke()
                    }
                }
            }
            Flow {
                Layout.fillWidth: true; spacing: 12
                Repeater {
                    model: plot.series
                    Row {
                        required property var modelData
                        spacing: 5
                        Rectangle { width: root.s(12); height: 3; radius: 1; color: parent.modelData.color; anchors.verticalCenter: parent.verticalCenter }
                        Label { text: parent.modelData.text; font.pixelSize: root.s(11); color: root.prefs.muted }
                    }
                }
            }
        }
    }
}

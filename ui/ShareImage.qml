// SPDX-License-Identifier: AGPL-3.0-or-later
// Une image à partager : la partie, son bilan ou la courbe de classement, aux couleurs et au
// format choisis.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    property string kind: "game"
    property int palettePick: 0
    property int shape: 0
    property int profileIndex: 0
    property var cadences: []
    property int cadence: 0
    readonly property var tags: backend.state.tags || ({})
    readonly property var scores: backend.reviewAccuracy || ({})
    readonly property bool reviewed: !!(scores.white && scores.white.allMoves > 0)
    // Le moment où la partie a basculé : la plus grosse perte du bilan, et la position d'après.
    readonly property var turn: (backend.review || []).reduce((top, r) => r.lossKnown && r.loss > (top ? top.loss : 99) ? r : top, null)
    readonly property var career: cadences[Math.min(cadence, cadences.length - 1)] || ({})
    readonly property var curve: career.history || []
    readonly property var curveRange: { const v = curve.map(p => p.rating); return v.length ? [Math.min(...v), Math.max(...v)] : [0, 1] }
    readonly property var looks: [
        {name: qsTr("Mes couleurs"), paper: String(backend.preferences.panel), ink: String(backend.preferences.foreground), mark: String(backend.preferences.accentColor)},
        {name: qsTr("Papier"), paper: "#f6f1e7", ink: "#2b2925", mark: "#a5512f"},
        {name: qsTr("Nuit"), paper: "#15191f", ink: "#eef0f2", mark: "#d9a441"},
        {name: qsTr("Forêt"), paper: "#1f3a2d", ink: "#f2efe4", mark: "#c9d86a"},
        {name: qsTr("Marine"), paper: "#12304a", ink: "#f4f6f8", mark: "#f0a07a"}]
    readonly property var look: looks[palettePick]
    readonly property var names: ({bullet: "Bullet", blitz: "Blitz", rapid: qsTr("Rapide"), classical: qsTr("Cadence lente"), correspondence: qsTr("Correspondance")})
    function known(text) { return text && text !== "?" && text !== "Étude Trait64" ? text : "" }
    function player(tag, elo) { return (known(tags[tag]) || (tag === "White" ? qsTr("Blancs") : qsTr("Noirs"))) + (Number(tags[elo]) > 0 ? "  " + tags[elo] : "") }
    function dateText() { const d = (tags.Date || "").split("."); return d[0] && d[0] !== "????" ? d.filter(p => p.indexOf("?") < 0).reverse().join("/") : "" }
    function precision(side) { const v = scores[side] ? scores[side].all : undefined; return v === undefined || v === null ? "—" : v.toLocaleString(Qt.locale(), "f", 1) + " %" }
    function show(what) { kind = what || "game"; open() }
    onOpened: if (backend.profiles.length) backend.requestStats(profileIndex, {})
    Connections {
        target: root.backend; enabled: root.visible
        function onStatsReady(index, stats) { if (index === root.profileIndex) root.cadences = (stats.cadences || []).filter(c => (c.history || []).length > 1) }
    }
    title: qsTr("Image à partager")
    width: Math.min(780, parent.width - 24); height: Math.min(700, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    Native.FileDialog {
        id: target; title: qsTr("Enregistrer l’image"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "png"; nameFilters: ["PNG (*.png)"]
        onAccepted: card.grabToImage(shot => root.backend.message(shot.saveToFile(selectedFile) ? qsTr("Image enregistrée.") : qsTr("Impossible d’écrire l’image ici."), false),
                                     Qt.size(1080, 1080 * card.height / card.width))
    }
    component Line: Text { Layout.fillWidth: true; color: root.look.ink; elide: Text.ElideRight; font.family: root.font.family; font.pixelSize: card.unit * 4 }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
            TButton { objectName: "shareGame"; text: qsTr("La partie"); accent: root.kind === "game"; onClicked: root.kind = "game" }
            TButton { objectName: "shareReview"; text: qsTr("Le bilan"); enabled: root.reviewed; accent: root.kind === "review"; onClicked: root.kind = "review" }
            TButton { objectName: "shareMoment"; text: qsTr("Le moment clé"); enabled: !!root.turn; accent: root.kind === "moment"; onClicked: root.kind = "moment" }
            TButton { objectName: "shareProgress"; text: qsTr("Ma progression"); enabled: root.cadences.length > 0; accent: root.kind === "progress"; onClicked: root.kind = "progress" }
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            Repeater {
                model: root.looks.length
                AbstractButton {
                    id: swatch
                    required property int index
                    objectName: "shareLook_" + index; width: 34; height: 34
                    Accessible.name: root.looks[index].name; Accessible.role: Accessible.RadioButton; Accessible.checked: root.palettePick === index
                    ToolTip.visible: hovered; ToolTip.text: root.looks[index].name
                    onClicked: root.palettePick = index
                    background: Rectangle { radius: 17; color: root.looks[swatch.index].paper; border.width: root.palettePick === swatch.index || swatch.visualFocus ? 3 : 1
                                            border.color: root.palettePick === swatch.index || swatch.visualFocus ? root.backend.preferences.accentColor : root.backend.preferences.line
                                            Rectangle { anchors.centerIn: parent; width: 12; height: 12; radius: 6; color: root.looks[swatch.index].mark } }
                }
            }
            TComboBox { objectName: "shareShape"; translateOptions: false; Accessible.name: qsTr("Format"); model: [qsTr("Carré"), qsTr("Vertical"), qsTr("Large")]; currentIndex: root.shape; onActivated: root.shape = currentIndex }
            TComboBox { visible: root.kind === "progress" && root.cadences.length > 1; translateOptions: false; Accessible.name: qsTr("Cadence")
                        model: root.cadences.map(c => root.names[c.cadence] || c.cadence); currentIndex: root.cadence; onActivated: root.cadence = currentIndex }
            TButton { objectName: "shareSave"; visible: Qt.platform.os !== "android"; text: qsTr("Enregistrer l’image…"); accent: true; onClicked: target.open() }
        }
        Item {
            id: stage
            Layout.fillWidth: true; Layout.fillHeight: true
            Rectangle {
                id: card
                objectName: "shareCard"
                readonly property real ratio: [1, 1.5, .5625][root.shape] // hauteur / largeur
                readonly property real unit: Math.min(width, height) / 100
                readonly property bool wide: root.shape === 2
                anchors.centerIn: parent
                width: Math.min(stage.width, stage.height / ratio); height: width * ratio; color: root.look.paper
                GridLayout {
                    anchors { fill: parent; margins: card.unit * 6 }
                    columns: card.wide ? 2 : 1; columnSpacing: card.unit * 6; rowSpacing: card.unit * 3
                    // À gauche ou en haut : l'échiquier, ou la courbe.
                    Item {
                        Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 10; Layout.preferredHeight: 20
                        MiniBoard {
                            readonly property bool moment: root.kind === "moment" && !!root.turn
                            visible: root.kind === "game" || moment; anchors.centerIn: parent; width: Math.min(parent.width, parent.height); height: width
                            fen: moment ? root.backend.fenAt(root.turn.node) : root.backend.state.fen || ""; lastMove: moment ? root.turn.played : ""
                            arrows: moment && root.turn.best ? [{move: root.turn.best, color: prefs.good}] : []; flipped: !!root.backend.state.flipped
                        }
                        Canvas {
                            id: graph
                            visible: root.kind === "review" || root.kind === "progress"; anchors.fill: parent
                            readonly property var values: root.kind === "review" ? (root.backend.review || []).map(r => Math.max(-6, Math.min(6, r.score || 0))) : root.curve.map(p => p.rating)
                            readonly property var colours: [root.look.ink, root.look.mark]
                            onValuesChanged: requestPaint(); onColoursChanged: requestPaint(); onWidthChanged: requestPaint(); onHeightChanged: requestPaint(); onVisibleChanged: requestPaint()
                            onPaint: {
                                const ctx = getContext("2d"); ctx.reset()
                                if (values.length < 2) return
                                const review = root.kind === "review", low = review ? -6 : Math.min(...values), high = review ? 6 : Math.max(...values), span = Math.max(1, high - low)
                                const x = i => width * i / (values.length - 1), y = v => height * .94 - height * .88 * (v - low) / span
                                ctx.globalAlpha = .25; ctx.strokeStyle = root.look.ink; ctx.lineWidth = 1
                                const axis = review ? y(0) : height * .94
                                ctx.beginPath(); ctx.moveTo(0, axis); ctx.lineTo(width, axis); ctx.stroke()
                                ctx.fillStyle = root.look.mark; ctx.globalAlpha = .22; ctx.beginPath(); ctx.moveTo(0, axis)
                                values.forEach((v, i) => ctx.lineTo(x(i), y(v))); ctx.lineTo(width, axis); ctx.fill()
                                ctx.globalAlpha = 1; ctx.strokeStyle = root.look.mark; ctx.lineWidth = Math.max(2, card.unit * .7); ctx.lineJoin = "round"; ctx.beginPath()
                                values.forEach((v, i) => i ? ctx.lineTo(x(i), y(v)) : ctx.moveTo(x(i), y(v))); ctx.stroke()
                            }
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true; Layout.preferredWidth: 9; Layout.alignment: Qt.AlignVCenter; spacing: card.unit * 1.2
                        Line { visible: root.kind !== "progress"; font.weight: Font.DemiBold; font.pixelSize: card.unit * 5; text: root.player("White", "WhiteElo") + (root.kind === "review" ? "  ·  " + root.precision("white") : "") }
                        Line { visible: root.kind !== "progress"; font.weight: Font.DemiBold; font.pixelSize: card.unit * 5; text: root.player("Black", "BlackElo") + (root.kind === "review" ? "  ·  " + root.precision("black") : "") }
                        Line { visible: root.kind === "review"; opacity: .7; font.pixelSize: card.unit * 3.2; text: qsTr("Précision de chaque camp") }
                        Line { visible: root.kind === "moment"; color: root.look.mark; font.weight: Font.Bold; font.pixelSize: card.unit * 6.5; wrapMode: Text.WordWrap; maximumLineCount: 2
                               text: root.turn ? qsTr("Tout bascule : %1").arg(root.backend.moveLabel(root.turn.move)) : "" }
                        Line { visible: root.kind === "moment"; text: root.turn ? root.turn.beforeEval + "  →  " + root.turn.eval : "" }
                        Line { visible: root.kind !== "progress" && root.kind !== "moment" && root.known(root.tags.Result) !== "" && root.tags.Result !== "*"; color: root.look.mark; font.weight: Font.Bold; font.pixelSize: card.unit * 9
                               text: root.tags.Result === "1/2-1/2" ? "½ – ½" : (root.tags.Result || "").replace("-", " – ") }
                        Line { visible: root.kind !== "progress" && text !== ""; text: [root.known(root.tags.Event), root.dateText()].filter(t => t).join("  ·  ") }
                        Line { visible: root.kind !== "progress" && text !== ""; opacity: .75; text: root.backend.state.openingName || "" }
                        Line { visible: root.kind === "progress"; font.weight: Font.DemiBold; font.pixelSize: card.unit * 5
                               text: ((root.backend.profiles[root.profileIndex] || {}).name || "") + "  ·  " + (root.names[root.career.cadence] || "") }
                        Line { visible: root.kind === "progress"; color: root.look.mark; font.weight: Font.Bold; font.pixelSize: card.unit * 11
                               text: root.curve.length ? root.curve[0].rating + " → " + root.curve[root.curve.length - 1].rating : "" }
                        Line { visible: root.kind === "progress" && root.curve.length > 0; text: root.curve.length ? root.curve[0].month + " – " + root.curve[root.curve.length - 1].month + "  ·  " + qsTr("record %1").arg(root.career.peak) : "" }
                        Line { opacity: .5; font.pixelSize: card.unit * 2.8; text: "Trait64" }
                    }
                }
            }
        }
    }
}

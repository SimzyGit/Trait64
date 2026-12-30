// SPDX-License-Identifier: AGPL-3.0-or-later
// Une page de PDF et ce qu'on y a posé. Sans outil, un clic cherche le coup ou le diagramme et
// un glissé choisit du texte ; avec un outil, le geste annote.
import QtQuick
import QtQuick.Controls

Rectangle {
    id: sheet
    required property int index
    required property var owner
    readonly property var p: owner.p
    // Relues à chaque changement : l'expression dépend de la liste entière.
    readonly property var notes: owner.reader.annotations.length ? owner.reader.annotationsOn(index) : []
    readonly property var strokes: notes.filter(n => n.kind === "pen")
    property var stroke: [] // le trait en cours
    property var frame: null // le cadre en cours, sur une page sans texte
    readonly property var chosen: owner.selection && owner.selection.page === index ? owner.selection : null

    width: ListView.view ? ListView.view.width : 0
    height: Math.round(width * owner.reader.ratio(index))
    color: "white"

    // Du point au segment : un trait rapide n'a que quelques sommets, très écartés.
    function gap(x, y, ax, ay, bx, by) {
        var dx = bx - ax, dy = by - ay, square = dx * dx + dy * dy
        var along = square ? Math.max(0, Math.min(1, ((x - ax) * dx + (y - ay) * dy) / square)) : 0
        return Math.hypot(x - ax - along * dx, y - ay - along * dy)
    }
    // La dernière annotation posée sous ce point.
    function under(x, y) {
        for (var i = notes.length - 1; i >= 0; --i) {
            var n = notes[i]
            if (n.kind === "pen") {
                for (var k = 0; k + 3 < n.points.length; k += 2)
                    if (gap(x * width, y * height, n.points[k] * width, n.points[k + 1] * height, n.points[k + 2] * width, n.points[k + 3] * height) < 9) return n
            } else if (n.kind === "note") {
                if (Math.abs(n.boxes[0][0] * width + 10 - x * width) < 14 && Math.abs(n.boxes[0][1] * height + 10 - y * height) < 14) return n
            } else if (n.boxes.some(b => x >= b[0] && x <= b[0] + b[2] && y >= b[1] - .004 && y <= b[1] + b[3] + .006)) return n
        }
        return null
    }

    Image {
        anchors.fill: parent; asynchronous: true; cache: false
        source: sheet.owner.opened ? "image://book/" + sheet.owner.book.serial + "/" + sheet.index : ""
        // Redessiner à chaque pixel d'un redimensionnement bloquerait la file des pages : la
        // largeur se fixe quand elle ne bouge plus.
        sourceSize.width: sharp
        property int sharp: 0
        readonly property int wanted: Math.max(64, Math.round(sheet.width * Screen.devicePixelRatio))
        Component.onCompleted: sharp = wanted
        onWantedChanged: if (sharp) still.restart()
        Timer { id: still; interval: 180; onTriggered: parent.sharp = parent.wanted }
    }
    Repeater {
        model: sheet.notes.filter(n => n.kind === "highlight" || n.kind === "underline")
        Item {
            id: mark
            required property var modelData
            Repeater {
                model: mark.modelData.boxes
                Rectangle {
                    required property var modelData
                    readonly property bool line: mark.modelData.kind === "underline"
                    x: modelData[0] * sheet.width; width: modelData[2] * sheet.width
                    y: (modelData[1] + (line ? modelData[3] : 0)) * sheet.height; height: line ? 2 : modelData[3] * sheet.height
                    color: mark.modelData.color; opacity: line ? 1 : .33
                }
            }
            // Un surlignage commenté se signale, et s'ouvre d'un clic.
            Rectangle {
                visible: !!mark.modelData.text
                x: mark.modelData.boxes[0][0] * sheet.width - 9; y: mark.modelData.boxes[0][1] * sheet.height
                width: 7; height: 7; radius: 4; color: mark.modelData.color; border.color: "#40000000"
            }
        }
    }
    Loader {
        anchors.fill: parent; active: sheet.strokes.length > 0 || sheet.stroke.length > 0
        sourceComponent: Canvas {
            readonly property var strokes: sheet.strokes
            readonly property var live: sheet.stroke
            onStrokesChanged: requestPaint()
            onLiveChanged: requestPaint()
            onPaint: {
                var ink = getContext("2d")
                ink.reset(); ink.lineWidth = Math.max(1.5, width * .003); ink.lineCap = ink.lineJoin = "round"
                var all = live.length ? strokes.concat([{color: sheet.owner.ink, points: live}]) : strokes
                all.forEach(s => {
                    ink.strokeStyle = s.color; ink.beginPath(); ink.moveTo(s.points[0] * width, s.points[1] * height)
                    for (var i = 2; i + 1 < s.points.length; i += 2) ink.lineTo(s.points[i] * width, s.points[i + 1] * height)
                    ink.stroke()
                })
            }
        }
    }
    Repeater {
        model: sheet.chosen ? sheet.chosen.boxes : []
        Rectangle {
            required property var modelData
            x: modelData[0] * sheet.width; y: modelData[1] * sheet.height; width: modelData[2] * sheet.width; height: modelData[3] * sheet.height
            color: sheet.p.accentColor; opacity: .3
        }
    }
    Rectangle {
        visible: !!sheet.frame; color: sheet.owner.ink; opacity: .4
        x: visible ? sheet.frame[0] * sheet.width : 0; y: visible ? sheet.frame[1] * sheet.height : 0
        width: visible ? sheet.frame[2] * sheet.width : 0; height: visible ? sheet.frame[3] * sheet.height : 0
    }

    // Au doigt et sans outil, le glissé fait défiler les pages.
    TapHandler {
        enabled: !hand.enabled; acceptedButtons: Qt.LeftButton; gesturePolicy: TapHandler.DragThreshold
        onTapped: point => sheet.owner.clicked(sheet, point.position.x / sheet.width, point.position.y / sheet.height)
    }
    MouseArea {
        id: hand
        property real fromX: 0
        property real fromY: 0
        property bool dragging: false
        anchors.fill: parent; preventStealing: true
        enabled: sheet.owner.tool !== "" || !sheet.p.touch
        cursorShape: sheet.owner.tool === "" || sheet.owner.tool === "highlight" || sheet.owner.tool === "underline" ? Qt.IBeamCursor : Qt.CrossCursor
        function inside(v) { return Math.max(0, Math.min(1, v)) }
        onPressed: mouse => {
            fromX = mouse.x / width; fromY = mouse.y / height; dragging = false
            sheet.owner.grab(sheet.index)
            if (sheet.owner.tool === "pen") sheet.stroke = [fromX, fromY]
        }
        onPositionChanged: mouse => {
            var x = inside(mouse.x / width), y = inside(mouse.y / height), tool = sheet.owner.tool
            if (!dragging && Math.abs(x - fromX) * width < 4 && Math.abs(y - fromY) * height < 4) return
            dragging = true
            if (tool === "pen") sheet.stroke = sheet.stroke.concat([x, y])
            else if (tool === "erase") sheet.owner.erase(sheet.under(x, y))
            else if (tool !== "note") {
                var found = sheet.owner.reader.selectText(sheet.index, fromX, fromY, x, y)
                if (found.boxes && found.boxes.length) { sheet.frame = null; sheet.owner.selection = Object.assign({page: sheet.index}, found) }
                else if (tool === "highlight" && !sheet.owner.selection) sheet.frame = [Math.min(x, fromX), Math.min(y, fromY), Math.abs(x - fromX), Math.abs(y - fromY)]
            }
        }
        onReleased: {
            var tool = sheet.owner.tool
            if (tool === "pen") {
                if (sheet.stroke.length >= 4) sheet.owner.annotate(sheet.index, {kind: "pen", points: sheet.stroke})
                sheet.stroke = []
            } else if (!dragging) sheet.owner.clicked(sheet, fromX, fromY)
            else if (tool === "highlight" || tool === "underline") {
                if (sheet.owner.selection) sheet.owner.mark(tool)
                else if (sheet.frame) sheet.owner.annotate(sheet.index, {kind: "highlight", boxes: [sheet.frame]})
            }
            sheet.frame = null
        }
        onCanceled: { sheet.stroke = []; sheet.frame = null }
    }
    Repeater {
        model: sheet.notes.filter(n => n.kind === "note")
        Rectangle {
            id: pin
            required property var modelData
            x: modelData.boxes[0][0] * sheet.width; y: modelData.boxes[0][1] * sheet.height
            width: 20; height: 20; radius: 4; color: modelData.color; border.color: "#50000000"
            T64Icon { anchors.fill: parent; anchors.margins: 3; source: "qrc:/assets/icons/note.svg"; color: "#26303a" }
            HoverHandler { id: over }
            ToolTip.text: modelData.text || ""; ToolTip.visible: over.hovered && ToolTip.text !== ""
        }
    }

    // Ce que le clic a trouvé, et le cache d'un exercice.
    Rectangle {
        readonly property bool here: !!sheet.owner.mark_ && sheet.owner.mark_.page === sheet.index
        readonly property color tint: sheet.p.accentColor
        visible: here; x: here ? sheet.owner.mark_.box.x * sheet.width - 3 : 0; y: here ? sheet.owner.mark_.box.y * sheet.height - 3 : 0
        width: here ? sheet.owner.mark_.box.width * sheet.width + 6 : 0; height: here ? sheet.owner.mark_.box.height * sheet.height + 6 : 0
        color: Qt.rgba(tint.r, tint.g, tint.b, .14); border.color: tint; border.width: 2; radius: 4
    }
    Rectangle {
        visible: !!sheet.owner.cover && sheet.owner.cover.page === sheet.index
        y: visible ? sheet.owner.cover.top * sheet.height + 4 : 0; width: parent.width; height: parent.height - y; color: sheet.p.raised
        TButton { anchors.horizontalCenter: parent.horizontalCenter; y: 16; text: qsTr("Montrer la solution"); onClicked: sheet.owner.cover = null }
    }
    // Que faire du texte choisi, juste dessous.
    Rectangle {
        visible: !!sheet.chosen && !hand.pressed && sheet.owner.tool === ""
        readonly property var last: visible ? sheet.chosen.boxes[sheet.chosen.boxes.length - 1] : [0, 0, 0, 0]
        x: Math.max(4, Math.min(sheet.width - width - 4, last[0] * sheet.width)); y: Math.min(sheet.height - height - 4, (last[1] + last[3]) * sheet.height + 6)
        width: actions.width + 8; height: actions.height + 8; radius: 6; color: sheet.p.panel; border.color: sheet.p.line
        Row {
            id: actions; x: 4; y: 4; spacing: 2
            TButton { flat: true; glyph: "copy"; Accessible.name: qsTr("Copier"); ToolTip.text: Accessible.name; ToolTip.visible: hovered
                onClicked: { sheet.owner.reader.copy(sheet.owner.selection.text); sheet.owner.selection = null } }
            TButton { flat: true; glyph: "highlight"; Accessible.name: qsTr("Surligner"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: sheet.owner.mark("highlight") }
            TButton { flat: true; glyph: "underline"; Accessible.name: qsTr("Souligner"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: sheet.owner.mark("underline") }
            TButton { flat: true; glyph: "note"; Accessible.name: qsTr("Commenter"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: sheet.owner.write(sheet.owner.mark("highlight")) }
        }
    }
}

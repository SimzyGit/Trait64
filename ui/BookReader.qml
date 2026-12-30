// SPDX-License-Identifier: AGPL-3.0-or-later
// Le lecteur de livres. Dans la page Études il a toute la place ; dans Analyse il se tient à
// côté de l'échiquier. Un clic sur un coup le joue, un clic sur un diagramme pose sa position.
// En mode exercice, le diagramme devient un problème et la page se cache dessous.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

Item {
    id: root
    required property var backend
    readonly property var reader: backend.reader
    readonly property var book: reader.book
    readonly property var p: backend.preferences
    readonly property bool opened: (book.pages || 0) > 0
    readonly property bool pdf: !!book.pdf
    // Seul dans sa page : l'étagère est ailleurs, et la position trouvée se montre en vignette.
    property bool alone: false
    property bool expanded: false
    signal beside()
    property bool exercise: false
    property bool panelShown: alone
    property string tool: "" // « », « highlight », « underline », « note », « pen » ou « erase »
    property color ink: "#f6d743"
    property var selection: null // {page, text, boxes}
    property bool peeking: false
    // L'explorateur, par-dessus le livre ouvert ou à sa place.
    property bool browsing: false
    property bool showRecent: false
    readonly property bool shelf: !alone && (browsing || !opened)
    property real zoom: 1
    property int page: 0
    property var mark_: null // {page, box} : ce que le dernier clic a trouvé
    property var cover: null // {page, top} : la page cachée sous le diagramme à résoudre

    function choose() { files.open() }
    function show(index) {
        index = Math.max(0, Math.min((book.pages || 1) - 1, index))
        if (pdf) sheets.positionViewAtIndex(index, ListView.Beginning)
        else text.contentY = 0
        page = index
    }
    function grab(index) { sheets.forceActiveFocus(); page = index; if (tool !== "") selection = null }
    function annotate(index, what) { what.color = String(what.kind === "pen" || what.kind === "underline" ? Qt.darker(ink, 1.5) : ink); return reader.annotate(index, what) }
    // Le texte choisi devient une annotation.
    function mark(kind) {
        var from = selection
        selection = null
        return from ? annotate(from.page, {kind: kind, boxes: from.boxes, quote: from.text}) : 0
    }
    function erase(note) { if (note) reader.eraseAnnotation(note.id) }
    function write(id) { if (id > 0) noteEditor.edit(id) }
    function exportNotes() { exportFile.open() }
    function clicked(sheet, x, y) {
        page = sheet.index
        var note = sheet.under(x, y)
        if (tool === "erase") erase(note)
        else if (tool === "note") write(note ? note.id : annotate(sheet.index, {kind: "note", boxes: [[x, y, .001, .001]]}))
        else if (selection) selection = null
        else if (note && note.text) write(note.id)
        else if (tool === "") reader.press(sheet.index, x, y)
    }
    function fitPage() { zoom = Math.max(.3, Math.min(1, pan.height / (pan.width * reader.ratio(page)))) }
    onPageChanged: if (opened) settle.restart()
    Timer { id: settle; interval: 800; onTriggered: root.reader.remember(root.page) }
    Connections {
        target: root.reader
        function onBookChanged() {
            root.browsing = false
            if (root.book.serial === undefined || root.book.serial !== root.shownSerial) {
                root.shownSerial = root.book.serial; root.mark_ = root.cover = root.selection = null; root.tool = ""; root.peeking = false; root.zoom = 1
                var start = root.book.page || 0
                root.page = start
                Qt.callLater(() => root.show(start))
            }
        }
        function onMarked(page, box) { root.mark_ = {page: page, box: box}; root.peeking = root.alone; fade.restart() }
        function onDiagramFound() {
            root.cover = root.exercise && root.mark_ ? {page: root.mark_.page, top: root.mark_.box.y + root.mark_.box.height} : null
            if (root.exercise) root.backend.solvePrinted()
        }
    }
    property var shownSerial: undefined
    Component.onCompleted: if (opened) { shownSerial = book.serial; page = book.page || 0; Qt.callLater(() => show(page)) }
    Timer { id: fade; interval: 2500; onTriggered: root.mark_ = null }

    Native.FileDialog {
        id: files
        title: qsTr("Ouvrir un livre")
        nameFilters: [qsTr("Livres (*.epub *.pdf *.html *.htm *.xhtml *.txt)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.readBook(selectedFile.toString())
    }

    Native.FileDialog {
        id: exportFile
        title: qsTr("Exporter les pages annotées…"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pdf"
        nameFilters: ["PDF (*.pdf)"]
        onAccepted: root.reader.exportAnnotated(selectedFile.toString())
    }
    TDialog {
        id: noteEditor
        objectName: "noteEditor"
        property int note: 0
        property bool fresh: false
        function edit(id) {
            var row = root.reader.annotations.find(a => a.id === id)
            if (!row) return
            note = id; fresh = row.kind === "note" && !row.text; noteText.text = row.text || ""
            quote.text = row.quote || ""
            open(); noteText.forceActiveFocus()
        }
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        title: qsTr("Note"); standardButtons: Dialog.Save | Dialog.Cancel
        width: Math.min(460, parent ? parent.width - 32 : 460)
        onAccepted: { if (fresh && !noteText.text.trim()) root.reader.eraseAnnotation(note); else root.reader.writeAnnotation(note, noteText.text) }
        // Une note vide n'est qu'un clic de trop.
        onRejected: if (fresh) root.reader.eraseAnnotation(note)
        contentItem: ColumnLayout {
            spacing: 8
            Label { id: quote; visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; maximumLineCount: 4; elide: Text.ElideRight; color: root.p.muted; font.italic: true }
            TTextArea { id: noteText; objectName: "noteText"; Layout.fillWidth: true; Layout.preferredHeight: 140; wrapMode: TextEdit.Wrap }
        }
    }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: root.alone ? 0 : 6; spacing: 6
        RowLayout {
            Layout.fillWidth: true; spacing: 4
            TButton { visible: root.opened && !root.alone; objectName: "readerShelf"; glyph: root.browsing ? "nav-back" : "book"; Accessible.name: root.browsing ? qsTr("Revenir au livre") : qsTr("Mes livres"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: root.browsing = !root.browsing }
            TButton { visible: !root.alone; objectName: "readerOpen"; glyph: "folder-open"; Accessible.name: qsTr("Ouvrir un livre"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; enabled: !root.reader.busy; onClicked: root.choose() }
            Label { visible: root.opened; Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: root.book.title || ""; font.weight: Font.DemiBold }
            Item { visible: !root.opened; Layout.fillWidth: true }
            TButton { visible: root.opened && root.alone; objectName: "readerExpand"; glyph: "fullscreen"; checkable: true; checked: root.expanded; accent: checked; Accessible.name: qsTr("Agrandir le livre"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onToggled: root.expanded = checked }
            TButton { visible: root.opened; glyph: "stop"; Accessible.name: qsTr("Fermer le livre"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: root.reader.close() }
        }
        // À côté de l’échiquier la place manque : la barre passe à la ligne au lieu de déborder.
        Flow {
            id: bar; visible: root.opened; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 4
            TButton { id: previous; glyph: "nav-back"; Accessible.name: qsTr("Page précédente"); enabled: root.page > 0; onClicked: root.show(root.page - 1) }
            TSpinBox { objectName: "readerPage"; from: 1; to: Math.max(1, root.book.pages || 1); value: root.page + 1; editable: true; onValueModified: root.show(value - 1) }
            Label { text: "/ " + (root.book.pages || 0); color: root.p.muted; height: previous.height; verticalAlignment: Text.AlignVCenter }
            TButton { glyph: "nav-forward"; Accessible.name: qsTr("Page suivante"); enabled: root.page < (root.book.pages || 1) - 1; onClicked: root.show(root.page + 1) }
            TButton { visible: root.opened; objectName: "readerPanel"; glyph: "menu"; checkable: true; checked: root.panelShown; accent: checked; Accessible.name: qsTr("Sommaire et annotations"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onToggled: root.panelShown = checked }
            TButton { visible: root.opened; glyph: "search"; Accessible.name: qsTr("Chercher dans le livre"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: { root.panelShown = true; panel.find() } }
            TButton { visible: root.opened; text: "−"; Accessible.name: qsTr("Réduire"); enabled: root.zoom > .35; onClicked: root.zoom /= 1.2 }
            TButton { visible: root.opened; text: "+"; Accessible.name: qsTr("Agrandir"); enabled: root.zoom < 3; onClicked: root.zoom *= 1.2 }
            TButton { visible: root.opened && root.pdf; text: root.zoom === 1 ? qsTr("Page entière") : qsTr("Pleine largeur"); onClicked: root.zoom === 1 ? root.fitPage() : root.zoom = 1 }
            TButton { objectName: "readerBeside"; visible: root.alone; text: qsTr("À côté de l’échiquier"); onClicked: root.beside() }
            TButton { objectName: "readerConvert"; text: qsTr("Convertir en étude"); enabled: !root.backend.busy; onClicked: root.backend.importBook(root.reader.path())
                ToolTip.text: qsTr("Crée une étude à part avec toutes les parties et variantes écrites dans le livre. Le livre reste tel quel."); ToolTip.visible: hovered; ToolTip.delay: 500 }
            TButton { objectName: "readerKeep"; visible: !root.alone; text: qsTr("Ajouter à l’étude"); enabled: !!root.backend.state.keepable; onClicked: root.backend.keepPrinted()
                ToolTip.text: qsTr("Les coups lus dans le livre rejoignent, en variante, l’étude ouverte avant lui."); ToolTip.visible: hovered; ToolTip.delay: 500 }
            TCheckBox { objectName: "readerExercise"; visible: !root.alone; text: qsTr("Exercices"); checked: root.exercise; onToggled: { root.exercise = checked; root.cover = null }
                ToolTip.text: qsTr("Un clic sur un diagramme cache la suite de la page : à vous de trouver les coups."); ToolTip.visible: hovered; ToolTip.delay: 500 }
        }
        // Les outils d'annotation.
        Flow {
            visible: root.opened && root.pdf; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 4
            Repeater {
                model: [["highlight", "highlight", qsTr("Surligner")], ["underline", "underline", qsTr("Souligner")], ["note", "note", qsTr("Poser une note")],
                        ["pen", "pencil", qsTr("Dessiner")], ["erase", "eraser", qsTr("Effacer")]]
                TButton {
                    required property var modelData
                    readonly property bool on: root.tool === modelData[0]
                    objectName: "readerTool-" + modelData[0]; glyph: modelData[1]; accent: on
                    Accessible.name: modelData[2]; ToolTip.text: modelData[2]; ToolTip.visible: hovered
                    onClicked: { root.selection = null; root.tool = on ? "" : modelData[0] }
                }
            }
            TButton { objectName: "readerUndo"; glyph: "undo"; enabled: root.reader.canUndo; Accessible.name: qsTr("Annuler la dernière annotation"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: root.reader.undoAnnotation() }
            Item { width: 6; height: 1 }
            Repeater {
                model: [["#f6d743", qsTr("Jaune")], ["#7ed68a", qsTr("Vert")], ["#7db8f5", qsTr("Bleu")], ["#f59bb5", qsTr("Rose")]]
                AbstractButton {
                    required property var modelData
                    width: root.p.touch ? 40 : 28; height: width; Accessible.name: modelData[1]; ToolTip.text: modelData[1]; ToolTip.visible: hovered
                    onClicked: root.ink = modelData[0]
                    contentItem: Item {
                        Rectangle { anchors.centerIn: parent; width: 16; height: 16; radius: 8; color: modelData[0]
                                    border.width: Qt.colorEqual(root.ink, modelData[0]) ? 2 : 1; border.color: Qt.colorEqual(root.ink, modelData[0]) ? root.p.foreground : root.p.line }
                    }
                }
            }
        }

        Item {
            id: desk
            Layout.fillWidth: true; Layout.fillHeight: true
            // À gauche des pages quand il y a la place, au-dessus sinon.
            readonly property bool wide: width > 620
            readonly property bool split: root.opened && !root.shelf && root.panelShown
            BookPanel {
                id: panel; objectName: "bookPanel"; owner: root; visible: desk.split
                width: desk.wide ? Math.min(280, desk.width * .32) : desk.width; height: desk.wide ? desk.height : desk.height * .38
            }
            EmptyState {
                anchors.centerIn: parent; visible: root.alone && !root.opened && !root.reader.busy
                icon: "qrc:/assets/icons/book.svg"; muted: root.p.muted
                title: qsTr("Vos livres, à lire et à annoter.")
                hint: qsTr("Choisissez un livre à gauche. Surlignez, notez, dessinez : vos annotations restent à part, le fichier n’est jamais modifié.")
                TButton { accent: true; text: qsTr("Ouvrir un livre"); onClicked: root.choose() }
            }
            Item {
                id: paper
                visible: root.opened && !root.shelf
                x: desk.split && desk.wide ? panel.width + 6 : 0; y: desk.split && !desk.wide ? panel.height + 6 : 0
                width: desk.width - x; height: desk.height - y
            }
            // L'étagère : le dossier de livres en arbre, ou les derniers ouverts.
            ColumnLayout {
                visible: root.shelf; anchors.fill: parent; spacing: 8
                Label { visible: !root.p.bookFolder && root.reader.recent.length === 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                    text: qsTr("Lisez un livre PDF, EPUB ou texte à côté de l’échiquier : cliquez un coup pour voir la position, un diagramme pour la poser.") }
                TButton { visible: Qt.platform.os === "android"; accent: true; text: qsTr("Ajouter un livre…"); enabled: !root.reader.busy; onClicked: root.choose() }
                Row {
                    spacing: 6
                    TTabButton { objectName: "shelfFolder"; text: qsTr("Dossier"); checked: !root.showRecent; onClicked: root.showRecent = false }
                    TTabButton { objectName: "shelfRecent"; text: qsTr("Récents"); checked: root.showRecent; onClicked: root.showRecent = true }
                }
                StudyExplorer {
                    objectName: "bookExplorer"; visible: !root.showRecent; books: true; backend: root.backend
                    Layout.fillWidth: true; Layout.fillHeight: true
                }
                ListView {
                    objectName: "readerRecent"; visible: root.showRecent; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 2
                    readonly property var rows: root.reader.recent
                    model: rows.length; ScrollBar.vertical: ScrollBar {}
                    delegate: ItemDelegate {
                        id: recent
                        required property int index
                        readonly property var row: ListView.view.rows[index] || ({})
                        width: ListView.view.width
                        onClicked: root.backend.readBook(row.path)
                        contentItem: RowLayout {
                            T64Icon { source: "qrc:/assets/icons/book.svg"; color: root.p.muted; Layout.preferredWidth: 16; Layout.preferredHeight: 16 }
                            Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: recent.row.title || "" }
                            Label { color: root.p.muted; text: qsTr("page %1 sur %2").arg((recent.row.page || 0) + 1).arg(recent.row.pages || 1) }
                            TButton { flat: true; glyph: "trash"; Accessible.name: qsTr("Retirer de la liste"); onClicked: root.reader.forget(recent.row.path) }
                        }
                    }
                }
            }
            // Le PDF, page sous page. Le dessin suit la largeur, au pixel de l'écran.
            Flickable {
                id: pan
                visible: !root.shelf && root.opened && root.pdf; anchors.fill: paper; clip: true
                contentWidth: Math.max(width, sheets.width); contentHeight: height; flickableDirection: Flickable.HorizontalFlick
                interactive: contentWidth > width; boundsBehavior: Flickable.StopAtBounds
                ScrollBar.horizontal: ScrollBar { policy: pan.contentWidth > pan.width + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                ListView {
                    id: sheets; objectName: "readerSheets"
                    width: Math.round(pan.width * root.zoom); height: pan.height; x: Math.max(0, (pan.width - width) / 2)
                    model: root.opened && root.pdf ? root.book.pages : 0; spacing: 8; cacheBuffer: 600; activeFocusOnTab: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    onContentYChanged: { var at = indexAt(10, contentY + height / 3); if (at >= 0 && moving) root.page = at }
                    // Agrandir garde la page sous les yeux.
                    onWidthChanged: Qt.callLater(() => positionViewAtIndex(root.page, ListView.Beginning))
                    delegate: BookSheet { owner: root }
                    Keys.onPressed: event => {
                        var pages = {[Qt.Key_PageDown]: 1, [Qt.Key_Space]: 1, [Qt.Key_PageUp]: -1}
                        if (event.key === Qt.Key_Home) root.show(0)
                        else if (event.key === Qt.Key_End) root.show(root.book.pages - 1)
                        else if (event.key === Qt.Key_Escape && (root.tool !== "" || root.selection)) { root.tool = ""; root.selection = null }
                        else if (event.matches(StandardKey.Copy) && root.selection) root.reader.copy(root.selection.text)
                        else if (pages[event.key]) root.show(root.page + pages[event.key])
                        else return
                        event.accepted = true
                    }
                }
                WheelHandler {
                    acceptedModifiers: Qt.ControlModifier
                    onWheel: event => root.zoom = Math.max(.35, Math.min(3, root.zoom * (event.angleDelta.y > 0 ? 1.1 : 1 / 1.1)))
                }
            }
            // La position du coup cliqué, sans quitter le livre.
            Rectangle {
                objectName: "bookPeek"
                visible: root.alone && root.opened && root.peeking
                anchors.right: parent.right; anchors.bottom: parent.bottom; anchors.margins: 14
                width: 216; height: 216 + peekRow.height + 8; radius: 6; color: root.p.panel; border.color: root.p.line
                MiniBoard { x: 8; y: 8; width: 200; height: 200; fen: root.backend.state.fen || "" }
                RowLayout {
                    id: peekRow; x: 8; width: 200; anchors.bottom: parent.bottom; anchors.bottomMargin: 6
                    TButton { Layout.fillWidth: true; text: qsTr("Voir sur l’échiquier"); onClicked: root.beside() }
                    TButton { flat: true; glyph: "stop"; Accessible.name: qsTr("Fermer"); onClicked: root.peeking = false }
                }
            }
            ScrollView {
                visible: !root.shelf && root.opened && !root.pdf; anchors.fill: paper; clip: true; contentWidth: availableWidth
                Flickable {
                    id: text; contentWidth: width; contentHeight: body.implicitHeight; boundsBehavior: Flickable.StopAtBounds
                    TextEdit {
                        id: body; objectName: "readerText"
                        width: text.width - 12; readOnly: true; wrapMode: TextEdit.Wrap; textFormat: TextEdit.RichText
                        color: root.p.foreground; selectByMouse: !root.p.touch; selectionColor: root.p.accentColor
                        font.pixelSize: Math.round(15 * root.p.textScale * root.zoom)
                        text: root.opened && !root.pdf ? root.reader.html(root.page) : ""
                        onLinkActivated: link => {
                            // L'image suit le doigt ; le texte qui vient après donne sa solution.
                            var plain = getText(0, length), at = positionAt(spot.point.pressPosition.x, spot.point.pressPosition.y)
                            root.reader.pressImage(link, plain.substring(at))
                        }
                        TapHandler {
                            id: spot; acceptedButtons: Qt.LeftButton
                            onTapped: point => {
                                if (body.linkAt(point.position.x, point.position.y) || body.selectedText) return
                                root.reader.pressText(body.getText(0, body.length), body.positionAt(point.position.x, point.position.y))
                            }
                        }
                        HoverHandler { cursorShape: body.hoveredLink ? Qt.PointingHandCursor : Qt.IBeamCursor }
                    }
                }
            }
            BusyIndicator { anchors.centerIn: parent; running: root.reader.busy; visible: running; width: 36; height: 36 }
        }
    }
}

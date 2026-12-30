// SPDX-License-Identifier: AGPL-3.0-or-later
// Le livre, à côté de l'échiquier : un clic sur un coup le joue, un clic sur un diagramme pose
// sa position. En mode exercice, le diagramme devient un problème et la page se cache dessous.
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
    property bool exercise: false
    property bool searching: false
    // L'explorateur, par-dessus le livre ouvert ou à sa place.
    property bool browsing: false
    property bool showRecent: false
    readonly property bool shelf: browsing || !opened
    property real zoom: 1
    property int page: 0
    property var hits: []
    property var mark: null  // {page, box}
    property var cover: null // {page, top} : la page cachée sous le diagramme à résoudre

    function choose() { files.open() }
    function show(index) {
        index = Math.max(0, Math.min((book.pages || 1) - 1, index))
        if (pdf) sheets.positionViewAtIndex(index, ListView.Beginning)
        else text.contentY = 0
        page = index
    }
    function pressed(pdfPage, x, y) { reader.press(pdfPage, x, y) }
    onPageChanged: if (opened) settle.restart()
    Timer { id: settle; interval: 800; onTriggered: root.reader.remember(root.page) }
    Connections {
        target: root.reader
        function onBookChanged() {
            root.browsing = false
            if (root.book.serial === undefined || root.book.serial !== root.shownSerial) {
                root.shownSerial = root.book.serial; root.mark = root.cover = null; root.hits = []; root.searching = false; root.zoom = 1
                var start = root.book.page || 0
                root.page = start
                Qt.callLater(() => root.show(start))
            }
        }
        function onMarked(page, box) { root.mark = {page: page, box: box}; fade.restart() }
        function onDiagramFound() {
            root.cover = root.exercise && root.mark ? {page: root.mark.page, top: root.mark.box.y + root.mark.box.height} : null
            if (root.exercise) root.backend.solvePrinted()
        }
        function onSearched(results) { root.hits = results; none.visible = results.length === 0 }
    }
    property var shownSerial: undefined
    Component.onCompleted: if (opened) { shownSerial = book.serial; page = book.page || 0; Qt.callLater(() => show(page)) }
    Timer { id: fade; interval: 2500; onTriggered: root.mark = null }

    Native.FileDialog {
        id: files
        title: qsTr("Ouvrir un livre")
        nameFilters: [qsTr("Livres (*.epub *.pdf *.html *.htm *.xhtml *.txt)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.readBook(selectedFile.toString())
    }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 6; spacing: 6
        RowLayout {
            Layout.fillWidth: true; spacing: 4
            TButton { visible: root.opened; objectName: "readerShelf"; glyph: root.browsing ? "nav-back" : "book"; Accessible.name: root.browsing ? qsTr("Revenir au livre") : qsTr("Mes livres"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: root.browsing = !root.browsing }
            TButton { objectName: "readerOpen"; glyph: "folder-open"; Accessible.name: qsTr("Ouvrir un livre"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; enabled: !root.reader.busy; onClicked: root.choose() }
            Label { visible: root.opened; Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: root.book.title || ""; font.weight: Font.DemiBold }
            Item { visible: !root.opened; Layout.fillWidth: true }
            TButton { visible: root.opened; glyph: "search"; Accessible.name: qsTr("Chercher dans le livre"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: { root.searching = !root.searching; if (root.searching) words.forceActiveFocus() } }
            TButton { visible: root.opened; text: "−"; Accessible.name: qsTr("Réduire"); enabled: root.zoom > .55; onClicked: root.zoom /= 1.2 }
            TButton { visible: root.opened; text: "+"; Accessible.name: qsTr("Agrandir"); enabled: root.zoom < 3; onClicked: root.zoom *= 1.2 }
            TButton { visible: root.opened; glyph: "stop"; Accessible.name: qsTr("Fermer le livre"); ToolTip.text: Accessible.name; ToolTip.visible: hovered; onClicked: root.reader.close() }
        }
        RowLayout {
            visible: root.opened; Layout.fillWidth: true; spacing: 4
            TButton { glyph: "nav-back"; Accessible.name: qsTr("Page précédente"); enabled: root.page > 0; onClicked: root.show(root.page - 1) }
            TSpinBox { objectName: "readerPage"; from: 1; to: Math.max(1, root.book.pages || 1); value: root.page + 1; editable: true; onValueModified: root.show(value - 1) }
            Label { text: "/ " + (root.book.pages || 0); color: root.p.muted }
            TButton { glyph: "nav-forward"; Accessible.name: qsTr("Page suivante"); enabled: root.page < (root.book.pages || 1) - 1; onClicked: root.show(root.page + 1) }
            Item { Layout.fillWidth: true }
            TButton { objectName: "readerKeep"; text: qsTr("Ajouter à l’étude"); enabled: !!root.backend.state.keepable; onClicked: root.backend.keepPrinted()
                ToolTip.text: qsTr("Les coups lus dans le livre rejoignent, en variante, l’étude ouverte avant lui."); ToolTip.visible: hovered; ToolTip.delay: 500 }
            TCheckBox { objectName: "readerExercise"; text: qsTr("Exercices"); checked: root.exercise; onToggled: { root.exercise = checked; root.cover = null }
                ToolTip.text: qsTr("Un clic sur un diagramme cache la suite de la page : à vous de trouver les coups."); ToolTip.visible: hovered; ToolTip.delay: 500 }
        }
        RowLayout {
            visible: root.opened && root.searching; Layout.fillWidth: true; spacing: 4
            TTextField { id: words; objectName: "readerWords"; Layout.fillWidth: true; placeholderText: qsTr("Un mot, un joueur, une ouverture…"); onAccepted: root.reader.search(text); onTextChanged: none.visible = false }
            Label { id: none; visible: false; text: qsTr("Introuvable"); color: root.p.muted }
        }
        ListView {
            visible: root.opened && root.searching && count > 0; Layout.fillWidth: true; Layout.preferredHeight: Math.min(contentHeight, root.height * .3); clip: true
            model: root.hits.length; ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate { Accessible.name:text
                required property int index
                readonly property var hit: root.hits[index] || ({})
                width: ListView.view.width; text: (hit.page + 1) + " · " + hit.text; onClicked: root.show(hit.page)
                contentItem: Label { text: parent.text; textFormat: Text.PlainText; elide: Text.ElideRight }
            }
        }

        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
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
                visible: !root.shelf && root.pdf; anchors.fill: parent; clip: true
                contentWidth: Math.max(width, sheets.width); contentHeight: height; flickableDirection: Flickable.HorizontalFlick
                interactive: contentWidth > width; boundsBehavior: Flickable.StopAtBounds
                ScrollBar.horizontal: ScrollBar { policy: pan.contentWidth > pan.width + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
                ListView {
                    id: sheets; objectName: "readerSheets"
                    width: Math.round(pan.width * root.zoom); height: pan.height; x: Math.max(0, (pan.width - width) / 2)
                    model: root.opened && root.pdf ? root.book.pages : 0; spacing: 8; cacheBuffer: 600
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {}
                    onContentYChanged: { var at = indexAt(10, contentY + height / 3); if (at >= 0 && moving) root.page = at }
                    // Agrandir garde la page sous les yeux.
                    onWidthChanged: Qt.callLater(() => positionViewAtIndex(root.page, ListView.Beginning))
                    delegate: Rectangle {
                        id: sheet
                        required property int index
                        width: ListView.view ? ListView.view.width : 0; height: Math.round(width * root.reader.ratio(index)); color: "white"
                        Image {
                            anchors.fill: parent; asynchronous: true; cache: false
                            source: root.opened ? "image://book/" + root.book.serial + "/" + sheet.index : ""
                            sourceSize.width: sharp.width
                        }
                        // Redessiner à chaque pixel d'un redimensionnement bloquerait la file des
                        // pages : la largeur se fixe quand elle ne bouge plus.
                        QtObject { id: sharp; property int width: Math.max(64, Math.round(sheet.width * Screen.devicePixelRatio)) }
                        TapHandler {
                            acceptedButtons: Qt.LeftButton; gesturePolicy: TapHandler.DragThreshold
                            onTapped: point => { root.page = sheet.index; root.pressed(sheet.index, point.position.x / sheet.width, point.position.y / sheet.height) }
                        }
                        Rectangle {
                            readonly property bool here: !!root.mark && root.mark.page === sheet.index
                            visible: here; x: here ? root.mark.box.x * sheet.width - 3 : 0; y: here ? root.mark.box.y * sheet.height - 3 : 0
                            width: here ? root.mark.box.width * sheet.width + 6 : 0; height: here ? root.mark.box.height * sheet.height + 6 : 0
                            color: Qt.rgba(root.p.accentColor.r || .3, root.p.accentColor.g || .5, root.p.accentColor.b || .9, .14)
                            border.color: root.p.accentColor; border.width: 2; radius: 4
                        }
                        Rectangle {
                            visible: !!root.cover && root.cover.page === sheet.index
                            y: visible ? root.cover.top * sheet.height + 4 : 0; width: parent.width; height: parent.height - y; color: root.p.raised
                            TButton { anchors.horizontalCenter: parent.horizontalCenter; y: 16; text: qsTr("Montrer la solution"); onClicked: root.cover = null }
                        }
                    }
                }
            }
            ScrollView {
                visible: !root.shelf && !root.pdf; anchors.fill: parent; clip: true; contentWidth: availableWidth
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

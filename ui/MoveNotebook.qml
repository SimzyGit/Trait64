import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    objectName: "notebookRoot"
    readonly property bool followPending: followTimer.running || pageTimer.running
    required property var backend
    required property real textScale
    required property color foreground
    required property color muted
    required property color accent
    required property color raised
    required property color lineColor
    property var outerViewport: null
    property int followedNode: -1
    readonly property real numberWidth: Math.max(32, 40 * textScale)
    // A move pair reads at a glance: cells stop growing on wide panels (long annotations wrap).
    // Un commentaire qui cite « [[Titre]] » renvoie au chapitre d'étude de ce titre.
    function linked(text) {
        text = String(text || "")
        if (text.indexOf("[[") < 0) return text
        var escaped = text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;").replace(/\n/g, "<br>")
        return escaped.replace(/\[\[([^\]]{1,120})\]\]/g, function(all, title) {
            return "<a href=\"study:" + encodeURIComponent(title) + "\">" + title + "</a>" })
    }
    // La couleur du coup, comme sur Lichess et Chess.com : le symbole écrit d'abord
    // (?? ? ?! !! ! !?), sinon le verdict du bilan. Teintes fixes : elles portent un sens.
    readonly property var glyphTints: ({"??": "#cf3d3d", "?": "#e08b2e", "?!": "#b8901a",
                                        "!!": "#1f9e93", "!": "#3fa35a", "!?": "#8b5cf6"})
    readonly property var qualityTints: ({blunder: "#cf3d3d", mistake: "#e08b2e", inaccuracy: "#b8901a"})
    function moveTint(text, quality, fallback) {
        var m = /^\S*?(\?\?|\?!|!\?|!!|\?|!)(\s|$)/.exec(String(text || ""))
        return (m && glyphTints[m[1]]) || qualityTints[quality] || fallback
    }
    function cellWidth(available) { return Math.max(0, Math.min((available - numberWidth) / 2, 170 * textScale)) }
    readonly property bool flowMode: backend.preferences.notebookLayout === "flow"

    // Clic droit sur un coup, comme sur Lichess : on s'y place, puis on le supprime avec sa
    // suite ou on promeut sa variante. Sans confirmation : Ctrl+Z défait.
    function openMoveMenu(item, id) {
        if (!id || backend.state.training) return
        backend.navigate(id)
        moveMenu.popup(item, 0, item.height)
    }
    // « ⇄ » : la même position existe ailleurs dans la partie ; un clic y mène.
    component Twin: Label {
        property int node: 0
        readonly property var twin: node ? root.backend.transpositions[node] : undefined
        objectName: "transposition_" + node
        visible: !!twin; text: "⇄"; color: root.accent; font.pixelSize: 12 * root.textScale
        Accessible.name: twin ? qsTr("Même position qu’après %1").arg(twin.text) : ""
        ToolTip.visible: twinHover.hovered; ToolTip.text: Accessible.name
        HoverHandler { id: twinHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { gesturePolicy: TapHandler.WithinBounds; onTapped: root.backend.navigate(parent.twin.to) }
    }
    Menu {
        id: moveMenu; objectName: "moveMenu"
        MenuItem { objectName: "deleteFromHere"; text: qsTr("Supprimer à partir d’ici"); onTriggered: root.backend.deleteVariation() }
        MenuItem { text: qsTr("Promouvoir la variante"); onTriggered: root.backend.promote() }
        MenuItem { objectName: "titleEdit"; text: qsTr("Titre de rubrique…"); onTriggered: { titleField.text = root.backend.state.moveTitle || ""; titleDialog.open() } }
        MenuItem { objectName: "diagramToggle"; text: qsTr("Diagramme après ce coup"); checkable: true; checked: !!root.backend.state.diagram; onTriggered: root.backend.toggleDiagram() }
    }
    // Un titre de rubrique avant le coup : vide, il s'efface.
    TDialog {
        id: titleDialog; objectName: "titleDialog"
        title: qsTr("Titre de rubrique"); anchors.centerIn: Overlay.overlay; modal: true; width: 420
        standardButtons: Dialog.Ok | Dialog.Cancel
        TTextField { id: titleField; width: parent.width; placeholderText: qsTr("Ex. Le milieu de jeu, La finale…") }
        onAccepted: root.backend.setMoveTitle(titleField.text)
    }
    property bool forceFollow: false
    function requestFollow(force) {
        forceFollow = forceFollow || force
        followTimer.restart()
    }
    // Wait for Qt Quick's layout pass after changing fonts/window geometry.
    Timer {
        id: followTimer; interval: 16
        onTriggered: { var force = root.forceFollow; root.forceFollow = false; root.followSelection(force) }
    }
    Timer { id: pageTimer; interval: 16; onTriggered: root.revealInPage() }
    function revealInPage() {
        if (!visible || !outerViewport) return
        var item = flowMode ? flowMoves.itemAt(flowMoves.selected) : (moves.currentIndex < 0 ? null : moves.itemAtIndex(moves.currentIndex))
        if (!item) return
        var top = item.mapToItem(outerViewport, 0, 0).y
        var bottom = top + (flowMode ? item.height : item.moveHeight)
        var flick = outerViewport.contentItem
        var target = flick.contentY
        if (top < 0) target += top
        else if (bottom > outerViewport.availableHeight) target += bottom - outerViewport.availableHeight
        flick.contentY = Math.max(0, Math.min(target, flick.contentHeight - flick.height))
    }
    function followFlow(force) {
        var node = backend.state.node, tokens = backend.moveFlow, selected = -1
        for (var i = 0; i < tokens.length; ++i)
            if (tokens[i].kind === "move" && tokens[i].id === node) { selected = i; break }
        flowMoves.selected = selected
        if (!visible || (!force && node === followedNode)) return
        followedNode = node
        var item = selected < 0 ? null : flowMoves.itemAt(selected)
        if (!item) { flowView.contentY = 0; return }
        if (item.y < flowView.contentY) flowView.contentY = item.y
        else if (item.y + item.height > flowView.contentY + flowView.height)
            flowView.contentY = Math.min(item.y, item.y + item.height - flowView.height)
        pageTimer.restart()
    }
    function followSelection(force) {
        if (flowMode) return followFlow(force)
        var node = backend.state.node
        var rows = backend.moveRows
        var selected = -1
        for (var i = 0; i < rows.length; ++i) {
            if ((rows[i].initial && node === 0) ||
                (rows[i].white && rows[i].white.id === node) ||
                (rows[i].black && rows[i].black.id === node)) { selected = i; break }
        }
        moves.currentIndex = selected
        if (!visible || selected < 0 || (!force && node === followedNode)) return
        followedNode = node
        // Keep the move cells visible, without trying to fit a very long comment.
        var item = moves.itemAtIndex(selected)
        if (!item) {
            // Le coup n'est pas encore construit : on l'amène, puis on corrige au tour
            // suivant, une fois les hauteurs des lignes au-dessus connues.
            moves.positionViewAtIndex(selected, ListView.Contain)
            followedNode = -1
            followTimer.restart()
            return
        } else {
            var top = item.y
            var bottom = top + item.moveHeight
            if (top < moves.contentY) moves.contentY = top
            else if (bottom > moves.contentY + moves.height)
                moves.contentY = Math.min(top, bottom - moves.height)
        }
        pageTimer.restart()
    }
    Connections {
        target: root.backend
        function onNotationChanged() { root.requestFollow(false) }
    }
    // La notation ne change plus quand on parcourt la partie : c'est le nœud actif qui
    // dit quel coup suivre.
    property int node: backend.state.node
    onNodeChanged: requestFollow(false)
    onVisibleChanged: if (visible) requestFollow(true)
    onFlowModeChanged: requestFollow(true)
    onHeightChanged: requestFollow(true)
    onWidthChanged: requestFollow(true)
    onTextScaleChanged: requestFollow(true)
    Component.onCompleted: requestFollow(true)

    ColumnLayout {
        anchors.fill: parent
        spacing: 4
        RowLayout {
            Layout.fillWidth: true
            Layout.rightMargin: 14
            spacing: 2
            Row {
                Layout.fillWidth: true
                visible: !root.flowMode
                Label { width: root.numberWidth; text: "N°"; color: root.muted; font.pixelSize: 10 * root.textScale }
                Repeater {
                    model: [qsTr("Blancs"), qsTr("Noirs")]
                    Label {
                        required property string modelData
                        width: root.cellWidth(parent.width)
                        text: modelData; color: root.muted; font.pixelSize: 10 * root.textScale
                    }
                }
            }
            Item { Layout.fillWidth: true; visible: root.flowMode }
            Repeater {
                model: 2 // un nombre : une liste traduite recréerait les boutons à chaque langue
                Button {
                    id: layoutButton
                    required property int index
                    readonly property bool flow: index === 1
                    readonly property string label: flow ? qsTr("Continu") : qsTr("Tableau")
                    objectName: flow ? "notebookLayoutFlow" : "notebookLayoutTable"
                    readonly property bool current: root.flowMode === flow
                    padding: 3; leftPadding: 7; rightPadding: 7
                    Accessible.name: qsTr("Affichage des coups : ") + label
                    contentItem: Label {
                        text: layoutButton.label; font.pixelSize: 10 * root.textScale
                        font.bold: layoutButton.current; color: layoutButton.current ? root.foreground : root.muted
                    }
                    background: Rectangle {
                        radius: 4; color: layoutButton.current || layoutButton.hovered ? root.raised : "transparent"
                        border.width: layoutButton.current || layoutButton.visualFocus ? 1 : 0; border.color: root.accent
                    }
                    onClicked: root.backend.setPreference("notebookLayout", layoutButton.flow ? "flow" : "table")
                }
            }
        }
        Flickable {
            id: flowView
            objectName: "moveFlow"
            TextZoom {}
            visible: root.flowMode
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: flow.height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            Flow {
                id: flow
                width: flowView.width - 14
                spacing: 2
                Button {
                    id: flowStart
                    objectName: "flowInitialPosition"
                    readonly property bool active: root.backend.state.node === 0
                    padding: 3; leftPadding: 5; rightPadding: 5
                    Accessible.name: qsTr("Position initiale")
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Position initiale")
                    contentItem: Label { text: "⏮"; color: root.muted; font.pixelSize: 12 * root.textScale }
                    background: Rectangle {
                        radius: 4; color: flowStart.active || flowStart.hovered ? root.raised : "transparent"
                        border.width: flowStart.active || flowStart.visualFocus ? 2 : 0; border.color: root.accent
                    }
                    onClicked: root.backend.navigate(0)
                }
                Repeater {
                    id: flowMoves
                    property int selected: -1
                    model: root.flowMode ? root.backend.moveFlowModel : null
                    delegate: Loader {
                        required property var modelData
                        required property int index
                        readonly property var token: modelData
                        readonly property bool side: token.depth > 0
                        sourceComponent: token.kind === "move" ? flowMove : token.kind === "comment" ? flowComment
                                       : token.kind === "diagram" ? flowDiagram : token.kind === "heading" ? flowHeading : flowParen
                    }
                }
            }
            Component {
                id: flowMove
                Button {
                    id: fm
                    readonly property var token: parent.token
                    readonly property bool active: parent.index === flowMoves.selected
                    objectName: "flowMove_" + token.id
                    padding: 3; leftPadding: 4; rightPadding: 4
                    Accessible.name: token.number + " " + token.text
                    contentItem: Row {
                        spacing: 3
                        Label {
                            visible: fm.token.number !== ""
                            text: fm.token.number; color: root.muted
                            font.pixelSize: (fm.parent.side ? 11 : 12) * root.textScale
                        }
                        Label {
                            text: fm.token.text; textFormat: Text.PlainText
                            font.pixelSize: (fm.parent.side ? 11 : 12) * root.textScale
                            font.bold: fm.active || !fm.parent.side
                            color: root.moveTint(fm.token.text, root.backend.reviewQuality[fm.token.id] || "",
                                                 fm.parent.side && !fm.active ? root.muted : root.foreground)
                        }
                        Label {
                            visible: !!fm.token.clock || !!fm.token.eval
                            text: [fm.token.eval, fm.token.clock].filter(v => !!v).join(" · ")
                            color: root.muted; font.pixelSize: 9 * root.textScale
                        }
                        Twin { node: fm.token.id }
                    }
                    background: Rectangle {
                        radius: 4
                        color: fm.active ? Qt.rgba(root.accent.r, root.accent.g, root.accent.b, .2) : fm.hovered ? root.raised : "transparent"
                        border.width: fm.visualFocus ? 2 : 0
                        border.color: root.accent
                    }
                    onClicked: root.backend.navigate(token.id)
                    TapHandler { acceptedButtons: Qt.RightButton; onTapped: root.openMoveMenu(fm, fm.token.id) }
                }
            }
            Component {
                id: flowParen
                Label {
                    text: parent.token.kind === "open" ? "(" : ")"
                    topPadding: 3; color: root.muted; font.pixelSize: 12 * root.textScale
                }
            }
            // Un titre de rubrique tient sa ligne, en gras, avant le coup qu'il annonce.
            Component {
                id: flowHeading
                Label {
                    width: flow.width; topPadding: 6 * root.textScale; bottomPadding: 2 * root.textScale
                    text: parent.token.text; wrapMode: Text.WordWrap
                    font.weight: Font.DemiBold; font.pixelSize: 14 * root.textScale
                }
            }
            // Un diagramme tient une ligne à lui seul, centré.
            Component {
                id: flowDiagram
                Item {
                    width: flow.width; height: board.height + 12 * root.textScale
                    MiniBoard {
                        id: board; anchors.centerIn: parent
                        width: Math.min(220 * root.textScale, flow.width - 8); height: width
                        fen: parent.parent.token.fen; lastMove: parent.parent.token.lastMove
                    }
                }
            }
            Component {
                id: flowComment
                Label {
                    id: comment
                    // Mesuré à part : la largeur naturelle d'un texte qui se replie dépend de la
                    // sienne, et l'interface tournait en rond.
                    TextMetrics { id: natural; font: comment.font; text: comment.text.replace(/<[^>]*>/g, "") }
                    width: Math.min(Math.ceil(natural.advanceWidth) + leftPadding + rightPadding + 1, flow.width)
                    topPadding: 3; leftPadding: 2; rightPadding: 4
                    text: root.linked(parent.token.text)
                    textFormat: text === parent.token.text ? Text.PlainText : Text.StyledText; wrapMode: Text.Wrap
                    font.italic: true; color: root.muted; font.pixelSize: 11 * root.textScale
                    onLinkActivated: link => root.backend.openStudyLink(decodeURIComponent(link.slice(6)))
                    HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
                }
            }
        }
        ListView {
            id: moves
            objectName: "moveNotebook"
            TextZoom {}
            visible: !root.flowMode
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: root.backend.moveRowsModel
            clip: true
            spacing: 0
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {}
            highlightFollowsCurrentItem: false
            // Une partie longue avec ses variantes fait beaucoup de lignes : on les
            // recycle au défilement plutôt que de les rebâtir une à une.
            reuseItems: true
            delegate: Column {
                id: row
                required property var modelData
                width: Math.max(0, moves.width - 14)
                spacing: 1
                property real indent: Math.min(modelData.depth * 12, width * .16)
                property real moveHeight: modelData.initial ? initialButton.height : cells.height + (branchLabel.visible ? branchLabel.implicitHeight + row.spacing : 0)
                                                                                + (heading.visible ? heading.implicitHeight + row.spacing : 0)
                Label {
                    id: heading
                    readonly property string titles: row.modelData.initial ? ""
                        : [(row.modelData.white || {}).title, (row.modelData.black || {}).title].filter(function(t) { return !!t }).join(" · ")
                    visible: titles.length > 0
                    width: row.width - row.indent; x: row.indent
                    topPadding: 6 * root.textScale
                    text: titles; wrapMode: Text.WordWrap
                    font.weight: Font.DemiBold; font.pixelSize: 14 * root.textScale
                }
                Label {
                    id: branchLabel
                    visible: !row.modelData.initial && row.modelData.depth > 0 && !!row.modelData.start
                    width: row.width - row.indent
                    x: row.indent
                    text: "↳ " + qsTr("Variante") + " · " + row.modelData.depth
                    color: root.muted; font.pixelSize: 9 * root.textScale
                }
                Button {
                    id: initialButton
                    objectName: "initialPositionMove"
                    visible: !!row.modelData.initial
                    width: row.width
                    height: visible ? Math.max(30 * root.textScale, contentItem.implicitHeight + 12) : 0
                    text: qsTr("Position initiale"); Accessible.name: text
                    contentItem: Label {
                        text: initialButton.text; wrapMode: Text.Wrap
                        font.pixelSize: 11 * root.textScale; color: root.foreground
                        font.bold: !!(!!row.modelData.initial && root.backend.state.node === 0)
                    }
                    background: Rectangle {
                        color: !!row.modelData.initial && root.backend.state.node === 0 ? Qt.rgba(root.accent.r, root.accent.g, root.accent.b, .2) : initialButton.hovered ? root.raised : "transparent"
                        border.width: initialButton.visualFocus ? 1 : 0
                        border.color: root.accent; radius: 4
                    }
                    onClicked: root.backend.navigate(0)
                }
                Row {
                    id: cells
                    visible: !row.modelData.initial
                    x: row.indent
                    width: row.width - row.indent
                    height: visible ? Math.max(whiteCell.item ? whiteCell.item.implicitHeight : 0,
                                              blackCell.item ? blackCell.item.implicitHeight : 0,
                                              23 * root.textScale) : 0
                    // Les numéros sur une bande à peine teintée, comme la notation de Lichess :
                    // l'œil suit les coups sans lire les chiffres.
                    Label {
                        width: root.numberWidth
                        height: cells.height
                        text: row.modelData.number || ""
                        verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter
                        color: root.muted; font.pixelSize: 11 * root.textScale
                        background: Rectangle { color: root.raised; opacity: .55 }
                    }
                    Loader { id: whiteCell; width: root.cellWidth(cells.width); height: cells.height; property var move: row.modelData.white || ({}); sourceComponent: moveCell }
                    Loader { id: blackCell; width: root.cellWidth(cells.width); height: cells.height; property var move: row.modelData.black || ({}); sourceComponent: moveCell }
                }
                Component {
                    id: moveCell
                    Button {
                        id: cell
                        property var move: parent.move
                        readonly property bool active: !!move.id && move.id === root.backend.state.node
                        objectName: move.id ? "notebookMove_" + move.id : "emptyMoveCell"
                        enabled: !!move.id
                        implicitHeight: Math.max(22 * root.textScale, contentItem.implicitHeight + 4)
                        padding: 3; leftPadding: 8
                        Accessible.name: (row.modelData.number || "") + (parent === whiteCell ? ". " : "… ") + (move.text || "")
                        Accessible.description: move.comment || ""
                        contentItem: Row {
                            spacing: 5
                            // Le point de qualité vient du bilan : il n'apparaît que sur
                            // les coups passés en revue, et reste muet ailleurs.
                            MoveQuality {
                                id: dot
                                anchors.verticalCenter: parent.verticalCenter
                                preferences: root.backend.preferences
                                quality: cell.move.id ? (root.backend.reviewQuality[cell.move.id] || "") : ""
                                side: Math.round(8 * root.textScale)
                            }
                            Label {
                                width: parent.width - (dot.visible ? dot.width + parent.spacing : 0) - (twin.visible ? twin.width + parent.spacing : 0)
                                text: (cell.move.text || "") + ([cell.move.eval, cell.move.clock].filter(v => !!v).length
                                                                 ? "   " + [cell.move.eval, cell.move.clock].filter(v => !!v).join(" · ") : "")
                                textFormat: Text.PlainText
                                wrapMode: Text.WrapAnywhere
                                verticalAlignment: Text.AlignVCenter
                                font.pixelSize: 13 * root.textScale
                                font.weight: cell.active ? Font.Bold : Font.Medium
                                color: root.moveTint(cell.move.text, dot.quality, root.foreground)
                            }
                            Twin { id: twin; anchors.verticalCenter: parent.verticalCenter; node: cell.move.id || 0 }
                        }
                        background: Rectangle {
                            radius: 4
                            // Le coup courant se lit à son fond teinté d'accent, comme une
                            // ligne choisie ; le cadre épais est gardé pour le focus clavier.
                            color: cell.active ? Qt.rgba(root.accent.r, root.accent.g, root.accent.b, .2) : cell.hovered ? root.raised : "transparent"
                            border.width: cell.visualFocus ? 2 : 0
                            border.color: root.accent
                        }
                        onClicked: root.backend.navigate(move.id)
                        TapHandler { acceptedButtons: Qt.RightButton; onTapped: root.openMoveMenu(cell, cell.move.id) }
                    }
                }
                Repeater {
                    model: row.modelData.initial ? [{text: "", comment: row.modelData.comment || ""}] :
                                                  [row.modelData.white || ({}), row.modelData.black || ({})]
                    Label {
                        required property var modelData
                        visible: !!modelData.comment
                        width: row.width - row.indent - 8
                        x: row.indent + 4
                        readonly property string plain: (modelData.text ? modelData.text + " — " : "") + (modelData.comment ? root.backend.readableComment(modelData.comment) : "")
                        text: root.linked(plain)
                        textFormat: text === plain ? Text.PlainText : Text.StyledText
                        onLinkActivated: link => root.backend.openStudyLink(decodeURIComponent(link.slice(6)))
                        HoverHandler { cursorShape: parent.hoveredLink ? Qt.PointingHandCursor : Qt.ArrowCursor }
                        wrapMode: Text.Wrap
                        color: root.muted; font.pixelSize: 10 * root.textScale
                    }
                }
                // Les diagrammes ne se créent que là où il y en a : une vignette par coup
                // ralentissait toute la notation d'une longue partie.
                Repeater {
                    model: row.modelData.initial ? [] : [row.modelData.white || ({}), row.modelData.black || ({})]
                    Loader {
                        required property var modelData
                        active: !!modelData.diagram
                        visible: active
                        width: row.width
                        sourceComponent: Item {
                            height: diagramBoard.height + 8
                            MiniBoard {
                                id: diagramBoard; anchors.horizontalCenter: parent.horizontalCenter; y: 4
                                width: Math.min(220 * root.textScale, row.width - 16); height: width
                                fen: parent.parent.modelData.diagram || ""; lastMove: parent.parent.modelData.lastMove || ""
                            }
                        }
                    }
                }
                Rectangle { width: row.width; height: 1; color: root.lineColor; opacity: .35 }
            }
        }
    }
}

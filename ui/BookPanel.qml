// SPDX-License-Identifier: AGPL-3.0-or-later
// À côté des pages : le sommaire du livre, ses annotations, ou ce que la recherche a trouvé.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: root
    required property var owner
    property string shown: "outline" // « outline », « notes » ou « search »
    property var hits: []
    readonly property var p: owner.p
    readonly property var rows: shown === "outline" ? owner.reader.outline : shown === "notes" ? owner.reader.annotations : hits
    readonly property var names: ({highlight: qsTr("Surlignage"), underline: qsTr("Soulignement"), note: qsTr("Note"), pen: qsTr("Dessin")})
    function find() { shown = "search"; words.forceActiveFocus() }
    color: p.panel; border.color: p.line; radius: 4

    Connections {
        target: root.owner.reader
        function onSearched(results) { root.hits = results; none.visible = results.length === 0 }
        function onBookChanged() { root.hits = []; none.visible = false }
    }
    ColumnLayout {
        anchors.fill: parent; anchors.margins: 6; spacing: 6
        Row {
            spacing: 4
            TTabButton { objectName: "bookOutline"; text: qsTr("Sommaire"); checked: root.shown === "outline"; onClicked: root.shown = "outline" }
            TTabButton { objectName: "bookNotes"; text: qsTr("Annotations"); checked: root.shown === "notes"; onClicked: root.shown = "notes" }
            TTabButton { objectName: "bookSearch"; text: qsTr("Recherche"); checked: root.shown === "search"; onClicked: root.find() }
        }
        TTextField {
            id: words; objectName: "readerWords"; visible: root.shown === "search"; Layout.fillWidth: true
            placeholderText: qsTr("Un mot, un joueur, une ouverture…"); onAccepted: root.owner.reader.search(text); onTextChanged: none.visible = false
        }
        Label { id: none; visible: false; text: qsTr("Introuvable"); color: root.p.muted }
        Label {
            visible: root.shown !== "search" && root.rows.length === 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
            text: root.shown === "outline" ? qsTr("Ce livre n’a pas de sommaire.") : qsTr("Choisissez du texte avec la souris, ou prenez un outil : surligneur, note, crayon.")
        }
        ListView {
            objectName: "bookPanelList"
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true
            model: root.rows.length; ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: line
                required property int index
                readonly property var row: root.rows[index] || ({})
                readonly property bool note: root.shown === "notes"
                width: ListView.view.width; padding: 6; leftPadding: 6 + 12 * (row.level || 0)
                highlighted: root.shown === "outline" && row.page === root.owner.page
                Accessible.name: words.text
                readonly property string title: note ? (row.text || row.quote || root.names[row.kind] || "") : row.title || row.text || ""
                onClicked: root.owner.show(row.page)
                contentItem: RowLayout {
                    spacing: 6
                    Rectangle { visible: line.note; implicitWidth: 8; implicitHeight: 8; radius: 4; color: line.row.color || "transparent" }
                    Label { Layout.fillWidth: true; text: line.title; maximumLineCount: line.note ? 3 : 1; wrapMode: line.note ? Text.WordWrap : Text.NoWrap; elide: Text.ElideRight }
                    Label { text: (line.row.page || 0) + 1; color: root.p.muted }
                    TButton { visible: line.note; flat: true; glyph: "pencil"; Accessible.name: qsTr("Modifier la note"); onClicked: root.owner.write(line.row.id) }
                    TButton { visible: line.note; flat: true; glyph: "trash"; Accessible.name: qsTr("Effacer l’annotation"); onClicked: root.owner.erase(line.row) }
                }
            }
        }
        TButton {
            objectName: "bookExport"; visible: root.shown === "notes" && root.rows.length > 0; enabled: !root.owner.reader.busy
            text: qsTr("Exporter les pages annotées…"); onClicked: root.owner.exportNotes()
        }
    }
}

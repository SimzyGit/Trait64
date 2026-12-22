// SPDX-License-Identifier: AGPL-3.0-or-later
// Les marque-pages : des positions à retrouver, dans leur partie quand elle existe encore.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    signal shown()
    title: qsTr("Marque-pages")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(640, parent.width - 32); height: Math.min(620, parent.height - 32)
    onOpened: title_.clear()
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            TTextField {id: title_; objectName: "bookmarkName"; Layout.fillWidth: true; maximumLength: 200; placeholderText: qsTr("Nom de la position affichée (facultatif)"); onAccepted: addButton.clicked()}
            TButton {id: addButton; objectName: "bookmarkAdd"; accent: true; text: qsTr("Marquer cette position"); enabled: !root.backend.state.training
                     onClicked: {root.backend.addBookmark(title_.text); title_.clear()}}
        }
        ListView {
            id: list; objectName: "bookmarkRows"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
            model: root.backend.bookmarks; ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: list.width; height: 96 * root.p.uiScale
                Accessible.name: modelData.name
                onClicked: {root.backend.openBookmark(modelData.id); root.close(); root.shown()}
                background: Rectangle {radius: 4; color: row.hovered || row.visualFocus ? root.p.raised : root.palette.alternateBase}
                contentItem: RowLayout {
                    spacing: 12
                    MiniBoard {Layout.preferredWidth: 80 * root.p.uiScale; Layout.preferredHeight: Layout.preferredWidth; fen: row.modelData.fen}
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 2
                        Label {Layout.fillWidth: true; font.bold: true; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight; text: row.modelData.name}
                        Label {Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.muted; text: row.modelData.game > 0 ? qsTr("Dans sa partie") : qsTr("Position seule")}
                    }
                    TButton {text: "✕"; flat: true; Accessible.name: qsTr("Retirer le marque-page %1").arg(row.modelData.name); onClicked: root.backend.removeBookmark(row.modelData.id)}
                }
            }
            EmptyState {anchors.centerIn: parent; visible: list.count === 0; icon: "qrc:/assets/icons/tag.svg"; title: qsTr("Aucun marque-page."); hint: qsTr("Ctrl+D marque la position affichée.")}
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Une note et des étiquettes sur le puzzle affiché : elles reviennent quand il revient.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    title: qsTr("Note sur ce puzzle")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Save | Dialog.Cancel
    width: Math.min(440, parent.width - 24)
    onAboutToShow: { const own = (backend.puzzles.current || {}).own || {}; note.text = own.note || ""; tags.text = (own.tags || "").split(" ").join(", ") }
    onAccepted: backend.notePuzzle(note.text, tags.text)
    ColumnLayout {
        width: root.availableWidth; spacing: 8
        TTextArea { id: note; objectName: "puzzleNoteText"; Accessible.name: qsTr("Note"); Layout.fillWidth: true; Layout.preferredHeight: 120; wrapMode: TextEdit.Wrap; placeholderText: qsTr("Ce que vous n’aviez pas vu, et à quoi penser la prochaine fois") }
        TTextField { id: tags; objectName: "puzzleNoteTags"; Layout.fillWidth: true; placeholderText: qsTr("Étiquettes, séparées par des virgules") }
    }
}

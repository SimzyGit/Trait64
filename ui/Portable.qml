// SPDX-License-Identifier: AGPL-3.0-or-later
// Trait64 sur une clé USB : on choisit la clé, le programme s'y copie, et tout ce qu'on y fera
// restera dessus.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    property var backend
    readonly property bool possible: backend.canMakePortable()
    title: qsTr("Trait64 sur une clé USB")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close; width: Math.min(540, parent.width - 32)
    ColumnLayout {
        width: root.availableWidth; spacing: 12
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: root.possible ? qsTr("Trait64 se copie dans un dossier de la clé. Lancé de là, sur n’importe quel ordinateur du même système, il garde ses bases et ses réglages sur la clé et ne laisse rien derrière lui.")
                                : qsTr("Cette version est installée par le système et ne se copie pas. Prenez l’AppImage (Linux), l’archive (Windows) ou l’application (macOS), puis revenez ici.") }
        TCheckBox { id: withData; objectName: "portableData"; visible: root.possible; checked: true; text: qsTr("Emporter mes bases et mes réglages") }
        Label { visible: root.possible; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Les mots de passe et les connexions à vos comptes ne sont jamais copiés : une clé se perd.") }
        TButton { objectName: "portableCopy"; visible: root.possible; text: qsTr("Choisir la clé…"); accent: true; enabled: !root.backend.busy; onClicked: folder.open() }
    }
    Native.FolderDialog { id: folder; title: qsTr("Où copier Trait64"); onAccepted: { root.backend.makePortable(selectedFolder.toString(), withData.checked); root.close() } }
}

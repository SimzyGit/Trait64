// SPDX-License-Identifier: AGPL-3.0-or-later
// Le visage d'un joueur à côté de l'échiquier. Un clic lui en choisit un autre.
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs as Native

Avatar {
    id: root
    required property var backend
    property bool white: true
    readonly property var portrait: backend.portraits[white ? "white" : "black"] || ({})

    preferences: backend.preferences
    visible: preferences.boardPortraits && !!portrait.name
    source: portrait.photo || ""
    playerName: portrait.name || ""
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Portrait de %1").arg(playerName)
    TapHandler { onTapped: { picker.active = true; picker.item.open() } }
    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    ToolTip.visible: hover.hovered
    ToolTip.text: qsTr("Choisir un portrait") + (portrait.credit ? "\n" + qsTr("Photo : %1").arg(portrait.credit) : "")
    Loader {
        id: picker
        active: false
        sourceComponent: Native.FileDialog {
            title: qsTr("Choisir un portrait")
            nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"), qsTr("Tous les fichiers (*)")]
            onAccepted: root.backend.setPlayerPhoto(root.playerName, selectedFile.toString())
        }
    }
}

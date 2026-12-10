// SPDX-License-Identifier: AGPL-3.0-or-later
// La vignette d'une étude : l'image choisie, ou à défaut l'initiale de son nom sur la
// couleur d'accent (un répertoire : sur la couleur du camp préparé).
import QtQuick
import QtQuick.Controls
import QtQuick.Window

Rectangle {
    id: cover
    property string source: ""
    property string name: ""
    property color tint: controller.preferences.accentColor
    radius: Math.round(width / 6)
    color: tint
    clip: true
    Label {
        anchors.centerIn: parent
        visible: picture.status !== Image.Ready
        text: (cover.name.trim()[0] || "?").toUpperCase()
        color: (cover.tint.r * .299 + cover.tint.g * .587 + cover.tint.b * .114) > .6 ? "#1d2125" : "#ffffff"
        font.pixelSize: Math.round(cover.height * .5)
        font.weight: Font.DemiBold
    }
    Image {
        id: picture
        anchors.fill: parent
        source: cover.source
        visible: status === Image.Ready
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        // Une vignette de la taille affichée : le décodage ne garde pas l'image entière.
        sourceSize.width: Math.ceil(cover.width * Screen.devicePixelRatio)
        sourceSize.height: Math.ceil(cover.height * Screen.devicePixelRatio)
        smooth: true
        mipmap: true
    }
}

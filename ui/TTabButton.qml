// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls

TabButton {
    id: control
    implicitHeight: Math.max((touch?40:26)*controller.preferences.uiScale,contentItem.implicitHeight+10)
    // La largeur compte le gras, sinon choisir un onglet ferait bouger les autres.
    implicitWidth: Math.ceil(bold.width) + 2 * contentItem.leftPadding + leftPadding + rightPadding
    width: implicitWidth + (TabBar.tabBar ? TabBar.tabBar.spare : 0)
    TextMetrics { id: bold; text: control.text; font.family: control.font.family; font.pixelSize: control.font.pixelSize; font.weight: Font.DemiBold }
    font.pixelSize: Math.round((touch?14:12)*controller.preferences.textScale)
    readonly property bool touch: !!controller.preferences.touch
    hoverEnabled: true
    Accessible.name: text // posé ici : un lecteur d’écran peut arriver après la fenêtre
    ToolTip.delay: 350
    ToolTip.visible:(hovered||visualFocus)&&ToolTip.text.length>0&&(contentItem.truncated||ToolTip.text!==text)
    ToolTip.text:text
    contentItem: Text {
        textFormat: Text.PlainText
        text: control.text
        font.family: control.font.family
        font.pixelSize: control.font.pixelSize
        color: control.checked ? control.palette.text : control.palette.placeholderText
        font.weight: control.checked ? Font.DemiBold : Font.Normal
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        leftPadding: control.touch ? 2 : 8; rightPadding: leftPadding
    }
    // Onglet à soulignement : le texte de l'onglet choisi passe en pleine encre, avec un
    // trait d'accent dessous. Les onglets en boîte, à liseré et fond, faisaient formulaire.
    background: Rectangle {
        color: control.hovered && !control.checked ? Qt.rgba(control.palette.highlight.r, control.palette.highlight.g,
                                                             control.palette.highlight.b, .07) : "transparent"
        Rectangle {
            anchors.bottom: parent.bottom; width: parent.width; height: control.checked || control.visualFocus ? 2 : 0
            color: control.palette.highlight
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
// Une pièce. Un échiquier en porte soixante-quatre : l'image est la racine, et la lettre de
// secours n'est bâtie que si l'on en a besoin.
Image {
    id: root
    property string code: ""
    property string pieceStyle: "cburnett"
    property string customPath: ""
    source: !code || pieceStyle === "unicode" ? "" : pieceStyle === "custom" ? (customPath.startsWith("/")?"file://":"file:///")+customPath+"/"+code+".svg" : "qrc:/assets/pieces/"+pieceStyle+"/"+code+".svg"
    // Qt redessine le SVG dès que sourceSize change d'un seul pixel : en tirant la
    // poignée d'un panneau, c'était soixante-quatre pièces redécodées à chaque
    // image. On arrondit au palier supérieur — la netteté est la même, le
    // redimensionnement ne redessine plus qu'une fois tous les huit pixels.
    readonly property int raster: Math.max(32, Math.ceil(Math.max(width, height)*2/16)*16)
    sourceSize: Qt.size(raster, raster)
    fillMode: Image.PreserveAspectFit
    Loader {
        anchors.centerIn: parent
        active: root.code !== "" && (root.pieceStyle === "unicode" || root.status === Image.Error)
        sourceComponent: Text {
            text: ({P:"♟",N:"♞",B:"♝",R:"♜",Q:"♛",K:"♚"})[root.code[1]] || ""
            font.family: "DejaVu Sans"
            font.pixelSize: Math.max(1, root.height*.86)
            color: root.code[0] === "w" ? "#fffaf0" : "#23302e"
            style: Text.Outline
            styleColor: "#26372e"
        }
    }
}

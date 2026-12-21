// SPDX-License-Identifier: AGPL-3.0-or-later
// Finales à jouer contre le moteur : les techniques de base, puis les positions qu'il faut
// savoir gagner ou tenir. On choisit, la position s'installe, le moteur répond de toute sa
// force — ce qui ne pardonne rien et ne dit jamais « presque ».
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id:root
    property var backend
    title:qsTr("Finales à jouer")
    anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
    width:Math.min(640,parent.width-32);height:Math.min(620,parent.height-32)
    // goal : "win" pour gagner, "draw" pour annuler ; white : le camp que l'on joue ; moves :
    // pour un mat, le nombre de coups permis (le pire cas théorique depuis n'importe où).
    readonly property var positions:[
        {key:"kq",name:qsTr("Roi et dame contre roi"),fen:"8/8/8/4k3/8/8/8/3QK3 w - - 0 1",white:true,goal:"win",moves:10},
        {key:"kr",name:qsTr("Roi et tour contre roi"),fen:"8/8/8/4k3/8/8/8/R3K3 w - - 0 1",white:true,goal:"win",moves:16},
        {key:"kbb",name:qsTr("Deux fous contre roi"),fen:"8/8/8/4k3/8/8/8/2B1KB2 w - - 0 1",white:true,goal:"win",moves:19},
        {key:"kbn",name:qsTr("Fou et cavalier contre roi"),fen:"8/8/8/4k3/8/8/8/2B1KN2 w - - 0 1",white:true,goal:"win",moves:33},
        {key:"square",name:qsTr("Pion : la règle du carré"),fen:"7k/8/8/8/p7/8/4K3/8 w - - 0 1",white:true,goal:"draw",moves:0},
        {key:"p6",name:qsTr("Pion : le roi devant, en sixième"),fen:"4k3/8/4K3/4P3/8/8/8/8 w - - 0 1",white:true,goal:"win",moves:0},
        {key:"opp",name:qsTr("Pion : tenir l’opposition"),fen:"4k3/8/8/4P3/4K3/8/8/8 b - - 0 1",white:false,goal:"draw",moves:0},
        {key:"reti",name:qsTr("La manœuvre de Réti"),fen:"7K/8/k1P5/7p/8/8/8/8 w - - 0 1",white:true,goal:"draw",moves:0},
        {key:"wrongb",name:qsTr("Fou de la mauvaise couleur"),fen:"7k/8/5K2/7P/8/3B4/8/8 b - - 0 1",white:false,goal:"draw",moves:0},
        {key:"lucena",name:qsTr("Tour : la position de Lucena"),fen:"1K1k4/1P6/8/8/8/8/r7/2R5 w - - 0 1",white:true,goal:"win",moves:0},
        {key:"philidor",name:qsTr("Tour : la défense Philidor"),fen:"4k3/8/7r/3PK3/8/8/8/R7 b - - 0 1",white:false,goal:"draw",moves:0},
        {key:"saavedra",name:qsTr("L’étude de Saavedra"),fen:"8/8/1KP5/3r4/8/8/8/k7 w - - 0 1",white:true,goal:"win",moves:0},
        {key:"rb",name:qsTr("Tour contre fou : le bon coin"),fen:"8/8/8/8/8/5k2/r4B2/7K w - - 0 1",white:true,goal:"draw",moves:0},
        {key:"qpb",name:qsTr("Dame contre pion b en septième"),fen:"8/8/8/8/8/8/1pk5/4Q2K w - - 0 1",white:true,goal:"win",moves:0},
        {key:"qr",name:qsTr("Dame contre tour"),fen:"8/8/8/3kr3/8/8/8/1Q4K1 w - - 0 1",white:true,goal:"win",moves:0}
    ]
    property var results:({})
    onAboutToShow:results=backend.endgameResults()
    function start(index){
        const p=positions[index]
        backend.startEndgame(p.key,p.fen,p.white,p.goal,p.moves)
        close()
    }
    ColumnLayout {
        anchors.fill:parent;spacing:10
        Label {
            Layout.fillWidth:true;wrapMode:Text.WordWrap
            text:root.backend&&root.backend.preferences.enginePath?qsTr("Choisissez une finale : la position s’installe et le moteur joue l’autre camp, sans retenue."):qsTr("Ces exercices se jouent contre un moteur : installez-en un dans les réglages.")
        }
        ListView {
            id:list;objectName:"endgameList";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:6;model:root.positions
            ScrollBar.vertical:ScrollBar {}
            delegate:Rectangle {
                required property var modelData;required property int index
                width:list.width;height:58;color:root.palette.alternateBase
                RowLayout {anchors.fill:parent;anchors.margins:10
                    ColumnLayout {Layout.fillWidth:true;spacing:2
                        Label {text:modelData.name;font.bold:true;Layout.fillWidth:true;elide:Text.ElideRight}
                        Label {Layout.fillWidth:true;elide:Text.ElideRight;opacity:.7
                            readonly property var r:root.results[modelData.key]||({})
                            text:(modelData.white?qsTr("Vous avez les Blancs"):qsTr("Vous avez les Noirs"))+" · "
                                 +(modelData.goal==="win"?(modelData.moves>0?qsTr("mat en %1 coups au plus").arg(modelData.moves):qsTr("à gagner")):qsTr("à tenir nulle"))
                                 +(r.tries?" · "+qsTr("%1 réussite(s) sur %2").arg(r.wins||0).arg(r.tries)+(r.best?" · "+qsTr("record : %1 coups").arg(r.best):""):"")}
                    }
                    TButton {objectName:"endgame"+index;text:qsTr("Jouer");accent:true;enabled:!!(root.backend&&root.backend.preferences.enginePath)&&!root.backend.busy;onClicked:root.start(index)}
                }
            }
        }
    }
}

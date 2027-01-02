// SPDX-License-Identifier: AGPL-3.0-or-later
// Variantes : Crazyhouse, Roi de la colline, Trois échecs, Atomique, Qui perd gagne, Horde et
// Course des rois, à deux sur le même
// écran ou contre Fairy-Stockfish. Les règles sont vérifiées par le programme ; le moteur ne
// fait que choisir ses coups.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id:root
    property var backend
    readonly property var game:backend?backend.variantGame:({})
    readonly property var names:["crazyhouse","kingofthehill","3check","atomic","antichess","horde","racingkings"]
    property int selected:-100 // case choisie, -1 à -5 : pièce de réserve, -100 : rien
    property var targets:[]
    property int promotionTo:-1
    property bool flipped:false
    title:qsTr("Variantes d’échecs")
    anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
    width:Math.min(900,parent.width-32);height:Math.min(700,parent.height-32)
    readonly property bool narrow:width<620 // téléphone : l'échiquier au-dessus des réglages
    readonly property string files:"abcdefgh"
    function squareName(sq){return files[sq%8]+(Math.floor(sq/8)+1)}
    function clear(){selected=-100;targets=[];promotionTo=-1}
    function myTurn(){return game.active&&!game.result&&(!game.opponent||game.whiteToMove===game.humanWhite)}
    function pick(sq){
        if(!myTurn())return
        if(targets.indexOf(sq)>=0){
            const code=game.cells[(7-Math.floor(selected/8))*8+selected%8]||""
            const lastRank=Math.floor(sq/8)===(game.whiteToMove?7:0)
            if(selected>=0&&code[1]==="P"&&lastRank){promotionTo=sq;return}
            play(sq,"")
            return
        }
        const code=game.cells[(7-Math.floor(sq/8))*8+sq%8]||""
        if(code&&(code[0]==="w")===game.whiteToMove){selected=sq;targets=backend.variantTargets(sq)}
        else clear()
    }
    function pickPocket(index){
        if(!myTurn())return
        selected=-index-1;targets=backend.variantTargets(selected)
    }
    function play(to,promotion){
        const from=selected<0?"PNBRQ"[-selected-1]+"@":squareName(selected)
        backend.variantMove(from+squareName(to)+promotion)
        clear()
    }
    function practice(){
        if(!game.active||(!game.opponent&&!(game.moves||[]).length)){clear();flipped=false;backend.startVariant(names[variantBox.currentIndex],true,0,4)}
    }
    onAboutToShow:practice()
    Native.FileDialog {id:engineDialog;title:qsTr("Choisir Fairy-Stockfish")
        onAccepted:root.backend.setPreference("fairyPath",decodeURIComponent(selectedFile.toString().replace(/^file:\/\//,"")))}
    Native.FileDialog {id:exportDialog;title:qsTr("Exporter la partie");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"pgn"
        nameFilters:["PGN (*.pgn)"];onAccepted:root.backend.exportVariant(selectedFile.toString())}
    Flickable {
        id:scroller;anchors.fill:parent;clip:true;contentWidth:width;contentHeight:root.narrow?layout.implicitHeight:height
        boundsBehavior:Flickable.StopAtBounds;interactive:root.narrow
    GridLayout {
        id:layout;width:scroller.width;height:root.narrow?implicitHeight:scroller.height
        columns:root.narrow?1:2;columnSpacing:16;rowSpacing:12
        // L'échiquier, les réserves au-dessus et au-dessous.
        ColumnLayout {
            Layout.fillHeight:!root.narrow;Layout.preferredWidth:boardBox.size;spacing:6
            component Pocket: Row {
                id:pocket
                property var items:[]
                property bool white
                spacing:4;height:36
                visible:root.game.variant==="crazyhouse"
                Repeater {
                    model:pocket.items
                    Rectangle {
                        required property var modelData
                        required property int index
                        width:44;height:36;radius:8
                        objectName:"pocket"+modelData.piece
                        color:root.selected===-index-1&&pocket.white===root.game.whiteToMove?palette.highlight:palette.alternateBase
                        opacity:modelData.count>0?1:.35
                        Piece {code:modelData.piece;width:28;height:28;anchors.verticalCenter:parent.verticalCenter;x:2}
                        Label {text:modelData.count;anchors.right:parent.right;anchors.rightMargin:4;anchors.verticalCenter:parent.verticalCenter;font.bold:true}
                        MouseArea {anchors.fill:parent;enabled:modelData.count>0&&pocket.white===root.game.whiteToMove;onClicked:root.pickPocket(index)}
                    }
                }
            }
            Pocket {white:root.flipped;items:root.flipped?root.game.whitePocket||[]:root.game.blackPocket||[]}
            Item {
                id:boardBox
                readonly property real size:Math.max(240,Math.min(root.availableHeight-124,root.availableWidth*(root.narrow?1:0.6)))
                Layout.preferredWidth:size;Layout.preferredHeight:size
                Grid {
                    id:board;objectName:"variantBoard"
                    columns:8;anchors.fill:parent
                    Repeater {
                        model:64
                        Rectangle {
                            required property int index
                            readonly property int sq:root.flipped?(Math.floor(index/8))*8+7-index%8:(7-Math.floor(index/8))*8+index%8
                            readonly property string code:root.game.active?root.game.cells[(7-Math.floor(sq/8))*8+sq%8]||"":""
                            objectName:"vsq"+sq
                            width:board.width/8;height:width
                            color:sq===root.game.check?"#d9534f":root.selected===sq?"#c9d86b":(sq===root.game.lastFrom||sq===root.game.lastTo)?((Math.floor(sq/8)+sq)%2?"#cdd26a":"#aaa23a"):((Math.floor(sq/8)+sq)%2?"#f0d9b5":"#b58863")
                            Piece {anchors.fill:parent;anchors.margins:2;code:parent.code}
                            Rectangle {visible:root.targets.indexOf(parent.sq)>=0;anchors.centerIn:parent;width:parent.width*(parent.code?0.9:0.3);height:width;radius:width/2
                                color:parent.code?"transparent":"#5520302a";border.width:parent.code?4:0;border.color:"#5520302a"}
                            MouseArea {anchors.fill:parent;onClicked:root.pick(parent.sq)}
                        }
                    }
                }
                // La colline du Roi de la colline : d4, e4, d5, e5.
                Rectangle {visible:root.game.variant==="racingkings";color:"transparent";border.color:controller.preferences.good;border.width:3
                    y:root.flipped?board.height*7/8:0;width:board.width;height:board.height/8}
                Rectangle {visible:root.game.variant==="kingofthehill";color:"transparent";border.color:controller.preferences.good;border.width:3
                    x:board.width*3/8;y:board.height*3/8;width:board.width/4;height:width}
                Rectangle {
                    visible:root.promotionTo>=0;anchors.centerIn:parent;width:(root.game.variant==="antichess"?5:4)*56+20;height:76;radius:8;color:palette.window;border.color:palette.mid
                    Row {anchors.centerIn:parent;spacing:4
                        Repeater {model:root.game.variant==="antichess"?["q","r","b","n","k"]:["q","r","b","n"]
                            TButton {required property string modelData;objectName:"promote"+modelData;implicitWidth:52;implicitHeight:52
                                contentItem:Piece {code:(root.game.whiteToMove?"w":"b")+modelData.toUpperCase();width:40;height:40}
                                onClicked:root.play(root.promotionTo,modelData)}}}
                }
            }
            Pocket {white:!root.flipped;items:root.flipped?root.game.blackPocket||[]:root.game.whitePocket||[]}
            Item {Layout.fillHeight:true}
        }
        // Les réglages, la partie, le moteur.
        ColumnLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:8
            GridLayout {
                columns:2;columnSpacing:8;rowSpacing:6;Layout.fillWidth:true
                Label {text:qsTr("Règles")}
                TComboBox {id:variantBox;objectName:"variantKind";Layout.fillWidth:true
                    model:[qsTr("Crazyhouse"),qsTr("Roi de la colline"),qsTr("Trois échecs"),qsTr("Atomique"),qsTr("Qui perd gagne"),qsTr("Horde"),qsTr("Course des rois")]
                    onActivated:root.practice()}
                Label {text:qsTr("Adversaire")}
                TComboBox {id:opponentBox;objectName:"variantOpponent";Layout.fillWidth:true
                    model:[qsTr("Deux joueurs"),qsTr("Fairy-Stockfish")]}
                Label {text:qsTr("Niveau");visible:opponentBox.currentIndex===1}
                TSpinBox {id:levelBox;objectName:"variantLevel";from:1;to:8;value:4;visible:opponentBox.currentIndex===1}
                Label {text:qsTr("Couleur");visible:opponentBox.currentIndex===1}
                TComboBox {id:colorBox;objectName:"variantColor";Layout.fillWidth:true;visible:opponentBox.currentIndex===1
                    model:[qsTr("Blancs"),qsTr("Noirs")]}
            }
            Label {
                Layout.fillWidth:true;wrapMode:Text.WordWrap;color:palette.placeholderText
                text:[qsTr("Les pièces prises passent dans la réserve de celui qui les prend, et peuvent être parachutées sur une case vide au lieu de jouer."),
                      qsTr("On gagne aussi en amenant son roi au centre : d4, e4, d5 ou e5."),
                      qsTr("On gagne aussi en donnant échec trois fois."),
                      qsTr("Une prise fait exploser toutes les pièces autour de la case, sauf les pions. Faire sauter le roi adverse gagne."),
                      qsTr("Prendre est obligatoire, et le roi se prend comme le reste : le premier qui n’a plus rien à jouer gagne."),
                      qsTr("Trente-six pions blancs contre une armée noire : les Blancs matent, les Noirs doivent tout prendre."),
                      qsTr("Pas de pions, et l’échec est interdit : le premier roi sur la huitième rangée gagne.")][variantBox.currentIndex]
            }
            Label {
                visible:opponentBox.currentIndex===1&&!root.game.enginePath;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:controller.preferences.bad
                text:qsTr("Fairy-Stockfish est introuvable : installez-le depuis Moteur → Télécharger un moteur, ou choisissez son exécutable.")
            }
            Flow {
                Layout.fillWidth:true;spacing:8
                TButton {objectName:"variantStart";text:qsTr("Nouvelle partie");accent:true
                    enabled:opponentBox.currentIndex===0||!!root.game.enginePath
                    onClicked:{root.clear();root.flipped=opponentBox.currentIndex===1&&colorBox.currentIndex===1
                        root.backend.startVariant(root.names[variantBox.currentIndex],colorBox.currentIndex===0,opponentBox.currentIndex,levelBox.value)}}
                TButton {text:qsTr("Choisir le moteur…");onClicked:engineDialog.open()}
            }
            Label {
                visible:!!root.game.enginePath;Layout.fillWidth:true;elide:Text.ElideMiddle;color:palette.placeholderText
                text:qsTr("Moteur : %1").arg(root.game.enginePath||"")
            }
            Rectangle {Layout.fillWidth:true;height:1;color:palette.mid;visible:!!root.game.active}
            RowLayout {
                visible:!!root.game.active;spacing:12
                Label {font.bold:true;text:root.game.title||""}
                Label {
                    visible:root.game.variant==="3check"
                    text:qsTr("Échecs restants : blancs %1, noirs %2").arg((root.game.checksLeft||[])[0]).arg((root.game.checksLeft||[])[1])
                }
            }
            Label {
                objectName:"variantStatus";visible:!!root.game.active;Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize: Math.round(16 * controller.preferences.textScale)
                text:root.game.result?root.game.result+" — "+root.game.reason
                     :root.game.thinking?qsTr("Fairy-Stockfish réfléchit…")
                     :root.game.whiteToMove?qsTr("Trait aux blancs"):qsTr("Trait aux noirs")
            }
            ScrollView {
                visible:!!root.game.active;Layout.fillWidth:true;Layout.fillHeight:true;clip:true
                Label {
                    objectName:"variantMoves";width:parent.width;wrapMode:Text.WordWrap
                    text:{
                        const moves=root.game.moves||[];var out=[]
                        for(var i=0;i<moves.length;++i)out.push((i%2===0?(i/2+1)+". ":"")+moves[i])
                        return out.join(" ")
                    }
                }
            }
            Item {visible:!root.game.active;Layout.fillHeight:true}
            Flow {
                visible:!!root.game.active;Layout.fillWidth:true;spacing:8
                TButton {objectName:"variantBack";text:qsTr("Reprendre le coup");enabled:(root.game.moves||[]).length>0;onClicked:{root.clear();root.backend.variantTakeBack()}}
                TButton {text:qsTr("Retourner");onClicked:root.flipped=!root.flipped}
                TButton {text:qsTr("Exporter en PGN…");onClicked:exportDialog.open()}
            }
        }
    }
    }
    onClosed:backend.stopVariant()
}

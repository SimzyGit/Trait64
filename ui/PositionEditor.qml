import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    property var backend
    property var pieces: []
    property string brush: "wP"
    property bool flipped: false
    title: qsTr("Éditeur de position")
    anchors.centerIn: parent
    width: Math.min(780,parent ? parent.width-24 : 780)
    height: Math.min(650,parent ? parent.height-24 : 650)
    modal:true
    standardButtons: Dialog.Cancel
    function loadFen(fen) {
        var fields=fen.split(" "), ranks=fields[0].split("/"), array=[]
        for(var r=7;r>=0;r--)for(var i=0;i<ranks[r].length;i++){
            var c=ranks[r][i], n=Number(c)
            if(n>0){for(var k=0;k<n;k++)array.push("")}
            else array.push((c===c.toUpperCase()?"w":"b")+c.toUpperCase())
        }
        pieces=array;side.currentIndex=fields[1]==="b"?1:0;castles.text=fields[2]||"-";ep.text=fields[3]||"-";half.value=Number(fields[4])||0;full.value=Number(fields[5])||1
    }
    function fen() {
        var rows=[]
        for(var r=7;r>=0;r--){var row="",empty=0;for(var c=0;c<8;c++){var p=pieces[r*8+c];if(!p){empty++;continue}if(empty){row+=empty;empty=0}row+=p[0]==="w"?p[1]:p[1].toLowerCase()}if(empty)row+=empty;rows.push(row)}
        return rows.join("/")+" "+(side.currentIndex===0?"w":"b")+" "+(castles.text||"-")+" "+(ep.text||"-")+" "+half.value+" "+full.value
    }
    property string toOpen:"" // une position à reprendre plutôt que celle de l'échiquier
    onOpened:{loadFen(toOpen||backend.state.fen);toOpen="";variant.checked=backend.state.chess960}
    Connections {target:root.backend;function onShowAnalysis(){if(root.visible)root.close()}}
    readonly property bool narrow:width<620 // téléphone : l'échiquier au-dessus des réglages
    GridLayout {
        anchors.fill:parent;columnSpacing:18;rowSpacing:10;columns:root.narrow?1:2
        ColumnLayout {
            Layout.fillWidth:true;Layout.fillHeight:!root.narrow
            Item {Layout.fillWidth:true;Layout.fillHeight:!root.narrow;Layout.preferredHeight:root.narrow?Math.min(root.availableWidth,root.availableHeight*.45):-1
                Grid {anchors.centerIn:parent;width:Math.min(parent.width,parent.height);height:width;columns:8
                    Repeater {model:64
                        delegate:Rectangle {
                            required property int index
                            property int sq:root.flipped?Math.floor(index/8)*8+7-index%8:(7-Math.floor(index/8))*8+index%8
                            width:parent.width/8;height:width
                            color:(Math.floor(index/8)+index%8)%2===0?root.backend.preferences.boardLight:root.backend.preferences.boardDark
                            Piece {anchors.fill:parent;anchors.margins:2;code:root.pieces[parent.sq]||"";pieceStyle:root.backend.preferences.pieceStyle;customPath:root.backend.preferences.customPiecePath}
                            MouseArea {anchors.fill:parent;acceptedButtons:Qt.LeftButton|Qt.RightButton;onPressed:function(mouse){var list=root.pieces.slice();list[parent.sq]=mouse.button===Qt.RightButton?"":root.brush;root.pieces=list}}
                        }
                    }
                }
            }
            Flow {Layout.fillWidth:true;spacing:6
                TButton {text:qsTr("Initiale");onClicked:root.loadFen("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1")}
                TButton {text:qsTr("Vider");onClicked:{var empty=[];for(var i=0;i<64;i++)empty.push("");root.pieces=empty;castles.text="-";ep.text="-"}}
                TButton {text:qsTr("Retourner");onClicked:root.flipped=!root.flipped}
            }
        }
        ScrollView {id:editorScroll;Layout.fillWidth:root.narrow;Layout.preferredWidth:root.narrow?-1:Math.min(root.width*.48,Math.max(244,244*controller.preferences.fontScale*controller.preferences.uiScale));Layout.fillHeight:true;contentWidth:availableWidth;clip:true
            ColumnLayout {width:editorScroll.availableWidth;spacing:12
                Label {text:qsTr("Pièce à placer");font.bold:true}
                GridLayout {columns:6;rowSpacing:3;columnSpacing:1
                    Repeater {model:["wK","wQ","wR","wB","wN","wP","bK","bQ","bR","bB","bN","bP"]
                        delegate:Button {required property string modelData;Layout.preferredWidth:38;Layout.preferredHeight:42
                            background:Rectangle {color:root.brush===modelData?root.backend.preferences.boardHighlight:root.backend.preferences.panel;radius:4}
                            contentItem:Piece {code:modelData;pieceStyle:root.backend.preferences.pieceStyle;customPath:root.backend.preferences.customPiecePath}
                            onClicked:root.brush=modelData;Accessible.name:modelData
                        }
                    }
                }
                TButton {text:qsTr("Gomme (ou clic droit)");onClicked:root.brush="";Layout.fillWidth:true}
                TComboBox {id:side;model:["Trait aux Blancs","Trait aux Noirs"];Layout.fillWidth:true}
                TCheckBox {id:variant;text:qsTr("Règles Chess960")}
                Label {text:qsTr("Roques : KQkq ou lettres des tours (960)");font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale);wrapMode:Text.WordWrap;Layout.fillWidth:true}
                TTextField {id:castles;Layout.fillWidth:true;maximumLength:4;selectByMouse:true}
                Label {text:qsTr("Case en passant (ou -)");font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                TTextField {id:ep;Layout.fillWidth:true;maximumLength:2}
                Label {text:qsTr("Demi-coups sans prise ni pion");Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                TSpinBox {id:half;from:0;to:255;editable:true;Layout.fillWidth:true}
                Label {text:qsTr("Numéro du coup");font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                TSpinBox {id:full;from:1;to:32000;value:1;editable:true;Layout.fillWidth:true}
                // Un diagramme d'une capture d'écran ou d'un livre numérisé : la position lue
                // remplit l'éditeur, à vérifier avant de créer l'étude.
                RowLayout {Layout.fillWidth:true;spacing:6
                    TButton {objectName:"readDiagramFile";text:qsTr("Lire une image…");Layout.fillWidth:true;onClicked:diagramFile.open()}
                    TButton {objectName:"pasteDiagram";text:qsTr("Coller une image");Layout.fillWidth:true
                        onClicked:{var f=root.backend.pasteDiagramImage();if(f)root.loadFen(f)}}
                }
                TButton {text:qsTr("Créer l’étude");accent:true;Layout.fillWidth:true;onClicked:root.backend.setPosition(root.fen(),variant.checked)}
            }
        }
    }
    Native.FileDialog {id:diagramFile;title:qsTr("Image d’un diagramme");nameFilters:[qsTr("Images (*.png *.jpg *.jpeg *.webp *.bmp)")]
        onAccepted:{var f=root.backend.readDiagramImage(selectedFile.toString());if(f)root.loadFen(f)}}
}

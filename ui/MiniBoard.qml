// SPDX-License-Identifier: AGPL-3.0-or-later
// Un échiquier en vignette, tiré d'une FEN : pas de coups, pas de sélection, les couleurs
// et les pièces de l'apparence choisie. La dernière case jouée est marquée.
import QtQuick
Item {
    id:root
    property string fen
    property string lastMove // « e2e4 »
    property bool flipped:false
    property var prefs:controller.preferences
    property real pieceOpacity:1
    property var marks:({}) // case → couleur, « e4 » : « #2e7d32 »
    property bool interactive:false
    property var arrows:[] // plusieurs à la fois : [{move, color}]
    property string arrow // un coup à montrer sans le jouer, « e2e4 »
    signal squareClicked(string square)
    readonly property real cell:width/8
    // La partie « pièces » de la FEN, case par case de a8 à h1.
    readonly property var cells:{
        var rows=(fen||"").split(" ")[0].split("/"),out=[]
        for(var r=0;r<8;++r){var row=rows[r]||"8"
            for(var i=0;i<row.length;++i){var c=row[i]
                if(c>="1"&&c<="8"){for(var k=0;k<Number(c);++k)out.push("")}
                else out.push((c===c.toUpperCase()?"w":"b")+c.toUpperCase())}}
        while(out.length<64)out.push("")
        return out.slice(0,64)
    }
    function squareName(index){return "abcdefgh"[index%8]+(8-Math.floor(index/8))}
    implicitWidth:160;implicitHeight:width
    // Une vignette se regarde ; celle où l'on répond se joue aussi au clavier.
    readonly property BoardKeys keys:BoardKeys {flipped:root.flipped;onChosen:square=>root.squareClicked(square)}
    activeFocusOnTab:interactive
    Accessible.role:interactive?Accessible.Table:Accessible.Graphic
    Accessible.name:activeFocus?keys.told(cells[keys.cursor^56]):qsTr("Échiquier")
    Accessible.description:interactive?keys.help:""
    Keys.onShortcutOverride:event=>event.accepted=interactive&&keys.wants(event.key)
    Keys.onPressed:event=>{if(interactive)keys.press(event)}
    // Le strict nécessaire : une page montre des dizaines de vignettes, et soixante-quatre
    // pièces et zones de clic par échiquier, vides pour la plupart, se sentaient à l'ouverture.
    readonly property var placed:{var out=[];for(var i=0;i<64;++i)if(cells[i])out.push(i);return out}
    component Square:Item {
        property int square // index de la FEN, retourné si l'on regarde du côté des Noirs
        readonly property int place:root.flipped?63-square:square
        visible:square>=0
        x:(place%8)*root.cell;y:Math.floor(place/8)*root.cell;width:root.cell;height:root.cell
    }
    function squareAt(name){return /^[a-h][1-8]$/.test(name)?"abcdefgh".indexOf(name[0])+8*(8-Number(name[1])):-1}
    Rectangle {width:root.cell*8;height:width;color:root.prefs.boardLight}
    Repeater {
        model:32
        Rectangle {
            required property int index
            readonly property int row:Math.floor(index/4)
            x:(2*(index%4)+1-row%2)*root.cell;y:row*root.cell;width:root.cell;height:root.cell
            color:root.prefs.boardDark
        }
    }
    Repeater {
        model:root.lastMove.length>=4?2:0
        Square {
            required property int index
            square:root.squareAt(root.lastMove.slice(2*index,2*index+2))
            Rectangle {anchors.fill:parent;color:root.prefs.boardHighlight;opacity:.5}
        }
    }
    Repeater {
        model:Object.keys(root.marks)
        Square {
            required property string modelData
            square:root.squareAt(modelData)
            Rectangle {anchors.fill:parent;color:root.marks[modelData]||"transparent";opacity:.6}
        }
    }
    Repeater {
        model:root.placed.length
        Square {
            required property int index
            square:index<root.placed.length?root.placed[index]:0
            Piece {anchors.fill:parent;anchors.margins:root.cell*.04;code:root.cells[parent.square];opacity:root.pieceOpacity
                pieceStyle:root.prefs.pieceStyle==="unicode"?"cburnett":root.prefs.pieceStyle;customPath:root.prefs.customPiecePath}
        }
    }
    Repeater {
        model:root.interactive?64:0
        Square {
            required property int index
            square:index
            MouseArea {anchors.fill:parent;cursorShape:Qt.PointingHandCursor
                Accessible.role:Accessible.Button;Accessible.name:root.squareName(parent.square)
                onClicked:root.squareClicked(root.squareName(parent.square))}
        }
    }
    Rectangle {
        readonly property int place:root.flipped?root.keys.cursor^7:root.keys.cursor^56
        objectName:"miniCursor";visible:root.activeFocus&&root.interactive
        x:(place%8)*root.cell;y:Math.floor(place/8)*root.cell;width:root.cell;height:root.cell
        color:"transparent";border.color:root.prefs.accentColor||"#3d7be0";border.width:Math.max(3,root.cell*.07)
    }
    // Un Loader : la plupart des vignettes n'ont pas de flèche, et une page en montre des dizaines.
    Loader {
        anchors.fill:parent;active:root.arrow.length>=4||root.arrows.length>0
        sourceComponent:Canvas {
            readonly property string shown:root.arrow+JSON.stringify(root.arrows)+root.flipped+root.cell
            onShownChanged:requestPaint()
            onPaint:{
                var ctx=getContext("2d");ctx.reset()
                var c=root.cell,f=root.flipped
                function x(s){var i="abcdefgh".indexOf(s);return ((f?7-i:i)+.5)*c}
                function y(s){return ((f?Number(s)-1:8-Number(s))+.5)*c}
                root.arrows.forEach(function(one){draw(one.move,one.color)})
                if(root.arrow.length>=4)draw(root.arrow,"#599c46")
                function draw(a,color){
                var x1=x(a[0]),y1=y(a[1]),x2=x(a[2]),y2=y(a[3]),angle=Math.atan2(y2-y1,x2-x1),head=c*.36
                ctx.strokeStyle=ctx.fillStyle=color;ctx.globalAlpha=.82;ctx.lineWidth=c*.14;ctx.lineCap="round"
                ctx.beginPath();ctx.moveTo(x1,y1);ctx.lineTo(x2-head*.45*Math.cos(angle),y2-head*.45*Math.sin(angle));ctx.stroke()
                ctx.beginPath();ctx.moveTo(x2,y2);ctx.lineTo(x2-head*Math.cos(angle-.5),y2-head*Math.sin(angle-.5));ctx.lineTo(x2-head*Math.cos(angle+.5),y2-head*Math.sin(angle+.5));ctx.closePath();ctx.fill()
                }
            }
        }
    }
}

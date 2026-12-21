// SPDX-License-Identifier: AGPL-3.0-or-later
// Calcul de tête : « Visualisation » montre une position et une suite de coups écrite, puis
// demande ce qui se trouve sur une case à l'arrivée ; « Plan » propose trois idées pour une
// position calme, décrites en mots, et la suite du puzzle dit laquelle était juste.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id:root
    property var backend
    property int mode:0 // 0 visualisation, 1 plan
    property int level:1
    property var quiz:({})
    property string picked:"" // réponse donnée, vide tant qu'on cherche
    property int score:0
    property int asked:0
    title:qsTr("Calcul de tête")
    anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
    width:Math.min(760,parent.width-32);height:Math.min(640,parent.height-32)
    readonly property var pieces:[["wK","wQ","wR","wB","wN","wP"],["bK","bQ","bR","bB","bN","bP"]]
    readonly property string glyphs:"KQRBNP"
    function pieceName(code){
        if(!code)return qsTr("case vide")
        const names=[qsTr("roi"),qsTr("dame"),qsTr("tour"),qsTr("fou"),qsTr("cavalier"),qsTr("pion")]
        return names[glyphs.indexOf(code[1])]+" "+(code[0]==="w"?qsTr("blanc"):qsTr("noir"))
    }
    function next(){
        picked=""
        quiz=mode===0?backend.visualisationQuiz(level):backend.planQuiz()
    }
    function answer(value){
        if(picked!==""||!quiz.fen)return
        picked=String(value)
        asked++
        if(String(quiz.answer)===picked)score++
    }
    // La suite de coups numérotée comme dans un livre : « 23… Cf4 24.Dxf4 ».
    function moveText(){
        if(!quiz.moves)return ""
        var out=[],n=quiz.firstMove,white=quiz.whiteFirst
        for(var i=0;i<quiz.moves.length;++i){
            if(white)out.push(n+". "+quiz.moves[i])
            else out.push((i===0?n+"… ":"")+quiz.moves[i])
            if(!white)n++
            white=!white
        }
        return out.join(" ")
    }
    onAboutToShow:{score=0;asked=0;quiz={};picked=""}
    ColumnLayout {
        anchors.fill:parent;spacing:10
        RowLayout {
            Layout.fillWidth:true;spacing:8
            TButton {objectName:"mindVisual";text:qsTr("Visualisation");accent:root.mode===0;onClicked:{root.mode=0;root.score=0;root.asked=0;root.next()}}
            TButton {objectName:"mindPlan";text:qsTr("Trouver le plan");accent:root.mode===1;onClicked:{root.mode=1;root.score=0;root.asked=0;root.next()}}
            Item {Layout.fillWidth:true}
            Label {visible:root.mode===0;text:qsTr("Niveau")}
            TComboBox {visible:root.mode===0;objectName:"mindLevel";model:[qsTr("2 demi-coups"),qsTr("4 demi-coups"),qsTr("6 demi-coups")]
                currentIndex:root.level-1;onActivated:{root.level=currentIndex+1;root.next()}}
            Label {text:qsTr("%1 / %2").arg(root.score).arg(root.asked);font.bold:true}
        }
        Label {
            visible:!root.quiz.fen;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:palette.placeholderText
            text:qsTr("Visualisation : lisez la suite de coups sans bouger les pièces, puis dites ce qui se trouve sur la case demandée. Trouver le plan : choisissez la bonne idée parmi trois.")
        }
        Item {visible:!root.quiz.fen;Layout.fillHeight:true}
        RowLayout {
            visible:!!root.quiz.fen;Layout.fillWidth:true;Layout.fillHeight:true;spacing:16
            MiniBoard {
                objectName:"mindBoard";Layout.preferredWidth:Math.min(320,root.width*0.42);Layout.preferredHeight:Layout.preferredWidth
                Layout.alignment:Qt.AlignTop;fen:root.quiz.fen||"";flipped:!!root.quiz.flipped
            }
            ColumnLayout {
                Layout.fillWidth:true;Layout.fillHeight:true;spacing:10
                // Visualisation
                Label {visible:root.mode===0;Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:17;text:root.moveText()}
                Label {visible:root.mode===0;Layout.fillWidth:true;wrapMode:Text.WordWrap;font.bold:true
                       text:qsTr("Après ces coups, qu’y a-t-il en %1 ?").arg(root.quiz.square||"")}
                GridLayout {
                    visible:root.mode===0;columns:6;columnSpacing:6;rowSpacing:6
                    Repeater {
                        model:12
                        TButton {
                            required property int index
                            readonly property string code:root.pieces[Math.floor(index/6)][index%6]
                            objectName:"mindPiece"+code;implicitWidth:48;implicitHeight:48
                            contentItem:Piece {code:parent.code;width:36;height:36}
                            enabled:root.picked==="";Accessible.name:root.pieceName(code)
                            onClicked:root.answer(code)
                        }
                    }
                }
                TButton {visible:root.mode===0;objectName:"mindEmpty";text:qsTr("Case vide");enabled:root.picked==="";onClicked:root.answer("")}
                // Plan
                Label {visible:root.mode===1;text:qsTr("Quelle est la bonne idée ?");font.bold:true}
                Repeater {
                    model:root.mode===1?(root.quiz.choices||[]):[]
                    TButton {
                        required property var modelData;required property int index
                        objectName:"mindChoice"+index;Layout.fillWidth:true;text:modelData.text
                        enabled:root.picked==="";accent:root.picked!==""&&index===root.quiz.answer
                        onClicked:root.answer(index)
                    }
                }
                Label {
                    objectName:"mindVerdict";visible:root.picked!=="";Layout.fillWidth:true;wrapMode:Text.WordWrap
                    color:String(root.quiz.answer)===root.picked?"#2e7d32":"#c62828"
                    text:(String(root.quiz.answer)===root.picked?qsTr("Juste !"):qsTr("Non."))+" "
                         +(root.mode===0?qsTr("En %1 : %2.").arg(root.quiz.square).arg(root.pieceName(root.quiz.answer))
                                        :qsTr("La suite : %1").arg(root.quiz.line||""))
                }
                Item {Layout.fillHeight:true}
            }
        }
        RowLayout {
            Layout.fillWidth:true
            Item {Layout.fillWidth:true}
            TButton {objectName:"mindNext";text:root.quiz.fen?qsTr("Suivant"):qsTr("Commencer");accent:true;enabled:!root.backend.busy&&(root.picked!==""||!root.quiz.fen);onClicked:root.next()}
        }
    }
}

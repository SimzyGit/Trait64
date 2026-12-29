// SPDX-License-Identifier: AGPL-3.0-or-later
// Calcul de tête : « Visualisation » montre une position et une suite de coups écrite, puis
// demande ce qui se trouve sur une case à l'arrivée ; « Plan » propose trois idées pour une
// position calme, décrites en mots, et la suite du puzzle dit laquelle était juste. Les autres
// exercices (mémoire, défenseurs, partie à l'aveugle, puzzle à distance) ont chacun leur
// fichier et partagent ce cadre : niveau, score, bouton « Suivant ».
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id:root
    property var backend
    property int mode:0 // rang dans `modes`
    property int level:1
    property var quiz:({})
    property string picked:"" // réponse donnée, vide tant qu'on cherche
    property int score:0
    property int asked:0
    readonly property bool narrow:width<620 // téléphone : l'échiquier au-dessus des réponses
    readonly property real boardSize:narrow?Math.min(availableWidth,availableHeight*.46):Math.min(420,(parent.width-32)*0.5,parent.height-222)
    readonly property var modes:[
        {name:qsTr("Visualisation"),help:qsTr("Lisez la suite de coups sans bouger les pièces, puis dites ce qui se trouve sur la case demandée."),levels:[qsTr("2 demi-coups"),qsTr("4 demi-coups"),qsTr("6 demi-coups")]},
        {name:qsTr("Trouver le plan"),help:qsTr("Choisissez la bonne idée parmi trois."),levels:[]},
        {name:qsTr("Mémoire"),help:qsTr("Une position reste quelques secondes à l’écran ; reposez ensuite ses pièces."),levels:[qsTr("10 pièces au plus"),qsTr("18 pièces au plus"),qsTr("Échiquier plein")],page:"MindMemory.qml"},
        {name:qsTr("Qui défend quoi"),help:qsTr("Désignez les pièces sans défense, en prise, ou celles qui protègent une case."),levels:[],page:"MindDefence.qml"},
        {name:qsTr("Partie à l’aveugle"),help:qsTr("Suivez une partie pendant que les pièces s’effacent ; une question revient tous les dix demi-coups."),levels:[qsTr("Effacement lent"),qsTr("Effacement moyen"),qsTr("Effacement rapide")],page:"MindFollow.qml"},
        {name:qsTr("Puzzle à distance"),help:qsTr("Vous voyez la position d’avant et les coups écrits qui mènent au puzzle ; tapez la solution."),levels:[qsTr("2 demi-coups"),qsTr("4 demi-coups"),qsTr("6 demi-coups")],page:"MindSteps.qml"},
        {name:qsTr("Juger la position"),help:qsTr("Dites qui est mieux, et de combien ; le moteur donne ensuite son avis."),levels:[],page:"MindJudge.qml"},
        {name:qsTr("Tactique ou coup calme ?"),help:qsTr("Parfois il y a un coup gagnant, parfois rien. Jouez-le sur l’échiquier, ou dites qu’il n’y a rien à trouver."),levels:[],page:"MindCalm.qml"},
        {name:qsTr("Intuition"),help:qsTr("Deux coups, dix secondes : lequel gagne ? Répondez avant de calculer."),levels:[],page:"MindIntuition.qml"},
        {name:qsTr("Trouver la menace"),help:qsTr("C’est à vous de jouer, mais que prépare l’adversaire ? Douze secondes pour montrer son coup le plus fort."),levels:[],page:"MindThreat.qml"},
        {name:qsTr("Gaffe ou bon coup ?"),help:qsTr("Un coup de vos propres parties : bon, ou à regretter ? Jugez avant de voir l’avis du moteur."),levels:[],page:"MindBlunder.qml"}]
    readonly property var drill:page.item // l'exercice de la page chargée, null pour les deux premiers
    readonly property bool started:drill?drill.ready:!!quiz.fen
    // Un mode par son fichier, pour la séance du jour.
    function openMode(page){open();choose(modes.findIndex(m=>m.page===page))}
    function choose(index){mode=index;score=0;asked=0;quiz={};picked="";if(drill)drill.quiz={};next()}
    function judged(success){asked++;score+=Number(success)} // un demi-point pour une réponse voisine
    title:qsTr("Calcul de tête")
    anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
    width:Math.min(840,parent.width-32);height:Math.min(640,parent.height-32)
    readonly property var pieces:[["wK","wQ","wR","wB","wN","wP"],["bK","bQ","bR","bB","bN","bP"]]
    readonly property string glyphs:"KQRBNP"
    function pieceName(code){
        if(!code)return qsTr("case vide")
        const names=[qsTr("roi"),qsTr("dame"),qsTr("tour"),qsTr("fou"),qsTr("cavalier"),qsTr("pion")]
        return names[glyphs.indexOf(code[1])]+" "+(code[0]==="w"?qsTr("blanc"):qsTr("noir"))
    }
    function next(){
        picked=""
        if(drill){drill.next();return}
        quiz=mode===0?backend.visualisationQuiz(level):backend.planQuiz()
    }
    function answer(value){
        if(picked!==""||!quiz.fen)return
        picked=String(value)
        judged(String(quiz.answer)===picked)
    }
    // La suite de coups numérotée comme dans un livre : « 23… Cf4 24.Dxf4 ».
    function moveText(quiz){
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
            TComboBox {objectName:"mindMode";Layout.fillWidth:true;Layout.preferredWidth:220;Layout.maximumWidth:220;model:root.modes.map(m=>m.name);currentIndex:root.mode;onActivated:root.choose(currentIndex)}
            Item {Layout.fillWidth:true}
            TComboBox {visible:model.length>0;objectName:"mindLevel";Layout.fillWidth:true;Layout.preferredWidth:170;Layout.maximumWidth:170;model:root.modes[root.mode].levels
                currentIndex:root.level-1;onActivated:{root.level=currentIndex+1;root.next()}}
            Label {text:qsTr("%1 / %2").arg(root.score%1?Math.floor(root.score)+"½":root.score).arg(root.asked);font.bold:true}
        }
        Label {
            visible:!root.started;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:palette.placeholderText
            text:root.modes[root.mode].help
        }
        Item {visible:!root.started&&!root.drill;Layout.fillHeight:true}
        Loader {
            id:page;objectName:"mindPage";visible:!!item&&root.started;Layout.fillWidth:true;Layout.fillHeight:true
            source:root.modes[root.mode].page||""
            onLoaded:item.host=root
        }
        Item {visible:!root.started&&!!root.drill;Layout.fillHeight:true}
        GridLayout {
            visible:!!root.quiz.fen;Layout.fillWidth:true;Layout.fillHeight:true;columnSpacing:16;rowSpacing:10;columns:root.narrow?1:2
            MiniBoard {
                objectName:"mindBoard";Layout.preferredWidth:root.boardSize;Layout.preferredHeight:Layout.preferredWidth
                Layout.alignment:Qt.AlignTop;fen:root.quiz.fen||"";flipped:!!root.quiz.flipped
            }
            ColumnLayout {
                Layout.fillWidth:true;Layout.fillHeight:true;spacing:10
                // Visualisation
                Label {visible:root.mode===0;Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:17;text:root.moveText(root.quiz)}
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
            TButton {objectName:"mindNext";text:root.started?qsTr("Suivant"):qsTr("Commencer");accent:true
                enabled:!root.backend.busy&&(!root.started||(root.drill?root.drill.answered:root.picked!==""));onClicked:root.next()}
        }
    }
}

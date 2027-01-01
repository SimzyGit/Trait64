// SPDX-License-Identifier: AGPL-3.0-or-later
// Exercice de coordonnées : une case est nommée, on la clique sur un échiquier nu. Trente
// secondes, autant de cases que possible. Les repères du bord sont masqués pendant la
// série : c'est justement eux qu'on apprend à ne plus chercher.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id:root
    property bool blackSide:false
    property bool running:false
    property string target:""
    property int score:0
    property int errors:0
    property int best:controller.preferences.coordinatesBest||0
    property int remaining:30
    property string missed:""
    property var stats:({})        // toutes les séries, case par case
    property var series:({})       // celle en cours
    property real askedAt:0
    property bool weakest:false
    // De 0 (trouvée vite et sans faute) à 1 (à travailler) ; -1 tant qu'on n'en sait rien.
    function weakness(name){
        var s=stats[name];if(!s||!s.n)return -1
        return Math.min(1,.6*Math.min(1,s.errors/s.n)+.4*Math.max(0,Math.min(1,(s.ms/s.n-700)/2500)))
    }
    function heat(name){
        var w=weakness(name);if(w<0)return "transparent"
        return Qt.hsla((1-w)*.33,.62,.45,.72)
    }
    function note(name,wrong){
        var s=series[name]||{n:0,errors:0,ms:0},now=Date.now()
        if(wrong)s.errors++;else{s.n++;s.ms+=Math.min(8000,now-askedAt);askedAt=now}
        series[name]=s
    }
    title:qsTr("Coordonnées")
    anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
    width:Math.min(560,parent.width-32);height:Math.min(680,parent.height-32)
    function squareName(index){var d=blackSide?63-index:index;return "abcdefgh"[d%8]+(8-Math.floor(d/8))}
    function next(){var name
        // Les cases faibles : tirées parmi les seize plus lentes ou plus fautives.
        if(weakest&&weak.length>1){do{name=weak[Math.floor(Math.random()*weak.length)]}while(name===target);target=name;return}
        do{name="abcdefgh"[Math.floor(Math.random()*8)]+(1+Math.floor(Math.random()*8))}while(name===target);target=name}
    function start(){score=0;errors=0;remaining=30;missed="";series=({});askedAt=Date.now();running=true;next()}
    function stop(){running=false;controller.saveCoordinates(series);stats=controller.coordinateStats();if(score>best){best=score;controller.setPreference("coordinatesBest",score)}}
    // Vrai si la case cliquée était la bonne.
    function answer(name){
        if(!running)return false
        if(name===target){note(name,false);score++;missed="";next();return true}
        note(target,true);errors++;missed=name;return false
    }
    onOpened:stats=controller.coordinateStats()
    onClosed:if(running)stop()
    readonly property var weak:{
        var names=Object.keys(stats).filter(function(n){return weakness(n)>=0})
        names.sort(function(a,b){return weakness(b)-weakness(a)})
        return names.slice(0,16)
    }
    Timer {interval:1000;repeat:true;running:root.running;onTriggered:{if(--root.remaining<=0)root.stop()}}
    ColumnLayout {
        anchors.fill:parent;spacing:10
        RowLayout {
            Layout.fillWidth:true;spacing:12
            Label {
                objectName:"coordinateTarget";Layout.fillWidth:true
                text:root.running?root.target:(root.score+root.errors>0?controller.counted(qsTr("%1 case(s) trouvée(s), %2 erreur(s)").arg(root.score).arg(root.errors)):qsTr("Cliquez la case demandée, le plus vite possible."))
                font.pixelSize:root.running?34:15;font.weight:root.running?Font.Bold:Font.Normal;wrapMode:Text.WordWrap
            }
            Label {visible:root.running;text:root.remaining+" s · "+root.score;font.pixelSize: Math.round(18 * controller.preferences.textScale);color:root.appearance.muted}
        }
        Item {
            Layout.fillWidth:true;Layout.fillHeight:true
            Grid {
                id:grid;anchors.centerIn:parent;columns:8
                readonly property real cell:Math.floor(Math.min(parent.width,parent.height)/8)
                Repeater {
                    model:64
                    Rectangle {
                        required property int index
                        readonly property string name:root.squareName(index)
                        width:grid.cell;height:grid.cell
                        color:root.missed===name?controller.preferences.bad:((Math.floor(index/8)+index%8)%2===0?root.appearance.boardLight:root.appearance.boardDark)
                        Accessible.role:Accessible.Button;Accessible.name:root.running?qsTr("Case de l’échiquier"):name
                        // Hors série, les noms sont là pour se repérer avant de commencer.
                        Rectangle {anchors.fill:parent;visible:!root.running;color:root.running?"transparent":root.heat(parent.name)}
                        Label {anchors.centerIn:parent;visible:!root.running;text:parent.name;opacity:.55;color:"#1d2125";font.pixelSize:Math.max(9,grid.cell*.22)}
                        MouseArea {anchors.fill:parent;onClicked:root.answer(parent.name)}
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth:true;spacing:8
            TButton {objectName:"coordinateStart";Layout.fillWidth:true;Layout.maximumWidth:implicitWidth;text:root.running?qsTr("Arrêter"):qsTr("Commencer (30 s)");accent:!root.running;onClicked:root.running?root.stop():root.start()}
            TButton {Layout.fillWidth:true;Layout.maximumWidth:implicitWidth;text:root.blackSide?qsTr("Vu des Noirs"):qsTr("Vu des Blancs");enabled:!root.running;onClicked:root.blackSide=!root.blackSide}
            TCheckBox {objectName:"coordinateWeakest";visible:root.weak.length>=8;enabled:!root.running;text:qsTr("Mes cases faibles");checked:root.weakest;onToggled:root.weakest=checked
                ToolTip.visible:hovered;ToolTip.text:qsTr("Vert : trouvée vite et sans faute. Rouge : à travailler.")}
            Item {Layout.fillWidth:true}
            Label {visible:root.best>0;text:qsTr("Meilleure série : %1").arg(root.best);color:root.appearance.muted}
        }
    }
}

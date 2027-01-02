// SPDX-License-Identifier: AGPL-3.0-or-later
// Le panneau du moteur : réglages rapides, désaccords, lignes étudiées.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Chances.js" as Chances

Item {
    // La fenêtre : ses couleurs, ses fonctions, et par `parts` ses boîtes de dialogue.
    required property var win
    ColumnLayout {anchors.fill:parent;anchors.margins:6;spacing:4
        // L'état du moteur passe au-dessus des boutons quand le panneau est
        // étroit : sur une seule rangée, les boutons le recouvraient.
        GridLayout {id:engineHeader;Layout.fillWidth:true;readonly property bool narrow:width<420*win.textScale;columnSpacing:6;rowSpacing:2
            columns:engineStatusLabel.implicitWidth+engineControls.implicitWidth+6>width?1:2
            Label {id:engineStatusLabel;visible:text!=="";text:win.systemText(controller.engineStatus)+(controller.state.opening?" · "+controller.state.opening:"");elide:Text.ElideRight;Layout.fillWidth:true;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)}
            RowLayout {id:engineControls;spacing:6;Layout.alignment:Qt.AlignRight
                // Sans moteur configuré, « Analyser » ne mène nulle part et rien
                // ne dit où en choisir un : premier mur venu pour qui découvre.
                TButton {visible:!controller.preferences.enginePath;text:qsTr("Choisir un moteur…");accent:true
                    // D'abord chercher : la plupart du temps Stockfish est déjà là.
                    onClicked:{if(controller.useDetectedEngine()==="")win.parts.settingsDialog.open()}
                    ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Stockfish depuis votre distribution, ou un moteur du catalogue dans Moteur → Télécharger un moteur.")}
                TButton {objectName:"chooseEngine";visible:!!controller.preferences.enginePath&&!engineHeader.narrow;text:qsTr("Moteur");enabled:!controller.state.training&&!controller.state.playing
                    onClicked:engineMenu.popup(engineHeader,mapToItem(engineHeader,0,height+2))
                    ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Choisir le moteur qui analyse la position.")}
                // Le nombre de lignes, comme les boutons − / + de ChessBase.
                RowLayout {visible:!!controller.preferences.enginePath;spacing:0
                    TButton {objectName:"fewerLines";text:"−";flat:true;implicitWidth:26;visible:!engineHeader.narrow;enabled:controller.preferences.multiPV>1
                        onClicked:controller.setEngineLines(controller.preferences.multiPV-1)
                        Accessible.name:qsTr("Une ligne de moins")}
                    // Un clic propose les nombres courants, la molette ajuste d'une ligne.
                    Label {objectName:"engineLineCount";text:controller.preferences.multiPV===1?qsTr("1 ligne"):qsTr("%1 lignes").arg(controller.preferences.multiPV);color:win.muted
                        font.pixelSize:Math.round(11*win.textScale);Layout.minimumWidth:Math.round(52*win.textScale);horizontalAlignment:Text.AlignHCenter
                        ToolTip.visible:countHover.hovered&&!linesMenu.visible;ToolTip.text:qsTr("Lignes du moteur (1 à 100). Plus de lignes coûtent de la profondeur.")
                        HoverHandler {id:countHover;cursorShape:Qt.PointingHandCursor}
                        TapHandler {onTapped:linesMenu.popup()}
                        WheelHandler {onWheel:function(event){controller.setEngineLines(controller.preferences.multiPV+(event.angleDelta.y>0?1:-1))}}
                        Menu {id:linesMenu
                            Repeater {model:[1,3,5,10,20,50,100]
                                MenuItem {required property int modelData;text:modelData===1?qsTr("1 ligne"):qsTr("%1 lignes").arg(modelData)
                                    checkable:true;checked:controller.preferences.multiPV===modelData;onTriggered:controller.setEngineLines(modelData)}}
                            MenuSeparator {}
                            MenuItem {text:qsTr("Choisir les coups à étudier…");enabled:!controller.state.training&&!controller.state.playing;onTriggered:win.parts.movePicker.open()}
                            MenuItem {text:qsTr("Analyse profonde…");onTriggered:win.parts.deepDialog.open()}
                            MenuItem {visible:engineHeader.narrow;height:visible?implicitHeight:0;text:qsTr("Changer de moteur…");enabled:!controller.state.training&&!controller.state.playing
                                onTriggered:engineMenu.popup(engineHeader)}
                            // Panneau étroit : le nuage et la menace quittent la rangée pour ce menu.
                            MenuSeparator {visible:engineHeader.narrow;height:visible?implicitHeight:0}
                            MenuItem {visible:engineHeader.narrow;height:visible?implicitHeight:0;text:qsTr("Nuage");checkable:true;checked:!!controller.preferences.cloudEval
                                onTriggered:controller.setPreference("cloudEval",!controller.preferences.cloudEval)}
                            MenuItem {visible:engineHeader.narrow;height:visible?implicitHeight:0;text:qsTr("Menace");checkable:true;checked:!!controller.state.threat
                                enabled:!controller.state.training&&!controller.state.playing;onTriggered:controller.toggleThreat()}}}
                    TButton {objectName:"moreLines";text:"+";flat:true;implicitWidth:26;visible:!engineHeader.narrow;enabled:controller.preferences.multiPV<100
                        onClicked:controller.setEngineLines(controller.preferences.multiPV+1)
                        Accessible.name:qsTr("Une ligne de plus")}
                }
                TButton {objectName:"toggleCloud";visible:!!controller.preferences.enginePath&&!engineHeader.narrow;text:qsTr("Nuage");accent:!!controller.preferences.cloudEval
                    onClicked:controller.setPreference("cloudEval",!controller.preferences.cloudEval)
                    ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Montre aussitôt l’analyse que Lichess garde pour la position, souvent plus profonde. La position est envoyée à Lichess.")}
                TButton {objectName:"toggleThreat";visible:!!controller.preferences.enginePath&&!engineHeader.narrow;text:qsTr("Menace");accent:!!controller.state.threat;enabled:!controller.state.training&&!controller.state.playing;onClicked:controller.toggleThreat();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Ce que jouerait l’adversaire si vous passiez votre tour (touche M).")}
                TButton {objectName:"toggleEngineAnalysis";visible:!!controller.preferences.enginePath;text:controller.state.analysis?qsTr("Arrêter"):qsTr("Analyser");accent:!controller.state.analysis;enabled:!controller.state.training;onClicked:controller.toggleAnalysis()}
            }
        }
        EngineMenu {id:engineMenu;onDepths:win.parts.depthDialog.open();onMore:win.parts.engineCatalog.open();onSettings:win.parts.enginesDialog.open()}
        // Le nuage de Lichess, tant qu'il voit plus loin que le moteur local.
        RowLayout {objectName:"cloudEvalRow";Layout.fillWidth:true;spacing:8
            readonly property var c:controller.cloudEval
            visible:controller.state.analysis&&!!c.eval&&c.depth>((controller.engineLines[0]||{}).fen===controller.engineFen?(controller.engineLines[0].depth||0):0)
            Label {text:"☁ "+(parent.c.eval||"");font.weight:Font.DemiBold;Layout.preferredWidth:Math.round(56*win.textScale);horizontalAlignment:Text.AlignHCenter}
            Label {text:parent.c.line||"";elide:Text.ElideRight;Layout.fillWidth:true}
            Label {text:qsTr("Lichess · d%1").arg(parent.c.depth||0);color:win.muted;font.pixelSize:Math.round(11*win.textScale)}
        }
        // Le second moteur, qui ne parle que s'il n'est pas d'accord.
        Label {objectName:"witnessRow";Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:Math.round(11*win.textScale)
            readonly property var w:(controller.engineLines,controller.witness)
            visible:controller.state.analysis&&!!w.san
            color:w.differs?controller.preferences.caution:win.muted
            text:w.differs?qsTr("%1 n’est pas d’accord : %2, %3 (profondeur %4)").arg(w.name).arg(w.san).arg(w.eval).arg(w.depth)
                :w.otherMove?qsTr("%1 préfère %2, même avis sur la position (%3)").arg(w.name).arg(w.san).arg(w.eval):qsTr("%1 confirme %2 (%3)").arg(w.name).arg(w.san).arg(w.eval)}
        // L'analyse limitée à quelques coups : le dire, et pouvoir en sortir.
        RowLayout {objectName:"limitedAnalysis";Layout.fillWidth:true;spacing:6;visible:controller.searchMoves.length>0
            Label {Layout.fillWidth:true;elide:Text.ElideRight;color:controller.preferences.caution;font.pixelSize:Math.round(11*win.textScale)
                text:controller.counted(qsTr("Analyse limitée à %1 coup(s)").arg(controller.searchMoves.length))}
            TButton {text:qsTr("Changer…");flat:true;onClicked:win.parts.movePicker.open()}
            TButton {objectName:"allMoves";text:qsTr("Tous les coups");flat:true;onClicked:controller.limitAnalysis([])}
        }
        // La difficulté : combien de coups gardent l'essentiel des chances du meilleur.
        Label {objectName:"positionDifficulty";Layout.fillWidth:true;elide:Text.ElideRight;color:kept===1?win.accent:win.muted;font.pixelSize:Math.round(11*win.textScale)
            readonly property var lines:controller.engineLines
            readonly property int kept:Chances.good(lines,!!controller.state.whiteTurn).length
            visible:controller.state.analysis&&kept>0&&lines[0].fen===controller.engineFen
            text:kept===1?qsTr("Un seul bon coup : le suivant perd %1 % de chances de gain.").arg(Math.round(Chances.mover(lines[0],controller.state.whiteTurn)-Chances.mover(lines[1],controller.state.whiteTurn)))
                :kept===lines.length?qsTr("Au moins %1 coups se valent.").arg(kept):qsTr("%1 bons coups.").arg(kept)
            ToolTip.visible:goodHover.hovered;ToolTip.text:qsTr("Un bon coup garde au moins neuf dixièmes des chances de gain du meilleur, à cinq points près. Trois lignes ou plus donnent une idée plus juste.")
            HoverHandler {id:goodHover}}
        ListView {
            Layout.fillWidth:true;Layout.fillHeight:true;visible:controller.state.analysis;clip:true;model:controller.engineLinesModel;spacing:2
            // Dix mises à jour par seconde remplacent tout le modèle : les lignes
            // sont recyclées au lieu d'être recréées à chaque fois.
            reuseItems:true
            delegate:RowLayout {
                required property var modelData
                required property int index
                width:ListView.view.width;spacing:8
                // Une ligne de la position précédente, en attendant les nouvelles.
                opacity:modelData.fen===controller.engineFen?1:.4
                // L'évaluation en pastille, claire si les Blancs sont mieux, sombre sinon, comme
                // sur Lichess : le signe se lit avant le chiffre.
                Rectangle {Layout.preferredWidth:Math.round(56*win.textScale);Layout.preferredHeight:Math.round(20*win.textScale);radius:4
                    readonly property bool black:String(modelData.eval).indexOf("-")===0||String(modelData.eval).indexOf("#-")===0
                    color:black?"#2a2926":"#f4f1ea";border.color:win.line
                    Label {anchors.centerIn:parent;text:modelData.eval;font.weight:Font.DemiBold;color:parent.black?"#f4f1ea":"#2a2926"
                        font.pixelSize:Math.round(12*win.textScale)}}
                // Gain, nulle, perte selon le moteur (vus des Blancs), comme dans
                // Nibbler : une évaluation de +1 ne dit pas si la nulle reste probable.
                Item {objectName:"engineWdl";visible:!!modelData.wdl;Layout.preferredWidth:44;Layout.preferredHeight:8
                    readonly property var w:modelData.wdl||[0,1000,0]
                    Row {anchors.fill:parent
                        Rectangle {width:parent.width*parent.parent.w[0]/1000;height:parent.height;color:"#f4f1ea"}
                        Rectangle {width:parent.width*parent.parent.w[1]/1000;height:parent.height;color:"#9a958b"}
                        Rectangle {width:parent.width*parent.parent.w[2]/1000;height:parent.height;color:"#2a2926"}}
                    Rectangle {anchors.fill:parent;color:"transparent";border.color:win.line;radius:1}
                    HoverHandler {id:wdlHover}
                    ToolTip.visible:wdlHover.hovered;ToolTip.delay:300
                    ToolTip.text:qsTr("Blancs %1 % · nulle %2 % · Noirs %3 % (estimation du moteur)").arg(Math.round(w[0]/10)).arg(Math.round(w[1]/10)).arg(Math.round(w[2]/10))}
                LinePreview {objectName:"engineLine"+index;text:controller.moveLabel(modelData.san);fen:modelData.fen;line:modelData.uci;Layout.fillWidth:true
                    TapHandler {acceptedButtons:Qt.RightButton;onTapped:lineMenu.popup()}
                    Menu {id:lineMenu
                        readonly property string first:String(modelData.uci||"").split(" ")[0]
                        MenuItem {text:qsTr("N’étudier que ce coup");onTriggered:controller.limitAnalysis([lineMenu.first])}
                        MenuItem {text:qsTr("Écarter ce coup");onTriggered:controller.limitAnalysis((controller.searchMoves.length?controller.searchMoves:controller.playableMoves().map(m=>m.uci)).filter(m=>m!==lineMenu.first))}
                        MenuItem {text:qsTr("Choisir les coups à étudier…");onTriggered:win.parts.movePicker.open()}}}
                Label {text:"d"+modelData.depth+" · "+Math.round(Number(modelData.nps)/1000)+" kN/s";color:win.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)}
                TButton {text:"+";flat:true;implicitWidth:24;implicitHeight:22;onClicked:controller.addEngineLine(index);ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Ajouter cette ligne à l’étude")}
            }
        }
        Label {Layout.fillWidth:true;Layout.fillHeight:true;visible:!controller.state.analysis&&!!controller.preferences.enginePath
            verticalAlignment:Text.AlignTop;topPadding:6;wrapMode:Text.Wrap;color:win.muted;font.pixelSize:Math.round(11*win.textScale)
            text:qsTr("« Analyser » lance le moteur sur la position affichée ; il suit chaque coup joué ou parcouru.")}
    }
}

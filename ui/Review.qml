import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    property var backend
    function explain(index) {explanation.rowIndex=index;choice.currentIndex=0;explanation.open()}
    title:qsTr("Bilan de la partie")
    width:Math.min(860,parent?parent.width-24:860)
    height:Math.min(700,parent?parent.height-24:700)
    anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
    readonly property var avoidable:(backend.peers.rows||[]).filter(r=>r.found>=.4).slice(0,4)
        .map(r=>Object.assign({},r,{move:(backend.review.find(x=>x.node===r.node)||{}).move||""})).filter(r=>r.move)
    // Plus instructif encore pour qui regarde : une faute que presque personne n'évite à ce niveau.
    readonly property var treacherous:(backend.peers.rows||[]).filter(r=>r.found<=.15).sort((a,b)=>a.found-b.found).slice(0,4)
        .map(r=>Object.assign({},r,{move:(backend.review.find(x=>x.node===r.node)||{}).move||""})).filter(r=>r.move)
    readonly property bool reviewed:visible&&!backend.reviewState.running&&backend.review.length>0
    onReviewedChanged:if(reviewed)backend.lookMistakes()
    function average(white) {var sum=0,n=0;for(var i=0;i<backend.review.length;i++){var row=backend.review[i];if(row.white===white&&row.lossKnown){sum+=row.loss;n++}}return n?Math.round(sum/n):"—"}
    ScrollView {id:reviewViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
ColumnLayout {width:reviewViewport.availableWidth;height:Math.max(reviewViewport.availableHeight,implicitHeight);
        spacing:12
        GridLayout {Layout.fillWidth:true;columns:root.width<620?2:20;columnSpacing:12
            // Une profondeur visée plutôt qu'un temps : c'est ce que donnent Lichess (vers
            // 22) et les services d'analyse, et ce qui se compare d'une machine à l'autre.
            // Le temps n'est qu'un plafond par position, pour qu'aucune ne bloque le bilan.
            Label {text:qsTr("Moteur");visible:reviewEngine.useful}
            EnginePicker {id:reviewEngine;objectName:"reviewEngine";backend:root.backend;Layout.fillWidth:true;Layout.columnSpan:root.width<620?1:19;Layout.maximumWidth:360;enabled:!root.backend.reviewState.running}
            Label {text:qsTr("Profondeur")}
            TComboBox {id:budget;objectName:"reviewDepthPreset";model:["18 · rapide", "22 · comme Lichess", "26 · approfondi", "30 · maximal"];currentIndex:1;enabled:!root.backend.reviewState.running
                readonly property int depth:[18,22,26,30][currentIndex]}
            TCheckBox {id:twoPasses;Layout.columnSpan:root.width<620?2:1;objectName:"reviewTwoPasses";text:qsTr("Deux passages");checked:true;enabled:!root.backend.reviewState.running
                ToolTip.visible:hovered;ToolTip.text:qsTr("Un passage rapide du début à la fin, puis un passage complet de la fin vers le début : le moteur profite de ce qu’il a appris sur la suite de la partie.")}
            TCheckBox {objectName:"smartReview";Layout.columnSpan:root.width<620?2:1;text:qsTr("Insister où ça bouge");checked:root.backend.preferences.smartReview;enabled:twoPasses.checked&&!root.backend.reviewState.running
                onToggled:root.backend.setPreference("smartReview",checked)
                ToolTip.visible:hovered;ToolTip.text:qsTr("Le second passage cherche plus loin aux moments où l’évaluation change, et moins longtemps quand rien ne se passe ou que la partie est décidée.")}
            TButton {Layout.columnSpan:root.width<620?2:1;text:root.backend.reviewState.running?qsTr("Interrompre"):qsTr("Analyser la partie");accent:true;onClicked:root.backend.reviewState.running?root.backend.cancelReview():root.backend.analyseGame(Math.min(30000,budget.depth*budget.depth*20),twoPasses.checked,budget.depth)}
            Item {visible:root.width>=620;Layout.fillWidth:true}
            Label {Layout.columnSpan:root.width<620?2:1;text:(root.backend.reviewState.running&&root.backend.reviewState.passes>1?(root.backend.reviewState.pass===1?qsTr("Passage 1/2, début → fin · "):qsTr("Passage 2/2, fin → début · ")):"")+root.backend.reviewState.done+" / "+root.backend.reviewState.total}
        }
        ProgressBar {Layout.fillWidth:true;from:0;to:Math.max(1,root.backend.reviewState.total);value:root.backend.reviewState.done}
        Label {objectName:"reviewReachedDepth";visible:root.backend.reviewState.reachedDepth!==undefined;color:palette.placeholderText
               font.pixelSize:Math.round(11*controller.preferences.textScale)
               text:qsTr("Profondeur atteinte : %1 en moyenne").arg(root.backend.reviewState.reachedDepth)}
        Label {text:root.backend.reviewState.error||qsTr("Évaluations du point de vue des Blancs. Cliquez le graphe ou un coup pour revoir la position.");wrapMode:Text.WordWrap;Layout.fillWidth:true;font.pixelSize:Math.round(11*controller.preferences.textScale)}
        EvalGraph {id:reviewGraph;Layout.fillWidth:true;Layout.preferredHeight:155;backend:root.backend}
        TimeGraph {objectName:"timeGraph";Layout.fillWidth:true;Layout.preferredHeight:implicitHeight;backend:root.backend}
        // Ce que l'autre moteur a jugé autrement : le reste de la partie, ils la voient pareil.
        ColumnLayout {objectName:"secondOpinion";Layout.fillWidth:true;spacing:4;visible:!!root.backend.secondOpinion.rows
            readonly property var opinion:root.backend.secondOpinion
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;font.bold:true
                text:(parent.opinion.rows||[]).length===0?qsTr("%1 et %2 jugent tous les coups de la même façon.").arg(parent.opinion.first).arg(parent.opinion.second)
                    :root.backend.counted(qsTr("%1 et %2 ne sont pas d’accord sur %3 coup(s) :").arg(parent.opinion.first).arg(parent.opinion.second).arg(parent.opinion.rows.length))}
            Flow {Layout.fillWidth:true;Layout.preferredWidth:1;spacing:6
                Repeater {model:(root.backend.secondOpinion.rows||[]).slice(0,12)
                    TButton {required property var modelData
                        text:modelData.move+"  "+modelData.firstEval+" / "+modelData.secondEval
                        ToolTip.visible:hovered;ToolTip.text:root.backend.uiText(modelData.firstLabel)+" / "+root.backend.uiText(modelData.secondLabel)
                        onClicked:root.backend.navigate(modelData.node)}}}
        }
        // Les moments clés, à portée de clic : les tournants d'abord, le détail ensuite.
        Flow {objectName:"keyMoments";Layout.fillWidth:true;Layout.preferredWidth:1;spacing:6;visible:reviewGraph.keyMoments.length>0
            Label {text:qsTr("Moments clés");font.bold:true;height:26*root.backend.preferences.uiScale;verticalAlignment:Text.AlignVCenter}
            Repeater {model:reviewGraph.keyMoments
                delegate:TButton {required property var modelData;required property int index
                    readonly property var row:reviewGraph.rows[modelData]
                    text:(index+1)+".  "+row.move+"  "+row.eval
                    ToolTip.text:qsTr("%1 · %2 centipions perdus").arg(row.label).arg(row.loss)
                    onClicked:root.backend.navigate(row.node)}}
        }
        // Une faute que tout le monde évite à son niveau rapporte plus que la finesse d'un maître.
        Flow {objectName:"peerMistakes";Layout.fillWidth:true;Layout.preferredWidth:1;spacing:6;visible:root.avoidable.length>0
            Label {text:qsTr("À travailler d’abord");font.bold:true;height:26*root.backend.preferences.uiScale;verticalAlignment:Text.AlignVCenter
                HoverHandler {id:peersHover} ToolTip.visible:peersHover.hovered;ToolTip.text:qsTr("Les fautes que les joueurs de %1 Elo évitent d’ordinaire, d’après Maia-3.").arg(root.backend.peers.elo||"")}
            Repeater {model:root.avoidable
                delegate:TButton {required property var modelData
                    text:modelData.move+" · "+qsTr("%1 % trouvent mieux").arg(Math.round(100*modelData.found))
                    onClicked:root.backend.navigate(modelData.node)}}
        }
        Flow {objectName:"treacherousMoves";Layout.fillWidth:true;Layout.preferredWidth:1;spacing:6;visible:root.treacherous.length>0
            Label {text:qsTr("Faciles à rater");font.bold:true;height:26*root.backend.preferences.uiScale;verticalAlignment:Text.AlignVCenter
                HoverHandler {id:treacherousHover} ToolTip.visible:treacherousHover.hovered;ToolTip.text:qsTr("Des positions où presque aucun joueur de %1 Elo ne trouve le bon coup, d’après Maia-3.").arg(root.backend.peers.elo||"")}
            Repeater {model:root.treacherous
                delegate:TButton {required property var modelData
                    text:modelData.move+" · "+(modelData.found<.01?qsTr("presque personne ne trouve"):qsTr("%1 % trouvent mieux").arg(Math.round(100*modelData.found)))
                    onClicked:root.backend.navigate(modelData.node)}}
        }
        AccuracyPanel {Layout.fillWidth:true;backend:root.backend}
        Label {text:qsTr("Perte moyenne (centipions) — Blancs : ")+root.average(true)+qsTr(" · Noirs : ")+root.average(false);Layout.fillWidth:true;wrapMode:Text.WordWrap;font.bold:true}
        ListView {id:rows;Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:170;model:root.backend.review;clip:true;spacing:3;ScrollBar.vertical:ScrollBar{}
            currentIndex:-1
            // Une ligne par coup : le point du verdict, le coup, l'évaluation en pastille,
            // puis le verdict dans sa couleur et la perte.
            delegate:ItemDelegate {id:reviewRow;required property var modelData;required property int index;width:rows.width;implicitHeight:30*controller.preferences.textScale;highlighted:ListView.isCurrentItem
                readonly property string quality:root.backend.reviewQuality[modelData.node]||""
                readonly property var tints:({blunder:controller.preferences.bad,mistake:"#e08b2e",inaccuracy:"#b8901a",good:controller.preferences.good,mate:"#8b5cf6"})
                Accessible.name:(index+1)+". "+modelData.move+" "+modelData.eval+" "+root.backend.uiText(modelData.label)
                onClicked:{rows.currentIndex=index;root.backend.navigate(modelData.node)}
                contentItem:RowLayout {spacing:10
                    Label {text:(index+1)+".";Layout.preferredWidth:34;horizontalAlignment:Text.AlignRight;opacity:.6}
                    MoveQuality {preferences:root.backend.preferences;quality:reviewRow.quality;side:10;Layout.preferredWidth:10}
                    Label {text:reviewRow.modelData.move;font.bold:true;Layout.preferredWidth:80;elide:Text.ElideRight}
                    Rectangle {Layout.preferredWidth:58;Layout.preferredHeight:20;radius:4
                        readonly property bool black:String(reviewRow.modelData.eval).indexOf("-")===0||String(reviewRow.modelData.eval).indexOf("#-")===0
                        color:black?"#2a2926":"#f4f1ea";border.color:root.backend.preferences.line
                        Label {anchors.centerIn:parent;text:reviewRow.modelData.eval;font.weight:Font.DemiBold;color:parent.black?"#f4f1ea":"#2a2926";font.pixelSize:Math.round(11*controller.preferences.textScale)}}
                    Label {text:root.backend.uiText(reviewRow.modelData.label);color:reviewRow.tints[reviewRow.quality]||palette.text;Layout.fillWidth:true;elide:Text.ElideRight}
                    Label {visible:reviewRow.modelData.lossKnown;text:"−"+reviewRow.modelData.loss+" cp";opacity:.6}
                }
            }
        }
        Flow {Layout.fillWidth:true;spacing:8
TButton {objectName:"explainReviewButton";text:qsTr("Comprendre ce coup");enabled:rows.currentIndex>=0&&rows.currentIndex<root.backend.review.length;onClicked:root.explain(rows.currentIndex)}
            TButton {objectName:"askSecondOpinion";visible:reviewEngine.useful;text:qsTr("Second avis…");enabled:!root.backend.reviewState.running&&root.backend.review.length>0
                property var others:[]
                onClicked:{others=root.backend.engineChoices();opinions.popup()}
                ToolTip.visible:hovered;ToolTip.text:qsTr("Un autre moteur refait la partie, puis les coups qu’ils jugent autrement s’affichent. Votre bilan reste celui du premier.")
                Menu {id:opinions
                    Repeater {model:opinions.parent.others
                        MenuItem {required property var modelData;text:modelData.name;onTriggered:root.backend.askSecondOpinion(modelData.key)}}}}
            TButton {text:qsTr("Annoter le PGN");enabled:!root.backend.reviewState.running&&root.backend.review.length>0;onClicked:root.backend.annotateReview()}
            TButton {objectName:"clearAnalysis";text:qsTr("Effacer l’analyse");enabled:!root.backend.reviewState.running;onClicked:root.backend.clearAnalysis()
                ToolTip.visible:hovered;ToolTip.text:qsTr("Retire les évaluations, les signes ? et ! et le bilan. Ctrl+Z les rend.")}
            TButton {objectName:"reviewPdfButton";text:qsTr("Rapport PDF…");enabled:!root.backend.reviewState.running&&root.backend.review.length>0;onClicked:reviewPdfDialog.open()}
            Native.FileDialog {id:reviewPdfDialog;title:qsTr("Exporter le rapport d’analyse");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"pdf";nameFilters:["PDF (*.pdf)"];onAccepted:root.backend.exportReviewPdf(selectedFile.toString())}
            TButton {text:qsTr("Créer des exercices des erreurs");enabled:!root.backend.reviewState.running&&root.backend.review.length>0;onClicked:root.backend.createMistakeCards()}
            TButton {objectName:"mistakePuzzles";text:qsTr("Créer des puzzles des erreurs");enabled:!root.backend.reviewState.running&&root.backend.review.length>0;onClicked:root.backend.createMistakePuzzles()}
        }
        Label {text:qsTr("Seuils indicatifs : 50 / 100 / 250 centipions. Les résultats dépendent du moteur et du temps accordé ; les exercices suivent sa variante principale.");wrapMode:Text.WordWrap;Layout.fillWidth:true;opacity:.7;font.pixelSize:Math.round(10*controller.preferences.textScale)}
    }
}
    TDialog {
        id:explanation;objectName:"reviewExplanationDialog";parent:Overlay.overlay
        property int rowIndex:-1
        property var details:visible&&root.backend.review.length>rowIndex&&rowIndex>=0?root.backend.explainReview(rowIndex,choice.currentIndex===1):({available:false,error:qsTr("Sélectionnez un coup analysé.")})
        title:qsTr("Comprendre le coup");modal:true;standardButtons:Dialog.Close;anchors.centerIn:parent
        width:Math.min(760,parent?parent.width-24:760);height:Math.min(660,parent?parent.height-24:660)
        ScrollView {id:explanationViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
        ColumnLayout {
            width:explanationViewport.availableWidth;spacing:10
            Label {Layout.fillWidth:true;text:explanation.details.available?explanation.details.move+" · "+root.backend.uiText(explanation.details.label)+" · "+explanation.details.beforeEval+" → "+explanation.details.afterEval+qsTr(" (Blancs)"):explanation.details.error;wrapMode:Text.WordWrap}
            // Le pourquoi, avant le détail : c'est la question qu'on se pose en ouvrant ce panneau.
            Rectangle {
                Layout.fillWidth:true;visible:explanation.details.available&&!!explanation.details.why
                readonly property color accent:controller.preferences.accentColor
                implicitHeight:whyText.implicitHeight+16;radius:8;color:Qt.rgba(accent.r,accent.g,accent.b,.12);border.color:accent;border.width:1
                Label {id:whyText;objectName:"reviewWhy";anchors.fill:parent;anchors.margins:8;wrapMode:Text.WordWrap;text:explanation.details.why||""}
            }
            TComboBox {id:choice;objectName:"reviewLineChoice";Layout.fillWidth:true;model:["Coup joué et réponse moteur", "Proposition moteur avant le coup"]}
            Label {Layout.fillWidth:true;visible:explanation.details.available;text:explanation.details.available?explanation.details.engine+" · "+explanation.details.milliseconds+qsTr(" ms par position · profondeur ")+explanation.details.depth:"";wrapMode:Text.WordWrap;font.pixelSize:Math.round(11*controller.preferences.textScale)}
            Label {Layout.fillWidth:true;visible:explanation.details.available;text:explanation.details.available?qsTr("Matériel (Blancs − Noirs) : ")+explanation.details.initialMaterial+" → "+explanation.details.finalMaterial+qsTr(". Pion = 1, cavalier/fou = 3, tour = 5, dame = 9. Ce compte ne mesure pas la qualité de la position."):"";wrapMode:Text.WordWrap;font.pixelSize:Math.round(11*controller.preferences.textScale)}
            ListView {
                id:factList;objectName:"reviewFacts";Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:170;clip:true;spacing:8
                model:explanation.details.steps||[];ScrollBar.vertical:ScrollBar{}
                delegate:Column {
                    required property var modelData;required property int index;width:factList.width;spacing:3
                    Label {width:parent.width;text:(index+1)+" · "+modelData.side+" · "+modelData.san;font.bold:true;wrapMode:Text.WordWrap}
                    Label {width:parent.width;text:modelData.facts;wrapMode:Text.WordWrap}
                }
            }
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:Math.round(11*controller.preferences.textScale);text:qsTr("Motifs observés, sans garantie de gain forcé. Dans la copie : flèches vertes = attaques, flèches rouges = prises adverses, marques jaunes = alignements de clouage/enfilade. La suite du moteur peut évoluer ; les répétitions antérieures au diagramme ne sont pas reproduites.")+(explanation.details.truncated?qsTr(" Suite limitée aux 128 premiers demi-coups."):"")}
            TButton {objectName:"openReviewLineButton";text:qsTr("Ouvrir la suite dans une nouvelle étude");enabled:explanation.details.available&&!root.backend.reviewState.running;onClicked:{if(root.backend.openReviewLine(explanation.rowIndex,choice.currentIndex===1)){explanation.close();root.close()}}}
        }
        }
    }
}

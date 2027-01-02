// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    parent: Overlay.overlay
    required property var backend
    property var detail: backend.repertoireState
    property double selectedId: detail.id || 0
    property bool editable: !backend.busy && !backend.state.training
    property string editFen: ""
    property var editedMove: ({})
    title: qsTr("Mes répertoires")
    width:Math.min(1000,parent.width-32); height:Math.min(790,parent.height-32)
    anchors.centerIn:parent; modal:true; standardButtons:Dialog.Close
    function syncSelection() {
        var rows = backend.repertoires
        var selected = -1
        for (var i = 0; i < rows.length; ++i)
            if (Number(rows[i].id) === Number(selectedId)) { selected = i; break }
        selector.currentIndex = selected
    }
    onOpened: {
        if (!selectedId && backend.repertoires.length) backend.selectRepertoire(backend.repertoires[0].id)
        syncSelection()
    }
    onSelectedIdChanged: syncSelection()
    ScrollView {id:repertoiresViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
ColumnLayout {width:repertoiresViewport.availableWidth;height:Math.max(repertoiresViewport.availableHeight,implicitHeight);
         spacing:10
        GridLayout {
            Layout.fillWidth:true;columns:root.width<620?2:10
            TComboBox {
                translateOptions:false; id: selector; objectName:"repertoireSelector"; Accessible.name:displayText||qsTr("Répertoires"); enabled:!root.backend.busy
                Layout.fillWidth:true; Layout.columnSpan:root.width<620?2:1; textRole:"name"; valueRole:"id"; model:root.backend.repertoires
                onActivated:if (currentValue) root.backend.selectRepertoire(currentValue) // rien à choisir dans une liste vide
                onModelChanged:root.syncSelection()
                Component.onCompleted:root.syncSelection()
            }
            Connections {target:root.backend;function onRepertoiresChanged(){root.syncSelection()}}
            TButton {objectName:"createRepertoire";Layout.fillWidth:true;Layout.maximumWidth:implicitWidth;text:qsTr("Créer depuis l’étude");enabled:root.editable;onClicked:{createName.clear();createDialog.open()}}
            TButton {objectName:"repertoireFromGames";Layout.fillWidth:true;Layout.maximumWidth:implicitWidth;text:qsTr("Depuis mes parties…");enabled:root.editable;onClicked:fromGamesDialog.open()}
            TButton {objectName:"suggestRepertoire";Layout.columnSpan:root.width<620?2:1;Layout.fillWidth:root.width<620;text:qsTr("Me proposer un répertoire…");enabled:root.editable;onClicked:suggestDialog.open()}
        }
        RowLayout {
            Layout.fillWidth:true
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:root.detail.loading?qsTr("Actualisation des statistiques et des réponses adverses…"):(root.detail.error||"")}
            TButton {text:root.detail.loading?qsTr("Annuler l’actualisation"):qsTr("Actualiser");onClicked:root.detail.loading?root.backend.cancelRepertoireOverview():root.backend.reloadRepertoires()}
        }
        RowLayout {
            Layout.fillWidth:true;visible:!!root.backend.repertoireTask.status
            BusyIndicator {running:!!root.backend.repertoireTask.running;visible:running;implicitWidth:24;implicitHeight:24}
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:(root.backend.repertoireTask.error||root.backend.repertoireTask.status||"")+(root.backend.repertoireTask.running?" · "+root.backend.repertoireTask.positions+qsTr(" positions traitées"):"")}
            TButton {text:qsTr("Annuler");visible:!!root.backend.repertoireTask.running;onClicked:root.backend.cancelTask()}
        }
        Label {
            Layout.fillWidth:true;wrapMode:Text.WordWrap
            text:root.selectedId ? (root.detail.white?qsTr("Répertoire Blancs"):qsTr("Répertoire Noirs")) + (root.detail.chess960?" · Chess960":qsTr(" · Classique")) + " · "+(root.detail.positions||0)+qsTr(" positions à apprendre · ")+(root.detail.due||0)+qsTr(" à réviser") : qsTr("Préparez une étude avec ses variantes, puis créez votre répertoire.")
        }
        Flow {
            Layout.fillWidth:true; spacing:8; enabled:root.selectedId>0 && root.editable
            TButton {text:qsTr("Ajouter l’étude et ses variantes");onClicked:root.backend.addStudyToRepertoire(root.selectedId)}
            TButton {text:qsTr("Importer PGN");onClicked:{importPgn.repertoireId=root.selectedId;importPgn.open()}}
            TButton {text:qsTr("Exporter…");onClicked:{exportPgn.repertoireId=root.selectedId;exportPgn.open()}}
            TButton {objectName:"repertoireSheet";text:qsTr("Fiche à imprimer…");enabled:(root.detail.positions||0)>0;onClicked:{sheetFile.repertoireId=root.selectedId;sheetFile.open()}
                ToolTip.visible:hovered;ToolTip.text:qsTr("Vos lignes sur une ou deux pages, à relire avant une ronde, et les positions que vous oubliez.")}
            TButton {objectName:"pocketRepertoire";text:qsTr("Répertoire de poche…");enabled:(root.detail.positions||0)>0;onClicked:{pocketFile.repertoireId=root.selectedId;pocketFile.open()}
                ToolTip.visible:hovered;ToolTip.text:qsTr("Un carnet au format A6, une petite page par ouverture, à glisser dans la poche.")}
            TButton {objectName:"surprisePosition";text:qsTr("Test surprise");enabled:root.backend.repertoires.length>0;onClicked:surpriseDialog.ask()
                ToolTip.visible:hovered;ToolTip.text:qsTr("Une position prise au hasard dans vos répertoires : quel coup avez-vous préparé ?")}
            TButton {objectName:"analyseRepertoire";Layout.fillWidth:true;Layout.maximumWidth:implicitWidth;text:qsTr("Analyser le répertoire");enabled:!!root.backend.analysisQueue.state.ready;onClicked:analysisDialog.open()}
            TButton {objectName:"planRepertoire";text:qsTr("Organiser…");enabled:(root.detail.positions||0)>0;onClicked:{planDialog.repertoireId=root.selectedId;planDialog.open()}
                ToolTip.visible:hovered;ToolTip.text:qsTr("Vos lignes de la plus fréquente à la plus rare, un objectif de couverture, les autres ordres de coups, un plan B et l’historique.")}
            TButton {objectName:"compareRepertoires";text:qsTr("Comparer…");enabled:root.backend.repertoires.length>1;onClicked:compareDialog.open()}
            TButton {text:qsTr("Renommer");onClicked:{renameField.text=root.detail.name;renameDialog.open()}}
            TButton {text:qsTr("Supprimer");onClicked:deleteDialog.open()}
        }
        Flow {Layout.fillWidth:true;spacing:8
            TButton {text:qsTr("Réviser les positions dues");enabled:root.editable && (root.detail.due||0)>0;onClicked:{root.backend.startRepertoireTraining(root.selectedId);root.close()}}
            TButton {objectName:"learnLine";accent:true;text:qsTr("Apprendre une ligne…");enabled:root.editable && (root.detail.positions||0)>0;onClicked:learnDialog.start(root.selectedId,false)
                     ToolTip.visible:hovered;ToolTip.text:qsTr("La ligne que vous connaissez le moins, lue coup par coup puis récitée.")}
            TButton {objectName:"learnFromHere";text:qsTr("Sous la position affichée");enabled:root.editable && (root.detail.positions||0)>0;onClicked:branchMenu.popup()
                     ToolTip.visible:hovered;ToolTip.text:qsTr("Ne travailler que les variantes qui suivent la position de l’échiquier.")
                     Menu {id:branchMenu
                         MenuItem {text:qsTr("Apprendre la ligne");onTriggered:learnDialog.start(root.selectedId,true)}
                         MenuItem {text:qsTr("Réviser ce qui est dû");onTriggered:{root.backend.startRepertoireTraining(root.selectedId,false,false,root.backend.state.fen);root.close()}}
                         MenuItem {text:qsTr("Tout revoir au hasard");onTriggered:{root.backend.startRepertoireTraining(root.selectedId,true,true,root.backend.state.fen);root.close()}}}}
            TButton {objectName:"hardMoves";text:qsTr("Coups difficiles…");onClicked:learnDialog.startHard()
                     ToolTip.visible:hovered;ToolTip.text:qsTr("Les coups que vous manquez le plus souvent, tous répertoires mêlés.")}
            TButton {objectName:"repertoirePace";text:qsTr("Rythme…");enabled:root.selectedId>0;onClicked:paceMenu.popup()
                     ToolTip.visible:hovered;ToolTip.text:qsTr("Réviser ce répertoire plus ou moins souvent que les autres.")
                     Menu {id:paceMenu
                         property int pace:0
                         onAboutToShow:pace=root.backend.repertoirePace(root.selectedId)
                         Repeater {model:[[0,qsTr("Comme les autres")],[80,qsTr("De loin en loin (80 %)")],[90,qsTr("Régulier (90 %)")],[95,qsTr("Serré (95 %)")]]
                             MenuItem {required property var modelData;text:modelData[1];checkable:true;checked:paceMenu.pace===modelData[0];onTriggered:root.backend.setRepertoirePace(root.selectedId,modelData[0])}}}}
            TButton {text:qsTr("Révision libre");enabled:root.editable && (root.detail.positions||0)>0;onClicked:{root.backend.startRepertoireTraining(root.selectedId,true);root.close()}}
            TButton {objectName:"quickTour";text:qsTr("Tour rapide");enabled:root.editable && (root.detail.positions||0)>0;onClicked:{quickDialog.repertoireId=root.selectedId;quickDialog.open()}
                     ToolTip.visible:hovered;ToolTip.text:qsTr("Les dix positions les plus probables, une fois chacune : de quoi se rassurer avant une ronde.")}
            TButton {objectName:"shuffledReview";text:qsTr("Positions au hasard");enabled:root.editable && (root.detail.positions||0)>0;onClicked:{root.backend.startRepertoireTraining(root.selectedId,true,true);root.close()}
                     ToolTip.visible:hovered;ToolTip.text:qsTr("Des positions tirées de tout le répertoire, sans suivre l’ordre des lignes.")}
            TButton {objectName:"sprintReview";text:qsTr("Contre la montre");enabled:root.editable && (root.detail.positions||0)>0;onClicked:sprintMenu.popup()
                     ToolTip.visible:hovered;ToolTip.text:qsTr("Le plus de coups retrouvés dans le temps donné. Trois erreurs arrêtent la course.")
                     Menu {id:sprintMenu
                         Repeater {model:[[60,qsTr("Une minute")],[180,qsTr("Trois minutes")],[300,qsTr("Cinq minutes")]]
                             MenuItem {required property var modelData;text:modelData[1];onTriggered:{root.backend.startRepertoireSprint(root.selectedId,modelData[0]);root.close()}}}}}
            TButton {objectName:"openWheel";text:qsTr("Roue des ouvertures…");enabled:root.selectedId>0&&(root.detail.positions||0)>0;onClicked:{wheelDialog.repertoireId=root.selectedId;wheelDialog.repertoireName=root.detail.name||"";wheelDialog.open()}}
            TButton {objectName:"openExam";accent:true;text:qsTr("Examiner…");enabled:root.editable && (root.detail.positions||0)>0;onClicked:{examDialog.repertoireId=root.selectedId;examDialog.repertoireName=root.detail.name||"";examDialog.open()}
                     ToolTip.visible:hovered;ToolTip.text:qsTr("Lignes réfutées, oubliées, jamais jouées, réponses qui manquent : tout dans une seule liste.")}
            TButton {objectName:"openScan";text:qsTr("Angles morts et pièges…");enabled:root.editable && (root.detail.positions||0)>0;onClicked:{scanDialog.repertoireId=root.selectedId;scanDialog.repertoireName=root.detail.name||"";scanDialog.open()}}
            Label {text:(root.detail.successes||0)+qsTr(" rappels réussis / ")+(root.detail.reviews||0);Layout.fillWidth:true;horizontalAlignment:Text.AlignRight}
        }
        TTabBar {
            id:section;Layout.fillWidth:true
            background: Rectangle {color: "transparent"; Rectangle {anchors.bottom: parent.bottom; width: parent.width; height: 1; color: palette.mid}}
            TTabButton {text:qsTr("Position actuelle")}
            TTabButton {text:qsTr("Réponses à préparer")}
            TTabButton {text:qsTr("Positions à retravailler")}
            TTabButton {objectName:"humanGapsTab";text:qsTr("Ce qu’un humain jouerait")}
        }
        StackLayout {
            currentIndex:section.currentIndex;Layout.fillWidth:true;Layout.fillHeight:true
            ColumnLayout {
                Flow {Layout.fillWidth:true;spacing:8
                    TButton {text:qsTr("Racine du répertoire");enabled:root.selectedId>0 && root.editable;onClicked:root.backend.openRepertoirePosition(root.selectedId,root.detail.root)}
                    TButton {text:qsTr("Reculer");enabled:root.editable && root.backend.state.canBack;onClicked:root.backend.step(-1)}
                    TButton {text:qsTr("Voir l’échiquier");onClicked:{root.close();root.backend.showAnalysis()}}
                }
                Label {text:root.backend.state.fen;Layout.fillWidth:true;elide:Text.ElideMiddle;font.pixelSize:Math.round(11*controller.preferences.textScale)}
                ListView {
                    id:moves;objectName:"repertoireMoves";Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:170;clip:true;spacing:8
                    model:root.detail.moves || [];ScrollBar.vertical:ScrollBar {}
                    delegate:Rectangle {
                        required property var modelData; required property int index
                        width:moves.width;height:moveBody.implicitHeight+20;color:root.palette.alternateBase
                        ColumnLayout {
                            id:moveBody;anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:10
                            RowLayout {
                                Label {text:modelData.san+(index===0?qsTr(" · principal"):qsTr(" · alternative"));font.bold:true;Layout.fillWidth:true}
                                TButton {text:qsTr("Jouer");enabled:root.editable;onClicked:root.backend.move(modelData.uci)}
                                TButton {text:qsTr("Note / priorité");enabled:root.editable;onClicked:{root.editFen=root.backend.state.fen;root.editedMove=modelData;noteField.text=modelData.note;mainCheck.checked=index===0;editDialog.open()}}
                                TButton {text:qsTr("Partie modèle");visible:modelData.model>0;enabled:root.editable;onClicked:{root.backend.loadGame(modelData.model);root.close()}}
                                TButton {text:qsTr("Retirer");enabled:root.editable;onClicked:{root.editFen=root.backend.state.fen;root.editedMove=modelData;removeMove.open()}}
                            }
                            Label {text:modelData.note;visible:text.length>0;Layout.fillWidth:true;wrapMode:Text.WordWrap}
                        }
                    }
                    EmptyState {anchors.centerIn:parent;title:qsTr("Aucune suite préparée à cette position.");icon:"qrc:/assets/icons/book.svg";visible:moves.count===0}
                }
            }
            ColumnLayout {
                // Comme le « Go to your biggest gap » de Chessbook : la réponse adverse la plus
                // fréquente qui sort du répertoire, ouverte d'un clic pour la préparer.
                TButton {objectName:"biggestGap";accent:true;visible:(root.detail.gaps||[]).length>0;enabled:root.editable
                    text:qsTr("Préparer la plus grande lacune : %1").arg(((root.detail.gaps||[])[0]||{}).san||"")
                    onClicked:{root.backend.openRepertoirePosition(root.selectedId,root.detail.gaps[0].fen);root.close()}}
                Label {objectName:"repertoireCoverage";Layout.fillWidth:true;wrapMode:Text.WordWrap;font.bold:true;visible:root.detail.coverage!==undefined&&!!root.detail.gapsLoaded;text:qsTr("Couverture estimée : %1 % des parties de la bibliothèque restent dans le répertoire jusqu’au bout de la préparation.").arg(Math.round((root.detail.coverage||0)*1000)/10)}
                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:qsTr("Réponses adverses présentes dans la bibliothèque mais absentes du répertoire, de celle qui fait le plus souvent sortir à la moins fréquente (100 maximum). Une absence ne prouve pas une nouveauté théorique.")}
                ListView {
                    id:gaps;Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:170;clip:true;spacing:6;model:root.detail.gaps||[]
                    ScrollBar.vertical:ScrollBar {}
                    delegate:Rectangle {
                        required property var modelData;width:gaps.width;height:72;color:root.palette.alternateBase
                        RowLayout {anchors.fill:parent;anchors.margins:10
                            ColumnLayout {Layout.fillWidth:true
                                Label {text:modelData.san+" · "+controller.counted(modelData.count+qsTr(" partie(s) dans la base"))+(modelData.chance>0?" · "+qsTr("%1 % des parties sortent par là").arg(modelData.chance>=0.001?Math.round(modelData.chance*1000)/10:"< 0,1"):"");font.bold:true}
                                Label {text:modelData.fen;Layout.fillWidth:true;elide:Text.ElideMiddle;font.pixelSize:Math.round(10*controller.preferences.textScale)}
                            }
                            TButton {text:qsTr("Préparer");enabled:root.editable;onClicked:{root.backend.openRepertoirePosition(root.selectedId,modelData.fen);root.close()}}
                        }
                    }
                    Label {anchors.centerIn:parent;visible:gaps.count===0 && !!root.detail.gapsLoaded;text:qsTr("Aucune réponse manquante trouvée dans la base locale.")}
                }
            }
            ColumnLayout {
                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:qsTr("Positions où au moins un rappel a échoué. Ce suivi mesure la mémorisation de vos coups préparés, pas leur qualité échiquéenne.")}
                ListView {
                    id:weak;Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:170;clip:true;spacing:6;model:root.detail.weaknesses||[]
                    ScrollBar.vertical:ScrollBar {}
                    delegate:Rectangle {
                        required property var modelData;width:weak.width;height:72;color:root.palette.alternateBase
                        RowLayout {anchors.fill:parent;anchors.margins:10
                            ColumnLayout {Layout.fillWidth:true
                                Label {text:modelData.successes+qsTr(" réussites / ")+modelData.reviews+qsTr(" rappels · prochaine révision : ")+modelData.due}
                                Label {text:modelData.fen;Layout.fillWidth:true;elide:Text.ElideMiddle;font.pixelSize:Math.round(10*controller.preferences.textScale)}
                            }
                            TButton {text:qsTr("Étudier");enabled:root.editable;onClicked:{root.backend.openRepertoirePosition(root.selectedId,modelData.fen);root.close()}}
                        }
                    }
                    Label {anchors.centerIn:parent;visible:weak.count===0 && !!root.detail.gapsLoaded;text:qsTr("Aucun rappel manqué enregistré.")}
                }
            }
            ColumnLayout {
                readonly property var found:Number(root.backend.humanGaps.repertoire)===Number(root.selectedId)?root.backend.humanGaps:({})
                id:human
                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:qsTr("Les réponses que joueraient des adversaires de ce niveau et que votre répertoire ne prévoit pas, de la plus à la moins probable.")}
                Flow {Layout.fillWidth:true;spacing:8
                    Label {text:qsTr("Niveau des adversaires");height:humanElo.height;verticalAlignment:Text.AlignVCenter}
                    TSpinBox {id:humanElo;from:600;to:2600;stepSize:100;value:1500;editable:true;Accessible.name:qsTr("Niveau des adversaires")}
                    TButton {objectName:"findHumanGaps";accent:true;text:qsTr("Chercher les trous");enabled:root.selectedId>0&&!root.backend.humanGaps.running;onClicked:root.backend.findHumanGaps(root.selectedId,humanElo.value)}
                    BusyIndicator {running:!!human.found.running;visible:running;implicitWidth:20;implicitHeight:20}
                }
                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:palette.placeholderText;visible:human.found.rows!==undefined
                    text:qsTr("D’après %1").arg("Maia-3")}
                Label {visible:!!human.found.error;text:human.found.error||"";color:controller.preferences.bad;Layout.fillWidth:true;wrapMode:Text.WordWrap}
                ListView {
                    id:humanList;objectName:"humanGapsList";Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:170;clip:true;spacing:4;model:human.found.rows||[]
                    ScrollBar.vertical:ScrollBar {}
                    delegate:RowLayout {
                        required property var modelData;width:humanList.width-12;spacing:10
                        Label {text:(modelData.chance*100).toLocaleString(Qt.locale(), "f", 1)+" %";font.bold:true;horizontalAlignment:Text.AlignRight;Layout.preferredWidth:Math.round(54*controller.preferences.textScale)
                            HoverHandler {id:chanceHover} ToolTip.visible:chanceHover.hovered;ToolTip.text:qsTr("Une partie sur %1 passera par là.").arg(Math.max(1,Math.round(1/modelData.chance)))}
                        Label {text:modelData.line;Layout.fillWidth:true;elide:Text.ElideLeft}
                        Label {text:qsTr("joué %1 % du temps").arg(Math.round(modelData.share*100));color:palette.placeholderText}
                        TButton {text:qsTr("Préparer");enabled:root.editable;onClicked:{root.backend.openRepertoirePosition(root.selectedId,modelData.fen);root.close()}}
                    }
                    Label {anchors.centerIn:parent;visible:humanList.count===0&&human.found.rows!==undefined;text:qsTr("Aucun trou à ce niveau : tout ce qui est probable est préparé.")}
                }
            }
        }
    }
}
    OpeningWheel {id:wheelDialog;objectName:"wheelDialog";parent:root.parent;backend:root.backend;onLineOpened:root.close()}
    Native.FileDialog {id:sheetFile;property double repertoireId:0;title:qsTr("Enregistrer la fiche");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"pdf";nameFilters:["PDF (*.pdf)"];onAccepted:root.backend.exportRepertoireSheet(repertoireId,selectedFile.toString())}
    Native.FileDialog {id:pocketFile;property double repertoireId:0;title:qsTr("Enregistrer le répertoire de poche");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"pdf";nameFilters:["PDF (*.pdf)"];onAccepted:root.backend.exportPocketRepertoire(repertoireId,selectedFile.toString())}
    SurprisePosition {id:surpriseDialog;objectName:"surpriseDialog";parent:root.parent;backend:root.backend;onPositionOpened:root.close()}
    RepertoirePlan {id:planDialog;objectName:"planDialog";parent:root.parent;backend:root.backend;onPositionOpened:root.close()}
    BeforeGame {id:quickDialog;objectName:"quickDialog";parent:root.parent;backend:root.backend;anyone:true}
    LearnLine {id:learnDialog;objectName:"learnDialog";parent:root.parent;backend:root.backend}
    RepertoireExam {id:examDialog;objectName:"examDialog";parent:root.parent;backend:root.backend;onPositionOpened:root.close();onReviewAsked:{root.backend.startRepertoireTraining(root.selectedId);root.close()}}
    RepertoireScan {id:scanDialog;objectName:"scanDialog";parent:root.parent;backend:root.backend;onPositionOpened:root.close()}
    TDialog {
        id:compareDialog;objectName:"compareDialog";title:qsTr("Comparer deux répertoires");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
        width:Math.min(760,root.width-24);height:Math.min(600,root.height-24)
        property var outcome:({})
        readonly property var others:root.backend.repertoires.filter(r=>r.id!==root.selectedId)
        function refresh(){outcome=others.length&&other.currentIndex>=0?root.backend.compareRepertoires(root.selectedId,others[other.currentIndex].id):({})}
        onOpened:refresh()
        ColumnLayout {anchors.fill:parent;spacing:10
            RowLayout {Layout.fillWidth:true
                Label {text:(root.detail.name||"")+qsTr(" comparé à")}
                TComboBox {id:other;objectName:"compareOther";Layout.fillWidth:true;model:compareDialog.others.map(r=>r.name);onActivated:compareDialog.refresh()}
            }
            Label {
                Layout.fillWidth:true;wrapMode:Text.WordWrap;visible:!!compareDialog.outcome.ready
                text:controller.counted(qsTr("%1 position(s) commune(s), %2 propre(s) au premier, %3 propre(s) au second. Ci-dessous, les positions communes où les coups préparés diffèrent (200 au plus).").arg(compareDialog.outcome.shared||0).arg(compareDialog.outcome.onlyFirst||0).arg(compareDialog.outcome.onlySecond||0))
            }
            ListView {
                id:differences;objectName:"compareDifferences";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;spacing:6;model:compareDialog.outcome.differences||[]
                ScrollBar.vertical:ScrollBar {}
                delegate:Rectangle {
                    required property var modelData;width:differences.width;height:74;color:root.palette.alternateBase
                    RowLayout {anchors.fill:parent;anchors.margins:10
                        ColumnLayout {Layout.fillWidth:true
                            Label {Layout.fillWidth:true;elide:Text.ElideRight;font.bold:true;text:(modelData.first?qsTr("Ici : ")+modelData.first:qsTr("Ici : rien"))+"   ·   "+(modelData.second?qsTr("Là-bas : ")+modelData.second:qsTr("Là-bas : rien"))}
                            Label {text:modelData.fen;Layout.fillWidth:true;elide:Text.ElideMiddle;font.pixelSize:Math.round(10*controller.preferences.textScale)}
                        }
                        TButton {objectName:"borrowMoves";visible:!!modelData.second&&root.editable;text:qsTr("Reprendre ses coups");onClicked:{root.backend.borrowMoves(root.selectedId,compareDialog.others[other.currentIndex].id,modelData.fen);compareDialog.refresh()}
                            ToolTip.visible:hovered;ToolTip.text:qsTr("Ses coups et leurs suites entrent dans ce répertoire, derrière les vôtres.")}
                        TButton {text:qsTr("Voir");onClicked:{root.backend.openRepertoirePosition(root.selectedId,modelData.fen);compareDialog.close();root.close()}}
                    }
                }
                Label {anchors.centerIn:parent;visible:differences.count===0&&!!compareDialog.outcome.ready;text:qsTr("Aucune différence sur les positions communes.")}
            }
        }
    }
    TDialog {
        id:createDialog;title:qsTr("Nouveau répertoire depuis l’étude");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Ok|Dialog.Cancel;width:460
        ColumnLayout {anchors.fill:parent
            TTextField {id:createName;objectName:"repertoireName";placeholderText:qsTr("Nom du répertoire");Layout.fillWidth:true;maximumLength:200}
            TComboBox {id:colour;model:["Je prépare les Blancs","Je prépare les Noirs"];Layout.fillWidth:true}
            Label {text:qsTr("Toutes les variantes accessibles de l’étude sont ajoutées. Les transpositions partagent leurs réponses et leurs révisions.");Layout.fillWidth:true;wrapMode:Text.WordWrap}
        }
        onAccepted:root.backend.createRepertoire(createName.text,colour.currentIndex===0)
    }
    TDialog {
        id:suggestDialog;objectName:"suggestDialog";title:qsTr("Me proposer un répertoire");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Ok|Dialog.Cancel;width:Math.min(520,parent.width-32)
        ColumnLayout {width:parent.width;spacing:10
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:qsTr("À chaque position, le coup qui marque le plus entre joueurs de ce niveau, parmi ceux que le moteur approuve, et une réponse prête à chaque coup courant de l’adversaire. Le résultat est un répertoire ordinaire, que vous pouvez corriger.")}
            TComboBox {id:suggestColour;model:[qsTr("Je prépare les Blancs"),qsTr("Je prépare les Noirs")];Layout.fillWidth:true}
            RowLayout {spacing:8
                Label {text:qsTr("Elo des parties, de")}
                TSpinBox {id:suggestLow;from:0;to:2900;stepSize:100;value:1400;editable:true;Accessible.name:qsTr("Elo minimal")}
                Label {text:qsTr("à")}
                TSpinBox {id:suggestHigh;from:0;to:3000;stepSize:100;value:1900;editable:true;Accessible.name:qsTr("Elo maximal")}
            }
            RowLayout {spacing:8
                Label {text:qsTr("Profondeur (demi-coups)")}
                TSpinBox {id:suggestPlies;from:4;to:40;value:16}
                Label {text:qsTr("Vu au moins")}
                TSpinBox {id:suggestMin;from:2;to:1000;value:10;editable:true}
            }
            TCheckBox {id:suggestHere;text:qsTr("Partir de la position affichée");enabled:(root.backend.state.node||0)>0}
        }
        onAccepted:root.backend.suggestRepertoire({white:suggestColour.currentIndex===0,eloMin:suggestLow.value,eloMax:suggestHigh.value,plies:suggestPlies.value,minGames:suggestMin.value,here:suggestHere.checked&&suggestHere.enabled})
    }
    TDialog {
        id:fromGamesDialog;objectName:"repertoireFromGamesDialog";title:qsTr("Répertoire tiré de mes parties");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Ok|Dialog.Cancel;width:Math.min(480,parent.width-32)
        ColumnLayout {anchors.fill:parent;spacing:8
            TComboBox {id:gamesColour;model:[qsTr("Mes parties avec les Blancs"),qsTr("Mes parties avec les Noirs")];Layout.fillWidth:true}
            RowLayout {spacing:8
                Label {text:qsTr("Profondeur (demi-coups)")}
                TSpinBox {id:gamesPlies;from:4;to:30;value:12}
                Label {text:qsTr("Vu au moins")}
                TSpinBox {id:gamesMin;from:1;to:50;value:3}
            }
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:palette.placeholderText
                text:qsTr("Votre coup le plus joué à chaque position, et toutes les réponses adverses rencontrées assez souvent, tirés des parties de votre premier profil.")}
        }
        onAccepted:root.backend.buildRepertoireFromGames(0,gamesColour.currentIndex===0,gamesPlies.value,gamesMin.value)
    }
    TDialog {id:renameDialog;objectName:"repertoireRename";title:qsTr("Renommer");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Ok|Dialog.Cancel;width:Math.min(440,parent.width-32)
        TTextField {id:renameField;width:renameDialog.availableWidth;maximumLength:200} onAccepted:root.backend.renameRepertoire(root.selectedId,renameField.text)
    }
    TDialog {id:deleteDialog;title:qsTr("Supprimer ce répertoire ?");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Yes|Dialog.No;width:450
        Label {width:parent.width;wrapMode:Text.WordWrap;text:qsTr("Les coups préparés et leurs révisions seront supprimés. Les parties de la bibliothèque seront conservées.")} onAccepted:root.backend.deleteRepertoire(root.selectedId)
    }
    TDialog {id:removeMove;title:qsTr("Retirer ce coup ?");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Yes|Dialog.No;width:450
        Label {width:parent.width;wrapMode:Text.WordWrap;text:qsTr("Les suites devenues inaccessibles seront retirées. Les transpositions encore accessibles conserveront leurs révisions.")}
        onAccepted:root.backend.removeRepertoireMove(root.selectedId,root.editFen,root.editedMove.uci)
    }
    TDialog {id:editDialog;title:qsTr("Coup préparé");anchors.centerIn:parent;modal:true;standardButtons:Dialog.Ok|Dialog.Cancel;width:500;height:310
        ColumnLayout {anchors.fill:parent
            TCheckBox {id:mainCheck;text:qsTr("Choisir comme coup principal")}
            ScrollView {Layout.fillWidth:true;Layout.fillHeight:true;TTextArea {id:noteField;wrapMode:TextEdit.Wrap;placeholderText:qsTr("Idée, plan ou rappel…")}}
        }
        onAccepted:root.backend.editRepertoireMove(root.selectedId,root.editFen,root.editedMove.uci,noteField.text,mainCheck.checked)
    }
    Connections {target:root.backend;function onShowAnalysisQueue(){root.close()}}
    TDialog {
        id:analysisDialog;title:qsTr("Analyser toutes les variantes");anchors.centerIn:parent;modal:true
        standardButtons:Dialog.Ok|Dialog.Cancel;width:500
        ColumnLayout {
            anchors.fill:parent
            Label {text:qsTr("Moteur");visible:repertoireEngine.useful}
            EnginePicker {id:repertoireEngine;backend:root.backend;Layout.fillWidth:true}
            Label {text:qsTr("Temps par position")}
            TComboBox {id:analysisBudget;Layout.fillWidth:true;model:["0,1 seconde","0,5 seconde","1 seconde","2 secondes","5 secondes","10 secondes"];currentIndex:1}
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:qsTr("Une copie de toutes les variantes est transmise à la file d’analyses. Chaque position de transposition est développée une seule fois. Vos notes et vos révisions restent conservées.")}
        }
        onAccepted:root.backend.analyseRepertoire(root.selectedId,[100,500,1000,2000,5000,10000][analysisBudget.currentIndex])
    }
    Native.FileDialog {id:importPgn;property double repertoireId:0;title:qsTr("Ajouter un PGN au répertoire");nameFilters:["PGN (*.pgn *.PGN)"];onAccepted:root.backend.importRepertoire(repertoireId,selectedFile.toString())}
    Native.FileDialog {id:exportPgn;property double repertoireId:0;title:qsTr("Exporter le répertoire");fileMode:Native.FileDialog.SaveFile;defaultSuffix:selectedNameFilter.index===1?"txt":"pgn";nameFilters:["PGN (*.pgn)",qsTr("Cartes Anki")+" (*.txt)"];onAccepted:root.backend.exportRepertoire(repertoireId,selectedFile.toString())}
}

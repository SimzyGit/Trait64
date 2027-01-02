// SPDX-License-Identifier: AGPL-3.0-or-later
// La page d'analyse : l'échiquier, ce qui l'entoure, et la place des panneaux.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    // La fenêtre : ses couleurs, ses fonctions, et par `parts` ses boîtes de dialogue.
    required property var win
    property alias analysisSplit: analysisSplit
    property alias boardPanel: boardPanel
    property alias moveEntry: moveEntry
    property alias positionMenu: positionMenu
    id:analysisViewport;objectName:"analysisViewport";contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
    ColumnLayout {width:analysisViewport.availableWidth;height:Math.max(analysisViewport.availableHeight,implicitHeight);
        Layout.margins:0;spacing:win.height<820?8:14
        // Toolbar: open studies, training status, study actions.
        RowLayout {Layout.fillWidth:true;spacing:4
            ListView {Layout.fillWidth:true;Layout.preferredHeight:28*win.uiScale;orientation:ListView.Horizontal;model:controller.tabs;spacing:4;clip:true
                // Un onglet de document : titre et croix dans le même cadre, l'onglet ouvert
                // marqué d'un trait d'accent. Deux boutons accolés, l'un vert plein, se
                // lisaient comme deux commandes et non comme une étude ouverte.
                delegate:Rectangle {id:studyTab;required property var modelData;required property int index
                    width:Math.min(240*win.textScale,Math.max(110*win.textScale,tabTitle.implicitWidth+tabClose.width+20*win.uiScale));height:28*win.uiScale
                    radius:4;color:modelData.active?win.panel:tabArea.containsMouse?win.raised:"transparent"
                    border.color:modelData.active?win.line:"transparent"
                    Rectangle {visible:studyTab.modelData.active;anchors.left:parent.left;anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:1;height:2;color:win.accent}
                    MouseArea {id:tabArea;anchors.fill:parent;hoverEnabled:true;onClicked:controller.switchTab(studyTab.index)}
                    Label {id:tabTitle;anchors.left:parent.left;anchors.leftMargin:10*win.uiScale;anchors.right:tabClose.left;anchors.verticalCenter:parent.verticalCenter
                        text:(studyTab.modelData.dirty?"• ":"")+studyTab.modelData.title;elide:Text.ElideRight
                        font.weight:studyTab.modelData.active?Font.DemiBold:Font.Normal;color:studyTab.modelData.active?win.fg:win.muted}
                    TButton {id:tabClose;flat:true;text:"×";anchors.right:parent.right;anchors.rightMargin:3;anchors.verticalCenter:parent.verticalCenter
                        implicitWidth:22*win.uiScale;implicitHeight:22*win.uiScale;Accessible.name:qsTr("Fermer l’étude");onClicked:controller.closeTab(studyTab.index)}
                    Accessible.role:Accessible.PageTab;Accessible.name:studyTab.modelData.title;Accessible.selected:studyTab.modelData.active
                }
            }
            TButton {
                objectName:"togetherBadge";visible:!!controller.together.on;flat:true;icon.source:"qrc:/assets/icons/sync.svg"
                text:(controller.together.others||[]).length?qsTr("Avec %1").arg(controller.together.others.join(", ")):qsTr("Partagé")
                onClicked:win.parts.togetherDialog.open()
            }
            // Parcourir la base ou le recueil depuis l'analyse : la partie
            // voisine de la liste de la bibliothèque remplace celle-ci, sans
            // aller-retour par l'onglet ni onglet d'étude en plus.
            // Dans une étude : les chapitres se suivent dans cet onglet, comme sur Lichess.
            RowLayout {objectName:"studyNavBar";spacing:2;visible:!controller.state.training&&!!controller.studyNav.chapters
                TButton {objectName:"previousChapter";text:"◀";glyph:"nav-back";flat:true;implicitWidth:26*win.textScale;implicitHeight:26*win.textScale
                    enabled:controller.studyNav.index>0;onClicked:controller.stepStudyChapter(-1)
                    Accessible.name:qsTr("Chapitre précédent");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Chapitre précédent de l’étude (Alt+←)")}
                TComboBox {objectName:"studyChapterBox";Layout.preferredWidth:Math.min(260*win.textScale,win.width/4);implicitHeight:26*win.textScale
                    model:(controller.studyNav.chapters||[]).map((c,i)=>(i+1)+". "+c.title);currentIndex:controller.studyNav.index===undefined?-1:controller.studyNav.index
                    onActivated:function(i){controller.gotoStudyChapter(controller.studyNav.chapters[i].id)}
                    ToolTip.visible:hovered;ToolTip.text:controller.studyNav.title||""}
                TButton {objectName:"nextChapter";text:"▶";glyph:"nav-forward";flat:true;implicitWidth:26*win.textScale;implicitHeight:26*win.textScale
                    enabled:!!controller.studyNav.chapters&&controller.studyNav.index<controller.studyNav.chapters.length-1;onClicked:controller.stepStudyChapter(1)
                    Accessible.name:qsTr("Chapitre suivant");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Chapitre suivant de l’étude (Alt+→)")}
            }
            RowLayout {spacing:2;visible:!controller.state.training&&controller.state.gameCount>0&&!controller.studyNav.chapters
                TButton {objectName:"previousGame";text:"◀";glyph:"nav-back";flat:true;implicitWidth:26*win.textScale;implicitHeight:26*win.textScale
                    enabled:controller.state.gameIndex!==0;onClicked:controller.stepGame(-1)
                    Accessible.name:qsTr("Partie précédente");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Partie précédente de la liste (Alt+←)")}
                Label {color:win.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)
                    text:controller.state.gameIndex>=0?qsTr("%1 / %2").arg(controller.state.gameIndex+1).arg(controller.state.gameCount)
                        :qsTr("hors liste")}
                TButton {objectName:"nextGame";text:"▶";glyph:"nav-forward";flat:true;implicitWidth:26*win.textScale;implicitHeight:26*win.textScale
                    enabled:controller.state.gameIndex<controller.state.gameCount-1;onClicked:controller.stepGame(1)
                    Accessible.name:qsTr("Partie suivante");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Partie suivante de la liste (Alt+→)")}
            }
            Label {visible:controller.state.training;Layout.maximumWidth:420;elide:Text.ElideRight;color:win.fg;font.weight:Font.DemiBold
                text:win.parts.trainingStatus.text}
            TButton {objectName:"guessReveal";text:qsTr("Montrer le coup");visible:!!controller.state.guessing&&!controller.state.trainingComplete;onClicked:controller.revealCard()}
            // Après une erreur : effacer ses flèches et réessayer, ou jouer le bon coup et
            // continuer l'exercice (il reste compté comme manqué).
            TButton {objectName:"retryTraining";text:qsTr("Réessayer");visible:controller.state.training&&!!(controller.state.mistake||{}).move;onClicked:controller.retryTraining()}
            TButton {objectName:"continueTraining";text:qsTr("Continuer");visible:controller.state.training&&!controller.state.trainingComplete&&!!(controller.state.mistake||{}).move&&!controller.state.guessing
                ToolTip.visible:hovered;ToolTip.text:qsTr("Joue le bon coup et poursuit l’exercice ; il reste compté comme manqué.");onClicked:controller.continueTraining()}
            TButton {objectName:"questionHint";text:qsTr("Indice");visible:controller.state.coach.points!==undefined;onClicked:controller.questionHint()
                ToolTip.visible:hovered;ToolTip.text:qsTr("Un indice de l’entraîneur, puis la case de la pièce à jouer ; chacun coûte un point.")}
            TButton {objectName:"puzzleHint";text:qsTr("Indice");visible:controller.puzzles.active&&!controller.state.trainingComplete&&!(controller.puzzles.rush||{}).active&&win.parts.trainingStatus.series.kind!=="exam";onClicked:controller.puzzleHint();ToolTip.visible:hovered;ToolTip.text:qsTr("Montre la pièce à jouer ; compte comme un échec.")}
            TButton {objectName:"nextLessonChapter";text:controller.state.lessonIndex<controller.state.lessonCount?qsTr("Chapitre suivant"):qsTr("Terminer la leçon");accent:true;visible:controller.state.lessonCount>0&&controller.state.trainingComplete;onClicked:controller.nextLessonChapter()}
            TButton {objectName:"continueDuel";accent:true;readonly property var duel:(controller.puzzles.rush||{}).duel||null
                visible:!!duel&&duel.turn===1&&!(controller.puzzles.rush||{}).active
                text:duel?qsTr("Au tour de %1").arg(duel.names[1]):"";onClicked:controller.continueDuel()}
            TButton {objectName:"skipPuzzle";text:qsTr("Passer");visible:win.parts.trainingStatus.series.active===true&&!controller.state.trainingComplete;onClicked:controller.skipPuzzle();ToolTip.visible:hovered;ToolTip.text:qsTr("Compte comme un échec et montre la position suivante.")}
            TButton {objectName:"stopSeries";text:qsTr("Arrêter la série");visible:win.parts.trainingStatus.series.active===true;onClicked:controller.stopSeries()}
            TButton {objectName:"twinPuzzles";text:qsTr("Positions semblables");visible:controller.puzzles.active&&controller.state.trainingComplete&&controller.state.trainingFailed===true&&!win.parts.trainingStatus.series.active&&!(controller.puzzles.rush||{}).active;onClicked:controller.startTwins(controller.puzzles.current.id)}
            TButton {readonly property var own:(controller.puzzles.current||{}).own||null
                objectName:"puzzleNote";text:own?qsTr("Votre note"):qsTr("Noter…");visible:controller.puzzles.active&&!(controller.puzzles.rush||{}).active&&!(win.parts.trainingStatus.series.minutes>0);onClicked:win.parts.puzzleNoteDialog.open()
                ToolTip.visible:hovered&&!!own;ToolTip.text:own?[own.note,own.tags].filter(t=>t).join("\n"):""}
            TButton {objectName:"stopRush";text:qsTr("Arrêter la course");visible:!!(controller.puzzles.rush||{}).active;onClicked:controller.stopRush()}
            TButton {objectName:"nextPuzzle";text:qsTr("Puzzle suivant");accent:true;visible:controller.puzzles.active&&controller.state.trainingComplete&&!(controller.puzzles.rush||{}).active;onClicked:controller.nextPuzzle()}
            TButton {text:qsTr("Position suivante");visible:controller.state.repertoireTraining>0;enabled:controller.state.trainingComplete && (controller.state.repertoireShuffled || controller.state.repertoireDue>0);onClicked:controller.startRepertoireTraining(controller.state.repertoireTraining,controller.state.repertoireShuffled,controller.state.repertoireShuffled)}
            TButton {text:controller.state.training?qsTr("Quitter l’exercice"):qsTr("Nouvelle étude");onClicked:controller.state.training?controller.finishTraining():controller.newGame()}
            TButton {objectName:"saveStudy";text:controller.state.training?qsTr("Voir la solution"):qsTr("Enregistrer");accent:true;onClicked:controller.state.training?controller.revealCard():controller.saveGame()}
            TButton {text:"⋮";Accessible.name:qsTr("Actions de l’étude");visible:!controller.state.training;onClicked:win.parts.analysisMenu.open()}
            TButton {text:"↶";Accessible.name:qsTr("Annuler le coup");enabled:controller.state.canUndo;onClicked:controller.undo();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Annuler le coup")}
            TButton {text:"↷";Accessible.name:qsTr("Rétablir");enabled:controller.state.canRedo;onClicked:controller.redo();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Rétablir")}
            TButton {text:qsTr("Bilan");enabled:!controller.state.training;onClicked:win.parts.reviewDialog.open()}
        }
        SplitView {
            id:analysisSplit;Layout.minimumHeight:365*win.textScale;
            property real savedRatio:controller.preferences.analysisPanelRatio
            readonly property real fittedBoardWidth:Math.max(290,Math.min(width*savedRatio,width-312-(leftDock.visible?leftDock.width+5:0)))
            onFittedBoardWidthChanged:if(boardPanel&&!resizing)boardPanel.SplitView.preferredWidth=fittedBoardWidth
            objectName:"analysisSplit"
            Layout.fillWidth:true;Layout.fillHeight:true;orientation:Qt.Horizontal
            onResizingChanged:if(!resizing&&width>0)controller.setPreference("analysisPanelRatio",boardPanel.width/width)
            handle:Rectangle {implicitWidth:5;color:SplitHandle.hovered||SplitHandle.pressed?win.line:"transparent";Rectangle {anchors.horizontalCenter:parent.horizontalCenter;width:1;height:parent.height;color:win.line}}
            DockColumn {
                id:leftDock;objectName:"leftDock";dock:win;zone:"left"
                visible:!win.boardOnly&&stacks.length>0
                SplitView.preferredWidth:Math.round((win.locate(win.dockLayout,"reader")?460:300)*win.uiScale);SplitView.minimumWidth:220
            }
            ColumnLayout {
                id:boardPanel;objectName:"boardPanel";SplitView.preferredWidth:analysisSplit.fittedBoardWidth;SplitView.minimumWidth:290;spacing:win.height<820?5:10
                // La question de l'entraîneur pendant les questions : l'énoncé, les
                // indices déjà donnés et les points encore à prendre.
                Rectangle {objectName:"coachAlert";visible:!!win.coachWarning
                    Layout.fillWidth:true;Layout.leftMargin:Math.max(0,(parent.width-chessboard.width)/2);Layout.rightMargin:Layout.leftMargin
                    implicitHeight:alertRow.implicitHeight+12;radius:8;color:Qt.rgba(.75,.3,.2,.16);border.color:"#b3402f"
                    RowLayout {id:alertRow;anchors.fill:parent;anchors.margins:6;spacing:8
                        Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:win.coachWarning?qsTr("%1 perd gros : attention à %2.").arg(win.coachWarning.move).arg(win.coachWarning.reply):""}
                        TButton {objectName:"coachTakeBack";accent:true;text:qsTr("Reprendre");onClicked:{win.coachWarning=null;controller.takeBack()}}
                        TButton {text:qsTr("Continuer");onClicked:win.coachWarning=null}
                    }
                }
                MaiaBanner {backend:controller;Layout.fillWidth:true;Layout.leftMargin:Math.max(0,(parent.width-chessboard.width)/2);Layout.rightMargin:Layout.leftMargin}
                Rectangle {objectName:"coachPanel";visible:controller.state.coach.points!==undefined
                    Layout.fillWidth:true;Layout.leftMargin:Math.max(0,(parent.width-chessboard.width)/2);Layout.rightMargin:Layout.leftMargin
                    implicitHeight:coachText.implicitHeight+16;radius:8;color:"transparent";border.color:win.accent
                    ColumnLayout {id:coachText;anchors.fill:parent;anchors.margins:8;spacing:2
                        Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;font.weight:Font.DemiBold
                            text:controller.state.coach.text||qsTr("Trouvez le meilleur coup.")}
                        Rows {model:controller.state.coach.hints||[]
                            Label {required property string modelData;Layout.fillWidth:true;wrapMode:Text.WordWrap;text:"• "+modelData}}
                        Label {color:win.muted;text:qsTr("Points à prendre : %1 · essais restants : %2").arg(controller.state.coach.points||0).arg(controller.state.coach.tries||0)}
                    }
                }
                // Ces rangées suivent la largeur de l’échiquier sans la renvoyer à la colonne qui
                // le mesure : autrement les deux se recalculaient l’un l’autre sans se poser.
                Item {Layout.fillWidth:true;implicitHeight:children[0].implicitHeight
                    RowLayout {anchors.horizontalCenter:parent.horizontalCenter;width:Math.min(parent.width,chessboard.width)
                        BoardPortrait {objectName:"portraitTop";backend:controller;white:!!controller.state.flipped;side:Math.round(32*controller.preferences.uiScale)}
                        Rectangle {Layout.preferredWidth:10;Layout.preferredHeight:10;Layout.alignment:Qt.AlignVCenter;radius:4;color:controller.state.flipped?"#ffffff":"#1d2125";border.color:"#1d2125"}
                        Label {Layout.fillWidth:true;elide:Text.ElideRight;text:controller.state.flipped?controller.state.whiteName:controller.state.blackName;font.weight:Font.DemiBold}
                        Label {objectName:"takenTop";text:win.takenLine(!!controller.state.flipped);color:win.muted;font.pixelSize:Math.round(13*controller.preferences.textScale)}
                        Label {text:controller.state.clockRunning?(controller.state.flipped?controller.state.whiteClock:controller.state.blackClock):((controller.state.flipped?controller.state.tags.WhiteElo:controller.state.tags.BlackElo)||"");color:win.muted}
                }}
                Item {
                    id:boardArea
                    Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:200
                    // La barre prend sa place d'abord : si l'échiquier se dimensionnait
                    // sur la largeur totale, les deux se poursuivraient sans se poser.
                    readonly property real barSpace:controller.preferences.evalBar?28:0
                    readonly property real fullSide:Math.max(0,Math.min(width-12-barSpace,height-12))
                    // Pendant qu'on tire la poignée, la taille suit la souris ; elle n'est
                    // enregistrée qu'au lâcher.
                    property real dragScale:-1
                    readonly property real side:fullSide*(dragScale>=0?dragScale:controller.preferences.boardScale)
                    Row {
                        anchors.centerIn:parent;spacing:boardArea.barSpace>0?5:0
                        // Hauteur tenue de l'échiquier lui-même, et non recalculée à
                        // côté : deux calculs parallèles finissent toujours par
                        // diverger d'un arrondi, et la barre ne tombe plus juste.
                        EvalBar {visible:boardArea.barSpace>0;width:22;height:chessboard.height;anchors.verticalCenter:parent.verticalCenter;backend:controller;flipped:controller.state.flipped}
                        Item {
                            width:boardArea.side+12;height:width;anchors.verticalCenter:parent.verticalCenter
                            // Une ombre douce plutôt qu'un cadre : l'échiquier se détache du
                            // fond comme une planche posée, sans filet autour.
                            Repeater {model:3
                                Rectangle {required property int index
                                    anchors.centerIn:parent;anchors.verticalCenterOffset:2+index
                                    width:boardArea.side+4*(index+1);height:width;radius:8+3*index
                                    // Elle se couche avec le plateau incliné : droite, elle restait derrière lui.
                                    transform:Rotation {origin.x:width/2;origin.y:height;axis.x:1;axis.y:0;axis.z:0;angle:controller.preferences.boardTilt||0}
                                    color:"#000000";opacity:(win.light?.07:.22)/(index+1)}}
                            // La poignée de Lichess : tirer le coin agrandit ou réduit l'échiquier.
                            // Au-delà de la place disponible, la colonne de l'échiquier s'élargit
                            // aux dépens des panneaux ; un double-clic rend la pleine taille.
                            Item {
                                id:boardGrip;objectName:"boardResizeGrip"
                                z:2;width:20;height:20;anchors.right:parent.right;anchors.bottom:parent.bottom
                                visible:!controller.state.training
                                property real startSide:0
                                property real startPanel:0
                                Canvas {anchors.fill:parent;opacity:gripArea.containsMouse||gripArea.pressed?1:.55
                                    onPaint:{var g=getContext("2d");g.reset();g.strokeStyle=win.muted;g.lineWidth=1.5
                                        for(var k=4;k<=12;k+=4){g.beginPath();g.moveTo(width-k,height-1);g.lineTo(width-1,height-k);g.stroke()}}}
                                // Une MouseArea et non un DragHandler : l'échiquier dessous prendrait
                                // le clic avant que le glisser ne commence.
                                MouseArea {
                                    id:gripArea;anchors.fill:parent;hoverEnabled:true;cursorShape:Qt.SizeFDiagCursor;preventStealing:true
                                    property point startAt
                                    onPressed:function(mouse){var p=mapToItem(null,mouse.x,mouse.y);startAt=Qt.point(p.x,p.y)
                                        boardGrip.startSide=boardArea.side;boardGrip.startPanel=boardPanel.width;boardArea.dragScale=controller.preferences.boardScale}
                                    onPositionChanged:function(mouse){if(!pressed)return
                                        var p=mapToItem(null,mouse.x,mouse.y)
                                        var wanted=boardGrip.startSide+Math.max(p.x-startAt.x,p.y-startAt.y)
                                        var room=Math.max(1,boardArea.fullSide)
                                        boardArea.dragScale=Math.max(.5,Math.min(1,wanted/room))
                                        // Plus grand que la place : la colonne s'élargit, jusqu'à laisser 312 px aux panneaux.
                                        if(wanted>room)boardPanel.SplitView.preferredWidth=Math.min(analysisSplit.width-312,boardGrip.startPanel+(wanted-boardGrip.startSide))}
                                    onReleased:{if(boardArea.dragScale>=0)controller.setPreference("boardScale",boardArea.dragScale)
                                        boardArea.dragScale=-1;if(analysisSplit.width>0)controller.setPreference("analysisPanelRatio",boardPanel.width/analysisSplit.width)}
                                    onDoubleClicked:{boardArea.dragScale=-1;controller.setPreference("boardScale",1)}
                                }
                                ToolTip.visible:gripArea.containsMouse&&!gripArea.pressed;ToolTip.delay:600
                                ToolTip.text:qsTr("Tirer pour redimensionner l’échiquier ; double-clic : pleine taille")
                            }
                            Board {id:chessboard;objectName:"chessboard";backend:controller;cornerRadius:5;hint:win.hint;
                                // L'inclinaison en perspective donne le relief ; les clics suivent la transformation.
                                transform:Rotation {origin.x:chessboard.width/2;origin.y:chessboard.height;axis.x:1;axis.y:0;axis.z:0;angle:controller.preferences.boardTilt||0}
                                onTextRequested:function(square){win.parts.squareTextDialog.ask(square)};hintThreat:!!controller.state.threat;pathLine:{const l=controller.engineLines[0];return controller.state.analysis&&controller.preferences.enginePaths&&!controller.state.threat&&!controller.state.training&&!controller.state.playing&&l&&l.fen===controller.engineFen?(l.uci||""):""}
                                hintMoves:controller.state.analysis&&controller.preferences.engineArrows&&!controller.preferences.enginePaths&&!controller.state.training&&!controller.state.playing?controller.engineLines.filter(l=>l.fen===controller.engineFen).slice(0,3).map(l=>(l.uci||"").split(" ")[0]).filter(m=>m.length>=4).join(" "):"";coordinates:controller.preferences.coordinates;width:boardArea.side;height:width;anchors.centerIn:parent
                                reviewMarks:(controller.state.mistake||{}).marks||win.reviewSpot.marks||[]}
                        }
                    }
                }
                Item {Layout.fillWidth:true;implicitHeight:children[0].implicitHeight
                    RowLayout {anchors.horizontalCenter:parent.horizontalCenter;width:Math.min(parent.width,chessboard.width)
                        BoardPortrait {objectName:"portraitBottom";backend:controller;white:!controller.state.flipped;side:Math.round(32*controller.preferences.uiScale)}
                        Rectangle {Layout.preferredWidth:10;Layout.preferredHeight:10;Layout.alignment:Qt.AlignVCenter;radius:4;color:controller.state.flipped?"#1d2125":"#ffffff";border.color:"#1d2125"}
                        Label {Layout.fillWidth:true;elide:Text.ElideRight;text:controller.state.flipped?controller.state.blackName:controller.state.whiteName;font.weight:Font.DemiBold}
                        Label {objectName:"takenBottom";text:win.takenLine(!controller.state.flipped);color:win.muted;font.pixelSize:Math.round(13*controller.preferences.textScale)}
                        Label {text:controller.state.clockRunning?(controller.state.flipped?controller.state.blackClock:controller.state.whiteClock):((controller.state.flipped?controller.state.tags.BlackElo:controller.state.tags.WhiteElo)||"");color:win.muted}
                }}
                Item {Layout.fillWidth:true;implicitHeight:children[0].implicitHeight
                    RowLayout {id:boardTools;readonly property bool roomy:width>=620*controller.preferences.uiScale;spacing:6
                        anchors.horizontalCenter:parent.horizontalCenter;width:Math.min(parent.width,Math.max(chessboard.width,476))
                        TButton {text:"|◀";glyph:"nav-first";implicitWidth:38;padding:4;enabled:controller.state.canBack&&!controller.state.training;onClicked:controller.step(-2);Accessible.name:qsTr("Début de la partie");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Début")}
                        TButton {text:"◀";glyph:"nav-back";implicitWidth:38;padding:4;enabled:controller.state.canBack&&!controller.state.training;onClicked:controller.step(-1);Accessible.name:qsTr("Coup précédent");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Coup précédent")}
                        TButton {text:"▶";glyph:"nav-forward";implicitWidth:38;padding:4;enabled:controller.state.canForward&&!controller.state.training;onClicked:controller.step(1);Accessible.name:qsTr("Coup suivant");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Coup suivant")}
                        TButton {objectName:"autoplay";text:win.parts.autoplay.running?"❚❚":"▶▶";glyph:win.parts.autoplay.running?"nav-pause":"nav-play";implicitWidth:38;padding:4;enabled:win.parts.autoplay.running||(controller.state.canForward&&!controller.state.training);onClicked:win.parts.autoplay.running=!win.parts.autoplay.running;Accessible.name:win.parts.autoplay.running?qsTr("Arrêter la lecture"):qsTr("Lire la partie");ToolTip.visible:hovered||visualFocus;ToolTip.text:(win.parts.autoplay.running?qsTr("Arrêter la lecture"):qsTr("Lire la partie"))+" ("+qsTr("Espace")+")"}
                        TButton {text:"▶|";glyph:"nav-last";implicitWidth:38;padding:4;enabled:controller.state.canForward&&!controller.state.training;onClicked:controller.step(2);Accessible.name:qsTr("Fin de la variante");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Fin de la variante")}
                        TButton {text:"⇅";glyph:"flip";implicitWidth:Math.max(38,contentItem.implicitWidth+12);onClicked:controller.flip();Accessible.name:qsTr("Retourner l’échiquier");ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Retourner l’échiquier · F")}
                        // Taper un coup plutôt que le jouer à la souris : « Cf3 », « e4 », « O-O ».
                        // Entrée le joue dès qu'un seul coup répond ; les candidats s'affichent
                        // pendant la frappe.
                        TTextField {id:moveEntry;objectName:"moveEntry";visible:!controller.state.training&&(boardPanel.width>=600||activeFocus);Layout.preferredWidth:84*controller.preferences.uiScale;Layout.preferredHeight:26*controller.preferences.uiScale
                            placeholderText:qsTr("Coup…");selectByMouse:true;Accessible.name:qsTr("Taper un coup")
                            readonly property var matches:text.length?controller.typedMoves(text):[]
                            color:text.length&&!matches.length?controller.preferences.bad:win.fg
                            onAccepted:{if(controller.playTyped(text))text=""}
                            Keys.onEscapePressed:{text="";focus=false}
                            ToolTip.visible:activeFocus&&text.length>0
                            ToolTip.text:matches.length===0?qsTr("Aucun coup légal ne s’écrit ainsi"):matches.length===1?qsTr("Entrée : %1").arg(matches[0].san)
                                :matches.slice(0,8).map(function(m){return m.san}).join(" · ")+(matches.length>8?" …":"")}
                        Item {Layout.fillWidth:true}
                        TButton {id:positionActions;objectName:"positionActions";text:boardTools.roomy?qsTr("Position  ⋯"):"⋯";visible:!controller.state.training;onClicked:positionMenu.open();Accessible.name:qsTr("Outils de la position")
                            Menu {id:positionMenu;y:-height
                                MenuItem {text:qsTr("Éditer la position");onTriggered:win.parts.positionEditor.open()}
                                MenuItem {text:qsTr("Copier la FEN");onTriggered:controller.copyText("fen")}
                                MenuItem {text:qsTr("Ouvrir sur un téléphone (QR)…");onTriggered:win.parts.positionQr.open()}
                                MenuItem {text:qsTr("Charger une FEN");onTriggered:win.parts.fenDialog.open()}
                                MenuItem {text:qsTr("Exporter le diagramme");onTriggered:win.parts.diagramDialog.open()}
                                MenuSeparator {}
                                MenuItem {text:controller.state.playing?qsTr("Arrêter la partie"):qsTr("Jouer une partie");onTriggered:controller.state.playing?controller.stopPlaying():win.parts.playDialog.open()}
                            }
                        }
                        Label {objectName:"ruleElo";visible:controller.state.ruleElo>0;text:qsTr("Adversaire : %1 Elo").arg(controller.state.ruleElo||0);color:win.muted}
                        TButton {objectName:"playHint";text:qsTr("Indice");visible:controller.state.playing;onClicked:controller.askHint()
                            ToolTip.visible:hovered;ToolTip.text:qsTr("Montre la pièce à jouer.")}
                        TButton {objectName:"takeBackButton";text:controller.state.takeBacksLeft>=0?qsTr("Reprendre")+" ("+controller.state.takeBacksLeft+")":qsTr("Reprendre");visible:controller.state.playing&&boardTools.roomy;enabled:controller.state.canBack&&controller.state.takeBacksLeft!==0;onClicked:controller.takeBack()}
                        TButton {text:controller.state.playing?qsTr("Arrêter"):qsTr("Jouer");visible:!controller.state.training&&boardTools.roomy;onClicked:controller.state.playing?controller.stopPlaying():win.parts.playDialog.open()}
                }}
                // L'état et la réfutation d'un bilan partagent une bande de hauteur fixe :
                // la note, ajoutée sous l'échiquier, le faisait rétrécir à chaque erreur.
                Item {
                    id:boardMessage
                    readonly property string note:(controller.state.mistake||{}).note||win.reviewSpot.note||""
                    Layout.fillWidth:true
                    Layout.preferredHeight:Math.ceil(2.6*12*controller.preferences.textScale)+4
                    Label {objectName:"reviewNote";visible:boardMessage.note!=="";text:boardMessage.note
                        anchors.fill:parent;anchors.leftMargin:8;anchors.rightMargin:8
                        color:"#c0523f";wrapMode:Text.WordWrap;maximumLineCount:2;elide:Text.ElideRight
                        horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
                        font.pixelSize:Math.round(12*controller.preferences.textScale)
                        HoverHandler {id:noteHover}
                        ToolTip.visible:noteHover.hovered&&truncated;ToolTip.text:text}
                    // Une bifurcation : les coups possibles, celui que → jouera en évidence
                    // (↑ ↓ pour en changer), comme sous l'échiquier de Lichess.
                    TableNote {id:tableNote;backend:controller;visible:text!==""&&boardMessage.note==="";anchors.fill:parent;font.pixelSize:Math.round(12*controller.preferences.textScale)}
                    Row {objectName:"forkChooser";visible:boardMessage.note===""&&!tableNote.visible&&(controller.state.fork||[]).length>1
                        anchors.centerIn:parent;spacing:6
                        Repeater {model:controller.state.fork||[]
                            AbstractButton {required property var modelData;required property int index
                                readonly property bool chosen:index===(controller.state.forkChoice||0)
                                height:Math.round(22*win.textScale);width:forkText.implicitWidth+16
                                Accessible.name:modelData.san;Accessible.selected:chosen
                                contentItem:Label {id:forkText;text:modelData.san;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
                                    font.weight:parent.chosen?Font.DemiBold:Font.Normal;color:parent.chosen?win.fg:win.muted}
                                background:Rectangle {radius:4;color:parent.chosen?Qt.rgba(win.accent.r,win.accent.g,win.accent.b,.18):"transparent"
                                    border.color:parent.chosen?win.accent:win.line}
                                onClicked:controller.navigate(modelData.id)}}
                        Label {text:"↑ ↓  →";color:win.muted;anchors.verticalCenter:parent.verticalCenter
                            font.pixelSize:Math.round(10*controller.preferences.textScale)}
                    }
                    TButton {objectName:"completeRepertoire";anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter;flat:true
                        // L'adversaire sort de ce qui était préparé : son coup entre au répertoire d'ici.
                        visible:boardMessage.note===""&&(controller.state.fork||[]).length<2&&!!win.repertoireSpot.name&&!win.repertoireSpot.inside
                        text:qsTr("Ajouter au répertoire");onClicked:controller.completeRepertoire()
                        ToolTip.visible:hovered;ToolTip.text:qsTr("%1 entre dans « %2 », à la suite des coups déjà préparés.").arg(win.repertoireSpot.move||"").arg(win.repertoireSpot.name||"")
                        id:completeButton}
                    Label {visible:boardMessage.note===""&&(controller.state.fork||[]).length<2;anchors.centerIn:parent;anchors.horizontalCenterOffset:completeButton.visible?-completeButton.width/2:0
                        text:win.systemText(controller.state.clockResult||controller.state.status)+win.repertoireNoteText;color:win.accent
                        width:Math.min(implicitWidth,parent.width-16-(completeButton.visible?completeButton.width:0));elide:Text.ElideRight
                        font.pixelSize:Math.round(11*controller.preferences.textScale)}
                }
                DockColumn {
                    objectName:"bottomDock";dock:win;zone:"bottom"
                    visible:!win.boardOnly&&stacks.length>0
                    Layout.fillWidth:true;Layout.preferredHeight:Math.min(Math.round(210*win.textScale),win.height*.24)
                }
            }
            // Right column, ChessBase style: notation, tree and book above, the engine pane below.
            // Les colonnes de panneaux, à la manière de Scid vs. PC : chaque panneau se
            // glisse par son onglet d'une pile à l'autre ou sur un bord (DockStack.qml).
            DockColumn {
                id:analysisPanel;objectName:"analysisPanel";dock:win;zone:"right"
                visible:!win.boardOnly&&stacks.length>0
                SplitView.fillWidth:true;SplitView.minimumWidth:300
            }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// L'accueil est un tableau de bord : ce qui attend aujourd'hui, l'étude en cours en
// vignette, les dernières parties, les comptes en ligne. Il répétait auparavant
// l'échiquier de l'analyse en grand, sans rien dire de plus.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
ScrollView {
    id:root
    required property var backend
    property var p:backend.preferences
    readonly property real gap:16*p.uiScale
    signal newStudy()
    signal importStudy()
    signal resumeStudy()
    signal showLibrary()
    signal showTraining()
    signal showRepertoires()
    signal showPreparation()
    signal showEngines()
    signal showAccounts()
    signal showActivity()
    contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
    // L'accueil se compose : chaque carte se cache et se déplace, l'ordre est gardé.
    property bool composing:false
    readonly property var cards:["today","recent","news","library","goals","dayGame","activity","prepare"]
    readonly property var order:{
        const kept=(p.homeOrder||[]).filter(k=>cards.includes(k))
        return kept.concat(cards.filter(k=>!kept.includes(k)))
    }
    readonly property var hidden:p.homeHidden||[]
    readonly property var shownCards:order.filter(k=>composing||!hidden.includes(k)&&(k!=="dayGame"||dayGame.fens.length>1)&&(k!=="news"||news.waiting))
    function toggleCard(key){backend.setPreference("homeHidden",hidden.includes(key)?hidden.filter(k=>k!==key):hidden.concat(key))}
    function moveCard(key,step){
        const next=order.slice(),from=next.indexOf(key),to=from+step
        if(to<0||to>=next.length)return
        next.splice(from,1);next.splice(to,0,key)
        backend.setPreference("homeOrder",next)
    }
    // Une carte : un titre et son contenu, sur le fond des panneaux.
    component Card: Rectangle {
        id:card
        property string heading
        property string key // vide : la carte ne se déplace pas
        readonly property int place:root.shownCards.indexOf(key)
        readonly property bool off:key!==""&&root.hidden.includes(key)
        default property alias content:body.data
        // Les cartes d'une même rangée prennent la même hauteur : à la hauteur de leur
        // contenu, elles laissaient des trous inégaux dans la grille.
        Layout.fillWidth:true;Layout.fillHeight:true
        implicitHeight:body.implicitHeight+2*root.gap
        radius:8;color:root.p.panel;border.color:root.p.line
        ColumnLayout {
            id:body;anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:root.gap;spacing:10
            RowLayout {
                Layout.fillWidth:true;spacing:4
                Label {text:card.heading;font.weight:Font.DemiBold;visible:text.length>0;Layout.fillWidth:true;elide:Text.ElideRight;opacity:card.off?.5:1}
                TButton {visible:root.composing&&card.key!=="";flat:true;text:"↑";enabled:card.place>0;Accessible.name:qsTr("Avancer");onClicked:root.moveCard(card.key,-1)}
                TButton {visible:root.composing&&card.key!=="";flat:true;text:"↓";enabled:card.place<root.cards.length-1;Accessible.name:qsTr("Reculer");onClicked:root.moveCard(card.key,1)}
                TButton {visible:root.composing&&card.key!=="";text:card.off?qsTr("Montrer"):qsTr("Cacher");onClicked:root.toggleCard(card.key)}
            }
        }
    }
    // Celle-ci prend la place que lui donne `cardGrid` : changer le rang d'un élément dans un
    // GridLayout pendant qu'il se mesure fait tomber Qt.
    component MovableCard: Card {
        readonly property int row:Math.floor(place/cardGrid.columns)
        visible:place>=0
        x:place<0?0:(place%cardGrid.columns)*(cardGrid.cell+root.gap)
        y:place<0?0:cardGrid.tops[row]||0
        width:cardGrid.cell;height:place<0?0:cardGrid.heights[row]||0
    }
    function resultText(result){return result==="1/2-1/2"?"½-½":(result||"*")}
    ColumnLayout {
        width:root.availableWidth;spacing:root.gap
        RowLayout {
            Layout.fillWidth:true;spacing:12
            ColumnLayout {
                Layout.fillWidth:true;spacing:0
                Label {text:"Trait64";font.pixelSize:Math.round(24*root.p.textScale);font.weight:Font.DemiBold}
                Label {Layout.fillWidth:true;elide:Text.ElideRight;color:root.p.muted;font.pixelSize:Math.round(12*root.p.textScale)
                    text:qsTr("Vos parties, votre analyse, votre progression — sur votre machine.")}
            }
            TButton {objectName:"composeHome";flat:!root.composing;accent:root.composing;text:root.composing?qsTr("Terminé"):qsTr("Composer l’accueil");onClicked:root.composing=!root.composing}
            TButton {text:qsTr("Nouvelle étude");accent:!root.composing;onClicked:root.newStudy()}
            TButton {text:qsTr("Importer un PGN");onClicked:root.importStudy()}
        }
        // L'étude en cours à gauche, les quatre cartes à droite deux par deux ; une seule
        // colonne quand la fenêtre est étroite.
        GridLayout {
            id:grid;objectName:"homeDashboard"
            Layout.fillWidth:true;columnSpacing:root.gap;rowSpacing:root.gap
            readonly property bool wide:root.availableWidth>=900*root.p.uiScale
            columns:wide?2:1
            // L'étude en cours, en vignette : on la reprend d'un clic.
            Card {
                objectName:"homeStudyCard";heading:qsTr("Étude en cours")
                Layout.fillWidth:!grid.wide;Layout.preferredWidth:grid.wide?Math.min(380*root.p.uiScale,root.availableWidth*.34):-1
                Item {
                    id:thumbnailBox
                    Layout.fillWidth:true;Layout.preferredHeight:Math.min(width,300*root.p.uiScale)
                    // Construite seulement quand l'accueil est affiché : cachée, elle suivait
                    // quand même chaque coup de l'analyse et doublait le travail de l'échiquier.
                    // Le Loader prend la taille de l'échiquier, et non l'inverse : rempli sur la
                    // boîte, il étirait l'échiquier à sa largeur sous Qt 6.8 (348 × 300).
                    Loader {active:root.visible;anchors.horizontalCenter:parent.horizontalCenter
                        width:Math.min(thumbnailBox.width,300*root.p.uiScale);height:width
                        sourceComponent:Board {id:thumbnail;objectName:"homeBoard";backend:root.backend;coordinates:false;interactive:false}}
                    TapHandler {onTapped:root.resumeStudy()}
                    HoverHandler {cursorShape:Qt.PointingHandCursor}
                }
                Label {text:root.backend.state.title;wrapMode:Text.WordWrap;Layout.fillWidth:true}
                Label {text:root.backend.state.dirty?qsTr("Modifications conservées dans votre session."):qsTr("Votre position vous attend.");wrapMode:Text.WordWrap;Layout.fillWidth:true;color:root.p.muted}
                TButton {text:qsTr("Reprendre l’analyse");accent:true;Layout.fillWidth:true;onClicked:root.resumeStudy()}
            }
            // Les cartes d'une rangée prennent la hauteur de la plus haute.
            Item {
            id:cardGrid
            Layout.fillWidth:true;Layout.alignment:Qt.AlignTop
            readonly property int columns:root.availableWidth>=700*root.p.uiScale?2:1
            readonly property real cell:Math.floor((width-root.gap*(columns-1))/columns)
            readonly property var heights:{
                const rows=[]
                for(let i=0;i<children.length;++i) {
                    const card=children[i]
                    if(card.place>=0)rows[card.row]=Math.max(rows[card.row]||0,card.implicitHeight)
                }
                return rows
            }
            readonly property var tops:heights.reduce((at,h)=>at.concat(at[at.length-1]+h+root.gap),[0])
            implicitHeight:Math.max(0,tops[tops.length-1]-root.gap)
            // Ce qui attend aujourd'hui : révisions, objectif du jour, puzzles.
            MovableCard {
                id:today;objectName:"homeTodayCard";key:"today";heading:qsTr("Aujourd’hui")
                readonly property int due:root.backend.stats.due||0
                readonly property int done:root.backend.stats.todayReviews||0
                readonly property int goal:Math.max(1,root.p.dailyGoal||10)
                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap
                    text:today.due>0?controller.counted(qsTr("%1 carte(s) à réviser.").arg(today.due)):qsTr("Aucune carte à réviser : tout est à jour.")}
                Label {objectName:"homeRound";Layout.fillWidth:true;wrapMode:Text.WordWrap;visible:text.length>0;textFormat:Text.PlainText
                    text:{root.p.nextRound;return root.backend.nextRoundText().join("\n")}}
                ProgressBar {Layout.fillWidth:true;from:0;to:today.goal;value:Math.min(today.done,today.goal)}
                Label {Layout.fillWidth:true;color:root.p.muted;font.pixelSize:Math.round(11*root.p.textScale)
                    text:qsTr("Objectif du jour : %1 sur %2").arg(today.done).arg(today.goal)}
                RowLayout {Layout.fillWidth:true
                    TButton {text:qsTr("S’entraîner");accent:today.due>0;Layout.fillWidth:true;onClicked:root.showTraining()}
                    TButton {text:qsTr("Mes répertoires");Layout.fillWidth:true;onClicked:root.showRepertoires()}
                }
                TButton {objectName:"homeMistakes";visible:(root.backend.puzzles.mine||0)>0;enabled:!root.backend.busy
                    text:qsTr("S’exercer sur mes fautes");Layout.fillWidth:true;onClicked:root.backend.startPuzzle("","mine")}
            }
            // Ce que les forts joueurs viennent d'inventer dans vos lignes.
            MovableCard {
                id:news;objectName:"homeNewsCard";key:"news";heading:qsTr("Nouveau dans vos lignes")
                readonly property var rows:root.backend.preparationNews
                readonly property bool waiting:rows.length>0
                Label {visible:!news.waiting;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:root.p.muted
                    text:qsTr("Rien pour l’instant. À chaque import, Trait64 cherche les coups nouveaux des forts joueurs dans vos répertoires.")}
                Repeater {model:news.rows.slice(0,4)
                    delegate:ItemDelegate {required property var modelData
                        Layout.fillWidth:true;implicitHeight:Math.max(30*root.p.uiScale,found.implicitHeight+8)
                        Accessible.name:move.text+", "+modelData.white+" – "+modelData.black
                        background:Rectangle {radius:4;color:parent.hovered||parent.visualFocus?root.p.raised:"transparent"}
                        contentItem:RowLayout {id:found;spacing:8
                            Label {id:move;font.weight:Font.DemiBold;text:Math.floor(modelData.ply/2)+1+(modelData.ply%2?"… ":". ")+root.backend.moveLabel(modelData.san)}
                            Label {text:modelData.white+" – "+modelData.black;elide:Text.ElideRight;Layout.fillWidth:true;color:root.p.muted}
                        }
                        onClicked:root.backend.loadGameAtPly(modelData.id,modelData.ply+1)
                    }
                }
                TButton {visible:news.waiting;text:qsTr("Tout marquer comme vu");flat:true;Layout.fillWidth:true;onClicked:root.backend.dismissPreparationNews()}
            }
            // Les dernières parties, avec leur résultat.
            MovableCard {
                objectName:"homeRecentCard";key:"recent";heading:qsTr("Dernières parties")
                Label {visible:root.backend.games.length===0;text:qsTr("Importez vos parties pour commencer.");color:root.p.muted;wrapMode:Text.WordWrap;Layout.fillWidth:true}
                Repeater {model:Math.min(5,root.backend.games.length)
                    delegate:ItemDelegate {required property int index;property var game:root.backend.games[index]||({})
                        Layout.fillWidth:true;implicitHeight:Math.max(30*root.p.uiScale,line.implicitHeight+8)
                        Accessible.name:(game.white||"")+" — "+(game.black||"")
                        background:Rectangle {radius:4;color:parent.hovered||parent.visualFocus?root.p.raised:"transparent";border.color:parent.visualFocus?root.p.accentColor:"transparent"}
                        contentItem:RowLayout {id:line;spacing:8
                            Label {text:(game.white||"?")+" — "+(game.black||"?");elide:Text.ElideRight;Layout.fillWidth:true}
                            Label {text:root.resultText(game.result);color:root.p.muted;font.weight:Font.DemiBold}
                        }
                        onClicked:root.backend.loadGame(game.id)
                    }
                }
                TButton {text:qsTr("Afficher la bibliothèque")+"  →";flat:true;Layout.fillWidth:true;onClicked:root.showLibrary()}
            }
            // La bibliothèque en chiffres et les comptes en ligne.
            MovableCard {
                objectName:"homeLibraryCard";key:"library";heading:qsTr("Bibliothèque")
                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap
                    text:((root.backend.stats.games||0)===1?qsTr("Une partie"):qsTr("%1 parties").arg(root.backend.stats.games||0))+" · "+controller.counted(qsTr("%1 favorite(s)").arg(root.backend.stats.favorites||0))}
                Repeater {model:root.backend.onlineAccounts
                    delegate:RowLayout {required property var modelData;Layout.fillWidth:true
                        Label {Layout.fillWidth:true;elide:Text.ElideRight
                            text:(modelData.site==="lichess"?"Lichess":"Chess.com")+" · "+modelData.user}
                        Label {color:root.p.muted;font.pixelSize:Math.round(11*root.p.textScale)
                            text:modelData.syncing?qsTr("synchronisation…"):modelData.lastSync>0?new Date(modelData.lastSync).toLocaleDateString(Qt.locale(controller.preferences.language==="auto"?"":controller.preferences.language),Locale.ShortFormat):qsTr("jamais")}
                    }
                }
                RowLayout {Layout.fillWidth:true
                    TButton {text:root.backend.onlineAccounts.length?qsTr("Synchroniser"):qsTr("Ajouter un compte en ligne");Layout.fillWidth:true
                        onClicked:root.backend.onlineAccounts.length?root.backend.syncAllAccounts():root.showAccounts()}
                    TButton {text:qsTr("Moteurs");Layout.fillWidth:true;onClicked:root.showEngines()}
                }
            }
            // Objectifs de progression : une cible par semaine, les huit dernières en pastilles.
            MovableCard {
                id:goals;objectName:"homeGoalsCard";key:"goals";heading:qsTr("Objectifs")
                property var report:[]
                function refresh(){root.backend.requestGoals()}
                Component.onCompleted:refresh()
                onVisibleChanged:if(visible)refresh()
                Connections {target:root.backend;function onGoalsReady(report){goals.report=report}function onProfilesChanged(){goals.refresh()}function onLibraryChanged(){goals.refresh()}}
                readonly property var metrics:({
                    games:{label:qsTr("Parties par semaine"),unit:"",step:1,start:10},
                    score:{label:qsTr("Score"),unit:" %",step:5,start:55},
                    accuracy:{label:qsTr("Précision moyenne"),unit:"",step:1,start:80},
                    blunders:{label:qsTr("Gaffes par partie, au plus"),unit:"",step:0.1,start:1},
                    zeitnot:{label:qsTr("Parties en zeitnot, au plus"),unit:" %",step:5,start:30},
                    puzzles:{label:qsTr("Exercices réussis par semaine"),unit:"",step:5,start:30}})
                function shown(value,metric){return value===undefined||value===null?"—":(Math.round(value*10)/10).toLocaleString(Qt.locale(),"f",metric==="blunders"?1:0)+metrics[metric].unit}
                Label {visible:root.backend.profiles.length===0;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:root.p.muted
                    text:qsTr("Créez un profil (page Profils) pour vous fixer des objectifs.")}
                Label {visible:root.backend.profiles.length>0&&goals.report.length===0;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:root.p.muted
                    text:qsTr("Fixez-vous une cible par semaine : moins de gaffes, plus d’exercices, moins de zeitnot…")}
                Repeater {model:goals.report
                    delegate:ColumnLayout {required property var modelData;readonly property var entry:modelData;Layout.fillWidth:true;spacing:6
                        Label {visible:goals.report.length>1;text:entry.profile;color:root.p.muted;font.pixelSize:Math.round(11*root.p.textScale)}
                        Rows {model:entry.goals
                            delegate:RowLayout {id:goalRow;required property var modelData;Layout.fillWidth:true;spacing:8
                                readonly property var now:modelData.values[modelData.values.length-1]
                                ColumnLayout {Layout.fillWidth:true;spacing:2
                                    Label {Layout.fillWidth:true;elide:Text.ElideRight
                                        text:goals.metrics[modelData.metric].label+" : "+goals.shown(modelData.target,modelData.metric)}
                                    Label {Layout.fillWidth:true;elide:Text.ElideRight;color:root.p.muted;font.pixelSize:Math.round(11*root.p.textScale)
                                        text:qsTr("Cette semaine : %1").arg(goals.shown(goalRow.now,modelData.metric))+(modelData.streak>1?" · "+qsTr("%1 semaines de suite").arg(modelData.streak):"")}
                                }
                                // Les huit semaines, la plus récente à droite : vert atteint, rouge manqué.
                                Row {spacing:3
                                    Repeater {model:modelData.met.length
                                        Rectangle {required property int index
                                            readonly property var value:modelData.values[index]
                                            width:9*root.p.uiScale;height:width;radius:width/2
                                            color:value===undefined||value===null?root.p.line:modelData.met[index]?controller.preferences.good:controller.preferences.bad
                                            opacity:index===modelData.met.length-1?1:.75
                                            HoverHandler {id:weekHover}
                                            ToolTip.visible:weekHover.hovered;ToolTip.text:goals.shown(value,modelData.metric)}}
                                }
                                TButton {text:"×";flat:true;Accessible.name:qsTr("Retirer l’objectif");onClicked:root.backend.setProfileGoal(entry.profileIndex,modelData.metric,0)}
                            }
                        }
                    }
                }
                RowLayout {visible:root.backend.profiles.length>0;Layout.fillWidth:true;spacing:6
                    TComboBox {id:goalMetric;objectName:"goalMetric";Layout.fillWidth:true
                        model:Object.keys(goals.metrics).map(k=>goals.metrics[k].label)
                        readonly property string key:Object.keys(goals.metrics)[currentIndex]||"games"
                        onActivated:goalTarget.value=goals.metrics[key].start*10}
                    TSpinBox {id:goalTarget;objectName:"goalTarget";from:1;to:10000;editable:true;stepSize:goals.metrics[goalMetric.key].step*10;value:100
                        textFromValue:function(v){return (v/10).toLocaleString(Qt.locale(),"f",goalMetric.key==="blunders"?1:0)}
                        valueFromText:function(t){return Math.round(Number.fromLocaleString(Qt.locale(),t)*10)}}
                    TButton {text:qsTr("Ajouter");objectName:"goalAdd";onClicked:root.backend.setProfileGoal(0,goalMetric.key,goalTarget.value/10)}
                }
            }
            // La partie du jour, tirée de la bibliothèque : la même jusqu'à minuit.
            MovableCard {
                objectName:"homeDayGameCard";key:"dayGame";heading:qsTr("La partie du jour")
                DayGame {id:dayGame;Layout.fillWidth:true;backend:root.backend;side:Math.round(150*root.p.uiScale);onOpened:root.resumeStudy()}
            }
            MovableCard {
                objectName:"homeActivityCard";key:"activity";heading:qsTr("Mon activité")
                ActivityPanel {Layout.fillWidth:true;backend:root.backend;steps:false}
                TButton {text:qsTr("Mes étapes");Layout.fillWidth:true;onClicked:root.showActivity()}
            }
            MovableCard {
                objectName:"homePrepareCard";key:"prepare";heading:qsTr("Préparer")
                Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:root.p.muted
                    text:qsTr("Ce qu’un adversaire joue dans une position, d’après votre bibliothèque et les parties en ligne.")}
                TButton {text:qsTr("Préparer une position");Layout.fillWidth:true;onClicked:root.showPreparation()}
            }
            }
        }
    }
}

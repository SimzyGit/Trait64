import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
ScrollView {id:root
    signal preparePlayer(string name)
    signal prepareOpponent(string name)
    signal importOnline()
    signal showFollowed()
    property var backend
    property var p: backend.preferences
    function systemText(value) {var language=backend.preferences.language;return backend.uiText(value)}
    function sideLabel(o) {return (o.white?qsTr("Blancs"):qsTr("Noirs"))+" · "+o.opening}
    property var profile: backend.playerProfile
;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
ColumnLayout {width:root.availableWidth;height:Math.max(root.availableHeight,implicitHeight);
    spacing:16
    Flow {Layout.fillWidth:true;spacing:8
        Item {Layout.fillWidth:true}
        TButton {objectName:"playersFollowed"
            readonly property int fresh:root.backend.followed.reduce((n,f)=>n+(f.fresh||0),0)
            text:fresh?controller.counted(qsTr("Joueurs suivis · %1 nouvelle(s)").arg(fresh)):qsTr("Joueurs suivis…");accent:fresh>0;onClicked:root.showFollowed()}
        TButton {objectName:"playersImportOnline";text:qsTr("Comptes Lichess / Chess.com");onClicked:root.importOnline()}
        TTextField {id:filter;placeholderText:qsTr("Rechercher un joueur");width:240*root.p.uiScale}
    }
    GridLayout {Layout.fillWidth:true;columns:root.width<620?1:8;Label {text:qsTr("Statistiques calculées depuis les parties de votre bibliothèque locale.");wrapMode:Text.WordWrap;color:root.p.muted;Layout.fillWidth:true} TButton {text:qsTr("Préparer cette position");enabled:!!root.profile.name;onClicked:root.preparePlayer(root.profile.name)} TButton {objectName:"prepareThisPlayer";text:qsTr("Préparer ce joueur…");accent:true;enabled:!!root.profile.name;onClicked:root.prepareOpponent(root.profile.name)} TButton {objectName:"playerPdf";text:qsTr("Dossier PDF…");enabled:!!root.profile.name;onClicked:playerPdfDialog.open()}}
    SplitView {orientation:root.width<620?Qt.Vertical:Qt.Horizontal;Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:350*controller.preferences.fontScale
        handle:Rectangle {implicitWidth:7;implicitHeight:7;color:"transparent";Rectangle {anchors.horizontalCenter:parent.horizontalCenter;width:1;height:parent.height;color:SplitHandle.hovered||SplitHandle.pressed?root.p.accentColor:root.p.line}}
        ListView {id:players;SplitView.preferredHeight:200;SplitView.preferredWidth:240;SplitView.minimumWidth:160;clip:true;model:root.backend.players.filter(function(row){return row.name.toLowerCase().indexOf(filter.text.toLowerCase())>=0});spacing:1;ScrollBar.vertical:ScrollBar{}
            // Le nom sur une ligne, le nombre de parties dessous : réunis dans le texte du
            // délégué, le nom se coupait dès la virgule (« Alpha, A… »).
            delegate:ItemDelegate {id:playerRow;required property var modelData;width:players.width
                readonly property bool current:root.profile.name===modelData.name
                Accessible.name:modelData.name;onClicked:root.backend.inspectPlayer(modelData.name)
                leftPadding:10;rightPadding:10;topPadding:6;bottomPadding:6
                contentItem:Column {spacing:1
                    Label {width:parent.width;text:playerRow.modelData.name;elide:Text.ElideRight;font.weight:playerRow.current?Font.DemiBold:Font.Normal}
                    Label {width:parent.width;text:controller.counted(qsTr("%1 partie(s)").arg(playerRow.modelData.games));color:root.p.muted
                           font.pixelSize:Math.round(11*root.p.textScale)}
                }
                background:Rectangle {radius:4
                    color:playerRow.current?Qt.rgba(root.p.accentColor.r,root.p.accentColor.g,root.p.accentColor.b,.16):playerRow.hovered?root.p.raised:"transparent"
                    border.width:playerRow.visualFocus?2:0;border.color:root.p.accentColor}
            }
        }
        ScrollView {id:profileScroll;SplitView.fillWidth:true;contentWidth:availableWidth;clip:true
            Column {id:profileBody;width:Math.max(1,profileScroll.availableWidth);spacing:18
                // Sa carte : le visage, le nom, l'Elo et sa courbe, le bilan en une barre.
                Label {visible:!root.profile.name;text:qsTr("Choisissez un nom dans la liste : sa fiche réunit ses scores avec chaque couleur, ses ouvertures, ses adversaires, son style et ses dernières parties.");wrapMode:Text.WordWrap;color:root.p.muted;x:20;width:Math.max(1,profileBody.width-20)}
                Rectangle {id:playerCard;x:20;width:Math.max(1,profileBody.width-20);visible:!!root.profile.name;radius:8;color:root.p.panel;border.color:root.p.edge
                    readonly property real k:root.p.textScale
                    height:cardBody.implicitHeight+32*k
                    ColumnLayout {id:cardBody;anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top;anchors.margins:16*playerCard.k;spacing:14*playerCard.k
                        RowLayout {objectName:"playerPortrait";Layout.fillWidth:true;spacing:18*playerCard.k
                            id:face
                            readonly property string fide:((root.profile.links||{}).fide||"").split("/").pop()
                            readonly property int year:Number((((root.profile.recent||[])[0]||{}).date||"").substring(0,4))||0
                            // L'image qu'on lui choisit, sinon la photo libre de Wikimedia Commons.
                            readonly property var portrait:{root.backend.portraits;return root.profile.name?root.backend.portrait(root.profile.name,root.profile.elo||0,fide,year):({})}
                            Avatar {preferences:root.p;source:face.portrait.photo||"";playerName:root.profile.name||"";side:Math.round(132*root.p.uiScale);Layout.alignment:Qt.AlignTop}
                            ColumnLayout {Layout.fillWidth:true;Layout.minimumWidth:0;Layout.alignment:Qt.AlignTop;spacing:4
                                Label {objectName:"playerName";text:root.profile.name||"";wrapMode:Text.WordWrap;font.pixelSize:Math.round(24*playerCard.k);font.weight:Font.DemiBold;Layout.fillWidth:true}
                                Label {text:controller.counted(qsTr("%1 partie(s) · Elo récent : %2").arg(root.profile.games).arg(root.profile.elo||qsTr("non renseigné")));color:root.p.muted;Layout.fillWidth:true;wrapMode:Text.WordWrap}
                                Label {text:controller.counted(qsTr("%1 avec les Blancs · %2 avec les Noirs · %3 inachevée(s)").arg(root.profile.whiteGames||0).arg(root.profile.blackGames||0).arg(root.profile.unfinished||0));wrapMode:Text.WordWrap;Layout.fillWidth:true;color:root.p.muted;font.pixelSize:Math.round(11*playerCard.k)}
                                Flow {Layout.fillWidth:true;Layout.topMargin:6;spacing:6
                                    TButton {objectName:"choosePlayerPhoto";text:qsTr("Choisir une image…");onClicked:playerPhotoDialog.open()}
                                    TButton {objectName:"clearPlayerPhoto";flat:true;visible:!!face.portrait.own;text:qsTr("Retirer");onClicked:root.backend.setPlayerPhoto(root.profile.name,"")}
                                    TButton {objectName:"findPlayerPhoto";flat:true;visible:!!face.portrait.findable;enabled:!face.portrait.searching
                                        text:enabled?qsTr("Photo de Wikimedia Commons"):qsTr("Téléchargement…")
                                        onClicked:root.backend.fetchPortrait(root.profile.name,root.profile.elo||0,face.fide,face.year)}
                                    TButton {visible:!!face.portrait.page;flat:true;text:qsTr("Photo : %1").arg(face.portrait.credit||"Wikimedia Commons")+"  ↗";onClicked:controller.openLink(face.portrait.page)}
                                }
                            }
                            Canvas {
                    id:eloChart;objectName:"eloChart";Layout.preferredWidth:Math.min(300,playerCard.width*.32);Layout.preferredHeight:Math.round(132*root.p.uiScale);Layout.alignment:Qt.AlignTop;Accessible.name:qsTr("Évolution de l’Elo")
                    visible:(root.profile.eloHistory||[]).length>1&&playerCard.width>640*playerCard.k
                    property var points:root.profile.eloHistory||[]
                    onPointsChanged:requestPaint()
                    onWidthChanged:requestPaint()
                    onPaint:{
                        var ctx=getContext("2d");ctx.clearRect(0,0,width,height)
                        if(points.length<2)return
                        var lo=1e9,hi=-1e9
                        for(var i=0;i<points.length;++i){lo=Math.min(lo,points[i].elo);hi=Math.max(hi,points[i].elo)}
                        // Au moins cent points de haut : huit points d'écart ne sont pas une montagne.
                        var span=Math.max(100,hi-lo),low=(lo+hi-span)/2,pad=14
                        ctx.strokeStyle=controller.preferences.accentColor||"#ef997a";ctx.lineWidth=2;ctx.beginPath()
                        for(var j=0;j<points.length;++j){
                            var x=pad+(width-2*pad)*j/(points.length-1),y=pad+(height-2*pad)*(1-(points[j].elo-low)/span)
                            j===0?ctx.moveTo(x,y):ctx.lineTo(x,y)
                        }
                        ctx.stroke()
                        ctx.fillStyle=palette.placeholderText;ctx.font="11px sans-serif"
                        ctx.fillText(Math.round(low+span),2,11);ctx.fillText(Math.round(low),2,height-2)
                    }
                }
                        }
                        RowLayout {Layout.fillWidth:true;spacing:14
                            Label {text:Math.round(root.profile.score||0)+" %";font.pixelSize:Math.round(24*playerCard.k);font.weight:Font.DemiBold}
                            ColumnLayout {Layout.fillWidth:true;spacing:4
                                ResultBar {objectName:"playerResults";Layout.fillWidth:true;Layout.preferredHeight:18*playerCard.k;white:root.profile.wins||0;draw:root.profile.draws||0;black:root.profile.losses||0;line:root.p.line;fontSize:Math.round(11*playerCard.k)}
                                Label {color:root.p.muted;font.pixelSize:Math.round(11*playerCard.k);text:controller.counted(qsTr("%1 victoire(s) · %2 nulle(s) · %3 défaite(s)").arg(root.profile.wins||0).arg(root.profile.draws||0).arg(root.profile.losses||0))}
                            }
                        }
                    }
                }
                // Ses pages en ligne : Lichess, Chess.com, FIDE, quand la bibliothèque les connaît.
                Flow {objectName:"playerLinks";x:20;width:Math.max(1,profileBody.width-20);spacing:8
                    visible:!!root.profile.name&&Object.keys(root.profile.links||{}).length>0
                    Repeater {model:[{key:"lichess",label:"Lichess"},{key:"chesscom",label:"Chess.com"},{key:"fide",label:qsTr("Fiche FIDE")}]
                        delegate:TButton {required property var modelData;visible:!!(root.profile.links||{})[modelData.key]
                            text:modelData.label+"  ↗";flat:true;onClicked:controller.openLink(root.profile.links[modelData.key])
                            ToolTip.visible:hovered;ToolTip.text:(root.profile.links||{})[modelData.key]||""}
                    }
                }
                // La fiche FIDE officielle, demandée à la volée (Lichess relaie la base de la FIDE).
                Column {x:20;width:Math.max(1,profileBody.width-20);spacing:4;visible:!!root.profile.name
                    readonly property var card:root.backend.fideCard.query===root.profile.name?root.backend.fideCard:({})
                    TButton {objectName:"playerFideLookup";text:parent.card.status==="searching"?qsTr("Recherche FIDE…"):qsTr("Classement FIDE officiel");flat:true
                        enabled:parent.card.status!=="searching";onClicked:root.backend.lookupFide(root.profile.name)}
                    Label {visible:parent.card.status==="error";color:controller.preferences.bad;width:parent.width;wrapMode:Text.WordWrap
                        text:qsTr("FIDE injoignable : %1").arg(parent.card.error||"")}
                    Label {visible:parent.card.status==="ready"&&!(parent.card.players||[]).length;color:root.p.muted
                        text:qsTr("Aucun joueur FIDE de ce nom.")}
                    Repeater {model:parent.card.status==="ready"?parent.card.players:[]
                        delegate:TButton {required property var modelData;flat:true;objectName:"fidePlayer"+modelData.id
                            text:(modelData.title?modelData.title+" ":"")+modelData.name+" ("+[modelData.federation,modelData.year||""].filter(String).join(", ")+") — "
                                 +[modelData.standard?qsTr("Standard %1").arg(modelData.standard):"",modelData.rapid?qsTr("Rapide %1").arg(modelData.rapid):"",
                                   modelData.blitz?qsTr("Blitz %1").arg(modelData.blitz):""].filter(String).join(" · ")+"  ↗"
                            onClicked:controller.openLink("https://ratings.fide.com/profile/"+modelData.id)}
                    }
                }
                // L'article de Wikipédia, à la demande : seul le nom du joueur part.
                Column {x:20;width:Math.max(1,profileBody.width-40);spacing:6;visible:!!root.profile.name
                    readonly property var bio:root.backend.biography.name===root.profile.name?root.backend.biography:({})
                    TButton {objectName:"playerBiography";flat:true;visible:parent.bio.status!=="ready";enabled:parent.bio.status!=="searching"
                        text:parent.bio.status==="searching"?qsTr("Recherche dans Wikipédia…"):qsTr("Biographie (Wikipédia)");onClicked:root.backend.fetchBiography(root.profile.name)}
                    Label {visible:parent.bio.status==="error";color:root.p.muted;width:parent.width;wrapMode:Text.WordWrap;text:root.backend.uiText(parent.bio.error||"")}
                    Label {objectName:"biographyText";visible:parent.bio.status==="ready";width:parent.width;wrapMode:Text.WordWrap;textFormat:Text.PlainText;lineHeight:1.25
                        property bool whole:false
                        maximumLineCount:whole?200:7;elide:Text.ElideRight;text:parent.bio.text||""
                        TapHandler {onTapped:parent.whole=!parent.whole}}
                    TButton {visible:parent.bio.status==="ready"&&!!parent.bio.url;flat:true;text:qsTr("%1 sur Wikipédia (CC BY-SA)").arg(parent.bio.title||"")+"  ↗";onClicked:controller.openLink(parent.bio.url)}
                }
                // Domaines de jeu (tactique, stratégie, conversion…), comme pour son propre
                // profil : ils n'existent que pour les parties passées au moteur.
                Label {text:qsTr("Domaines de jeu");visible:!!root.profile.name;x:20;font.bold:true}
                Row {x:20;spacing:10;visible:!!root.profile.name
                    readonly property int reviewed:(root.profile.review||{}).games||0
                    Label {anchors.verticalCenter:parent.verticalCenter;color:root.p.muted
                           text:parent.reviewed>0?controller.counted(qsTr("%1 partie(s) passée(s) au moteur, précision %2 %").arg(parent.reviewed).arg(((root.profile.review||{}).all||0).toLocaleString(Qt.locale(), "f", 1)))
                                                 :qsTr("Aucune partie de ce joueur n’est encore passée au moteur.")}
                    TButton {objectName:"reviewPlayer";text:qsTr("Analyser ses parties");enabled:!root.backend.busy
                             onClicked:root.backend.reviewPlayer(root.profile.name,14)}
                    EnginePicker {backend:root.backend;width:190}
                }
                Flow {id:playerSkills;objectName:"playerSkills";x:20;width:Math.max(1,profileBody.width-20);spacing:8
                    readonly property var skills:root.profile.skills||({})
                    readonly property var rivals:skills.opponents||({})
                    visible:!!root.profile.name&&(skills.games||0)>0
                    Repeater {model:[{key:"tactics",label:qsTr("Tactique")},{key:"strategy",label:qsTr("Stratégie")},
                                     {key:"conversion",label:qsTr("Conversion")},{key:"defense",label:qsTr("Défense")},
                                     {key:"endgame",label:qsTr("Finales")},{key:"openingExit",label:qsTr("Sortie d’ouverture")}]
                        delegate:Rectangle {required property var modelData
                            readonly property var mine:playerSkills.skills[modelData.key]
                            readonly property var theirs:playerSkills.rivals[modelData.key]
                            width:150*root.p.textScale;height:skillCell.implicitHeight+16;radius:8;color:root.p.panel
                            Column {id:skillCell;x:8;y:8;width:parent.width-16;spacing:2
                                Label {text:modelData.label;color:root.p.muted;font.pixelSize:Math.round(11*root.p.textScale)}
                                Label {text:mine===undefined||mine===null?"—":mine.toLocaleString(Qt.locale(), "f", 1)+" %";font.bold:true
                                       font.pixelSize:Math.round(18*root.p.textScale)
                                       color:mine!==undefined&&mine!==null&&theirs!==undefined&&theirs!==null?(mine>=theirs?controller.preferences.good:controller.preferences.bad):root.p.foreground}
                                Label {visible:theirs!==undefined&&theirs!==null;text:qsTr("Adversaires : %1").arg((theirs||0).toLocaleString(Qt.locale(), "f", 1)+" %")
                                       color:root.p.muted;font.pixelSize:Math.round(10*root.p.textScale)}
                            }
                        }
                    }
                }
                // Le style en quelques chiffres, d'après la ligne principale de ses parties.
                Label {text:qsTr("Style");visible:!!(root.profile.style||{}).averageMoves;x:20;font.bold:true}
                Label {objectName:"playerStyle";visible:!!(root.profile.style||{}).averageMoves;x:20;width:Math.max(1,profileBody.width-20);wrapMode:Text.WordWrap;color:root.p.muted
                    readonly property var st:root.profile.style||({})
                    text:controller.counted(qsTr("%1 % de parties décisives · %2 coups en moyenne · %3 échec(s) et %4 prise(s) par partie · roques opposés dans %5 % des parties")
                        .arg(st.decisive).arg(st.averageMoves).arg(Number(st.checks||0).toLocaleString(Qt.locale(controller.preferences.language==="auto"?"":controller.preferences.language),"f",1))
                        .arg(Number(st.captures||0).toLocaleString(Qt.locale(controller.preferences.language==="auto"?"":controller.preferences.language),"f",1)).arg(st.oppositeCastling))}
                // Son répertoire : les lignes qu'il rejoue, avec chaque couleur, puis ses premiers
                // choix année par année — ce qu'il faut savoir avant de l'affronter.
                Repeater {model:[{key:"white",title:qsTr("Lignes régulières avec les Blancs")},{key:"black",title:qsTr("Lignes régulières avec les Noirs")}]
                    delegate:Column {required property var modelData;x:20;width:Math.max(1,profileBody.width-20);spacing:4
                        readonly property var rows:((root.profile.repertoire||{})[modelData.key])||[]
                        visible:rows.length>0
                        Label {text:modelData.title;font.bold:true}
                        Repeater {model:parent.rows
                            delegate:Rectangle {required property var modelData;width:parent.width;height:Math.max(32,32*root.p.textScale);color:root.p.panel;radius:4
                                RowLayout {anchors.fill:parent;anchors.leftMargin:10;anchors.rightMargin:10
                                    Label {text:root.backend.moveLabel(modelData.line);Layout.fillWidth:true;elide:Text.ElideRight;font.family:"monospace"}
                                    Label {text:controller.counted(qsTr("%1 partie(s) · %2 %").arg(modelData.games).arg(modelData.score));color:root.p.muted}}}}
                    }
                }
                Column {objectName:"playerEvolution";x:20;width:Math.max(1,profileBody.width-20);spacing:2
                    readonly property var years:((root.profile.repertoire||{}).years)||[]
                    visible:years.length>1
                    Label {text:qsTr("Évolution de ses choix");font.bold:true}
                    Repeater {model:parent.years
                        delegate:Label {required property var modelData;width:parent.width;elide:Text.ElideRight;color:root.p.muted
                            text:modelData.year+" — "+qsTr("Blancs : %1").arg(modelData.white&&modelData.white.move?root.backend.moveLabel(modelData.white.move)+" ("+modelData.white.games+"/"+modelData.white.total+")":"—")
                                 +" · "+qsTr("Noirs : %1").arg(modelData.black&&modelData.black.move?root.backend.moveLabel(modelData.black.move)+" ("+modelData.black.games+"/"+modelData.black.total+")":"—")}}
                }
                Label {text:qsTr("Ouvertures jouées");visible:!!root.profile.name;x:20;width:Math.max(1,profileBody.width-20);font.bold:true}
                Repeater {model:root.profile.openings||[]
                    delegate:Rectangle {required property var modelData;x:20;width:Math.max(1,profileBody.width-20);height:Math.max(40,40*root.p.textScale);color:root.p.panel;radius:4
                        RowLayout {anchors.fill:parent;anchors.margins:10;Label {text:root.sideLabel(modelData);Layout.fillWidth:true;Layout.minimumWidth:0;elide:Text.ElideRight} Label {text:modelData.count+qsTr(" parties · ")+(modelData.finished?Math.round(100*modelData.points/modelData.finished)+" %":"—");color:root.p.muted}}
                    }
                }
                Repeater {
                    model:[{title:qsTr("Lignes jouées avec les Blancs"),key:"whiteLines"},{title:qsTr("Lignes jouées avec les Noirs"),key:"blackLines"}]
                    delegate:Column {
                        required property var modelData
                        x:20;width:Math.max(1,profileBody.width-20);spacing:4
                        visible:(root.profile[modelData.key]||[]).length>0
                        Label {text:modelData.title;font.bold:true}
                        Repeater {
                            model:root.profile[parent.modelData.key]||[]
                            delegate:RowLayout {
                                required property var modelData
                                width:parent.width
                                Label {text:root.backend.moveLabel(modelData.line);Layout.fillWidth:true;Layout.minimumWidth:0;elide:Text.ElideRight}
                                Label {text:controller.counted(modelData.count+qsTr(" partie(s)"))+(modelData.score!==undefined?" · "+modelData.score+" %":"");color:palette.placeholderText}
                            }
                        }
                    }
                }
                Label {text:qsTr("Résultats selon la longueur de la partie");visible:!!root.profile.name;x:20;font.bold:true}
                Repeater {model:root.profile.phases||[]
                    delegate:Label {required property var modelData;x:20;width:Math.max(1,profileBody.width-20);wrapMode:Text.WordWrap
                        text:root.systemText(modelData.label)+" : "+controller.counted(modelData.wins+qsTr(" victoire(s), ")+modelData.draws+qsTr(" nulle(s), ")+modelData.losses+qsTr(" défaite(s)"))}
                }
                Label {text:qsTr("Ouvertures à cibler");visible:(root.profile.weakest||[]).length>0;x:20;font.bold:true}
                Label {visible:(root.profile.weakest||[]).length>0;x:20;width:Math.max(1,profileBody.width-20);wrapMode:Text.WordWrap;color:palette.placeholderText
                    text:qsTr("Ses plus faibles scores, sur au moins trois parties terminées.")}
                Repeater {model:root.profile.weakest||[]
                    delegate:Label {required property var modelData;x:20;width:Math.max(1,profileBody.width-20);elide:Text.ElideRight
                        text:root.sideLabel(modelData)+" · "+modelData.score+" % "+qsTr("sur ")+controller.counted(modelData.count+qsTr(" partie(s)"))}
                }
                Label {text:qsTr("Parties récentes");visible:!!root.profile.name;x:20;width:Math.max(1,profileBody.width-20);font.bold:true}
                Repeater {model:root.profile.recent||[]
                    delegate:Label {required property var modelData;x:20;width:Math.max(1,profileBody.width-20);text:(/^[?.]*$/.test(modelData.date||"")?qsTr("date inconnue"):modelData.date.replace(/\.\?\?/g,""))+" · "+modelData.opponent+" · "+(modelData.result==="*"?qsTr("en cours"):modelData.result);elide:Text.ElideRight}
                }
            }
        }
    }
}
    Native.FileDialog {id:playerPhotoDialog;title:qsTr("Choisir un portrait");nameFilters:[qsTr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"),qsTr("Tous les fichiers (*)")];onAccepted:root.backend.setPlayerPhoto(root.profile.name,selectedFile.toString())}
    Native.FileDialog {id:playerPdfDialog;title:qsTr("Enregistrer le dossier du joueur");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"pdf";nameFilters:["PDF (*.pdf)"];onAccepted:root.backend.exportPlayerPdf(selectedFile.toString())}
}

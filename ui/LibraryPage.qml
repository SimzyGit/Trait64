// SPDX-License-Identifier: AGPL-3.0-or-later
// La bibliothèque : recherche, filtres, liste des parties et aperçu.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Understood.js" as Understood

ScrollView {
    // La fenêtre : ses couleurs, ses fonctions, et par `parts` ses boîtes de dialogue.
    required property var win
    property alias baseBox: baseBox
    property alias favoriteCheck: favoriteCheck
    property alias pawnCheck: pawnCheck
    property alias positionCheck: positionCheck
    property alias resultBox: resultBox
    property alias searchField: searchField
    property alias trashCheck: trashCheck
    id:libraryViewport;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
    ColumnLayout {width:libraryViewport.availableWidth;height:Math.max(libraryViewport.availableHeight,implicitHeight);spacing:12
        // Une seule rangée : la base, la recherche, Importer. Le reste du travail sur
        // la base (exports, classements, comptes, téléchargements) attend dans le menu
        // « Base » : onze boutons sur deux rangées écrasaient la recherche.
        RowLayout {Layout.fillWidth:true;spacing:8
            TComboBox {id:baseBox;onlyFirstOption:true;objectName:"baseSelector";Layout.preferredWidth:200*win.textScale;Layout.minimumWidth:120*win.textScale;textRole:"title";valueRole:"id";model:[{id:0,title:qsTr("Toutes les bases")}].concat(win.openBaseIds.length>1?[{id:-1,title:qsTr("%1 bases ouvertes").arg(win.openBaseIds.length)}]:[]).concat(controller.sources.map(b=>({id:b.id,title:b.title+((b.tags||[]).length?"   #"+b.tags.join("  #"):""),tags:b.tags||[],name:b.title})));onActivated:{if(currentValue<0)return;win.openBaseIds=[];win.selectedBaseId=currentValue;settle();win.filterLibrary()} onModelChanged:settle()
                function settle(){currentIndex=Math.max(0,indexOfValue(win.openBaseIds.length>1?-1:win.selectedBaseId))}}
            // Supprimer la base choisie : visible seulement quand une base l'est.
            TButton {objectName:"baseTags";visible:win.selectedBaseId>0;text:qsTr("Étiquettes…");onClicked:{var b=controller.sources.find(x=>Number(x.id)===Number(win.selectedBaseId));if(b)win.parts.baseTagsDialog.load().ask("base",b.id,b.title,b.tags)}}
            TButton {objectName:"removeBase";visible:win.selectedBaseId>0;text:qsTr("Supprimer…");onClicked:win.parts.removeBaseDialog.ask(win.selectedBaseId)
                ToolTip.visible:hovered;ToolTip.delay:400;ToolTip.text:qsTr("Supprimer cette base et mettre ses parties à la corbeille")}
            TTextField {id:searchField;objectName:"librarySearch";placeholderText:qsTr("Rechercher un joueur, un code ECO, un tournoi…");Layout.fillWidth:true;Layout.minimumWidth:0;onTextChanged:win.parts.searchTimer.restart();onAccepted:{win.parts.searchTimer.stop();win.filterLibrary()}}
            TComboBox {id:resultBox;model:["Tous résultats","1-0","0-1","1/2-1/2","*"];onActivated:win.filterLibrary();Layout.preferredWidth:140*win.textScale}
            TButton {text:qsTr("Recherche avancée");onClicked:win.parts.advancedDialog.open()}
            // Les recherches enregistrées, et de quoi garder celle qui est à l'écran.
            TButton {id:savedButton;objectName:"savedSearches";text:qsTr("Recherches  ▾");onClicked:savedMenu.popup(savedButton,0,savedButton.height)
                Menu {id:savedMenu
                    property var counts:[]
                    onAboutToShow:if(controller.savedSearches.length)controller.countSavedSearches()
                    readonly property Connections counting:Connections {target:controller;function onSearchCounts(counts){savedMenu.counts=counts}}
                    MenuItem {text:qsTr("Enregistrer cette recherche…");onTriggered:win.parts.saveSearchDialog.open()}
                    MenuItem {objectName:"openChain";text:qsTr("Enchaîner des recherches…");onTriggered:win.parts.chainDialog.open()}
                    MenuSeparator {visible:controller.savedSearches.length>0}
                    Instantiator {model:controller.savedSearches
                        delegate:MenuItem {required property var modelData;required property int index;text:modelData.name+(savedMenu.counts[index]>=0?"   ·   "+Number(savedMenu.counts[index]).toLocaleString(Qt.locale(),"f",0):"");onTriggered:win.applySearch(modelData)}
                        onObjectAdded:function(index,object){savedMenu.insertItem(index+3,object)}
                        onObjectRemoved:function(index,object){savedMenu.removeItem(object)}}
                    MenuSeparator {visible:controller.savedSearches.length>0}
                    Menu {id:deleteSearchMenu;title:qsTr("Supprimer");enabled:controller.savedSearches.length>0
                        Instantiator {model:controller.savedSearches
                            delegate:MenuItem {required property var modelData;required property int index;text:modelData.name;onTriggered:controller.removeSearch(index)}
                            onObjectAdded:function(index,object){deleteSearchMenu.insertItem(index,object)}
                            onObjectRemoved:function(index,object){deleteSearchMenu.removeItem(object)}}}
                }
            }
            TButton {text:qsTr("+  Importer");accent:true;enabled:!controller.busy;onClicked:win.parts.importDialog.open()}
            TButton {id:libraryMenuButton;objectName:"libraryMenuButton";text:qsTr("Base  ▾");onClicked:libraryMenu.popup(libraryMenuButton,0,libraryMenuButton.height)
                Menu {id:libraryMenu
                    MenuItem {objectName:"downloadBase";text:qsTr("Télécharger une base…");onTriggered:win.downloadBase()}
                    MenuItem {text:qsTr("Comptes en ligne…");objectName:"showAccounts";onTriggered:win.parts.accountsDialog.open()}
                    MenuItem {text:qsTr("Imports reprenables…");objectName:"showImports";onTriggered:win.parts.importsDialog.open()}
                    MenuSeparator {}
                    MenuItem {text:qsTr("Exporter la bibliothèque…");onTriggered:win.openExport(true)}
                    MenuItem {text:qsTr("Exporter cette base…");enabled:win.selectedBaseId>0;onTriggered:win.parts.sourceExportDialog.open()}
                    MenuItem {objectName:"exportPolyglot";text:qsTr("Exporter un livre Polyglot…");onTriggered:win.parts.polyglotDialog.open()}
                    MenuSeparator {}
                    MenuItem {objectName:"classifyOpenings";text:qsTr("Classer les ouvertures");enabled:!controller.busy;onTriggered:controller.classifyLibraryOpenings()}
                    MenuItem {objectName:"groupByOpening";text:qsTr("Ranger par ouverture");enabled:!controller.busy;onTriggered:controller.groupLibraryByOpening()}
                    MenuItem {text:qsTr("Doublons de coups");onTriggered:controller.findDuplicates()}
                    MenuItem {text:qsTr("Fusionner les doublons");enabled:!controller.busy;onTriggered:controller.mergeDuplicates()}
                    MenuItem {objectName:"batchShown";text:qsTr("Bilan des parties affichées…");enabled:controller.games.length>0;onTriggered:win.parts.batchDialog.open()}
                    MenuItem {objectName:"mergeShown";text:qsTr("Fusionner les parties affichées en une étude");enabled:controller.games.length>1;onTriggered:controller.mergeShownGames()}
                    MenuItem {text:qsTr("Corriger les noms…");objectName:"showNames";onTriggered:win.parts.namesDialog.open()}
                    MenuItem {text:qsTr("Faire le ménage…");objectName:"showCleanup";onTriggered:win.parts.cleanupDialog.open()}
                    MenuItem {text:controller.watchedFolder?qsTr("Ne plus surveiller « %1 »").arg(controller.watchedFolder.split("/").pop()):qsTr("Surveiller un dossier…");objectName:"watchFolder"
                        onTriggered:controller.watchedFolder?controller.setWatchedFolder(""):win.parts.watchedDialog.open()}
                    MenuItem {text:qsTr("Annuler le dernier import");objectName:"undoImport";enabled:controller.undoableImport>0&&!controller.busy;onTriggered:controller.undoImport()}
                    MenuSeparator {}
                    MenuItem {text:qsTr("Mes compétences…");objectName:"showSkills";onTriggered:win.parts.skillDialog.open()}
                }
            }
        }
        // Une phrase tapée dans la recherche, comprise en filtres : on l'applique d'un clic.
        RowLayout {objectName:"understoodRow";Layout.fillWidth:true;spacing:8;visible:understood.useful
            Label {id:understood;Layout.fillWidth:true;elide:Text.ElideRight;color:win.muted
                readonly property var read:searchField.text.trim().length>3?controller.understandSearch(searchField.text):({parts:[]})
                readonly property bool useful:read.parts.some(p=>p.key!=="text")&&(read.parts.length>1||read.parts[0].key!=="eco")
                text:read.noProfile?qsTr("« Mes parties » demande un profil : créez le vôtre dans Profils."):qsTr("Compris : %1").arg(read.parts.map(win.partText).join(" · "))}
            TButton {objectName:"applyUnderstood";text:qsTr("Filtrer ainsi");enabled:!understood.read.noProfile;onClicked:win.applySearch(Understood.asSearch(understood.read))}
        }
        Flow {Layout.fillWidth:true;spacing:6
            TChip {id:favoriteCheck;text:qsTr("Favoris");onToggled:win.filterLibrary()}
            TChip {id:positionCheck;objectName:"positionFilter";text:qsTr("Position de l’échiquier");onToggled:win.filterLibrary()}
            TChip {id:pawnCheck;objectName:"pawnStructureFilter";text:qsTr("Même structure de pions");visible:positionCheck.checked
                ToolTip.visible:hovered;ToolTip.text:qsTr("Parties qui atteignent la structure de pions de l’échiquier, quelles que soient les autres pièces.")
                onToggled:win.filterLibrary()}
            TChip {id:trashCheck;text:qsTr("Corbeille");onToggled:win.filterLibrary()}
            TButton {text:qsTr("Annuler la recherche");visible:controller.librarySearching;onClicked:controller.cancelLibrarySearch()}
        }
        Label {text:controller.busy?qsTr("Traitement en cours…"):controller.librarySearchStatus;color:win.muted;font.pixelSize:Math.round(11*win.textScale);Layout.fillWidth:true;wrapMode:Text.WordWrap}
        // Dense game table, one row per game, like a ChessBase or SCID list.
        // Le tableau et, à côté, un aperçu : on y fait défiler les coups de la partie
        // choisie sans quitter l’onglet ni perdre l’étude en cours d’analyse.
        RowLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:10
            ColumnLayout {
                Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumWidth:360;spacing:0
                Rectangle {Layout.fillWidth:true;implicitHeight:24*win.textScale;color:win.raised;border.color:win.line
                    RowLayout {anchors.fill:parent;anchors.leftMargin:6;anchors.rightMargin:6;spacing:8
                        // Un clic sur un titre trie sur sa colonne, un second l'inverse ; la
                        // flèche dit l'ordre en cours. N° revient à l'ordre de modification.
                        // Le modèle ne dépend pas de la taille du texte : il en dépendait, et
                        // chaque cran de Ctrl + molette recréait les titres pendant que la rangée
                        // les plaçait. Qt 6.4 gardait alors un pointeur mort (plantage vu sous
                        // ASan, une fois sur trois). Les largeurs se calculent dans chaque titre.
                        Rows {
                            id: headings
                            property var rows: [{t:qsTr("N°"),c:"number",k:"updated"},{t:qsTr("Blancs"),c:"",k:"white"},{t:"Elo",c:"elo",k:"whiteElo"},
                                {t:qsTr("Noirs"),c:"",k:"black"},{t:"Elo",c:"elo",k:"blackElo"},{t:qsTr("Résultat"),c:"result",k:"result"},
                                {t:qsTr("Coups"),c:"moves",k:"length"},{t:"ECO",c:"eco",k:"eco"},
                                {t:qsTr("Événement"),c:"event",k:"event"},{t:qsTr("Lieu"),c:"site",k:"site"},{t:qsTr("Ronde"),c:"round",k:"round"},{t:qsTr("Date"),c:"date",k:"date"},
                                {t:"",c:"actions",k:""}]
                            model: rows.length
                            Label {required property int index; readonly property var modelData: headings.rows[index]
                                readonly property real w:modelData.c===""?-1:modelData.c==="event"&&!libraryList.detailed||(modelData.c==="site"||modelData.c==="round")&&!libraryList.wide?0:libraryList.columns[modelData.c]
                                readonly property bool active:modelData.k!==""&&((win.advanced.sort||"updated")===modelData.k||(win.advanced.sort==="elo"&&modelData.k.indexOf("Elo")>0))
                                // Flèche vers le haut : de A à Z, du plus petit au plus grand.
                                readonly property bool rising:["updated","whiteElo","blackElo","date"].indexOf(modelData.k)<0!==!!win.advanced.reverse
                                text:modelData.t+(active?(rising?" ▲":" ▼"):"");visible:w!==0;elide:Text.ElideRight
                                color:active?win.fg:win.muted;font.weight:active?Font.DemiBold:Font.Normal
                                Layout.fillWidth:w<0;Layout.preferredWidth:w<0?80:w;Layout.maximumWidth:w<0?100000:w;Layout.minimumWidth:0
                                Accessible.role:modelData.k?Accessible.ColumnHeader:Accessible.StaticText;Accessible.name:modelData.k?qsTr("Trier par %1").arg(modelData.t):text
                                HoverHandler {enabled:modelData.k!=="";cursorShape:Qt.PointingHandCursor}
                                TapHandler {enabled:modelData.k!=="";onTapped:win.sortLibrary(modelData.k)}
                            }
                        }
                    }
                }
                ListView {id:libraryList;objectName:"libraryResults";TextZoom {}Layout.fillWidth:true;Layout.fillHeight:true;Layout.minimumHeight:180;clip:true;spacing:0;model:controller.games;enabled:!controller.librarySearching;opacity:enabled?1:.5
                    // Pas de recyclage des lignes : avec Qt 6.4, une ligne recyclée pendant
                    // que la taille du texte change (Ctrl + molette) laissait un pointeur
                    // mort dans sa mise en page, et le programme tombait (vu sous ASan,
                    // un passage sur quatre environ). Une page compte au plus 200 lignes.
                    reuseItems:false
                    readonly property bool detailed:width>900*win.textScale
                    // Lieu et ronde, comme dans ChessBase, quand la liste a la place.
                    readonly property bool wide:width>1180*win.textScale
                    readonly property var columns:({number:40*win.textScale,elo:42*win.textScale,result:56*win.textScale,moves:44*win.textScale,
                        eco:38*win.textScale,event:200*win.textScale,site:130*win.textScale,round:46*win.textScale,
                        date:82*win.textScale,actions:132*win.textScale})
                    ScrollBar.vertical:ScrollBar {}
                    delegate:Rectangle {required property var modelData;required property int index
                        // Des lignes de 24 pixels sans état de survol : on ne savait pas
                        // laquelle on visait avant de cliquer.
                        width:libraryList.width;height:controller.preferences.rowHeight*win.textScale
                        // La partie choisie pour l'aperçu reste marquée : sans cela, rien ne
                        // reliait l'aperçu à sa ligne.
                        readonly property bool picked:libraryPreview.gameId===modelData.id
                        color:picked?Qt.rgba(win.accent.r,win.accent.g,win.accent.b,.24)
                            :rowHover.hovered?Qt.rgba(win.accent.r,win.accent.g,win.accent.b,controller.preferences.highContrast?.3:.15)
                            :(index%2?win.bg:win.panel)
                        HoverHandler {id:rowHover}
                        GamePeek {gameId:modelData.id;hovered:rowHover.hovered&&libraryPreview.gameId!==modelData.id}
                        Rectangle {anchors.bottom:parent.bottom;width:parent.width;height:1;color:win.line;opacity:.5}
                        RowLayout {anchors.fill:parent;anchors.leftMargin:6;anchors.rightMargin:6;spacing:8
                            // Mêmes contraintes que l'en-tête, colonne par colonne. Sans la
                            // largeur préférée commune, les deux colonnes extensibles se
                            // partageaient l'espace restant différemment des titres — « Noirs »
                            // démarrait vingt-cinq pixels plus loin que son en-tête. Et sans
                            // plafond, une valeur un peu large élargit sa colonne et pousse
                            // toutes les suivantes.
                            Label {text:modelData.id;Layout.preferredWidth:libraryList.columns.number;Layout.maximumWidth:libraryList.columns.number;Layout.minimumWidth:0;color:win.muted;elide:Text.ElideRight}
                            Label {text:modelData.white;Layout.fillWidth:true;Layout.preferredWidth:80;Layout.minimumWidth:0;elide:Text.ElideRight;font.weight:modelData.result==="1-0"?Font.DemiBold:Font.Normal}
                            Label {text:modelData.whiteElo>0?modelData.whiteElo:"";Layout.preferredWidth:libraryList.columns.elo;Layout.maximumWidth:libraryList.columns.elo;Layout.minimumWidth:0;color:win.muted}
                            Label {text:modelData.black;Layout.fillWidth:true;Layout.preferredWidth:80;Layout.minimumWidth:0;elide:Text.ElideRight;font.weight:modelData.result==="0-1"?Font.DemiBold:Font.Normal}
                            Label {text:modelData.blackElo>0?modelData.blackElo:"";Layout.preferredWidth:libraryList.columns.elo;Layout.maximumWidth:libraryList.columns.elo;Layout.minimumWidth:0;color:win.muted}
                            // Le résultat en pastille, claire si les Blancs gagnent, sombre si ce sont
                            // les Noirs, grise pour la nulle : la colonne se lit sans les chiffres.
                            Item {Layout.preferredWidth:libraryList.columns.result;Layout.maximumWidth:libraryList.columns.result;Layout.minimumWidth:0;Layout.fillHeight:true
                                readonly property string r:modelData.result||"*"
                                Rectangle {anchors.verticalCenter:parent.verticalCenter;width:Math.min(parent.width,44*win.textScale);height:18*win.textScale;radius:4
                                    color:parent.r==="1-0"?"#f4f1ea":parent.r==="0-1"?"#2b2925":parent.r==="1/2-1/2"?"#a19c91":"transparent"
                                    border.color:parent.r==="*"?"transparent":win.line
                                    Label {anchors.centerIn:parent;text:parent.parent.r==="1/2-1/2"?"½-½":parent.parent.r
                                        color:parent.parent.r==="1-0"?"#2b2925":parent.parent.r==="*"?win.muted:"#f4f1ea"
                                        font.pixelSize:Math.round(11*win.textScale);font.weight:Font.DemiBold}}}
                            Label {text:modelData.plies>0?Math.ceil(modelData.plies/2):"";Layout.preferredWidth:libraryList.columns.moves;Layout.maximumWidth:libraryList.columns.moves;Layout.minimumWidth:0;color:win.muted}
                            Label {text:modelData.eco||"";Layout.preferredWidth:libraryList.columns.eco;Layout.maximumWidth:libraryList.columns.eco;Layout.minimumWidth:0;elide:Text.ElideRight}
                            Label {visible:libraryList.detailed;text:[modelData.event,modelData.collection].filter(function(s){return !!s}).join(" · ");Layout.preferredWidth:libraryList.columns.event;Layout.maximumWidth:libraryList.columns.event;Layout.minimumWidth:0;elide:Text.ElideRight;color:win.muted}
                            // « ? » est l'inconnu du PGN : un blanc se lit mieux.
                            Label {visible:libraryList.wide;text:modelData.site&&modelData.site!=="?"?modelData.site:"";Layout.preferredWidth:libraryList.columns.site;Layout.maximumWidth:libraryList.columns.site;Layout.minimumWidth:0;elide:Text.ElideRight;color:win.muted}
                            Label {visible:libraryList.wide;text:modelData.round&&modelData.round!=="?"&&modelData.round!=="-"?modelData.round:"";Layout.preferredWidth:libraryList.columns.round;Layout.maximumWidth:libraryList.columns.round;Layout.minimumWidth:0;elide:Text.ElideRight;color:win.muted}
                            // Le PGN note une date inconnue « ????.??.?? » : un tiret se
                            // lit mieux dans une colonne, et dit la même chose.
                            Label {text:modelData.date && modelData.date.indexOf("?")<0 ? modelData.date : "—";Layout.preferredWidth:libraryList.columns.date;Layout.maximumWidth:libraryList.columns.date;Layout.minimumWidth:0;color:win.muted;elide:Text.ElideRight}
                            RowLayout {Layout.fillWidth:false;Layout.preferredWidth:libraryList.columns.actions;Layout.maximumWidth:libraryList.columns.actions;spacing:2
                                TButton {text:modelData.favorite?"★":"☆";implicitHeight:22;flat:true;Layout.preferredWidth:24;Accessible.name:qsTr("Favori");onClicked:controller.favorite(modelData.id,!modelData.favorite)}
                                Label {objectName:"medalMark";visible:(modelData.medals||0)>0;text:"◆";color:controller.preferences.accentColor;Layout.preferredWidth:10
                                    HoverHandler {id:medalHover} ToolTip.visible:medalHover.hovered;ToolTip.text:win.medalList(modelData.medals||0)}
                                // « Ouvrir » ne paraît que sur la ligne visée : répété sur deux cents lignes,
                                // il faisait une colonne de boutons plus voyante que les parties. Un double
                                // clic sur la ligne ouvre toujours la partie.
                                TButton {text:qsTr("Ouvrir");implicitHeight:22;Layout.fillWidth:true;opacity:rowHover.hovered||activeFocus?1:0;onClicked:controller.loadGame(modelData.id)}
                                TButton {text:"⋮";implicitHeight:22;flat:true;Layout.preferredWidth:24;Accessible.name:qsTr("Actions de la partie");onClicked:{win.selectedGame=modelData.id;win.selectedMedals=modelData.medals||0;win.parts.collectionField.text=modelData.collection||"";win.parts.gameMenu.open()}}
                            }
                        }
                        // Un clic choisit la partie pour l'aperçu, un double-clic l'ouvre
                        // dans Analyse : regarder ne doit pas coûter l'étude en cours.
                        TapHandler {onSingleTapped:libraryPreview.gameId=modelData.id
                            onDoubleTapped:controller.loadGame(modelData.id)}
                    }
                }
            }
            // En dessous, l'aperçu mangerait les colonnes du tableau. Sa place se règle par
            // la largeur : rendu visible pendant que la rangée se redimensionne, il
            // restait par-dessus la liste (Qt 6.4).
            Item {
                readonly property bool shown:win.width>Math.round(1040*win.textScale)
                readonly property real room:shown?Math.round(300*win.textScale):0
                Layout.preferredWidth:room;Layout.minimumWidth:room;Layout.maximumWidth:room
                Layout.leftMargin:shown?0:-parent.spacing
                Layout.fillHeight:true
                GamePreview {id:libraryPreview;objectName:"libraryPreview"
                    // La première de la liste tant qu'on n'a rien choisi : un panneau vide ne sert à rien.
                    function settle(){if(shown&&!controller.games.some(g=>g.id===gameId))gameId=controller.games.length?controller.games[0].id:0}
                    readonly property bool shown:parent.shown&&win.page===1
                    readonly property var games:controller.games
                    onGamesChanged:settle();onShownChanged:settle()
                    game:controller.games.find(g=>g.id===gameId)||({})
                    width:parent.width;visible:parent.shown
                    backend:controller;boardSide:Math.round(260*win.textScale)}
            }
        }
        RowLayout {Layout.fillWidth:true;spacing:6
            Label {text:(controller.stats.games||0)===1?qsTr("Une partie dans la bibliothèque"):qsTr("%1 parties dans la bibliothèque").arg(controller.stats.games||0);color:win.muted;Layout.fillWidth:true;elide:Text.ElideRight}
            TButton {text:"‹";flat:true;objectName:"previousLibraryPage";Accessible.name:qsTr("Page précédente");enabled:!controller.librarySearching&&controller.libraryPage>1;onClicked:controller.previousLibraryPage()}
            Label {text:qsTr("Page %1").arg(controller.libraryPage);color:win.muted}
            TButton {text:"›";flat:true;objectName:"nextLibraryPage";Accessible.name:qsTr("Page suivante");enabled:!controller.librarySearching&&controller.libraryHasNext;onClicked:controller.nextLibraryPage()}
        }
    }
}

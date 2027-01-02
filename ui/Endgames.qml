// SPDX-License-Identifier: AGPL-3.0-or-later
// Finales à jouer contre le moteur : les techniques de base, puis les positions qu'il faut
// savoir gagner ou tenir. On choisit, la position s'installe, le moteur répond de toute sa
// force — ce qui ne pardonne rien et ne dit jamais « presque ».
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id:root
    property var backend
    title:qsTr("Positions à jouer")
    anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
    width:Math.min(640,parent.width-32);height:Math.min(620,parent.height-32)
    // goal : "win" pour gagner, "draw" pour annuler ; white : le camp que l'on joue ; moves :
    // pour un mat, le nombre de coups permis (le pire cas théorique depuis n'importe où).
    readonly property var positions:[
        {key:"kq",name:qsTr("Roi et dame contre roi"),fen:"8/8/8/4k3/8/8/8/3QK3 w - - 0 1",white:true,goal:"win",moves:10},
        {key:"kr",name:qsTr("Roi et tour contre roi"),fen:"8/8/8/4k3/8/8/8/R3K3 w - - 0 1",white:true,goal:"win",moves:16},
        {key:"kbb",name:qsTr("Deux fous contre roi"),fen:"8/8/8/4k3/8/8/8/2B1KB2 w - - 0 1",white:true,goal:"win",moves:19},
        {key:"kbn",name:qsTr("Fou et cavalier contre roi"),fen:"8/8/8/4k3/8/8/8/2B1KN2 w - - 0 1",white:true,goal:"win",moves:33},
        {key:"square",name:qsTr("Pion : la règle du carré"),fen:"7k/8/8/8/p7/8/4K3/8 w - - 0 1",white:true,goal:"draw",moves:0},
        {key:"p6",name:qsTr("Pion : le roi devant, en sixième"),fen:"4k3/8/4K3/4P3/8/8/8/8 w - - 0 1",white:true,goal:"win",moves:0},
        {key:"opp",name:qsTr("Pion : tenir l’opposition"),fen:"4k3/8/8/4P3/4K3/8/8/8 b - - 0 1",white:false,goal:"draw",moves:0},
        {key:"reti",name:qsTr("La manœuvre de Réti"),fen:"7K/8/k1P5/7p/8/8/8/8 w - - 0 1",white:true,goal:"draw",moves:0},
        {key:"wrongb",name:qsTr("Fou de la mauvaise couleur"),fen:"7k/8/5K2/7P/8/3B4/8/8 b - - 0 1",white:false,goal:"draw",moves:0},
        {key:"lucena",name:qsTr("Tour : la position de Lucena"),fen:"1K1k4/1P6/8/8/8/8/r7/2R5 w - - 0 1",white:true,goal:"win",moves:0},
        {key:"philidor",name:qsTr("Tour : la défense Philidor"),fen:"4k3/8/7r/3PK3/8/8/8/R7 b - - 0 1",white:false,goal:"draw",moves:0},
        {key:"saavedra",name:qsTr("L’étude de Saavedra"),fen:"8/8/1KP5/3r4/8/8/8/k7 w - - 0 1",white:true,goal:"win",moves:0},
        {key:"rb",name:qsTr("Tour contre fou : le bon coin"),fen:"8/8/8/8/8/5k2/r4B2/7K w - - 0 1",white:true,goal:"draw",moves:0},
        {key:"qpb",name:qsTr("Dame contre pion b en septième"),fen:"8/8/8/8/8/8/1pk5/4Q2K w - - 0 1",white:true,goal:"win",moves:0},
        {key:"qr",name:qsTr("Dame contre tour"),fen:"8/8/8/3kr3/8/8/8/1Q4K1 w - - 0 1",white:true,goal:"win",moves:0}
    ]
    // Les mini-jeux : « promote » se gagne en promouvant le premier, « stop » en l'empêchant.
    readonly property var games:[
        {key:"war",name:qsTr("La guerre des pions"),detail:qsTr("Huit pions chacun : la première promotion gagne."),fen:"4k3/pppppppp/8/8/8/8/PPPPPPPP/4K3 w - - 0 1",white:true,goal:"promote"},
        {key:"wings",name:qsTr("Trois contre trois"),detail:qsTr("Des pions passés de chaque côté : comptez les temps."),fen:"4k3/5ppp/8/8/8/8/PPP5/4K3 w - - 0 1",white:true,goal:"promote"},
        {key:"knight",name:qsTr("Le cavalier contre trois pions"),detail:qsTr("Arrêtez les pions avec le cavalier et le roi."),fen:"4k3/ppp5/8/8/8/8/8/4K1N1 w - - 0 1",white:true,goal:"stop"},
        {key:"bishop",name:qsTr("Le fou contre trois pions"),detail:qsTr("Le fou voit loin, mais une seule couleur de cases."),fen:"4k3/ppp5/8/8/8/8/8/4KB2 w - - 0 1",white:true,goal:"stop"},
        {key:"rook",name:qsTr("La tour contre cinq pions"),detail:qsTr("Prenez-les tous avant qu’un seul ne passe."),fen:"4k3/ppppp3/8/8/8/8/8/R3K3 w - - 0 1",white:true,goal:"stop"},
        {key:"queen",name:qsTr("La dame contre huit pions"),detail:qsTr("La dame est forte, mais les pions sont nombreux."),fen:"4k3/pppppppp/8/8/8/8/8/3QK3 w - - 0 1",white:true,goal:"stop"},
        {key:"qn",name:qsTr("La dame contre le cavalier"),detail:qsTr("Matez malgré les fourchettes du cavalier."),fen:"8/8/8/3nk3/8/8/8/3QK3 w - - 0 1",white:true,goal:"win"}
    ]
    // Moins de matériel, mais un mur : toutes vérifiées nulles dans les tables de finales.
    readonly property var fortresses:[
        {key:"rookpawn",name:qsTr("Tour et pion contre la dame"),detail:qsTr("La tour reste protégée par le pion ; le roi ne quitte pas l’abri."),fen:"1k6/1p6/2r5/8/3K4/8/8/Q7 b - - 0 1"},
        {key:"lolli",name:qsTr("Deux fous contre la dame"),detail:qsTr("La défense de Lolli : les fous se tiennent devant le roi."),fen:"8/6k1/5bb1/8/8/8/4Q3/4K3 b - - 0 1"},
        {key:"knights",name:qsTr("Deux cavaliers contre la dame"),detail:qsTr("Cavaliers groupés, roi collé à eux."),fen:"8/6k1/4nn2/8/8/8/3QK3/8 b - - 0 1"},
        {key:"ocb",name:qsTr("Fous de couleurs opposées, deux pions de moins"),detail:qsTr("Le fou vise le pion le plus avancé, et ne lâche plus."),fen:"8/3k4/3b4/3PP3/3KB3/8/8/8 b - - 0 1"},
        {key:"delrio",name:qsTr("Fou contre tour et pion"),detail:qsTr("Le roi dans le coin que le fou ne contrôle pas."),fen:"5k2/8/4KP2/8/8/3b4/8/R7 b - - 0 1"},
        {key:"vancura",name:qsTr("La position de Vančura"),detail:qsTr("La tour attaque de côté, et garde ses échecs."),fen:"R7/6k1/P4r2/8/8/8/4K3/8 b - - 0 1"},
        {key:"cornerknight",name:qsTr("Le cavalier et le pion de bord"),detail:qsTr("Le pion est trop loin : le roi ne sort plus du coin."),fen:"1k6/P7/K7/8/8/8/8/6N1 b - - 0 1"},
        {key:"backrank",name:qsTr("Tour : la défense sur la première rangée"),detail:qsTr("Contre un pion cavalier, la tour passive suffit."),fen:"6k1/R7/5KP1/8/8/8/8/1r6 b - - 0 1"}
    ]
    readonly property var advantages:[
        {key:"pawn",name:qsTr("Un pion de plus"),detail:qsTr("Mêmes pièces, un pion d’écart.")},
        {key:"exchange",name:qsTr("La qualité de plus"),detail:qsTr("Une tour contre une pièce légère.")},
        {key:"piece",name:qsTr("Une pièce contre des pions"),detail:qsTr("Une pièce légère de plus, avec ou sans compensation en pions.")},
        {key:"bishops",name:qsTr("La paire de fous"),detail:qsTr("Deux fous contre fou et cavalier, à pions égaux.")}
    ]
    readonly property var scenes:[
        {key:"castling",name:qsTr("Roques opposés"),detail:qsTr("Chacun attaque le roi de l’autre : qui arrivera le premier ?")},
        {key:"isolani",name:qsTr("Le pion isolé"),detail:qsTr("De l’activité contre une faiblesse durable.")},
        {key:"queenless",name:qsTr("Milieu de jeu sans dames"),detail:qsTr("Améliorer ses pièces, sans se presser.")},
        {key:"rooks",name:qsTr("Finale de tours"),detail:qsTr("La plus fréquente de toutes : l’activité avant les pions.")},
        {key:"minor",name:qsTr("Cavalier contre fou"),detail:qsTr("Lequel vaut mieux, ici ?")}
    ]
    readonly property var tiers:[qsTr("Palier 1 : une pièce de plus, adversaire d’Elo 1400"),qsTr("Palier 2 : avantage décisif, Elo 1700"),qsTr("Palier 3 : avantage décisif, Elo 2000"),qsTr("Palier 4 : léger avantage, Elo 2300"),qsTr("Palier 5 : léger avantage, sans retenue")]
    property var won:[]
    readonly property string kind:["","convert","hold","resist","random","mini","study","gain","scene","fortress"][tabs.currentIndex]
    // Le matériel, côté fort d'abord ; « draw » donne le camp qui se défend.
    readonly property var materials:[
        ["KPvK",qsTr("Roi et pion contre roi"),1],["KPPvKP",qsTr("Deux pions contre un"),1],["KQvKP",qsTr("Dame contre pion"),0],
        ["KRvKP",qsTr("Tour contre pion"),0],["KRPvKR",qsTr("Tour et pion contre tour"),1],["KRPPvKRP",qsTr("Tours, deux pions contre un"),1],
        ["KBPvKB",qsTr("Fou et pion contre fou"),1],["KNPvKN",qsTr("Cavalier et pion contre cavalier"),1],["KBPvKN",qsTr("Fou et pion contre cavalier"),1],
        ["KRBvKR",qsTr("Tour et fou contre tour"),1],["KQvKR",qsTr("Dame contre tour"),0],["KQPvKQ",qsTr("Dame et pion contre dame"),1],
        ["KBNvK",qsTr("Fou et cavalier contre roi"),0]].reduce((all,m)=>all.concat([{key:m[0]+":win",material:m[0],goal:"win",name:m[1],detail:qsTr("à gagner")}],
            m[2]?[{key:m[0]+":draw",material:m[0],goal:"draw",name:m[1],detail:qsTr("à tenir nulle")}]:[]),[])
    function resisted(){const r=results["resist:"+strengths[strength.currentIndex]];return r&&r.tries?[controller.counted(qsTr("%1 essai(s)").arg(r.tries)),controller.counted(qsTr("record : %1 coup(s)").arg(r.best||0)),r.wins?controller.counted(qsTr("%1 sauvée(s)").arg(r.wins)):""].filter(Boolean).join(" · "):""}
    readonly property var strengths:[1000,1400,1800,2200,0]
    readonly property bool playable:!!(backend&&backend.preferences.enginePath)&&!backend.busy
    property bool searching:false
    property var results:({})
    property var studies:[]
    onAboutToShow:{results=backend.endgameResults();studies=backend.compositionStudies();won=backend.winningTiers()}
    function openAt(index){open();tabs.currentIndex=index}
    function tally(key){const r=results[key];return r&&r.tries?controller.counted(qsTr("%1 réussite(s) sur %2").arg(r.wins||0).arg(r.tries)):""}
    function search(kind,theme){searching=true;backend.requestDrill(kind,theme,strengths[strength.currentIndex])}
    Connections {target:root.backend;function onDrillReady(drill){if(!root.searching)return;root.searching=false;if(drill.fen)root.close()}}
    function start(index){
        const p=positions[index]
        backend.startEndgame(p.key,p.fen,p.white,p.goal,p.moves)
        close()
    }
    // Une ligne de la liste : le nom, ce qu'on y fait, les résultats, le bouton.
    component Entry: Item {
        id:entry
        property string name
        property string detail
        property string button:qsTr("Jouer")
        signal chosen()
        implicitHeight:row.implicitHeight+14
        RowLayout {
            id:row;anchors.fill:parent;spacing:12
            ColumnLayout {Layout.fillWidth:true;spacing:1
                Label {text:entry.name;font.weight:Font.DemiBold;Layout.fillWidth:true;elide:Text.ElideRight}
                Label {text:entry.detail;color:palette.placeholderText;Layout.fillWidth:true;elide:Text.ElideRight}
            }
            TButton {objectName:entry.objectName+"Play";text:entry.button;enabled:root.playable&&!root.searching;onClicked:entry.chosen()}
        }
        Rectangle {anchors.bottom:parent.bottom;width:parent.width;height:1;color:palette.mid;opacity:.6}
    }
    ColumnLayout {
        anchors.fill:parent;spacing:10
        TTabBar {
            id:tabs;objectName:"playTabs";visible:!choice.visible;Layout.fillWidth:true
            TTabButton {text:qsTr("Finales")}
            TTabButton {objectName:"convertTab";text:qsTr("Convertir")}
            TTabButton {objectName:"holdTab";text:qsTr("Tenir la nulle")}
            TTabButton {objectName:"resistTab";text:qsTr("Résister")}
            TTabButton {objectName:"randomTab";text:qsTr("Au hasard")}
            TTabButton {objectName:"miniTab";text:qsTr("Mini-jeux")}
            TTabButton {objectName:"studyTab";text:qsTr("Études")}
            TTabButton {objectName:"gainTab";text:qsTr("À gagner")}
            TTabButton {objectName:"sceneTab";text:qsTr("Scénarios")}
            TTabButton {objectName:"fortressTab";text:qsTr("Forteresses")}
        }
        // Six onglets ne tiennent pas sur un téléphone.
        TComboBox {
            id:choice;visible:!!controller.preferences.touch;Layout.fillWidth:true
            model:Array.from(tabs.contentChildren,t=>t.text)
            currentIndex:tabs.currentIndex;onActivated:i=>tabs.currentIndex=i
        }
        RowLayout {
            visible:tabs.currentIndex>0;Layout.fillWidth:true;spacing:8
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:palette.placeholderText
                text:root.searching?qsTr("Recherche d’une position dans vos bases…"):tabs.currentIndex===1?qsTr("Une position tirée de vos bases, où vous avez l’avantage : il reste à gagner.")
                    :tabs.currentIndex===2?qsTr("Vous avez un peu moins : la nulle suffit.")
                    :tabs.currentIndex===3?qsTr("Une position perdue de vos bases. Tenez le plus longtemps possible : chaque coup compte pour votre record.")
                    :tabs.currentIndex===4?qsTr("Une position nouvelle à chaque fois, avec le matériel choisi. Les tables de finales garantissent qu’elle se gagne, ou se tient."):tabs.currentIndex===5?qsTr("De courtes parties pour apprendre à compter les temps et à coordonner ses pièces."):tabs.currentIndex===6?qsTr("Des études d’auteurs : les Blancs gagnent ou annulent contre toute apparence. Le moteur défend de toute sa force."):tabs.currentIndex===7?qsTr("La combinaison vient d’être jouée : il reste à gagner. Vingt positions par palier, toujours les mêmes, avec un adversaire de plus en plus fort.")
                    :root.kind==="fortress"?qsTr("Moins de matériel, et pourtant rien à craindre si l’on ne bouge pas le mur. Tenez la nulle.")
                    :qsTr("Une situation type de vos bases, à peu près égale, à jouer jusqu’au bout. Ne pas perdre suffit ; gagner, c’est mieux.")}
            Label {visible:strength.visible;text:qsTr("Force")}
            TComboBox {id:strength;visible:root.kind!=="study"&&root.kind!=="gain";objectName:"exerciseStrength";implicitWidth:130*root.backend.preferences.uiScale;currentIndex:root.kind==="mini"?1:3
                model:root.strengths.map(e=>e?qsTr("Elo %1").arg(e):qsTr("Sans retenue"))}
        }
        TCheckBox {
            objectName:"endgameTables";visible:["","random","study","fortress"].includes(root.kind);text:qsTr("Jouer contre les tables de finales")
            checked:!!root.backend.preferences.endgameTables;onToggled:root.backend.setPreference("endgameTables",checked)
            ToolTip.visible:hovered;ToolTip.text:qsTr("Jusqu’à sept pièces, les tables répondent sans une erreur, donnent la distance au mat et signalent le coup qui change le résultat. Sans vos propres tables, elles sont lues sur Lichess.")
        }
        ScrollView {
            id:extra;visible:tabs.currentIndex>0;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;contentWidth:availableWidth
            ColumnLayout {
                width:extra.availableWidth-10;spacing:0
                Rows {
                    model:({convert:root.advantages,hold:root.advantages,resist:[{key:"any",name:qsTr("Une position perdue"),detail:""}],random:root.materials,mini:root.games,study:root.studies,scene:root.scenes,fortress:root.fortresses,gain:root.won.map((t,i)=>({key:String(i),name:root.tiers[i],detail:controller.counted(qsTr("%1 gagnée(s) sur %2").arg(t.won).arg(t.count))}))})[root.kind]||[]
                    Entry {
                        required property var modelData
                        required property int index
                        readonly property string kind:root.kind
                        objectName:kind+index;Layout.fillWidth:true;name:modelData.name
                        detail:[kind==="study"?(modelData.goal==="win"?qsTr("les Blancs gagnent"):qsTr("les Blancs annulent")):modelData.detail,kind==="resist"?root.resisted():root.tally(kind==="study"?modelData.key:kind+":"+modelData.key)].filter(Boolean).join(" · ")
                        onChosen:{
                            if(kind==="random"){root.searching=true;root.backend.requestRandomEndgame(modelData.material,modelData.goal,root.strengths[strength.currentIndex]);return}
                            if(kind==="gain"){root.backend.playWinning(Number(modelData.key));if(root.backend.state.playing)root.close();return}
                            if(kind==="fortress"){root.backend.startEndgame("fortress:"+modelData.key,modelData.fen,false,"draw",0,root.strengths[strength.currentIndex]);root.close();return}
                            if(kind==="study"){root.backend.startEndgame(modelData.key,modelData.fen,modelData.white,modelData.goal,0);root.close();return}
                            if(kind!=="mini"){root.search(kind,modelData.key);return}
                            root.backend.startEndgame("mini:"+modelData.key,modelData.fen,modelData.white,modelData.goal,0,root.strengths[strength.currentIndex]);root.close()
                        }
                    }
                }
            }
        }
        Label {
            visible:tabs.currentIndex===0;Layout.fillWidth:true;wrapMode:Text.WordWrap
            text:root.backend&&root.backend.preferences.enginePath?qsTr("Choisissez une finale : la position s’installe et le moteur joue l’autre camp, sans retenue."):qsTr("Ces exercices se jouent contre un moteur : installez-en un dans les réglages.")
        }
        ListView {
            id:list;visible:tabs.currentIndex===0;objectName:"endgameList";Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:root.positions
            ScrollBar.vertical:ScrollBar {}
            delegate:Entry {
                id:lesson
                required property var modelData;required property int index
                readonly property var r:root.results[modelData.key]||({})
                objectName:"endgame"+index;width:list.width-10;name:modelData.name
                detail:(modelData.white?qsTr("Vous avez les Blancs"):qsTr("Vous avez les Noirs"))+" · "
                       +(modelData.goal==="win"?(modelData.moves>0?qsTr("mat en %1 coups au plus").arg(modelData.moves):qsTr("à gagner")):qsTr("à tenir nulle"))
                       +(r.tries?" · "+controller.counted(qsTr("%1 réussite(s) sur %2").arg(r.wins||0).arg(r.tries))+(r.best?" · "+qsTr("record : %1 coups").arg(r.best):""):"")
                onChosen:root.start(index)
            }
        }
    }
}

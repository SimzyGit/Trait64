// SPDX-License-Identifier: AGPL-3.0-or-later
// La recherche avancée dans les parties : joueurs, dates, Elo, thèmes, placements.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {id:advancedDialog;required property var shell;objectName:"advancedDialog";title:qsTr("Recherche avancée");anchors.centerIn:parent;width:Math.min(690,shell.width-32);height:Math.min(760,shell.height-32);modal:true;standardButtons:Dialog.Ok|Dialog.Cancel
    property var draft:({})
    property int themesPending:0
    onOpened:{draft=Object.assign({},shell.advanced);minElo.value=draft.minElo||0;maxElo.value=draft.maxElo||0;maxPlies.value=draft.maxPlies||0;sortBy.currentIndex=["updated","date","players","elo","length"].indexOf(draft.sort||"updated");colourFilter.currentIndex=Math.max(0,["","white","black"].indexOf(draft.colour||""));nagFilter.currentIndex=Math.max(0,[0,3,1,5,6,2,4].indexOf(draft.nag||0));medalFilter.currentIndex=draft.medal?Math.round(Math.log2(draft.medal))+1:0;endgameFilter.currentIndex=Math.max(0,endgameFilter.keys.indexOf(draft.endgame||""));themeFilter.currentIndex=shell.themeKeys.indexOf(draft.theme||"")+1;themesPending=controller.gamesWithoutThemes()}
    ScrollView {id:advancedScroll;anchors.fill:parent;contentWidth:availableWidth;clip:true
    GridLayout {width:advancedScroll.availableWidth;columns:2;columnSpacing:12;rowSpacing:10
        Repeater {id:fieldRepeater;property var rows:[{key:"player",label:qsTr("Joueur (selon la couleur ci-dessous)")},{key:"openingName",label:qsTr("Ouverture : Française, Najdorf… → ECO")},{key:"white",label:qsTr("Blancs")},{key:"black",label:qsTr("Noirs")},{key:"event",label:qsTr("Tournoi / événement")},{key:"eco",label:qsTr("Code ECO ou fragment")},{key:"ecoFrom",label:qsTr("ECO de (ex. B20)")},{key:"ecoTo",label:qsTr("ECO à (ex. B99)")},{key:"collection",label:qsTr("Collection personnelle")},{key:"material",label:qsTr("Matériel exact (ex. KRkrp)")},{key:"placement",label:qsTr("Pièces sur des cases (ex. Ke1 Pd4 pd5 ; majuscule = Blancs ; lent : rejoue toutes les parties)")},{key:"dateFrom",label:qsTr("À partir de (AAAA.MM.JJ)")},{key:"dateTo",label:qsTr("Jusqu’au (AAAA.MM.JJ)")},{key:"comment",label:qsTr("Texte dans les commentaires")},{key:"maneuver",label:qsTr("Manœuvre d’une pièce (ex. Cf3-d2-f1)")},{key:"cql",label:qsTr("Requête CQL (ex. « Ra8 kg8 mate » ; lent : rejoue chaque partie, variantes comprises)")}];model:rows.length
            delegate:ColumnLayout {required property int index; readonly property var modelData: fieldRepeater.rows[index];Layout.fillWidth:true
                Label {text:modelData.label;wrapMode:Text.WordWrap;Layout.fillWidth:true;font.pixelSize:Math.round(11*controller.preferences.textScale)}
                TTextField {Layout.fillWidth:true;text:advancedDialog.draft[modelData.key]||"";onTextEdited:advancedDialog.draft[modelData.key]=text}
            }
        }
        // Les champs sont en nombre impair : une case vide remet chaque libellé suivant en
        // face de sa liste.
        Item {Layout.fillWidth:true;visible:fieldRepeater.count%2===1}
        // Un système se reconnaît à ses propres pièces, quoi que joue l'adversaire.
        Label {text:qsTr("Système joué, quoi que fasse l’adversaire");wrapMode:Text.WordWrap;Layout.fillWidth:true} TComboBox {id:systemFilter;objectName:"systemFilter";Layout.fillWidth:true
            readonly property var setups:["","Pd4 Pe3 Bf4 Nf3","Pd4 Pe3 Pf4 Bd3","Pd4 Pe3 Pc3 Bd3 Nf3","Pd3 Pe4 Pg3 Bg2 Nf3","Pc4 Pd4 Pg3 Bg2 Nf3","Pb3 Bb2 Pe3 Nf3","Pc4 Pe4 Nc3 -Pd4","Pc4 Pg3 Bg2 Nc3","pd6 pg6 bg7 nf6","pg6 bg7 pd6 pe7 -nf6","pd5 pe6 pf5 pc6","pa6 pb6 pd6 pe6","pd6 pe5 pc5 nf6","pc6 pd5 bf5 pe6"]
            model:[qsTr("Aucun"),qsTr("Londres"),qsTr("Stonewall blanc"),qsTr("Colle"),qsTr("Attaque est-indienne"),qsTr("Catalane"),qsTr("Larsen–Nimzowitsch (b3)"),qsTr("Étau de Maróczy"),qsTr("Anglaise en fianchetto"),qsTr("Est-indienne"),qsTr("Moderne"),qsTr("Stonewall noir"),qsTr("Hérisson"),qsTr("Vieille Benoni"),qsTr("Slave, fou sorti")]
            currentIndex:Math.max(0,setups.indexOf(advancedDialog.draft.placement||""))
            onActivated:{var d=Object.assign({},advancedDialog.draft);d.placement=setups[currentIndex];advancedDialog.draft=d}}
        Label {text:qsTr("Couleur du joueur")} TComboBox {id:colourFilter;Layout.fillWidth:true;model:[qsTr("Les deux couleurs"),qsTr("Blancs"),qsTr("Noirs")]}
        // Les six symboles courants, dans l'ordre du plus fort au plus faible ; la valeur
        // est le NAG du PGN ($3 pour !!).
        Label {text:qsTr("Finale atteinte")} TComboBox {id:endgameFilter;objectName:"endgameFilter";Layout.fillWidth:true
            readonly property var keys:["","pawns","knights","bishops","knightBishop","minor","rooks","rookMinor","rookMinorRook","doubleRooks","queens","queenRook"]
            model:[qsTr("Aucune"),qsTr("Pions seuls"),qsTr("Cavalier contre cavalier"),qsTr("Fou contre fou"),qsTr("Cavalier contre fou"),qsTr("Pièces mineures"),
                qsTr("Tour contre tour"),qsTr("Tour contre pièce mineure"),qsTr("Tour et pièce mineure contre tour"),qsTr("Deux tours contre deux tours"),qsTr("Dame contre dame"),qsTr("Dame contre tour")]}
        Label {text:qsTr("Clé stratégique")} ColumnLayout {Layout.fillWidth:true;spacing:2
            TComboBox {id:themeFilter;objectName:"themeFilter";Layout.fillWidth:true;model:[qsTr("Aucune")].concat(shell.themeNames)}
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;opacity:.7;visible:advancedDialog.themesPending>0
                font.pixelSize:Math.round(11*controller.preferences.textScale)
                text:controller.counted(qsTr("%1 partie(s) importée(s) avant cette version ne sont pas encore classées : Outils → Réindexer.").arg(advancedDialog.themesPending))}}
        Label {text:qsTr("Médaille")} TComboBox {id:medalFilter;objectName:"medalFilter";Layout.fillWidth:true;model:[qsTr("Aucune")].concat(shell.medalNames)}
        Label {text:qsTr("Symbole d’annotation")} TComboBox {id:nagFilter;objectName:"nagFilter";Layout.fillWidth:true;model:[qsTr("Aucun"),"!!","!","!?","?!","?","??"]}
        TCheckBox {text:qsTr("Parties commentées seulement");font.pixelSize:Math.round(12*shell.textScale);checked:advancedDialog.draft.annotated||false;Layout.columnSpan:2;onToggled:advancedDialog.draft.annotated=checked}
        Label {text:qsTr("Elo minimal des deux joueurs");wrapMode:Text.WordWrap;Layout.fillWidth:true} TSpinBox {id:minElo;from:0;to:3500;stepSize:100;editable:true}
        Label {text:qsTr("Elo maximal (0 = sans limite)");wrapMode:Text.WordWrap;Layout.fillWidth:true} TSpinBox {id:maxElo;from:0;to:3500;stepSize:100;editable:true}
        Label {text:qsTr("Demi-coups maximum (0 = tous)");wrapMode:Text.WordWrap;Layout.fillWidth:true} TSpinBox {id:maxPlies;from:0;to:2000;editable:true}
        TCheckBox {text:qsTr("Correspondance exacte des champs texte");font.pixelSize:Math.round(12*shell.textScale);checked:advancedDialog.draft.exactNames||false;Layout.columnSpan:2;onToggled:advancedDialog.draft.exactNames=checked}
        Label {text:qsTr("Trier par")} TComboBox {id:sortBy;model:["Modification","Date","Joueurs","Elo","Longueur"]}
        Label {text:qsTr("Le nom d’ouverture sélectionne les codes ECO du catalogue Lichess, pas une variante exacte. Pour celle-ci, utilisez la position de l’échiquier. Les filtres Elo excluent les classements inconnus. Le matériel est recherché dans toutes les variantes.");wrapMode:Text.WordWrap;Layout.fillWidth:true;Layout.columnSpan:2;font.pixelSize:Math.round(10*controller.preferences.textScale);color:shell.muted}
        TButton {text:qsTr("Effacer les filtres");onClicked:{shell.advanced={};shell.applyAdvanced();advancedDialog.close()}}
    }}
    onAccepted:{draft.minElo=minElo.value;draft.maxElo=maxElo.value;draft.maxPlies=maxPlies.value;draft.colour=["","white","black"][colourFilter.currentIndex];draft.nag=[0,3,1,5,6,2,4][nagFilter.currentIndex];draft.medal=medalFilter.currentIndex>0?1<<(medalFilter.currentIndex-1):0;draft.endgame=endgameFilter.keys[endgameFilter.currentIndex];draft.theme=themeFilter.currentIndex>0?shell.themeKeys[themeFilter.currentIndex-1]:"";if(sortBy.currentIndex>=0&&["updated","date","players","elo","length"][sortBy.currentIndex]!==(draft.sort||"updated")){draft.sort=["updated","date","players","elo","length"][sortBy.currentIndex];draft.reverse=false}shell.advanced=Object.assign({},draft);shell.applyAdvanced()}
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Le panneau de l'arbre : ce que jouent les autres, et vos propres parties.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    // La fenêtre : ses couleurs, ses fonctions, et par `parts` ses boîtes de dialogue.
    required property var win
    // Opening tree: move, games, result bar (White / draws / Black), score.
    ListView {id:miniExplorer;anchors.fill:parent;anchors.margins:6;objectName:"openingTree";model:controller.openingsModel;clip:true;spacing:0
        // Une autre position, d'autres coups : on repart du haut, en-tête compris.
        readonly property string shownFen:controller.state.fen||""
        onShownFenChanged:{positionViewAtBeginning();Qt.callLater(askEngine)}
        // L'avis du moteur sur chaque coup, si l'on y tient et tant qu'on regarde l'arbre.
        readonly property bool judged:!!controller.preferences.treeEval&&!!controller.preferences.enginePath
        readonly property var verdicts:controller.treeEvals.fen===shownFen?controller.treeEvals.moves||({}):({})
        onJudgedChanged:askEngine()
        onVisibleChanged:askEngine()
        function askEngine(){if(visible)controller.requestTreeEvals()}
        Component.onCompleted:askEngine()
        // Les parties qui passent par ici, les mieux classées d'abord : la
        // bibliothèque filtrée sur la position, triée par Elo.
        // En finale, le score de ce matériel dans la bibliothèque, quelle
        // que soit la place des pièces.
        footer:Column {width:miniExplorer.width
            // Dans le pied et non centré sur la liste : dans un panneau bas,
            // le message recouvrait les liens qui suivent.
            Label {width:parent.width;padding:8;wrapMode:Text.WordWrap;horizontalAlignment:Text.AlignHCenter;visible:controller.openings.length===0;text:win.pastOpeningIndex()?qsTr("L’arbre couvre les 20 premiers coups. Au-delà, la recherche de position retrouve les parties."):qsTr("Aucune suite dans votre base.");color:win.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)}
            Label {objectName:"endgameOdds";width:parent.width;padding:6;wrapMode:Text.WordWrap;color:win.muted
                readonly property var odds:controller.state.endgame||({})
                visible:(odds.games||0)>0
                text:controller.counted(qsTr("Ce matériel dans la bibliothèque : %1 partie(s) · Blancs %2 % · nulles %3 % · Noirs %4 %").arg(odds.games||0)
                        .arg(Math.round(100*(odds.white||0)/Math.max(1,odds.games||0))).arg(Math.round(100*(odds.draws||0)/Math.max(1,odds.games||0)))
                        .arg(Math.round(100*(odds.black||0)/Math.max(1,odds.games||0))))}
            // Les clés stratégiques de la position.
            Label {objectName:"positionThemes";width:parent.width;leftPadding:6;rightPadding:6;bottomPadding:6;wrapMode:Text.WordWrap;color:win.muted
                readonly property var keys:controller.state.themes||[]
                visible:keys.length>0
                text:qsTr("Clés stratégiques : %1").arg(keys.map(function(k){return win.themeNames[win.themeKeys.indexOf(k)]||k}).join(" · "))}
            // La tendance : le score des Blancs selon l'écart d'Elo, quand il est connu.
            Label {objectName:"endgameTrend";width:parent.width;leftPadding:6;rightPadding:6;bottomPadding:6;wrapMode:Text.WordWrap;color:win.muted
                readonly property var rows:(controller.state.endgame||{}).byElo||[]
                readonly property var names:[qsTr("Blancs plus forts"),qsTr("Elo proches"),qsTr("Noirs plus forts")]
                visible:rows.some(function(r){return r.games>0})
                text:qsTr("Score des Blancs selon l’Elo : %1").arg(rows.map(function(r,i){return r.games>0?names[i]+" "+r.score+" % ("+r.games+")":""}).filter(function(t){return t}).join(" · "))
                ToolTip.visible:trendHover.hovered;ToolTip.delay:500
                ToolTip.text:qsTr("« Plus forts » : au moins 100 points d’Elo d’avance. Les parties sans Elo ne comptent pas ici.")
                HoverHandler {id:trendHover}}
            TButton {objectName:"bestGamesHere";width:parent.width;flat:true;text:qsTr("Meilleures parties de cette position")+"  →";onClicked:win.bestGamesHere()}
            TButton {objectName:"plansHere";width:parent.width;flat:true;text:qsTr("Plans de cette structure")+"  →";onClicked:win.parts.plansDialog.open()}
            TButton {objectName:"sheetHere";width:parent.width;flat:true;text:qsTr("Fiche de l’ouverture")+"  →";onClicked:win.parts.openingSheetDialog.open()}
            TButton {objectName:"similarHere";width:parent.width;flat:true;text:qsTr("Positions semblables")+"  →";onClicked:win.parts.similarDialog.open()}
            TButton {objectName:"sideTreesHere";width:parent.width;flat:true;text:qsTr("Trois arbres côte à côte")+"  →";onClicked:win.parts.sideTreesDialog.open()}
        }
        header:ColumnLayout {width:miniExplorer.width;spacing:2;onHeightChanged:Qt.callLater(miniExplorer.positionViewAtBeginning)
            // Toute la bibliothèque, ou ses propres parties, tous comptes réunis.
            TComboBox {objectName:"treeScope";visible:controller.profiles.length>0;Layout.fillWidth:true
                readonly property var scopes:["all","mine","white","black"]
                model:[qsTr("Toute la bibliothèque"),qsTr("Mes parties"),qsTr("Mes parties avec les Blancs"),qsTr("Mes parties avec les Noirs")]
                currentIndex:Math.max(0,scopes.indexOf(controller.preferences.treeScope))
                onActivated:controller.setPreference("treeScope",scopes[currentIndex])}
            RowLayout {Layout.fillWidth:true;spacing:8
                Label {text:qsTr("Coup");Layout.preferredWidth:58;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)}
                Label {text:qsTr("Parties");Layout.preferredWidth:58;horizontalAlignment:Text.AlignRight;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)}
                Label {text:qsTr("Blancs · nulles · Noirs");Layout.fillWidth:true;Layout.minimumWidth:0;elide:Text.ElideRight;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)}
                Label {text:qsTr("Score");Layout.preferredWidth:44;horizontalAlignment:Text.AlignRight;color:win.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)}
                TButton {objectName:"treeEval";visible:!!controller.preferences.enginePath;flat:true;Layout.preferredWidth:Math.round(58*win.textScale);font.pixelSize:Math.round(11*win.textScale)
                    text:qsTr("Moteur");accent:miniExplorer.judged;onClicked:controller.setPreference("treeEval",!controller.preferences.treeEval)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("L’évaluation du moteur pour chaque coup de l’arbre, à côté de son score.")}
            }
        }
        delegate:ItemDelegate {
            id:treeRow
            required property var modelData
            readonly property real total:modelData.white+modelData.draw+modelData.black
            width:miniExplorer.width;padding:3;onClicked:controller.move(modelData.uci)
            Accessible.name:modelData.san+", "+controller.counted(modelData.count+qsTr(" partie(s)"))
            contentItem:RowLayout {spacing:8
                Label {text:modelData.san;Layout.preferredWidth:58;font.weight:Font.DemiBold}
                Label {text:modelData.count;Layout.preferredWidth:58;horizontalAlignment:Text.AlignRight}
                ResultBar {Layout.fillWidth:true;Layout.preferredHeight:implicitHeight;Layout.alignment:Qt.AlignVCenter;white:treeRow.modelData.white;draw:treeRow.modelData.draw;black:treeRow.modelData.black;line:win.line;fontSize:Math.round(10*win.textScale)}
                Label {text:treeRow.total?Math.round(100*(treeRow.modelData.white+treeRow.modelData.draw/2)/treeRow.total)+" %":"—";Layout.preferredWidth:44;horizontalAlignment:Text.AlignRight;color:win.muted}
                Label {visible:!!controller.preferences.enginePath;Layout.preferredWidth:Math.round(58*win.textScale);horizontalAlignment:Text.AlignRight
                    readonly property var verdict:miniExplorer.judged?miniExplorer.verdicts[treeRow.modelData.uci]:undefined
                    text:verdict?String(verdict.eval).replace(" ≈",""):""}
            }
        }
    }
}

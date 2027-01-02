// SPDX-License-Identifier: AGPL-3.0-or-later
// Le panneau des parties qui ont la position affichée.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    // La fenêtre : ses couleurs, ses fonctions, et par `parts` ses boîtes de dialogue.
    required property var win
    id:gamesPanel
    readonly property bool shown:!!parent&&!!parent.panelActive&&win.page===2
    readonly property string fen:controller.state.fen||""
    readonly property var found:controller.positionGames
    readonly property var rows:found.fen===fen?(found.games||[]):[]
    function refresh(){if(shown)controller.requestPositionGames()}
    // Après la mise à jour des liaisons : demandée pendant celle de « fen », la
    // recherche changeait « found » au milieu du calcul de « rows » (boucle de liaison).
    onShownChanged:Qt.callLater(refresh)
    onFenChanged:Qt.callLater(refresh)
    Connections {target:controller;function onLibraryChanged(){gamesPanel.refresh()}}
    Component.onCompleted:refresh()
    ColumnLayout {anchors.fill:parent;anchors.margins:6;spacing:4
        RowLayout {Layout.fillWidth:true;spacing:6
            Label {objectName:"positionGamesCount";Layout.fillWidth:true;elide:Text.ElideRight;color:win.muted
                font.pixelSize:Math.round(11*win.textScale)
                text:gamesPanel.found.running&&gamesPanel.rows.length===0?qsTr("Recherche des parties…")
                    :gamesPanel.rows.length>=400?qsTr("Au moins 400 parties passées par cette position")
                    :controller.counted(qsTr("%1 partie(s) passée(s) par cette position").arg(gamesPanel.rows.length))}
            BusyIndicator {running:!!gamesPanel.found.running;visible:running;implicitWidth:18;implicitHeight:18}
        }
        ListView {
            id:positionGameList;objectName:"positionGames"
            Layout.fillWidth:true;Layout.fillHeight:true;clip:true;model:gamesPanel.rows;reuseItems:true
            ScrollBar.vertical:ScrollBar {}
            delegate:Rectangle {
                required property var modelData
                required property int index
                width:positionGameList.width;height:Math.round(26*win.textScale)
                color:rowHover.hovered?win.raised:index%2?"transparent":Qt.rgba(win.fg.r,win.fg.g,win.fg.b,.025)
                HoverHandler {id:rowHover;cursorShape:Qt.PointingHandCursor}
                TapHandler {onDoubleTapped:controller.loadGameAt(modelData.id,gamesPanel.fen)}
                ToolTip.visible:rowHover.hovered;ToolTip.delay:700
                ToolTip.text:qsTr("Double-cliquez pour ouvrir la partie sur cette position.")
                RowLayout {anchors.fill:parent;anchors.leftMargin:6;anchors.rightMargin:6;spacing:8
                    Label {Layout.fillWidth:true;elide:Text.ElideRight;font.pixelSize:Math.round(12*win.textScale)
                        text:(modelData.white||"?")+(modelData.whiteElo>0?" "+modelData.whiteElo:"")+" – "+(modelData.black||"?")+(modelData.blackElo>0?" "+modelData.blackElo:"")}
                    Label {text:modelData.result||"*";font.pixelSize:Math.round(12*win.textScale);font.weight:Font.DemiBold}
                    Label {Layout.preferredWidth:Math.round(36*win.textScale);horizontalAlignment:Text.AlignRight;color:win.muted
                        font.pixelSize:Math.round(11*win.textScale);text:String(modelData.date||"").slice(0,4).replace(/\?/g,"")}
                    Label {Layout.preferredWidth:Math.round(120*win.textScale);elide:Text.ElideRight;color:win.muted
                        font.pixelSize:Math.round(11*win.textScale);text:modelData.event||""}
                }
            }
        }
    }
}

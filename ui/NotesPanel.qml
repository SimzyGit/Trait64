// SPDX-License-Identifier: AGPL-3.0-or-later
// Le panneau des notes : les symboles d'annotation et le commentaire du coup.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    // La fenêtre : ses couleurs, ses fonctions, et par `parts` ses boîtes de dialogue.
    required property var win
    ColumnLayout {anchors.fill:parent;spacing:0
        // Les symboles d'annotation, comme dans En Croissant : le coup, la position,
        // les idées. Un clic pose le symbole, un second l'ôte ; un symbole de coup
        // ou de position remplace le précédent de sa famille.
        Flow {objectName:"nagPalette";Layout.fillWidth:true;Layout.margins:4;spacing:3;visible:!controller.state.training
            // Initiative, attaque… existent pour chaque camp : celui qui vient de jouer.
            readonly property bool blackMoved:!!controller.state.whiteTurn
            readonly property var groups:[
                [[3,"!!",qsTr("Excellent coup")],[1,"!",qsTr("Bon coup")],[5,"!?",qsTr("Coup intéressant")],[6,"?!",qsTr("Coup douteux")],
                    [2,"?",qsTr("Erreur")],[4,"??",qsTr("Gaffe")],[7,"□",qsTr("Seul coup")]],
                [[18,"+−",qsTr("Les Blancs gagnent")],[16,"±",qsTr("Avantage blanc")],[14,"⩲",qsTr("Léger avantage blanc")],[10,"=",qsTr("Égalité")],
                    [13,"∞",qsTr("Position incertaine")],[15,"⩱",qsTr("Léger avantage noir")],[17,"∓",qsTr("Avantage noir")],[19,"−+",qsTr("Les Noirs gagnent")]],
                [[146,"N",qsTr("Nouveauté")],[36,"↑",qsTr("Initiative"),1],[40,"→",qsTr("Attaque"),1],[132,"⇆",qsTr("Contre-jeu"),1],
                    [44,"=∞",qsTr("Compensation"),1],[32,"⟳",qsTr("Avance de développement"),1],[22,"⨀",qsTr("Zugzwang"),1],
                    [140,"Δ",qsTr("Avec l’idée"),0],[138,"⊕",qsTr("Zeitnot"),1]]]
            Repeater {model:parent.groups.length
                Row {required property int index;spacing:2
                    readonly property var symbols:parent.groups[index]
                    Repeater {model:parent.symbols
                        AbstractButton {
                            required property var modelData
                            readonly property int nag:modelData[0]+(modelData[3]&&parent.parent.parent.blackMoved?1:0)
                            readonly property bool on:(controller.state.nags||[]).indexOf(nag)>=0
                            objectName:"nag"+modelData[0]
                            enabled:controller.state.node>0
                            width:Math.max(Math.round(24*win.textScale),symbol.implicitWidth+8);height:Math.round(24*win.textScale)
                            hoverEnabled:true;focusPolicy:Qt.TabFocus
                            Accessible.name:modelData[2];Accessible.checked:on;Accessible.role:Accessible.CheckBox
                            ToolTip.visible:hovered;ToolTip.delay:300;ToolTip.text:modelData[2]
                            contentItem:Label {id:symbol;text:parent.modelData[1];horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
                                font.weight:Font.DemiBold;color:parent.on?win.fg:win.muted}
                            background:Rectangle {radius:4;color:parent.on?Qt.rgba(win.accent.r,win.accent.g,win.accent.b,.2):parent.hovered?win.raised:"transparent"
                                border.color:parent.on?win.accent:win.line;opacity:parent.enabled?1:.4}
                            onClicked:controller.setNag(nag)}}
                    Rectangle {width:1;height:Math.round(20*win.textScale);color:win.line;anchors.verticalCenter:parent.verticalCenter}
            }}
            TButton {text:qsTr("Effacer");flat:true;enabled:(controller.state.nags||[]).length>0;onClicked:controller.setNag(0)}
            TButton {text:"↑";enabled:controller.state.node>0;onClicked:controller.promote();ToolTip.visible:hovered||visualFocus;ToolTip.text:qsTr("Promouvoir en ligne principale")}
        }
        // Ses phrases toutes prêtes : un clic, ou Alt + leur numéro, les ajoute au commentaire.
        RowLayout {Layout.fillWidth:true;Layout.leftMargin:4;Layout.rightMargin:4;spacing:4;visible:!controller.state.training
            Flickable {Layout.fillWidth:true;implicitHeight:snippets.implicitHeight;contentWidth:snippets.implicitWidth;clip:true;boundsBehavior:Flickable.StopAtBounds
                Row {id:snippets;objectName:"noteSnippets";spacing:3
                    readonly property var texts:controller.preferences.noteSnippets.length?controller.preferences.noteSnippets
                        :[qsTr("Coup théorique."),qsTr("Perd un temps."),qsTr("À revoir avec le moteur."),qsTr("Le plan : "),qsTr("Manque de temps.")]
                    function insert(index){const text=texts[index];if(text===undefined)return;const before=(controller.state.comment||"").trim();controller.setComment(before?before+" "+text:text);note.forceActiveFocus();note.cursorPosition=note.length}
                    Repeater {model:snippets.texts
                        TButton {required property string modelData;required property int index;flat:true;text:modelData.length>26?modelData.slice(0,25)+"…":modelData
                            ToolTip.visible:hovered;ToolTip.text:modelData+(index<9?"  (Alt + "+(index+1)+")":"");onClicked:snippets.insert(index)}}}}
            TButton {id:snippetEdit;objectName:"editSnippets";flat:true;text:"⋯";Accessible.name:qsTr("Modèles de commentaires");onClicked:snippetMenu.popup(snippetEdit,0,snippetEdit.height)
                Menu {id:snippetMenu
                    MenuItem {text:qsTr("Garder ce commentaire comme modèle");enabled:note.text.trim()!=="";onTriggered:controller.setPreference("noteSnippets",snippets.texts.concat([note.text.trim()]))}
                    Menu {id:dropMenu;title:qsTr("Retirer un modèle")
                        Instantiator {model:snippets.texts
                            delegate:MenuItem {required property string modelData;required property int index;text:modelData;onTriggered:controller.setPreference("noteSnippets",snippets.texts.filter((t,i)=>i!==index))}
                            onObjectAdded:(index,object)=>dropMenu.insertItem(index,object)
                            onObjectRemoved:(index,object)=>dropMenu.removeItem(object)}}}}
        }
        ScrollView {Layout.fillWidth:true;Layout.fillHeight:true;Layout.leftMargin:4;Layout.rightMargin:4;Layout.bottomMargin:4
            TextArea {id:note;objectName:"positionNote";text:controller.state.comment;readOnly:controller.state.training;placeholderText:qsTr("Une idée, un plan, une question…");wrapMode:TextEdit.Wrap;font.pixelSize:Math.round(12*controller.preferences.textScale);selectByMouse:true
                Keys.onPressed:event=>{if(event.modifiers===Qt.AltModifier&&event.key>=Qt.Key_1&&event.key<=Qt.Key_9){snippets.insert(event.key-Qt.Key_1);event.accepted=true}}
                onTextChanged:if(activeFocus&&text!==controller.state.comment)controller.setComment(text)
            }
        }
    }
}

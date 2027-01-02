import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
import "Spoken.js" as Spoken
TDialog {
    id: root
    property var backend
    function systemText(value) {var language=backend.preferences.language;return backend.uiText(value)}
    title: qsTr("Apparence et langue")
    width: Math.min(760,parent ? parent.width-32 : 760)
    // Le dialogue s'arrêtait à 700 pixels même sur un grand écran : on faisait défiler
    // beaucoup pour rien. Il prend la hauteur disponible, sans devenir démesuré.
    height: Math.min(960,parent ? parent.height-64 : 700)
    anchors.centerIn: parent
    modal: true
    standardButtons: Dialog.Close
    Native.ColorDialog {
        id: picker
        property string key: ""
        onAccepted: root.backend.setPreference(key,selectedColor.toString())
    }
    Native.FolderDialog {id: soundFolder;title:qsTr("Dossier de vos sons (WAV)")
        onAccepted:{root.backend.setPreference("soundTheme",selectedFolder.toString());root.backend.previewSound(root.backend.preferences.soundTheme)}
        onRejected:soundTheme.currentIndex=Qt.binding(function(){return soundTheme.shown})}
    Native.FolderDialog {id: customFolder;title:qsTr("Dossier contenant les 12 pièces SVG");onAccepted:root.backend.importPieceSet(selectedFolder.toString())}
    function search(words) { open(); finder.text = words }
    ColumnLayout {
    anchors.fill: parent; spacing: 10
    SettingsFinder { id: finder; view: appearanceScroll; Layout.fillWidth: true }
    ScrollView {
        id:appearanceScroll
        Layout.fillWidth: true; Layout.fillHeight: true;contentWidth: availableWidth;clip:true
        ColumnLayout {
            width: appearanceScroll.availableWidth;spacing:16
            Label {text:qsTr("Interface");font.bold:true}
            GridLayout {columns:2;Layout.fillWidth:true;columnSpacing:16;rowSpacing:10
                Label {text:qsTr("Langue")}
                TComboBox {objectName:"languageSelector";Layout.fillWidth:true;translateOptions:false;model:["Français","English","Español","Deutsch","Italiano","Português","Nederlands","Русский","Українська","Polski","Čeština","Türkçe","Ελληνικά","Oʻzbekcha","简体中文","Système · System"];property var values:["fr","en","es","de","it","pt","nl","ru","uk","pl","cs","tr","el","uz","zh","auto"];currentIndex:values.indexOf(root.backend.preferences.language);onActivated:root.backend.setPreference("language",values[currentIndex])}
                Label {text:qsTr("Police")}
                TComboBox {translateOptions:false;objectName:"fontSelector";Layout.fillWidth:true;model:root.backend.preferences.fontFamilies;currentIndex:model.indexOf(root.backend.preferences.fontFamily);onActivated:root.backend.setPreference("fontFamily",currentText)}
                Label {text:qsTr("Taille du texte")}
                TSpinBox {objectName:"fontScaleControl";from:90;to:150;stepSize:10;value:Math.round(root.backend.preferences.fontScale*100);textFromValue:function(v){return v+" %"};onValueModified:root.backend.setPreference("fontScale",value/100)}
                Label {text:qsTr("Taille de l’interface")}
                TSpinBox {objectName:"uiScaleControl";from:90;to:125;stepSize:5;value:Math.round(root.backend.preferences.uiScale*100);textFromValue:function(v){return v+" %"};onValueModified:root.backend.setPreference("uiScale",value/100)}
            }
            TCheckBox {objectName:"figurineNotation";text:qsTr("Notation figurine (♘ ♗ ♖ ♕ ♔)");checked:root.backend.preferences.figurines;onToggled:root.backend.setPreference("figurines",checked)}
            RowLayout {spacing:8
                Label {text:qsTr("Densité")}
                TComboBox {objectName:"densityControl";translateOptions:false;model:[qsTr("Confortable"),qsTr("Compacte")];currentIndex:root.backend.preferences.density==="compact"?1:0
                    onActivated:root.backend.setPreference("density",currentIndex===1?"compact":"comfortable")}
            }
            TCheckBox {text:qsTr("Contraste renforcé");checked:root.backend.preferences.highContrast;onToggled:root.backend.setPreference("highContrast",checked)}
            RowLayout {spacing:8
                Label {text:qsTr("Plateau incliné (3D)")}
                TSpinBox {objectName:"boardTiltControl";from:0;to:40;stepSize:5;value:root.backend.preferences.boardTilt||0;textFromValue:function(v){return v+"°"};onValueModified:root.backend.setPreference("boardTilt",value)}
            }
            TButton {objectName:"relief3d";text:qsTr("Échiquier 3D : pièces en volume et plateau incliné");onClicked:{root.backend.setPreference("pieceStyle","relief");root.backend.setPreference("boardTilt",25)}}
            RowLayout {spacing:8
                Label {text:qsTr("Déplacement des pièces")}
                TComboBox {id:moveSpeed;objectName:"moveSpeedControl";translateOptions:false;readonly property var times:[0,70,140,280,500];enabled:!root.backend.preferences.reduceMotion
                    model:[qsTr("Immédiat"),qsTr("Vif"),qsTr("Normal"),qsTr("Lent"),qsTr("Très lent")]
                    currentIndex:{let best=0;for(let i=1;i<times.length;++i)if(Math.abs(times[i]-root.backend.preferences.moveSpeed)<Math.abs(times[best]-root.backend.preferences.moveSpeed))best=i;return best}
                    onActivated:root.backend.setPreference("moveSpeed",times[currentIndex])}
            }
            TCheckBox {text:qsTr("Réduire les animations");checked:root.backend.preferences.reduceMotion;onToggled:root.backend.setPreference("reduceMotion",checked)}
            TButton {text:qsTr("Rétablir la largeur des panneaux");onClicked:root.backend.setPreference("analysisPanelRatio",.58)}
            Label {text:qsTr("Jeu de pièces");font.bold:true}
            Flow {Layout.fillWidth:true;spacing:8
                Repeater {model:[{key:"cburnett",label:"Classique"},{key:"merida",label:"Merida"},{key:"spatial",label:"Spatial"},{key:"pixel",label:"Pixel"},{key:"chessnut",label:"Chessnut"},{key:"fantasy",label:"Fantasy"},{key:"celtic",label:"Celtic"},{key:"mpchess",label:"MPChess"},{key:"rhosgfx",label:"RhosGFX"},{key:"kiwen-suwi",label:"Kiwen-suwi"},{key:"totoy",label:"Totoy"},{key:"papercut",label:"Papercut"},{key:"relief",label:"Relief"},{key:"unicode",label:"Unicode"}]
                    delegate:Button { Accessible.name:Spoken.inside(contentItem)
                        required property var modelData
                        width:Math.max(122,122*root.backend.preferences.fontScale);height:Math.max(106,106*root.backend.preferences.fontScale)
                        background:Rectangle {color:root.backend.preferences.panel;radius:4;border.width:root.backend.preferences.pieceStyle===modelData.key?2:1;border.color:root.backend.preferences.pieceStyle===modelData.key?root.backend.preferences.accentColor:root.backend.preferences.line}
                        contentItem:ColumnLayout {
                            Rectangle {Layout.alignment:Qt.AlignHCenter;Layout.preferredWidth:96;Layout.preferredHeight:52;color:root.backend.preferences.boardLight;radius:1
                                Row {anchors.centerIn:parent;Piece {code:"wN";pieceStyle:modelData.key;width:45;height:49} Piece {code:"bQ";pieceStyle:modelData.key;width:45;height:49}}
                            }
                            Label {text:root.systemText(modelData.label);Layout.alignment:Qt.AlignHCenter}
                        }
                        onClicked:root.backend.setPreference("pieceStyle",modelData.key)
                    }
                }
            }
            Flow {Layout.fillWidth:true;spacing:8
                TButton {text:qsTr("Importer mes 12 SVG…");onClicked:customFolder.open()}
                // Un jeu par bouton : on peut en garder plusieurs et passer de l'un à
                // l'autre, au lieu que chaque import remplace le précédent.
                Repeater {model:root.backend.preferences.customPieceSets
                    delegate:TButton {required property var modelData;required property int index
                        text:modelData.name
                        checkable:true
                        checked:root.backend.preferences.pieceStyle === "custom"
                                && root.backend.preferences.customPiecePath === modelData.path
                        onClicked:root.backend.useCustomPieceSet(index)
                        TButton {
                            anchors.left:parent.right;anchors.leftMargin:-4
                            anchors.verticalCenter:parent.verticalCenter
                            text:"×";flat:true;implicitWidth:18;implicitHeight:18
                            Accessible.name:qsTr("Retirer ce jeu de pièces")
                            onClicked:root.backend.removeCustomPieceSet(parent.index)
                        }
                    }
                }
            }
            Label {text:qsTr("Palettes de l’échiquier");font.bold:true}
            Flow {Layout.fillWidth:true;spacing:8
                // Les noms viennent du contrôleur : une palette ajoutée là apparaît ici
                // sans retouche, et deux cases montrent ce qu'on va obtenir.
                Repeater {model:root.backend.boardPresets()
                    delegate:TButton {required property var modelData;text:modelData.name
                        onClicked:root.backend.applyBoardPreset(modelData.name)
                        // Le bouton se dimensionne sur son seul libellé : sans ce
                        // rattrapage, la place prise par l'aperçu rognait le nom.
                        leftPadding:28
                        implicitWidth:contentItem.implicitWidth+18+leftPadding
                        Row {x:8;anchors.verticalCenter:parent.verticalCenter;spacing:0
                            Rectangle {width:7;height:14;color:parent.parent.modelData.light}
                            Rectangle {width:7;height:14;color:parent.parent.modelData.dark}
                        }
                    }
                }
            }
            GridLayout {columns:3;Layout.fillWidth:true;columnSpacing:12;rowSpacing:9
                Rows {id:tints;property var rows:[{key:"boardLight",label:qsTr("Cases claires")},{key:"boardDark",label:qsTr("Cases foncées")},{key:"boardHighlight",label:qsTr("Dernier coup")},{key:"backgroundColor",label:qsTr("Fond de l’application")},{key:"accentColor",label:qsTr("Couleur d’accent")}];model:rows.length
                    delegate:RowLayout {
                        required property int index; readonly property var modelData: tints.rows[index]
                        Layout.columnSpan:3;Layout.fillWidth:true
                        Label {text:root.systemText(modelData.label);Layout.preferredWidth:180;wrapMode:Text.WordWrap}
                        TTextField {Layout.fillWidth:true;text:root.backend.preferences[modelData.key]||root.backend.preferences.background;onEditingFinished:root.backend.setPreference(modelData.key,text);selectByMouse:true;maximumLength:7}
                        Button {Layout.preferredWidth:46;implicitHeight:32
                            background:Rectangle {color:root.backend.preferences[modelData.key]||root.backend.preferences.background;radius:4;border.color:root.backend.preferences.foreground}
                            onClicked:{picker.key=modelData.key;picker.selectedColor=root.backend.preferences[modelData.key]||root.backend.preferences.background;picker.open()}
                            Accessible.name:qsTr("Choisir ")+modelData.label
                        }
                    }
                }
            }
            Flow {Layout.fillWidth:true;spacing:8
                TButton {objectName:"exportTheme";text:qsTr("Partager mon thème…");onClicked:themeOut.open()}
                TButton {objectName:"importTheme";text:qsTr("Ouvrir un thème…");onClicked:themeIn.open()}
                TButton {readonly property bool on:root.backend.preferences.fontFamily==="OpenDyslexic";objectName:"dyslexia";text:qsTr("Police pour la dyslexie");accent:on;visible:root.backend.preferences.fontFamilies.indexOf("OpenDyslexic")>=0
                    Accessible.role:Accessible.CheckBox;Accessible.checked:on;onClicked:root.backend.setPreference("fontFamily",on?"IBM Plex Sans":"OpenDyslexic")}
            }
            Native.FileDialog {id:themeOut;title:qsTr("Partager mon thème");fileMode:Native.FileDialog.SaveFile;defaultSuffix:"json";nameFilters:[qsTr("Thème Trait64")+" (*.json)"];onAccepted:root.backend.exportTheme(selectedFile.toString())}
            Native.FileDialog {id:themeIn;title:qsTr("Ouvrir un thème");nameFilters:[qsTr("Thème Trait64")+" (*.json)"];onAccepted:root.backend.importTheme(selectedFile.toString())}
            Flow {Layout.fillWidth:true;spacing:12
                TCheckBox {text:qsTr("Thème clair");checked:root.backend.preferences.lightTheme;onToggled:{root.backend.setPreference("lightTheme",checked);root.backend.setPreference("backgroundColor","")}}
                TCheckBox {text:qsTr("Coordonnées");checked:root.backend.preferences.coordinates;onToggled:root.backend.setPreference("coordinates",checked)}
                TCheckBox {text:qsTr("Coups possibles");checked:root.backend.preferences.legalMoves;onToggled:root.backend.setPreference("legalMoves",checked)}
                TCheckBox {text:qsTr("Dernier coup");checked:root.backend.preferences.lastMove;onToggled:root.backend.setPreference("lastMove",checked)}
                TCheckBox {text:qsTr("Flèches du moteur");checked:root.backend.preferences.engineArrows;onToggled:root.backend.setPreference("engineArrows",checked)}
                TCheckBox {text:qsTr("Trajets des pièces dans la ligne du moteur");checked:root.backend.preferences.enginePaths;onToggled:root.backend.setPreference("enginePaths",checked)}
                TCheckBox {text:qsTr("Analyse assistée");checked:root.backend.preferences.assistedAnalysis;onToggled:root.backend.setPreference("assistedAnalysis",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Quand une pièce est choisie, ses cases d’arrivée se colorent : vert pour le meilleur coup du moteur, vert clair à moins d’un demi-pion, rouge pour un coup qui perd du matériel ou que le moteur juge mauvais.")}
                TCheckBox {objectName:"variationArrows";text:qsTr("Flèches des variantes");checked:root.backend.preferences.variationArrows!==false;onToggled:root.backend.setPreference("variationArrows",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("À une bifurcation, une flèche par coup possible : pleine pour celui que → jouera, estompée pour les autres.")}
                TCheckBox {text:qsTr("Pièces en prise");checked:root.backend.preferences.showHanging;onToggled:root.backend.setPreference("showHanging",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Entoure de rouge les pièces, des deux camps, qu’une prise gagnerait une fois les échanges joués.")}
                TCheckBox {text:qsTr("Relations d’attaque");checked:root.backend.preferences.showAttacks;onToggled:root.backend.setPreference("showAttacks",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Quand une pièce est choisie, une flèche rouge part de chaque pièce qui l’attaque, une verte de chaque pièce qui la défend.")}
                TCheckBox {objectName:"distinctColors";text:qsTr("Flèches pour daltoniens");checked:root.backend.preferences.distinctColors;onToggled:root.backend.setPreference("distinctColors",checked)}
                TCheckBox {objectName:"childMode";text:qsTr("Mode enfant");checked:root.backend.preferences.childMode;onToggled:root.backend.setPreference("childMode",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Les leçons sont lues à voix haute, un indice vient tout seul quand une position dure, et chaque exercice rapporte des étoiles.")}
                TCheckBox {objectName:"premove";text:qsTr("Coup anticipé contre l’ordinateur");checked:root.backend.preferences.premove;onToggled:root.backend.setPreference("premove",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Jouez pendant que l’ordinateur réfléchit : votre coup part dès sa réponse, s’il est encore légal. Un clic ailleurs l’annule.")}
                TCheckBox {objectName:"autoFlip";text:qsTr("Mes parties de mon côté");checked:root.backend.preferences.autoFlip;onToggled:root.backend.setPreference("autoFlip",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Une partie où vous jouez les Noirs s’ouvre l’échiquier retourné. Vos noms sont ceux de vos profils et de vos comptes en ligne.")}
                TCheckBox {text:qsTr("Molette : parcourir les coups");checked:root.backend.preferences.wheelMoves;onToggled:root.backend.setPreference("wheelMoves",checked)}
                TCheckBox {objectName:"blindfold";text:qsTr("À l’aveugle : pièces masquées");checked:root.backend.preferences.blindfold;onToggled:root.backend.setPreference("blindfold",checked)}
                TCheckBox {objectName:"boardPortraits";text:qsTr("Portraits des joueurs");checked:root.backend.preferences.boardPortraits;onToggled:root.backend.setPreference("boardPortraits",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("L’image choisie pour un joueur, celle de son profil, ou ses initiales, à côté de l’échiquier.")}
                TCheckBox {objectName:"portraitsOnline";enabled:root.backend.preferences.boardPortraits;text:qsTr("Photos des joueurs connus (Internet)");checked:root.backend.preferences.portraitsOnline;onToggled:root.backend.setPreference("portraitsOnline",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Télécharge une fois la photo libre des joueurs connus depuis Wikimedia Commons. La recherche se fait sur votre appareil ; seule l’image est demandée.")}
                TCheckBox {text:qsTr("Barre d’évaluation");checked:root.backend.preferences.evalBar;onToggled:root.backend.setPreference("evalBar",checked)
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Bande verticale contre l’échiquier : la part claire est l’avantage des Blancs.")}
            }
            RowLayout {Layout.fillWidth:true;spacing:10
                Label {text:qsTr("Taille de l’échiquier");color:root.backend.preferences.muted}
                Slider {
                    id:boardSizeSlider;Accessible.name:Spoken.before(this);Layout.fillWidth:true;Layout.maximumWidth:260
                    from:.5;to:1;stepSize:.05;value:root.backend.preferences.boardScale
                    onMoved:root.backend.setPreference("boardScale",value)
                    ToolTip.visible:hovered||pressed;ToolTip.text:qsTr("Réglable aussi à la molette, en maintenant Ctrl au-dessus de l’échiquier.")
                }
                Label {text:Math.round(root.backend.preferences.boardScale*100)+" %";color:root.backend.preferences.muted}
            }
            // Les sons : un jeu au choix, un volume, et de quoi les couper d'un clic. Chaque
            // genre de coup a le sien (coup, prise, échec, roque, promotion, mat).
            Label {text:qsTr("Sons");font.bold:true}
            Flow {Layout.fillWidth:true;Layout.preferredWidth:1;spacing:10
                TCheckBox {objectName:"soundsEnabled";text:qsTr("Sons des coups");checked:root.backend.preferences.sounds;onToggled:root.backend.setPreference("sounds",checked)}
                TCheckBox {objectName:"announceMoves";text:qsTr("Annoncer les coups à voix haute");checked:!!root.backend.preferences.announceMoves;onToggled:root.backend.setPreference("announceMoves",checked)}
                // Les jeux de Trait64, ceux qui sont libres chez Lichess, PyChess et XBoard, puis trois entrées qui ouvrent un dossier à
                // soi : les sons standard de Lichess et ceux de Chess.com ne sont pas libres, on
                // ne les livre pas, mais leurs fichiers d'origine se lisent tels quels.
                TComboBox {id:soundTheme;objectName:"soundTheme";width:170;enabled:root.backend.preferences.sounds
                    readonly property var keys:["bois","feutre","clic","marbre","retro","club","verre","lichess-sfx","lichess-piano","lichess-nes","lichess-futuriste","pychess","xboard"]
                    readonly property int shown:{const i=keys.indexOf(root.backend.preferences.soundTheme);return i<0?keys.length+2:i}
                    model:[qsTr("Bois"),qsTr("Feutre"),qsTr("Clic"),qsTr("Marbre"),qsTr("Rétro"),qsTr("Pièces de club"),qsTr("Verre"),"Lichess SFX",qsTr("Lichess Piano"),"Lichess NES",qsTr("Lichess Futuriste"),"PyChess","XBoard",
                           qsTr("Lichess Standard (vos fichiers)…"),qsTr("Chess.com (vos fichiers)…"),qsTr("Mes sons…")];translateOptions:false
                    currentIndex:shown
                    onActivated:function(index){if(index>=keys.length){soundFolder.open();return}
                        root.backend.setPreference("soundTheme",keys[index]);root.backend.previewSound(keys[index])}}
                Label {text:qsTr("Volume");height:28*root.backend.preferences.uiScale;verticalAlignment:Text.AlignVCenter;color:root.backend.preferences.muted}
                Slider {objectName:"soundVolume";Accessible.name:Spoken.before(this);width:160;from:0;to:100;stepSize:5;enabled:root.backend.preferences.sounds
                    value:root.backend.preferences.soundVolume;onMoved:root.backend.setPreference("soundVolume",value)}
                Label {text:Math.round(root.backend.preferences.soundVolume)+" %";height:28*root.backend.preferences.uiScale;verticalAlignment:Text.AlignVCenter;color:root.backend.preferences.muted}
                TButton {text:qsTr("Écouter");enabled:root.backend.preferences.sounds&&root.backend.preferences.soundVolume>0
                         onClicked:root.backend.previewSound(root.backend.preferences.soundTheme)}
            }
            Label {visible:soundTheme.shown>=soundTheme.keys.length;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:root.backend.preferences.muted
                text:qsTr("Sons lus dans %1, en WAV ou MP3, sous les noms de Trait64 (move, capture, check, castle, promote, mate), de Lichess (Move, Capture, Checkmate) ou de Chess.com (move-self, capture, move-check, castle, promote, game-end). Ceux qui manquent restent en bois.").arg(root.backend.preferences.soundTheme)}
            Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:root.backend.preferences.muted
                text:qsTr("Les sons standard de Lichess et ceux de Chess.com ne sont pas libres : Trait64 ne peut pas les fournir. Choisissez le dossier où vous les avez, par exemple celui de l’extension Lichess Tools.")}
            TButton {text:qsTr("Rétablir l’apparence par défaut");onClicked:root.backend.resetAppearance()}
            Label {text:qsTr("Pièces : C. M. L. Burnett et A. Hernandez Marroquin (GPL-2.0+), Maurizio Monge (MIT), therealqtpi (AGPL-3.0+). Sons Lichess : Enigmahack (AGPL-3.0+), sons PyChess et XBoard : leurs auteurs (GPL-3.0+). Les choix sont enregistrés automatiquement.");wrapMode:Text.WordWrap;Layout.fillWidth:true;font.pixelSize:Math.round(10*controller.preferences.textScale);opacity:.7}
        }
    }
    }
}

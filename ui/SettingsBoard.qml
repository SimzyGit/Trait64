// SPDX-License-Identifier: AGPL-3.0-or-later
// L’échiquier : ses pièces, ses couleurs, ce qu’il montre.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
import "Spoken.js" as Spoken
SettingsPage {
    id: page
    Native.ColorDialog { id: picker; property string key: ""; onAccepted: controller.setPreference(key, selectedColor.toString()) }
    Native.FolderDialog { id: customFolder; title: qsTr("Dossier contenant les 12 pièces SVG"); onAccepted: controller.importPieceSet(selectedFolder.toString()) }
    SettingsPage.Heading { text: qsTr("Jeu de pièces") }
    Flow {Layout.fillWidth:true;spacing:8
        Repeater {model:[{key:"cburnett",label:"Classique"},{key:"merida",label:"Merida"},{key:"spatial",label:"Spatial"},{key:"pixel",label:"Pixel"},{key:"chessnut",label:"Chessnut"},{key:"fantasy",label:"Fantasy"},{key:"celtic",label:"Celtic"},{key:"mpchess",label:"MPChess"},{key:"rhosgfx",label:"RhosGFX"},{key:"kiwen-suwi",label:"Kiwen-suwi"},{key:"totoy",label:"Totoy"},{key:"papercut",label:"Papercut"},{key:"relief",label:"Relief"},{key:"unicode",label:"Unicode"}]
            delegate:Button { Accessible.name:Spoken.inside(contentItem)
                required property var modelData
                width:Math.max(122,122*controller.preferences.fontScale);height:Math.max(106,106*controller.preferences.fontScale)
                background:Rectangle {color:controller.preferences.panel;radius:4;border.width:controller.preferences.pieceStyle===modelData.key?2:1;border.color:controller.preferences.pieceStyle===modelData.key?controller.preferences.accentColor:controller.preferences.line}
                contentItem:ColumnLayout {
                    Rectangle {Layout.alignment:Qt.AlignHCenter;Layout.preferredWidth:96;Layout.preferredHeight:52;color:controller.preferences.boardLight;radius:1
                        Row {anchors.centerIn:parent;Piece {code:"wN";pieceStyle:modelData.key;width:45;height:49} Piece {code:"bQ";pieceStyle:modelData.key;width:45;height:49}}
                    }
                    Label {text:controller.uiText(modelData.label);Layout.alignment:Qt.AlignHCenter}
                }
                onClicked:controller.setPreference("pieceStyle",modelData.key)
            }
        }
    }
    Flow {Layout.fillWidth:true;spacing:8
        TButton {text:qsTr("Importer mes 12 SVG…");onClicked:customFolder.open()}
        // Un jeu par bouton : on peut en garder plusieurs et passer de l'un à
        // l'autre, au lieu que chaque import remplace le précédent.
        Repeater {model:controller.preferences.customPieceSets
            delegate:TButton {required property var modelData;required property int index
                text:modelData.name
                checkable:true
                checked:controller.preferences.pieceStyle === "custom"
                        && controller.preferences.customPiecePath === modelData.path
                onClicked:controller.useCustomPieceSet(index)
                TButton {
                    anchors.left:parent.right;anchors.leftMargin:-4
                    anchors.verticalCenter:parent.verticalCenter
                    text:"×";flat:true;implicitWidth:18;implicitHeight:18
                    Accessible.name:qsTr("Retirer ce jeu de pièces")
                    onClicked:controller.removeCustomPieceSet(parent.index)
                }
            }
        }
    }
    SettingsPage.Heading { text: qsTr("Palettes de l’échiquier") }
    Flow {Layout.fillWidth:true;spacing:8
        // Les noms viennent du contrôleur : une palette ajoutée là apparaît ici
        // sans retouche, et deux cases montrent ce qu'on va obtenir.
        Repeater {model:controller.boardPresets()
            delegate:TButton {required property var modelData;text:modelData.name
                onClicked:controller.applyBoardPreset(modelData.name)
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
        Rows {id:tints;property var rows:[{key:"boardLight",label:qsTr("Cases claires")},{key:"boardDark",label:qsTr("Cases foncées")},{key:"boardHighlight",label:qsTr("Dernier coup")}];model:rows.length
            delegate:RowLayout {
                required property int index; readonly property var modelData: tints.rows[index]
                Layout.columnSpan:3;Layout.fillWidth:true
                Label {text:controller.uiText(modelData.label);Layout.preferredWidth:180;wrapMode:Text.WordWrap}
                TTextField {Layout.fillWidth:true;text:controller.preferences[modelData.key]||controller.preferences.background;onEditingFinished:controller.setPreference(modelData.key,text);selectByMouse:true;maximumLength:7}
                Button {Layout.preferredWidth:46;implicitHeight:32
                    background:Rectangle {color:controller.preferences[modelData.key]||controller.preferences.background;radius:4;border.color:controller.preferences.foreground}
                    onClicked:{picker.key=modelData.key;picker.selectedColor=controller.preferences[modelData.key]||controller.preferences.background;picker.open()}
                    Accessible.name:qsTr("Choisir ")+modelData.label
                }
            }
        }
    }
    SettingsPage.Heading { text: qsTr("Relief et mouvement") }
    SettingsPage.Number { objectName: "boardTiltRow"; key: "boardTilt"; label: qsTr("Plateau incliné (3D)"); from: 0; to: 40; stepSize: 5; textFromValue: v => v + "°" }
    TButton { Layout.fillWidth: page.width < 420; Layout.preferredWidth: page.width < 420 ? 1 : implicitWidth; objectName: "relief3d"; text: qsTr("Échiquier 3D : pièces en volume et plateau incliné"); onClicked: { controller.setPreference("pieceStyle", "relief"); controller.setPreference("boardTilt", 25) } }
    RowLayout {
        Layout.fillWidth: true; spacing: 12
        Label {Layout.fillWidth:page.width<420;wrapMode:Text.WordWrap;text:qsTr("Déplacement des pièces")}
        TComboBox {id:moveSpeed;objectName:"moveSpeedControl";translateOptions:false;readonly property var times:[0,70,140,280,500];enabled:!controller.preferences.reduceMotion
            model:[qsTr("Immédiat"),qsTr("Vif"),qsTr("Normal"),qsTr("Lent"),qsTr("Très lent")]
            currentIndex:{let best=0;for(let i=1;i<times.length;++i)if(Math.abs(times[i]-controller.preferences.moveSpeed)<Math.abs(times[best]-controller.preferences.moveSpeed))best=i;return best}
            onActivated:controller.setPreference("moveSpeed",times[currentIndex])}
    }
    RowLayout {
        visible: !page.panel.phone; Layout.fillWidth: true; spacing: 12
        Label {text:qsTr("Taille de l’échiquier");color:controller.preferences.muted}
        Slider {
            id:boardSizeSlider;Accessible.name:Spoken.before(this);Layout.fillWidth:true;Layout.maximumWidth:260
            from:.5;to:1;stepSize:.05;value:controller.preferences.boardScale
            onMoved:controller.setPreference("boardScale",value)
            ToolTip.visible:hovered||pressed;ToolTip.text:qsTr("Réglable aussi à la molette, en maintenant Ctrl au-dessus de l’échiquier.")
        }
        Label {text:Math.round(controller.preferences.boardScale*100)+" %";color:controller.preferences.muted}
    }
    SettingsPage.Heading { text: qsTr("Ce que l’échiquier montre") }
    SettingsPage.Toggle { key: "coordinates"; text: qsTr("Coordonnées") }
    SettingsPage.Toggle { key: "legalMoves"; text: qsTr("Coups possibles") }
    SettingsPage.Toggle { key: "lastMove"; text: qsTr("Dernier coup") }
    SettingsPage.Toggle { key: "showHanging"; text: qsTr("Pièces en prise")
             hint: qsTr("Entoure de rouge les pièces, des deux camps, qu’une prise gagnerait une fois les échanges joués.") }
    SettingsPage.Toggle { key: "showAttacks"; text: qsTr("Relations d’attaque")
             hint: qsTr("Quand une pièce est choisie, une flèche rouge part de chaque pièce qui l’attaque, une verte de chaque pièce qui la défend.") }
    SettingsPage.Toggle { key: "distinctColors"; text: qsTr("Flèches pour daltoniens") }
    SettingsPage.Toggle { key: "showXray"; text: qsTr("Radiographie")
             hint: qsTr("Cases faibles, colonnes ouvertes, centre et pression sur les rois.") }
    SettingsPage.Toggle { key: "autoFlip"; text: qsTr("Mes parties de mon côté")
             hint: qsTr("Une partie où vous jouez les Noirs s’ouvre l’échiquier retourné. Vos noms sont ceux de vos profils et de vos comptes en ligne.") }
    SettingsPage.Toggle { key: "blindfold"; text: qsTr("À l’aveugle : pièces masquées") }
    SettingsPage.Toggle { key: "evalBar"; text: qsTr("Barre d’évaluation")
             hint: qsTr("Bande verticale contre l’échiquier : la part claire est l’avantage des Blancs.") }
    SettingsPage.Heading { text: qsTr("Flèches du moteur et des variantes") }
    SettingsPage.Toggle { key: "engineArrows"; text: qsTr("Flèches du moteur") }
    SettingsPage.Toggle { key: "enginePaths"; text: qsTr("Trajets des pièces dans la ligne du moteur") }
    SettingsPage.Toggle { key: "assistedAnalysis"; text: qsTr("Analyse assistée")
             hint: qsTr("Quand une pièce est choisie, ses cases d’arrivée se colorent : vert pour le meilleur coup du moteur, vert clair à moins d’un demi-pion, rouge pour un coup qui perd du matériel ou que le moteur juge mauvais.") }
    SettingsPage.Toggle { key: "variationArrows"; text: qsTr("Flèches des variantes")
             hint: qsTr("À une bifurcation, une flèche par coup possible : pleine pour celui que → jouera, estompée pour les autres.") }
    SettingsPage.Heading { text: qsTr("Joueurs") }
    SettingsPage.Toggle { key: "boardPortraits"; text: qsTr("Portraits des joueurs")
             hint: qsTr("L’image choisie pour un joueur, celle de son profil, ou ses initiales, à côté de l’échiquier.") }
    SettingsPage.Toggle { enabled: page.p.boardPortraits; key: "portraitsOnline"; text: qsTr("Photos des joueurs connus (Internet)")
             hint: qsTr("Télécharge une fois la photo libre des joueurs connus depuis Wikimedia Commons. La recherche se fait sur votre appareil ; seule l’image est demandée.") }
    SettingsPage.Hint { text: qsTr("Pièces : C. M. L. Burnett et A. Hernandez Marroquin (GPL-2.0+), Maurizio Monge (MIT), therealqtpi (AGPL-3.0+). Les choix sont enregistrés automatiquement.") }
}

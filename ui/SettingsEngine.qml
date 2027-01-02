// SPDX-License-Identifier: AGPL-3.0-or-later
// Le moteur : lequel, et ce qu’on lui laisse de la machine.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
SettingsPage {
    id: page
    SettingsPage.Heading { text: qsTr("Moteur UCI local") }
    RowLayout {visible:!page.panel.phone;Layout.fillWidth:true;TTextField {id:enginePathField;Layout.fillWidth:true;text:controller.preferences.enginePath;placeholderText:"/usr/games/stockfish";onEditingFinished:controller.setPreference("enginePath",text)
            Connections {target:controller;function onPreferencesChanged(){enginePathField.text=controller.preferences.enginePath}}} TButton {objectName:"detectEngine";text:qsTr("Détecter");onClicked:{var found=controller.useDetectedEngine();if(found!=="")enginePathField.text=found}
                 ToolTip.visible:hovered;ToolTip.text:qsTr("Cherche Stockfish et les autres moteurs dans les dossiers du système, dans Téléchargements et dans votre dossier personnel.")}
        TButton {text:qsTr("Parcourir");onClicked:page.panel.ask("chooseEngine")}}
    RowLayout {TButton {text:qsTr("Démarrer / appliquer");accent:true;onClicked:controller.startEngine()} Label {text:controller.uiText(controller.engineStatus);elide:Text.ElideRight;Layout.fillWidth:true;font.pixelSize:Math.round(11*controller.preferences.textScale);color:page.p.muted}}
    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
        TButton { objectName: "allEngines"; visible: !page.panel.phone; text: qsTr("Mes moteurs…"); onClicked: page.panel.ask("engines") }
        TButton { text: qsTr("Télécharger d’autres moteurs"); onClicked: page.panel.ask("moreEngines") }
        TButton { objectName: "remoteEngine"; visible: !page.panel.phone; text: qsTr("Moteur d’un autre ordinateur…"); onClicked: page.panel.ask("remoteEngine") }
    }
    SettingsPage.Heading { text: qsTr("Effort de l’ordinateur") }
    Flow {Layout.fillWidth:true;spacing:8
        Repeater {
            model:[["light",qsTr("Économe")],["balanced",qsTr("Équilibré")],["full",qsTr("Maximum")]]
            TButton {required property var modelData;objectName:"effort-"+modelData[0];text:modelData[1];accent:controller.preferences.effort===modelData[0];onClicked:controller.setEffort(modelData[0])}
        }
    }
    Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:page.p.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)
        text:qsTr("Économe : un quart des cœurs, peu de mémoire, l’analyse s’arrête à la profondeur 22. Équilibré : la moitié des cœurs. Maximum : tout sauf un cœur. Le moteur se met en pause quand la fenêtre est réduite.")}
    GridLayout {columns:page.width>700*page.p.textScale?4:2;columnSpacing:14;rowSpacing:10;Layout.fillWidth:true
        Label {text:qsTr("Fils de calcul");color:page.p.muted;ToolTip.visible:threadsHover.hovered;ToolTip.text:qsTr("Votre processeur offre %1 cœurs.").arg(controller.preferences.cpuCores);HoverHandler {id:threadsHover}}
        TSpinBox {from:1;to:1024;value:controller.preferences.threads;onValueModified:controller.setPreference("threads",value)}
        Label {text:qsTr("Mémoire (Mio)");color:page.p.muted;ToolTip.visible:hashHover.hovered;ToolTip.text:qsTr("Table de hachage du moteur. Votre machine dispose de %1 Mio.").arg(Math.round(controller.preferences.memoryMb));HoverHandler {id:hashHover}}
        TSpinBox {from:16;to:262144;stepSize:64;value:controller.preferences.hash;onValueModified:controller.setPreference("hash",value)}
        Label {text:qsTr("Variantes");color:page.p.muted} TSpinBox {objectName:"multiPV";from:1;to:100;editable:true;value:controller.preferences.multiPV;onValueModified:controller.setPreference("multiPV",value)}
        Label {text:qsTr("Niveau de jeu");color:page.p.muted} TSpinBox {from:0;to:20;value:controller.preferences.skill;onValueModified:controller.setPreference("skill",value)}
        Label {text:qsTr("Réflexion (ms)");color:page.p.muted} TSpinBox {from:100;to:10000;stepSize:100;value:controller.preferences.moveTime;onValueModified:controller.setPreference("moveTime",value)}
    }
    Label {text:qsTr("Le niveau concerne le jeu contre Stockfish. L’analyse utilise sa pleine force.\nLes réglages sont appliqués au démarrage du moteur.");color:page.p.muted;font.pixelSize:Math.round(11*controller.preferences.textScale);wrapMode:Text.WordWrap;Layout.fillWidth:true}
    RowLayout {Label {text:qsTr("Profondeur d’analyse");color:page.p.muted} TSpinBox {objectName:"analysisDepth";from:0;to:99;value:controller.preferences.analysisDepth;onValueModified:controller.setPreference("analysisDepth",value)
                // 0 : le moteur creuse tant qu'on regarde la position.
                // Le texte affiché est une liaison à part : le SpinBox de Qt 6.4 ne
                // recalcule pas son texte quand la langue change, et « no limit »
                // restait affiché en français.
                id:analysisDepthBox
                textFromValue:function(value){return value===0?qsTr("sans limite"):String(value)}
                contentItem:Label {text:analysisDepthBox.value===0?qsTr("sans limite"):String(analysisDepthBox.value);font:analysisDepthBox.font
                    horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;color:page.p.foreground}
                valueFromText:function(text){var n=parseInt(text);return isNaN(n)?0:n}
                ToolTip.visible:hovered;ToolTip.text:qsTr("Sans limite, le moteur approfondit tant que la position reste affichée. Une profondeur fixe l’arrête dès qu’elle est atteinte.")}}
    SyzygyTables {Layout.fillWidth:true}
    SettingsPage.Heading { text: qsTr("Réglages mémorisés") }
    RowLayout {Layout.fillWidth:true
        TTextField {id:profileName;Layout.fillWidth:true;placeholderText:qsTr("Nom du profil moteur")}
        TButton {text:qsTr("Mémoriser");onClicked:controller.saveEngineProfile(profileName.text)}
    }
    RowLayout {Layout.fillWidth:true
        TComboBox {translateOptions:false;id:profileBox;Layout.fillWidth:true;model:controller.preferences.engineProfiles;textRole:"name"}
        TButton {text:qsTr("Charger");enabled:profileBox.currentIndex>=0;onClicked:controller.loadEngineProfile(profileBox.currentIndex)}
        TButton {text:"×";Accessible.name:qsTr("Supprimer ce profil");enabled:profileBox.currentIndex>=0;onClicked:controller.removeEngineProfile(profileBox.currentIndex)}
    }
    EngineOptions { backend: controller }
}

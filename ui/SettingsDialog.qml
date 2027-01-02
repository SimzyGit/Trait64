// SPDX-License-Identifier: AGPL-3.0-or-later
// Les paramètres : langue, thème, interface, moteur et ses profils, sauvegardes.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {id:settingsDialog;required property var shell;signal chooseEngine();signal remoteEngine();signal moreEngines();signal allEngines();signal appearance(string words);signal guide();signal tour()
    objectName:"settingsDialog";title:qsTr("Paramètres");anchors.centerIn:parent;width:700;height:Math.min(690,shell.height-32);modal:true;standardButtons:Dialog.Close
    ColumnLayout {anchors.fill:parent;spacing:10
    RowLayout {Layout.fillWidth:true;spacing:8
        SettingsFinder {id:finder;view:settingsScroll;Layout.fillWidth:true}
        TButton {Layout.alignment:Qt.AlignTop;objectName:"searchAppearance";visible:finder.lost;text:qsTr("Chercher dans l’apparence");onClicked:{settingsDialog.close();settingsDialog.appearance(finder.text)}}}
    ScrollView {id:settingsScroll;Layout.fillWidth:true;Layout.fillHeight:true;contentWidth:availableWidth;clip:true
    ColumnLayout {width:settingsScroll.availableWidth;spacing:18
        Flow {Layout.fillWidth:true;spacing:8
            TButton {id:guideButton;objectName:"settingsGuide";text:qsTr("Guide d’utilisation");accent:true;onClicked:{settingsDialog.close();settingsDialog.guide()}}
            TButton {objectName:"settingsTour";text:qsTr("Revoir la visite");onClicked:{settingsDialog.close();settingsDialog.tour()}}
            Label {height:guideButton.height;verticalAlignment:Text.AlignVCenter;color:shell.muted;text:qsTr("Tout ce que fait Trait64, par chapitre.")}
        }
        Label {text:qsTr("Ambiance");font.weight:Font.DemiBold}
        AmbiancePicker {Layout.fillWidth:true;backend:controller}
        RowLayout {Layout.fillWidth:true;spacing:8
            Label {text:qsTr("Thème")}
            TComboBox {objectName:"themeMode";Layout.preferredWidth:240*shell.textScale;translateOptions:false;readonly property var modes:["manual","system","evening"]
                model:[qsTr("Thème choisi"),qsTr("Comme l’appareil"),qsTr("Sombre le soir")]
                currentIndex:Math.max(0,modes.indexOf(controller.preferences.themeMode));onActivated:controller.setPreference("themeMode",modes[currentIndex])}
        }
        InterfaceSettings {win:settingsDialog.shell;Layout.fillWidth:true}
        Label {text:qsTr("Moteur UCI local");font.pixelSize:Math.round(10*controller.preferences.textScale);color:shell.muted}
        RowLayout {Layout.fillWidth:true;TTextField {id:enginePathField;Layout.fillWidth:true;text:controller.preferences.enginePath;placeholderText:"/usr/games/stockfish";onEditingFinished:controller.setPreference("enginePath",text)
                Connections {target:controller;function onPreferencesChanged(){enginePathField.text=controller.preferences.enginePath}}} TButton {objectName:"detectEngine";text:qsTr("Détecter");onClicked:{var found=controller.useDetectedEngine();if(found!=="")enginePathField.text=found}
                     ToolTip.visible:hovered;ToolTip.text:qsTr("Cherche Stockfish et les autres moteurs dans les dossiers du système, dans Téléchargements et dans votre dossier personnel.")}
            TButton {text:qsTr("Parcourir");onClicked:settingsDialog.chooseEngine()}}
        TCheckBox {text:qsTr("Sauvegardes automatiques");checked:controller.preferences.autoBackup;onToggled:controller.setPreference("autoBackup",checked)}
        TCheckBox {objectName:"softwareRendering";text:qsTr("Affichage sans la carte graphique");checked:controller.preferences.softwareRendering;onToggled:controller.setPreference("softwareRendering",checked)
            ToolTip.visible:hovered;ToolTip.text:qsTr("Au prochain lancement. Plus lent, mais sûr : à essayer si Trait64 se ferme tout seul, clignote ou reste noir.")}
        TButton {text:qsTr("Créer une sauvegarde automatique maintenant");onClicked:controller.automaticBackup()}
        RowLayout {Layout.fillWidth:true;spacing:8
            Label {text:qsTr("Longueur de l’arbre des ouvertures")}
            TComboBox {objectName:"treePlies";translateOptions:false;enabled:!controller.busy;readonly property var steps:[20,40,60]
                model:[qsTr("10 coups"),qsTr("20 coups"),qsTr("30 coups")];currentIndex:{controller.busy;return Math.max(0,steps.indexOf(controller.treePlies()))}
                onActivated:controller.setTreePlies(steps[currentIndex])
                ToolTip.visible:hovered;ToolTip.text:qsTr("Plus long, l’arbre suit les ouvertures plus loin ; plus court, la base pèse moins et s’importe plus vite. Le changer relit toutes les parties.")}
        }
        Label {text:qsTr("Effort de l’ordinateur");color:shell.muted}
        Flow {Layout.fillWidth:true;spacing:8
            Repeater {
                model:[["light",qsTr("Économe")],["balanced",qsTr("Équilibré")],["full",qsTr("Maximum")]]
                TButton {required property var modelData;objectName:"effort-"+modelData[0];text:modelData[1];accent:controller.preferences.effort===modelData[0];onClicked:controller.setEffort(modelData[0])}
            }
        }
        Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:shell.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)
            text:qsTr("Économe : un quart des cœurs, peu de mémoire, l’analyse s’arrête à la profondeur 22. Équilibré : la moitié des cœurs. Maximum : tout sauf un cœur. Le moteur se met en pause quand la fenêtre est réduite.")}
        GridLayout {columns:settingsScroll.availableWidth>700*shell.textScale?4:2;columnSpacing:14;rowSpacing:10;Layout.fillWidth:true
            Label {text:qsTr("Fils de calcul");color:shell.muted;ToolTip.visible:threadsHover.hovered;ToolTip.text:qsTr("Votre processeur offre %1 cœurs.").arg(controller.preferences.cpuCores);HoverHandler {id:threadsHover}}
            TSpinBox {from:1;to:1024;value:controller.preferences.threads;onValueModified:controller.setPreference("threads",value)}
            Label {text:qsTr("Mémoire (Mio)");color:shell.muted;ToolTip.visible:hashHover.hovered;ToolTip.text:qsTr("Table de hachage du moteur. Votre machine dispose de %1 Mio.").arg(Math.round(controller.preferences.memoryMb));HoverHandler {id:hashHover}}
            TSpinBox {from:16;to:262144;stepSize:64;value:controller.preferences.hash;onValueModified:controller.setPreference("hash",value)}
            Label {text:qsTr("Variantes");color:shell.muted} TSpinBox {objectName:"multiPV";from:1;to:100;editable:true;value:controller.preferences.multiPV;onValueModified:controller.setPreference("multiPV",value)}
            Label {text:qsTr("Niveau de jeu");color:shell.muted} TSpinBox {from:0;to:20;value:controller.preferences.skill;onValueModified:controller.setPreference("skill",value)}
            Label {text:qsTr("Réflexion (ms)");color:shell.muted} TSpinBox {from:100;to:10000;stepSize:100;value:controller.preferences.moveTime;onValueModified:controller.setPreference("moveTime",value)}
        }
        Label {text:qsTr("Le niveau concerne le jeu contre Stockfish. L’analyse utilise sa pleine force.\nLes réglages sont appliqués au démarrage du moteur.");color:shell.muted;font.pixelSize:Math.round(11*controller.preferences.textScale);wrapMode:Text.WordWrap;Layout.fillWidth:true}
        RowLayout {Label {text:qsTr("Profondeur d’analyse");color:shell.muted} TSpinBox {objectName:"analysisDepth";from:0;to:99;value:controller.preferences.analysisDepth;onValueModified:controller.setPreference("analysisDepth",value)
                    // 0 : le moteur creuse tant qu'on regarde la position.
                    // Le texte affiché est une liaison à part : le SpinBox de Qt 6.4 ne
                    // recalcule pas son texte quand la langue change, et « no limit »
                    // restait affiché en français.
                    id:analysisDepthBox
                    textFromValue:function(value){return value===0?qsTr("sans limite"):String(value)}
                    contentItem:Label {text:analysisDepthBox.value===0?qsTr("sans limite"):String(analysisDepthBox.value);font:analysisDepthBox.font
                        horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;color:shell.fg}
                    valueFromText:function(text){var n=parseInt(text);return isNaN(n)?0:n}
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Sans limite, le moteur approfondit tant que la position reste affichée. Une profondeur fixe l’arrête dès qu’elle est atteinte.")}}
        SyzygyTables {Layout.fillWidth:true}
        TTextField {objectName:"bookPathField";Layout.fillWidth:true;text:controller.preferences.bookPath;placeholderText:qsTr("Livre d’ouvertures Polyglot .bin, ChessBase .ctg, Arena .abk ou Shredder .bkt (optionnel)");onEditingFinished:controller.setPreference("bookPath",text);selectByMouse:true}
        RowLayout {Layout.fillWidth:true
            TTextField {id:profileName;Layout.fillWidth:true;placeholderText:qsTr("Nom du profil moteur")}
            TButton {text:qsTr("Mémoriser");onClicked:controller.saveEngineProfile(profileName.text)}
        }
        RowLayout {Layout.fillWidth:true
            TComboBox {translateOptions:false;id:profileBox;Layout.fillWidth:true;model:controller.preferences.engineProfiles;textRole:"name"}
            TButton {text:qsTr("Charger");enabled:profileBox.currentIndex>=0;onClicked:controller.loadEngineProfile(profileBox.currentIndex)}
            TButton {text:"×";Accessible.name:qsTr("Supprimer ce profil");enabled:profileBox.currentIndex>=0;onClicked:controller.removeEngineProfile(profileBox.currentIndex)}
        }
        TButton {objectName:"allEngines";text:qsTr("Mes moteurs…");onClicked:{settingsDialog.close();settingsDialog.allEngines()}}
        TButton {objectName:"remoteEngine";text:qsTr("Moteur d’un autre ordinateur…");onClicked:settingsDialog.remoteEngine()}
        RowLayout {TButton {text:qsTr("Démarrer / appliquer");accent:true;onClicked:controller.startEngine()} Label {text:shell.systemText(controller.engineStatus);elide:Text.ElideRight;Layout.fillWidth:true;font.pixelSize:Math.round(11*controller.preferences.textScale);color:shell.muted}}
        Rectangle {Layout.fillWidth:true;implicitHeight:1;color:shell.line}
        RowLayout {TCheckBox {text:qsTr("Thème clair");checked:controller.preferences.lightTheme;onToggled:controller.setPreference("lightTheme",checked)} TCheckBox {text:qsTr("Coordonnées de l’échiquier");checked:controller.preferences.coordinates;onToggled:controller.setPreference("coordinates",checked)}}
        TButton {text:qsTr("Télécharger d’autres moteurs");onClicked:{settingsDialog.close();settingsDialog.moreEngines()}}
        EngineOptions {backend:controller}
        Label {text:qsTr("Vos données : ")+controller.preferences.dataPath;wrapMode:Text.WordWrap;Layout.fillWidth:true;color:shell.muted;font.pixelSize:Math.round(10*controller.preferences.textScale)}
    }
}
}
}

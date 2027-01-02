// SPDX-License-Identifier: AGPL-3.0-or-later
// Une partie locale : la couleur, la force, la cadence, l’adversaire et la position de départ.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {id:playDialog;required property var shell;objectName:"playDialog";title:qsTr("Partie locale");anchors.centerIn:parent;width:Math.min(620,shell.width-32);height:Math.min(720,shell.height-32);modal:true
    readonly property var clockModes:["fischer","bronstein","delay"]
    function currentClock(){return {minutes:clockMinutes.value,increment:clockIncrement.value,mode:clockModes[clockMode.currentIndex],periodMoves:periodMoves.value,periodMinutes:periodMoves.value?periodMinutes.value:0}}
    function useClock(c){clockMinutes.value=c.minutes;clockIncrement.value=c.increment;clockMode.currentIndex=Math.max(0,clockModes.indexOf(c.mode));periodMoves.value=c.periodMoves;if(c.periodMoves)periodMinutes.value=c.periodMinutes}
    function clockText(c){return c.minutes+(c.mode==="fischer"?"+":c.mode==="delay"?" d":" b")+c.increment+(c.periodMoves?" · "+c.periodMoves+" → +"+c.periodMinutes:"")}
    // Le tirage se fait au départ, et vaut pour le handicap comme pour la couleur.
    function whiteSide(){return playSide.currentIndex===2?Math.random()<.5:playSide.currentIndex===0}
    // Les réglages défilent ; les boutons qui lancent la partie restent en vue.
    footer:Pane {padding:12;topPadding:8;background:Rectangle {color:"transparent";Rectangle {width:parent.width;height:1;color:shell.line;opacity:.7}}
        contentItem:Flow {layoutDirection:Qt.RightToLeft;spacing:8
            TButton {objectName:"startTimed";text:qsTr("Démarrer avec pendule");accent:true
            onClicked:{if(!playOpening.apply())return
                       var white=playDialog.whiteSide()
                       if(!playOpening.chosen)shell.applyOdds(opponent.currentIndex===1?odds.currentIndex:0,!white)
                       if(armageddon.checked)controller.startArmageddon(clockMinutes.value,blackMinutes.value,opponent.currentIndex,white)
                       else controller.startTimedGame(clockMinutes.value,clockIncrement.value,opponent.currentIndex,white,playDialog.clockModes[clockMode.currentIndex],periodMoves.value,periodMinutes.value);playDialog.close()}}
            TButton {text:qsTr("Moteur sans pendule");visible:opponent.currentIndex===1
            onClicked:{if(!playOpening.apply())return
                       var white=playDialog.whiteSide()
                       if(!playOpening.chosen)shell.applyOdds(odds.currentIndex,!white);controller.playComputer(white);playDialog.close()}}
        }
    }
    ScrollView {id:playDialogViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
    ColumnLayout {width:playDialogViewport.availableWidth;spacing:16
        TComboBox {id:opponent;model:["Deux joueurs sur cet ordinateur","Contre le moteur UCI"];currentIndex:1;Layout.fillWidth:true}
        GridLayout {columns:2;Layout.fillWidth:true;Label {text:armageddon.checked?qsTr("Minutes des Blancs"):qsTr("Minutes")} TSpinBox {id:clockMinutes;from:1;to:180;value:10;editable:true} Label {visible:armageddon.checked;text:qsTr("Minutes des Noirs")} TSpinBox {id:blackMinutes;objectName:"blackMinutes";visible:armageddon.checked;from:1;to:180;value:4;editable:true}
            Label {visible:!armageddon.checked;text:qsTr("Incrément (s)")} TSpinBox {id:clockIncrement;visible:!armageddon.checked;from:0;to:120;value:5;editable:true}}
        TCheckBox {id:armageddon;objectName:"armageddon";Layout.fillWidth:true;Layout.preferredWidth:0;text:qsTr("Armageddon : les Noirs ont moins de temps, mais la nulle leur suffit");onToggled:if(checked){clockMinutes.value=5;blackMinutes.value=4}}
        // Les cadences gardées : un clic les remet, une croix les retire.
        Flow {Layout.fillWidth:true;spacing:6
            Repeater {model:controller.clocks
                TButton {id:savedClock;required property var modelData;required property int index;objectName:"savedClock"+index
                    text:playDialog.clockText(modelData);onClicked:playDialog.useClock(modelData)
                    TapHandler {acceptedButtons:Qt.RightButton;onTapped:controller.removeClock(savedClock.index)}
                    ToolTip.visible:hovered;ToolTip.text:qsTr("Clic droit : oublier cette cadence")}}
            TButton {objectName:"saveClock";flat:true;text:qsTr("Garder cette cadence");onClicked:controller.saveClock(playDialog.currentClock())}}
        TComboBox {id:playSide;objectName:"playSide";model:["Je joue les Blancs","Je joue les Noirs",qsTr("Couleur au hasard")];Layout.fillWidth:true}
        OpeningPicker {id:playOpening;objectName:"playOpening";backend:controller;Layout.fillWidth:true}
        // La cadence : l'incrément classique, Bronstein ou le délai simple ; une période
        // de temps en plus au n-ième coup pour les cadences longues.
        GridLayout {columns:2;Layout.fillWidth:true;columnSpacing:10
            Label {visible:!armageddon.checked;text:qsTr("Pendule")}
            TComboBox {id:clockMode;visible:!armageddon.checked;objectName:"clockMode";Layout.fillWidth:true
                model:[qsTr("Incrément (Fischer)"),qsTr("Bronstein : le temps pris est rendu"),qsTr("Délai simple : le décompte attend")]}
            Label {visible:!armageddon.checked;text:qsTr("Période")}
            RowLayout {visible:!armageddon.checked;spacing:6
                TSpinBox {id:periodMoves;objectName:"periodMoves";from:0;to:100;value:0;editable:true}
                Label {text:qsTr("coups → +")}
                TSpinBox {id:periodMinutes;objectName:"periodMinutes";from:0;to:180;value:30;editable:true;enabled:periodMoves.value>0}
                Label {text:qsTr("min");color:shell.muted}
            }
            Label {text:qsTr("Handicap");visible:opponent.currentIndex===1}
            TComboBox {id:odds;objectName:"playOdds";visible:opponent.currentIndex===1;Layout.fillWidth:true
                model:[qsTr("Aucun"),qsTr("Le moteur joue sans le pion f"),qsTr("Le moteur joue sans un cavalier"),qsTr("Le moteur joue sans une tour"),qsTr("Le moteur joue sans la dame")]}
        }
        TCheckBox {objectName:"playBlind";Layout.fillWidth:true;Layout.preferredWidth:0;text:qsTr("Partie à l’aveugle");checked:controller.preferences.blindfold;onToggled:controller.setPreference("blindfold",checked)}
        TCheckBox {objectName:"playAnnounce";Layout.fillWidth:true;Layout.preferredWidth:0;text:qsTr("Annoncer les coups du moteur à voix haute");checked:controller.preferences.announceMoves;onToggled:controller.setPreference("announceMoves",checked)}
        // Des niveaux tout faits : la force limitée de Stockfish, à un rythme humain.
        Flow {Layout.fillWidth:true;visible:opponent.currentIndex===1;spacing:6
            Repeater {model:[{t:qsTr("Débutant"),e:800},{t:qsTr("Club"),e:1400},{t:qsTr("Confirmé"),e:1900},{t:qsTr("Expert"),e:2300},{t:qsTr("Maître"),e:2700},{t:qsTr("Maximum"),e:0}]
                TButton {required property var modelData;objectName:"playLevel"+modelData.e;text:modelData.e?modelData.t+" · "+modelData.e:modelData.t
                    accent:controller.preferences.playElo===modelData.e
                    onClicked:{controller.setPreference("playElo",modelData.e);limitElo.checked=modelData.e>0;if(modelData.e)playEloValue.value=modelData.e}}}}
        RowLayout {Layout.fillWidth:true;visible:opponent.currentIndex===1;spacing:10
            TCheckBox {id:limitElo;objectName:"limitElo";text:qsTr("Limiter la force à");checked:controller.preferences.playElo>0
                onToggled:controller.setPreference("playElo",checked?playEloValue.value:0)}
            TSpinBox {id:playEloValue;objectName:"playElo";from:800;to:3200;stepSize:50;editable:true;enabled:limitElo.checked
                value:controller.preferences.playElo>0?controller.preferences.playElo:1500
                onValueModified:if(limitElo.checked)controller.setPreference("playElo",value)}
            Label {text:qsTr("Elo");color:shell.muted}
        }
        // Le style : la force bridée du moteur, ou un adversaire qui choisit parmi
        // plusieurs coups et se trompe à la mesure de son niveau.
        TComboBox {objectName:"playStyle";visible:opponent.currentIndex===1;Layout.fillWidth:true
            model:[qsTr("Moteur bridé : la force Elo du moteur"),qsTr("Humain : il hésite et se trompe à la mesure du niveau"),qsTr("Maia : les coups d’un vrai joueur de ce niveau, de 600 à 2600")]
            readonly property var styles:["engine","human","maia"]
            currentIndex:Math.max(0,styles.indexOf(controller.preferences.playStyle))
            onActivated:controller.setPreference("playStyle",styles[currentIndex])}
        // Une règle de plus : elle passe par l'adversaire « humain », qui choisit ses coups lui-même.
        TComboBox {objectName:"playRule";visible:opponent.currentIndex===1;Layout.fillWidth:true
            readonly property var rules:["","tiring","generous","attacker","trapper","defender"]
            model:[qsTr("Sans règle spéciale"),qsTr("Il se fatigue : 50 Elo de moins à chaque coup"),qsTr("Beau joueur : vos bons coups l’affaiblissent"),qsTr("Attaquant : il vise votre roi, quitte à sacrifier"),qsTr("Piégeur : il tend des appâts"),qsTr("Défenseur : il échange et se met à l’abri")]
            currentIndex:Math.max(0,rules.indexOf(controller.preferences.playRule))
            onActivated:controller.setPreference("playRule",rules[currentIndex])}
        TTextField {objectName:"playPersona";visible:opponent.currentIndex===1;Layout.fillWidth:true
            placeholderText:qsTr("Imiter un joueur de la bibliothèque (facultatif)")
            text:controller.preferences.playPersona
            onEditingFinished:controller.setPreference("playPersona",text)
            ToolTip.visible:hovered&&text.length===0;ToolTip.text:qsTr("Tant que la partie suit les siennes, le moteur joue les ouvertures de ce joueur, à la fréquence où il les joue.")}
        RowLayout {Layout.fillWidth:true;visible:opponent.currentIndex===1&&controller.repertoires.length>0;spacing:8
            Label {text:qsTr("Le moteur suit")}
            TComboBox {objectName:"playRepertoire";Layout.fillWidth:true;translateOptions:false
                readonly property var choices:[{id:0,name:qsTr("aucun répertoire")}].concat(controller.repertoires)
                model:choices.map(r=>r.name)
                currentIndex:Math.max(0,choices.findIndex(r=>Number(r.id)===Number(controller.preferences.playRepertoire)))
                onActivated:controller.setPreference("playRepertoire",choices[currentIndex].id)
                ToolTip.visible:hovered;ToolTip.text:qsTr("Tant que la position s’y trouve, le moteur joue les coups de ce répertoire.")}
        }
        TCheckBox {objectName:"playCoach";visible:opponent.currentIndex===1;text:qsTr("Le coach me prévient des gaffes");checked:controller.preferences.playCoach;onToggled:controller.setPreference("playCoach",checked)}
        TCheckBox {objectName:"playFeedback";visible:opponent.currentIndex===1;Layout.fillWidth:true;Layout.preferredWidth:0;text:qsTr("Noter chaque coup : bon, moyen ou mauvais, sans la solution");checked:controller.preferences.playFeedback;onToggled:controller.setPreference("playFeedback",checked)}
        RowLayout {spacing:8
            Label {text:qsTr("Reprises de coup")}
            TComboBox {objectName:"playTakeBacks";model:[qsTr("Sans limite"),qsTr("Aucune"),"1","2","3","4","5"];currentIndex:controller.preferences.playTakeBacks+1;onActivated:controller.setPreference("playTakeBacks",currentIndex-1)}
        }
        TCheckBox {objectName:"reviewAfterGame";text:qsTr("Bilan de la partie à la fin");checked:controller.preferences.reviewAfterGame;onToggled:controller.setPreference("reviewAfterGame",checked)}
        Label {text:qsTr("La partie démarre depuis la position de l’échiquier. Parcourir les coups arrête la pendule.");wrapMode:Text.WordWrap;Layout.fillWidth:true;color:shell.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)}
    }
    }
}

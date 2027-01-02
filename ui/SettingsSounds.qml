// SPDX-License-Identifier: AGPL-3.0-or-later
// Les sons, la voix et les vibrations.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
import "Spoken.js" as Spoken
SettingsPage {
    id: page
    Native.FolderDialog {
        id: soundFolder; title: qsTr("Dossier de vos sons (WAV)")
        onAccepted: { controller.setPreference("soundTheme", selectedFolder.toString()); controller.previewSound(controller.preferences.soundTheme) }
        onRejected: soundTheme.currentIndex = Qt.binding(() => soundTheme.shown)
    }
    SettingsPage.Toggle { key: "sounds"; text: qsTr("Sons des coups") }
    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 10
        TComboBox {id:soundTheme;objectName:"soundTheme";width:170;enabled:controller.preferences.sounds
            readonly property var keys:["bois","feutre","clic","marbre","retro","club","verre","lichess-sfx","lichess-piano","lichess-nes","lichess-futuriste","pychess","xboard"]
            readonly property int shown:{const i=keys.indexOf(controller.preferences.soundTheme);return i<0?keys.length+2:i}
            model:[qsTr("Bois"),qsTr("Feutre"),qsTr("Clic"),qsTr("Marbre"),qsTr("Rétro"),qsTr("Pièces de club"),qsTr("Verre"),"Lichess SFX",qsTr("Lichess Piano"),"Lichess NES",qsTr("Lichess Futuriste"),"PyChess","XBoard",
                   qsTr("Lichess Standard (vos fichiers)…"),qsTr("Chess.com (vos fichiers)…"),qsTr("Mes sons…")];translateOptions:false
            currentIndex:shown
            onActivated:function(index){if(index>=keys.length){soundFolder.open();return}
                controller.setPreference("soundTheme",keys[index]);controller.previewSound(keys[index])}}
        Label {text:qsTr("Volume");height:28*controller.preferences.uiScale;verticalAlignment:Text.AlignVCenter;color:controller.preferences.muted}
        Slider {objectName:"soundVolume";Accessible.name:Spoken.before(this);width:160;from:0;to:100;stepSize:5;enabled:controller.preferences.sounds
            value:controller.preferences.soundVolume;onMoved:controller.setPreference("soundVolume",value)}
        Label {text:Math.round(controller.preferences.soundVolume)+" %";height:28*controller.preferences.uiScale;verticalAlignment:Text.AlignVCenter;color:controller.preferences.muted}
        TButton {text:qsTr("Écouter");enabled:controller.preferences.sounds&&controller.preferences.soundVolume>0
                 onClicked:controller.previewSound(controller.preferences.soundTheme)}
    }
    Label {visible:soundTheme.shown>=soundTheme.keys.length;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:controller.preferences.muted
        text:qsTr("Sons lus dans %1, en WAV ou MP3, sous les noms de Trait64 (move, capture, check, castle, promote, mate), de Lichess (Move, Capture, Checkmate) ou de Chess.com (move-self, capture, move-check, castle, promote, game-end). Ceux qui manquent restent en bois.").arg(controller.preferences.soundTheme)}
    Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;color:controller.preferences.muted
        text:qsTr("Les sons standard de Lichess et ceux de Chess.com ne sont pas libres : Trait64 ne peut pas les fournir. Choisissez le dossier où vous les avez, par exemple celui de l’extension Lichess Tools.")}
    SettingsPage.Heading { text: qsTr("Voix et gestes") }
    SettingsPage.Toggle { key: "announceMoves"; text: qsTr("Annoncer les coups à voix haute") }
    SettingsPage.Toggle { visible: page.panel.phone; key: "haptics"; text: qsTr("Vibration à chaque coup") }
    SettingsPage.Toggle { visible: !page.panel.phone; key: "wheelMoves"; text: qsTr("Molette : parcourir les coups") }
    SettingsPage.Toggle { visible: !page.panel.phone && Qt.platform.os !== "osx"; key: "gamepad"; text: qsTr("Manette de jeu : parcourir la partie")
             hint: qsTr("La croix avance et recule, les gâchettes hautes changent de partie, A lance la lecture, X retourne l’échiquier, Y passe en présentation.") }
    SettingsPage.Hint { visible: !!page.p.gamepad && !page.panel.phone; text: controller.gamepadConnected ? qsTr("Manette reconnue.") : qsTr("Aucune manette branchée.") }
    SettingsPage.Hint { text: qsTr("Sons Lichess : Enigmahack (AGPL-3.0+), sons PyChess et XBoard : leurs auteurs (GPL-3.0+).") }
}

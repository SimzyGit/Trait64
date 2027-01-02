// SPDX-License-Identifier: AGPL-3.0-or-later
// L’allure de la fenêtre : la police, les tailles, les couleurs, les barres.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
SettingsPage {
    id: page
    Native.ColorDialog { id: picker; property string key: ""; onAccepted: controller.setPreference(key, selectedColor.toString()) }
    SettingsPage.Heading { text: qsTr("Texte") }
    RowLayout {
        Layout.fillWidth: true; spacing: 12
        Label { text: qsTr("Police") }
        TComboBox {translateOptions:false;objectName:"fontSelector";Layout.fillWidth:true;model:controller.preferences.fontFamilies;currentIndex:model.indexOf(controller.preferences.fontFamily);onActivated:controller.setPreference("fontFamily",currentText)}
    }
    TButton {readonly property bool on:controller.preferences.fontFamily==="OpenDyslexic";objectName:"dyslexia";text:qsTr("Police pour la dyslexie");accent:on;visible:controller.preferences.fontFamilies.indexOf("OpenDyslexic")>=0
        Accessible.role:Accessible.CheckBox;Accessible.checked:on;onClicked:controller.setPreference("fontFamily",on?"IBM Plex Sans":"OpenDyslexic")}
    RowLayout {
        Layout.fillWidth: true; spacing: 12
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Taille du texte") }
        TSpinBox { objectName: "fontScaleControl"; Accessible.name: qsTr("Taille du texte"); from: 90; to: 150; stepSize: 10; value: Math.round(page.p.fontScale * 100); textFromValue: v => v + " %"; onValueModified: controller.setPreference("fontScale", value / 100) }
    }
    RowLayout {
        Layout.fillWidth: true; spacing: 12
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Taille de l’interface") }
        TSpinBox { objectName: "uiScaleControl"; Accessible.name: qsTr("Taille de l’interface"); from: 90; to: 125; stepSize: 5; value: Math.round(page.p.uiScale * 100); textFromValue: v => v + " %"; onValueModified: controller.setPreference("uiScale", value / 100) }
    }
    RowLayout {
        Layout.fillWidth: true; spacing: 12
        Label { Layout.fillWidth: true; wrapMode: Text.Wrap; text: qsTr("Densité") }
        TComboBox { objectName: "densityControl"; translateOptions: false; model: [qsTr("Confortable"), qsTr("Compacte")]; currentIndex: page.p.density === "compact" ? 1 : 0
                    onActivated: controller.setPreference("density", currentIndex === 1 ? "compact" : "comfortable") }
    }
    SettingsPage.Toggle { key: "figurines"; text: qsTr("Notation figurine (♘ ♗ ♖ ♕ ♔)") }
    SettingsPage.Toggle { key: "highContrast"; text: qsTr("Contraste renforcé") }
    InterfaceSettings { visible: !page.panel.phone; win: page.panel.shell; Layout.fillWidth: true; Layout.topMargin: 8 }
    Flow {
        visible: !page.panel.phone; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
        TButton { text: qsTr("Raccourcis clavier…"); onClicked: page.panel.ask("shortcuts") }
        TButton { text: qsTr("Rétablir la largeur des panneaux"); onClicked: controller.setPreference("analysisPanelRatio", .58) }
    }
    TButton { visible: page.panel.phone; text: qsTr("Composer mes raccourcis"); onClicked: page.panel.ask("bar") }
    SettingsPage.Heading { text: qsTr("Couleurs") }
    GridLayout {columns:3;Layout.fillWidth:true;columnSpacing:12;rowSpacing:9
        Rows {id:tints;property var rows:[{key:"backgroundColor",label:qsTr("Fond de l’application")},{key:"accentColor",label:qsTr("Couleur d’accent")}];model:rows.length
            delegate:RowLayout {
                required property int index; readonly property var modelData: tints.rows[index]
                Layout.columnSpan:3;Layout.fillWidth:true
                Label {text:controller.uiText(modelData.label);Layout.preferredWidth:180;wrapMode:Text.Wrap}
                TTextField {Layout.fillWidth:true;text:controller.preferences[modelData.key]||controller.preferences.background;onEditingFinished:controller.setPreference(modelData.key,text);selectByMouse:true;maximumLength:7}
                Button {Layout.preferredWidth:46;implicitHeight:32
                    background:Rectangle {color:controller.preferences[modelData.key]||controller.preferences.background;radius:4;border.color:controller.preferences.foreground}
                    onClicked:{picker.key=modelData.key;picker.selectedColor=controller.preferences[modelData.key]||controller.preferences.background;picker.open()}
                    Accessible.name:qsTr("Choisir ")+modelData.label
                }
            }
        }
    }
    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
        TButton { objectName: "exportTheme"; text: qsTr("Partager mon thème…"); onClicked: themeOut.open() }
        TButton { objectName: "importTheme"; text: qsTr("Ouvrir un thème…"); onClicked: themeIn.open() }
        TButton { text: qsTr("Rétablir l’apparence par défaut"); onClicked: controller.resetAppearance() }
    }
    Native.FileDialog { id: themeOut; title: qsTr("Partager mon thème"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "json"; nameFilters: [qsTr("Thème Trait64") + " (*.json)"]; onAccepted: controller.exportTheme(selectedFile.toString()) }
    Native.FileDialog { id: themeIn; title: qsTr("Ouvrir un thème"); nameFilters: [qsTr("Thème Trait64") + " (*.json)"]; onAccepted: controller.importTheme(selectedFile.toString()) }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Par où commencer : la langue, le thème, l’aide, et ce qui soulage un vieil ordinateur.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
SettingsPage {
    id: page
    RowLayout {
        Layout.fillWidth: true; spacing: 12
        Label { text: qsTr("Langue") }
        TComboBox {objectName:"languageSelector";Layout.fillWidth:true;translateOptions:false;model:["Français","English","Español","Deutsch","Italiano","Português","Nederlands","Русский","Українська","Polski","Čeština","Türkçe","Ελληνικά","Oʻzbekcha","简体中文","Système · System"];property var values:["fr","en","es","de","it","pt","nl","ru","uk","pl","cs","tr","el","uz","zh","auto"];currentIndex:values.indexOf(controller.preferences.language);onActivated:controller.setPreference("language",values[currentIndex])}
    }
    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
        TButton { objectName: "settingsGuide"; accent: true; text: qsTr("Guide d’utilisation"); onClicked: page.panel.ask("guide") }
        TButton { objectName: "settingsTour"; text: qsTr("Revoir la visite"); onClicked: page.panel.ask("tour") }
    }
    SettingsPage.Heading { text: qsTr("Ambiance") }
    AmbiancePicker { Layout.fillWidth: true; backend: controller }
    RowLayout {
        Layout.fillWidth: true; spacing: 12
        Label { text: qsTr("Thème") }
        TComboBox {
            objectName: "themeMode"; Layout.fillWidth: true; translateOptions: false; readonly property var modes: ["manual", "system", "evening"]
            model: [qsTr("Thème choisi"), qsTr("Comme l’appareil"), qsTr("Sombre le soir")]
            currentIndex: Math.max(0, modes.indexOf(page.p.themeMode)); onActivated: controller.setPreference("themeMode", modes[currentIndex])
        }
    }
    TCheckBox { objectName: "lightTheme"; text: qsTr("Thème clair"); checked: page.p.lightTheme; onToggled: { controller.setPreference("lightTheme", checked); controller.setPreference("backgroundColor", "") } }
    ColumnLayout {
        visible: page.panel.phone; Layout.fillWidth: true; spacing: 12
        SettingsPage.Heading { text: qsTr("Rappel quotidien") }
        SettingsPage.Toggle { key: "reminderOn"; text: qsTr("Me prévenir des cartes à réviser") }
        SettingsPage.Number { visible: !!page.p.reminderOn; key: "reminderHour"; label: qsTr("Chaque jour à"); from: 0; to: 23; textFromValue: v => String(v).padStart(2, "0") + ":00"; valueFromText: t => parseInt(t) || 0 }
    }
    SettingsPage.Heading { text: qsTr("Un ordinateur ancien ou lent") }
    SettingsPage.Toggle { key: "economy"; text: qsTr("Mode économie") }
    SettingsPage.Hint { text: qsTr("Le moteur ne prend qu’un cœur et peu de mémoire, rien ne bouge ni ne se télécharge tout seul. Vos réglages d’avant reviennent quand vous décochez.") }
    SettingsPage.Toggle { key: "reduceMotion"; text: qsTr("Réduire les animations") }
    SettingsPage.Toggle { visible: !page.panel.phone; key: "softwareRendering"; text: qsTr("Affichage sans la carte graphique")
             hint: qsTr("Au prochain lancement. Plus lent, mais sûr : à essayer si Trait64 se ferme tout seul, clignote ou reste noir.") }
    SettingsPage.Hint { text: qsTr("Trait64 %1, logiciel libre (AGPL). Vos parties restent sur cet appareil.").arg(Qt.application.version) }
}

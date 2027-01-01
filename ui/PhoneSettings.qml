// SPDX-License-Identifier: AGPL-3.0-or-later
// Les réglages du téléphone, et le guide : tout ce qu'on cherche une fois y est.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    required property var shell
    readonly property var prefs: backend.preferences
    readonly property real unit: prefs.textScale
    title: qsTr("Paramètres"); modal: true; anchors.centerIn: parent; standardButtons: Dialog.Close
    width: Math.min(640, parent.width - 32); height: parent.height - 32
    component Heading: Label { Layout.fillWidth: true; Layout.topMargin: 12; font.weight: Font.DemiBold; font.pixelSize: Math.round(17 * root.unit); wrapMode: Text.WordWrap }
    component Toggle: TCheckBox {
        property string key
        Layout.fillWidth: true; Layout.preferredWidth: 0
        checked: !!root.prefs[key]; onToggled: root.backend.setPreference(key, checked)
    }
    ScrollView {
        id: view
        anchors.fill: parent; contentWidth: availableWidth; clip: true
        ColumnLayout {
            width: view.availableWidth; spacing: 6
            Heading { text: qsTr("Apprendre à s’en servir"); Layout.topMargin: 0 }
            PhoneTile { objectName: "settingsGuide"; Layout.fillWidth: true; wide: true; glyph: "guide"; title: qsTr("Guide d’utilisation"); detail: qsTr("Tout ce que fait Trait64, par chapitre"); onClicked: root.shell.open("guide") }
            PhoneTile { objectName: "settingsTour"; Layout.fillWidth: true; wide: true; glyph: "info"; title: qsTr("Revoir la visite"); detail: qsTr("Une minute pour savoir où tout se trouve"); onClicked: root.shell.open("tour") }
            Heading { text: qsTr("Apparence") }
            AmbiancePicker { Layout.fillWidth: true; backend: root.backend }
            TComboBox { objectName: "phoneTheme"; Layout.fillWidth: true; model: [qsTr("Thème choisi"), qsTr("Comme l’appareil"), qsTr("Sombre le soir")]; translateOptions: false; readonly property var modes: ["manual", "system", "evening"]; currentIndex: Math.max(0, modes.indexOf(root.prefs.themeMode)); onActivated: root.backend.setPreference("themeMode", modes[currentIndex]) }
            Toggle { key: "lightTheme"; text: qsTr("Thème clair") }
            Toggle { key: "coordinates"; text: qsTr("Coordonnées de l’échiquier") }
            Toggle { key: "legalMoves"; text: qsTr("Montrer les coups possibles") }
            Toggle { key: "enginePaths"; text: qsTr("Trajets des pièces dans la ligne du moteur") }
            Toggle { key: "boardPortraits"; text: qsTr("Portraits des joueurs") }
            Toggle { key: "portraitsOnline"; text: qsTr("Photos des joueurs connus (Internet)") }
            TButton { text: qsTr("Pièces, couleurs, police…"); onClicked: root.shell.open("appearance") }
            RowLayout {
                Layout.fillWidth: true
                Label { Layout.fillWidth: true; text: qsTr("Taille du texte") }
                TSpinBox { from: 80; to: 160; stepSize: 10; value: Math.round(root.prefs.fontScale * 100); onValueModified: root.backend.setPreference("fontScale", value / 100) }
            }
            Heading { text: qsTr("Langue") }
            TComboBox { Layout.fillWidth: true; translateOptions: false; readonly property var codes: ["auto", "fr", "en", "es", "de", "it", "pt", "nl", "ru", "uk", "pl", "cs", "tr", "el", "uz", "zh"]; model: [qsTr("Automatique"), "Français", "English", "Español", "Deutsch", "Italiano", "Português", "Nederlands", "Русский", "Українська", "Polski", "Čeština", "Türkçe", "Ελληνικά", "Oʻzbekcha", "简体中文"]; currentIndex: Math.max(0, codes.indexOf(root.prefs.language)); onActivated: root.backend.setPreference("language", codes[currentIndex]) }
            Heading { text: qsTr("Sons et gestes") }
            Toggle { key: "sounds"; text: qsTr("Sons des coups") }
            Toggle { key: "haptics"; text: qsTr("Vibration à chaque coup") }
            Toggle { key: "announceMoves"; text: qsTr("Annoncer les coups à voix haute") }
            Toggle { key: "reduceMotion"; text: qsTr("Réduire les animations") }
            Heading { text: qsTr("Moteur") }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.muted; text: root.prefs.language ? root.backend.uiText(root.backend.engineStatus) : "" }
            GridLayout {
                Layout.fillWidth: true; columns: 2; columnSpacing: 10; rowSpacing: 8
                Label { Layout.fillWidth: true; text: qsTr("Lignes affichées") }
                TSpinBox { from: 1; to: 5; value: root.prefs.multiPV; onValueModified: root.backend.setPreference("multiPV", value) }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Cœurs utilisés") }
                TSpinBox { from: 1; to: Math.max(1, root.prefs.cpuCores); value: root.prefs.threads; onValueModified: root.backend.setPreference("threads", value) }
            }
            Flow {
                Layout.fillWidth: true; spacing: 6
                Repeater {
                    model: [["light", qsTr("Économe")], ["balanced", qsTr("Équilibré")], ["full", qsTr("Maximum")]]
                    TButton { required property var modelData; text: modelData[1]; accent: root.prefs.effort === modelData[0]; onClicked: root.backend.setEffort(modelData[0]) }
                }
            }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.muted; font.pixelSize: Math.round(12 * root.unit); text: qsTr("Moins de cœurs : la batterie dure plus longtemps.") }
            Heading { text: qsTr("Rappel quotidien") }
            Toggle { key: "reminderOn"; text: qsTr("Me prévenir des cartes à réviser") }
            RowLayout {
                visible: !!root.prefs.reminderOn; Layout.fillWidth: true
                Label { Layout.fillWidth: true; text: qsTr("Chaque jour à"); wrapMode: Text.WordWrap }
                TSpinBox { objectName: "reminderHour"; from: 0; to: 23; value: root.prefs.reminderHour; textFromValue: v => String(v).padStart(2, "0") + ":00"; valueFromText: t => parseInt(t) || 0; onValueModified: root.backend.setPreference("reminderHour", value) }
            }
            Heading { text: qsTr("Jeu et entraînement") }
            Toggle { key: "playCoach"; text: qsTr("Le coach me prévient des gaffes") }
            Toggle { key: "childMode"; text: qsTr("Mode enfant : leçons lues, indices, étoiles") }
            Toggle { key: "reviewAfterGame"; text: qsTr("Bilan de la partie à la fin") }
            RowLayout {
                Layout.fillWidth: true
                Label { Layout.fillWidth: true; text: qsTr("Rappel visé, en %"); wrapMode: Text.WordWrap }
                TSpinBox { from: 70; to: 97; value: root.prefs.recallTarget; onValueModified: root.backend.setPreference("recallTarget", value) }
            }
            RowLayout {
                Layout.fillWidth: true
                Label { Layout.fillWidth: true; text: qsTr("Objectif de révisions par jour"); wrapMode: Text.WordWrap }
                TSpinBox { from: 1; to: 1000; value: root.prefs.dailyGoal; onValueModified: root.backend.setPreference("dailyGoal", value) }
            }
            Heading { text: qsTr("Vos données") }
            Toggle { key: "autoBackup"; text: qsTr("Sauvegardes automatiques") }
            Flow {
                Layout.fillWidth: true; spacing: 8
                TButton { text: qsTr("Sauvegardes"); onClicked: root.shell.open("backups") }
                TButton { text: qsTr("Synchroniser"); onClicked: root.shell.open("sync") }
                TButton { text: qsTr("Comptes en ligne"); onClicked: root.shell.open("accounts") }
                TButton { text: qsTr("Télécharger une base"); onClicked: root.shell.open("downloads") }
            }
            Heading { text: qsTr("À propos") }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.muted; text: qsTr("Trait64 %1, logiciel libre (AGPL). Vos parties restent sur ce téléphone.").arg(Qt.application.version) }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Vos parties : les comptes, les bases, les sauvegardes.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
SettingsPage {
    id: page
    Native.FolderDialog { id: usbFolder; title: qsTr("Dossier sur la clé USB"); onAccepted: controller.chooseUsbFolder(selectedFolder.toString()) }
    readonly property var usb: controller.usbBackup
    SettingsPage.Heading { text: qsTr("Sauvegardes") }
    SettingsPage.Toggle { key: "autoBackup"; text: qsTr("Sauvegardes automatiques") }
    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
        TButton { text: qsTr("Sauvegarder maintenant"); onClicked: controller.automaticBackup() }
        TButton { text: qsTr("Retrouver une sauvegarde…"); onClicked: page.panel.ask("backups") }
        TButton { text: qsTr("Synchroniser mes appareils…"); onClicked: page.panel.ask("sync") }
    }
    ColumnLayout {
        visible: !page.panel.phone; Layout.fillWidth: true; spacing: 12
        Label { Layout.fillWidth: true; Layout.topMargin: 6; wrapMode: Text.WordWrap; font.weight: Font.DemiBold; text: qsTr("Copie sur une clé USB") }
        SettingsPage.Hint {
            objectName: "usbState"
            text: !page.usb.folder ? qsTr("Choisissez un dossier sur une clé ou un disque externe : votre bibliothèque y est copiée dès que vous le branchez.")
                : [page.usb.folder, page.usb.running ? qsTr("copie en cours, ne retirez pas la clé") : page.usb.present ? qsTr("clé branchée") : qsTr("clé débranchée"),
                   page.usb.error ? controller.uiText(page.usb.error) : page.usb.last ? qsTr("dernière copie le %1").arg(new Date(page.usb.last).toLocaleString(Qt.locale(page.p.language || ""), Locale.ShortFormat)) : ""].filter(t => t).join(" · ")
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TButton { objectName: "usbChoose"; text: page.usb.folder ? qsTr("Changer de dossier…") : qsTr("Choisir la clé…"); onClicked: usbFolder.open() }
            TButton { visible: !!page.usb.folder; enabled: !!page.usb.present && !page.usb.running; text: qsTr("Copier maintenant"); onClicked: controller.copyToUsb() }
            TButton { visible: !!page.usb.folder; text: qsTr("Ne plus copier"); onClicked: controller.chooseUsbFolder("") }
        }
    }
    SettingsPage.Heading { text: qsTr("Comptes et nouvelles parties") }
    SettingsPage.Toggle { key: "syncAtStartup"; text: qsTr("Synchroniser au démarrage") }
    SettingsPage.Toggle { key: "syncDaily"; text: qsTr("Chercher les nouvelles parties chaque jour") }
    SettingsPage.Toggle { key: "followAtStartup"; text: qsTr("Vérifier les joueurs suivis au lancement") }
    SettingsPage.Toggle { key: "fideMonthly"; text: qsTr("Relire ma fiche FIDE chaque mois et m’annoncer la variation") }
    SettingsPage.Toggle { key: "watchNovelties"; text: qsTr("Me prévenir à chaque import quand une nouveauté tombe dans mes lignes") }
    TButton { text: qsTr("Comptes en ligne…"); onClicked: page.panel.ask("accounts") }
    SettingsPage.Heading { text: qsTr("Bases et ouvertures") }
        RowLayout {
        Layout.fillWidth: true; spacing: 12
        Label {Layout.fillWidth:true;wrapMode:Text.WordWrap;text:qsTr("Longueur de l’arbre des ouvertures")}
            TComboBox {objectName:"treePlies";translateOptions:false;enabled:!controller.busy;readonly property var steps:[20,40,60]
                model:[qsTr("10 coups"),qsTr("20 coups"),qsTr("30 coups")];currentIndex:{controller.busy;return Math.max(0,steps.indexOf(controller.treePlies()))}
                onActivated:controller.setTreePlies(steps[currentIndex])
                ToolTip.visible:hovered;ToolTip.text:qsTr("Plus long, l’arbre suit les ouvertures plus loin ; plus court, la base pèse moins et s’importe plus vite. Le changer relit toutes les parties.")}
    }
    TTextField {objectName:"bookPathField";Layout.fillWidth:true;text:controller.preferences.bookPath;placeholderText:qsTr("Livre d’ouvertures Polyglot .bin, ChessBase .ctg, Arena .abk ou Shredder .bkt (optionnel)");onEditingFinished:controller.setPreference("bookPath",text);selectByMouse:true;Accessible.name:qsTr("Livre d’ouvertures")}
    SettingsPage.Number { key: "importWorkers"; label: qsTr("Lecteurs parallèles pendant un import"); from: 1; to: 8 }
    TButton { text: qsTr("Télécharger une base…"); onClicked: page.panel.ask("downloads") }
    SettingsPage.Hint { text: qsTr("Vos données : ") + page.p.dataPath }
}

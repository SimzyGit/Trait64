// SPDX-License-Identifier: AGPL-3.0-or-later
// Synchroniser entre appareils par un dossier que l'on synchronise soi-même (Syncthing,
// Nextcloud, Dropbox…) : le paquet y est chiffré par une phrase de passe.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    readonly property var sync: backend.syncState
    property string folder: sync.folder || ""
    objectName: "syncDialog"
    title: qsTr("Synchroniser entre appareils")
    width: Math.min(620, parent.width - 32)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    readonly property bool server: place.currentIndex === 1
    readonly property bool placed: server ? address.text.trim().length > 8 : folder.length > 0
    onOpened: { folder = sync.remote ? "" : sync.folder || ""; address.text = sync.remote ? sync.folder : ""; place.currentIndex = sync.remote ? 1 : 0 }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: root.server ? qsTr("L’adresse d’un dossier à vous, en WebDAV (Nextcloud, ownCloud, un NAS) ou en FTP. Trait64 y dépose un paquet chiffré : répertoires, études, profils, comptes (sans leurs jetons) et réglages. Sans la phrase de passe, le paquet est illisible.")
                  : qsTr("Choisissez un dossier que vous synchronisez déjà entre vos appareils (Syncthing, Nextcloud, Dropbox…). Trait64 y dépose un paquet chiffré : répertoires, études, profils, comptes (sans leurs jetons) et réglages. Aucun serveur Trait64 n’intervient ; sans la phrase de passe, le paquet est illisible.")
        }
        TComboBox { id: place; objectName: "syncPlace"; Layout.fillWidth: true; model: [qsTr("Un dossier de cet appareil"), qsTr("Un serveur WebDAV ou FTP")] }
        TTextField { id: address; objectName: "syncAddress"; visible: root.server; Layout.fillWidth: true; inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase; placeholderText: "https://nuage.exemple.fr/remote.php/dav/files/moi/Trait64/" }
        RowLayout {
            visible: root.server; Layout.fillWidth: true; spacing: 8
            TTextField { id: user; objectName: "syncUser"; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: qsTr("Identifiant"); text: root.sync.user || ""; inputMethodHints: Qt.ImhNoAutoUppercase }
            TTextField { id: password; objectName: "syncPassword"; Layout.fillWidth: true; Layout.preferredWidth: 1; echoMode: TextInput.Password; placeholderText: root.sync.remote ? qsTr("Mot de passe enregistré") : qsTr("Mot de passe") }
        }
        Label { visible: root.server && address.text.trim().indexOf("ftp://") === 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: controller.preferences.caution; text: qsTr("En ftp://, votre mot de passe voyage en clair. Préférez ftps:// si le serveur le permet.") }
        RowLayout {
            visible: !root.server; Layout.fillWidth: true; spacing: 8
            Label { Layout.fillWidth: true; elide: Text.ElideMiddle; text: root.folder || qsTr("Aucun dossier choisi") }
            TButton { text: qsTr("Choisir le dossier…"); onClicked: folderDialog.open() }
        }
        TTextField {
            id: passphrase; objectName: "syncPassphrase"; Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: root.sync.ready ? qsTr("Phrase de passe enregistrée (la retaper pour la changer)")
                                             : qsTr("Phrase de passe, huit caractères au moins")
        }
        TTextField {
            id: confirm; Layout.fillWidth: true; echoMode: TextInput.Password
            visible: passphrase.text.length > 0
            placeholderText: qsTr("La même, pour confirmer")
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("La phrase de passe reste sur cet appareil ; tapez la même sur les autres. Perdue, elle ne se retrouve pas : le paquet devra être recréé.")
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TCheckBox { id: startup; text: qsTr("Au démarrage"); checked: !!root.sync.atStartup }
            TButton {
                objectName: "saveSync"; text: qsTr("Enregistrer")
                enabled: root.placed && passphrase.text.length >= 8 && passphrase.text === confirm.text
                onClicked: { root.backend.configureSync(root.server ? address.text : root.folder, passphrase.text, startup.checked, user.text, password.text); password.text = ""; passphrase.text = ""; confirm.text = "" }
            }
            TButton {
                objectName: "syncNow"; accent: true
                text: root.sync.running ? qsTr("Synchronisation…") : qsTr("Synchroniser maintenant")
                enabled: !!root.sync.ready && !root.sync.running && !root.backend.busy
                onClicked: root.backend.syncNow()
            }
            TButton { text: qsTr("Oublier ce réglage"); flat: true; visible: !!root.sync.ready; onClicked: root.backend.forgetSync() }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: (root.sync.last > 0 ? qsTr("Dernière synchronisation : %1").arg(new Date(root.sync.last).toLocaleString(Qt.locale(controller.preferences.language === "auto" ? "" : controller.preferences.language), Locale.ShortFormat)) : "")
                  + (root.sync.status ? (root.sync.last > 0 ? " · " : "") + root.sync.status : "")
        }
    }
    Native.FolderDialog { id: folderDialog; title: qsTr("Dossier de synchronisation"); onAccepted: root.folder = selectedFolder.toString() }
}

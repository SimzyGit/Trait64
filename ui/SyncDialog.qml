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
    readonly property var direct: backend.directSync.state
    readonly property bool straight: place.currentIndex === 2 // d'appareil à appareil
    property string offered: "" // le lien d'un code QR scanné : rien ne part avant l'accord
    readonly property bool server: place.currentIndex === 1
    readonly property bool placed: server ? address.text.trim().length > 8 : folder.length > 0
    onOpened: { folder = sync.remote ? "" : sync.folder || ""; address.text = sync.remote ? sync.folder : ""; place.currentIndex = offered ? 2 : sync.remote ? 1 : 0
        link.text = offered; offered = "" }
    onClosed: if (direct.stage === "waiting") backend.directSync.close()
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: root.straight ? qsTr("Deux appareils sur le même réseau s’échangent tout une fois : répertoires, études, profils, comptes (sans leurs jetons) et réglages. L’un affiche un code, l’autre le scanne. L’échange est chiffré par ce code et rien ne passe par Internet.")
                  : root.server ? qsTr("L’adresse d’un dossier à vous, en WebDAV (Nextcloud, ownCloud, un NAS) ou en FTP. Trait64 y dépose un paquet chiffré : répertoires, études, profils, comptes (sans leurs jetons) et réglages. Sans la phrase de passe, le paquet est illisible.")
                  : qsTr("Choisissez un dossier que vous synchronisez déjà entre vos appareils (Syncthing, Nextcloud, Dropbox…). Trait64 y dépose un paquet chiffré : répertoires, études, profils, comptes (sans leurs jetons) et réglages. Aucun serveur Trait64 n’intervient ; sans la phrase de passe, le paquet est illisible.")
        }
        TComboBox { id: place; objectName: "syncPlace"; Layout.fillWidth: true; model: [qsTr("Un dossier de cet appareil"), qsTr("Un serveur WebDAV ou FTP"), qsTr("Directement d’un appareil à l’autre")] }
        TTextField { id: address; objectName: "syncAddress"; visible: root.server; Layout.fillWidth: true; inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase; placeholderText: "https://nuage.exemple.fr/remote.php/dav/files/moi/Trait64/" }
        RowLayout {
            visible: root.server; Layout.fillWidth: true; spacing: 8
            TTextField { id: user; objectName: "syncUser"; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: qsTr("Identifiant"); text: root.sync.user || ""; inputMethodHints: Qt.ImhNoAutoUppercase }
            TTextField { id: password; objectName: "syncPassword"; Layout.fillWidth: true; Layout.preferredWidth: 1; echoMode: TextInput.Password; placeholderText: root.sync.remote ? qsTr("Mot de passe enregistré") : qsTr("Mot de passe") }
        }
        Label { visible: root.server && address.text.trim().indexOf("ftp://") === 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: controller.preferences.caution; text: qsTr("En ftp://, votre mot de passe voyage en clair. Préférez ftps:// si le serveur le permet.") }
        RowLayout {
            visible: !root.server && !root.straight; Layout.fillWidth: true; spacing: 8
            Label { Layout.fillWidth: true; elide: Text.ElideMiddle; text: root.folder || qsTr("Aucun dossier choisi") }
            TButton { text: qsTr("Choisir le dossier…"); onClicked: folderDialog.open() }
        }
        TTextField {
            id: passphrase; objectName: "syncPassphrase"; visible: !root.straight; Layout.fillWidth: true
            echoMode: TextInput.Password
            placeholderText: root.sync.ready ? qsTr("Phrase de passe enregistrée (la retaper pour la changer)")
                                             : qsTr("Phrase de passe, huit caractères au moins")
        }
        TTextField {
            id: confirm; Layout.fillWidth: true; echoMode: TextInput.Password
            visible: !root.straight && passphrase.text.length > 0
            placeholderText: qsTr("La même, pour confirmer")
        }
        Label {
            visible: !root.straight; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("La phrase de passe reste sur cet appareil ; tapez la même sur les autres. Perdue, elle ne se retrouve pas : le paquet devra être recréé.")
        }
        // La liaison directe : un côté montre son code, l'autre le recopie ou l'a scanné.
        Image {
            objectName: "directCode"; visible: root.straight && root.direct.stage === "waiting"; Layout.alignment: Qt.AlignHCenter
            source: root.direct.image || ""; smooth: false; fillMode: Image.PreserveAspectFit
            Layout.preferredWidth: 220 * root.backend.preferences.uiScale; Layout.preferredHeight: Layout.preferredWidth
        }
        TTextField { visible: root.straight && root.direct.stage === "waiting"; Layout.fillWidth: true; readOnly: true; selectByMouse: true; text: root.direct.link || "" }
        TTextField {
            id: link; objectName: "directLink"; visible: root.straight && root.direct.stage !== "waiting"; Layout.fillWidth: true
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText; placeholderText: "trait64:sync/192.168…"
        }
        Flow {
            visible: root.straight; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TButton {
                objectName: "directJoin"; accent: link.text.length > 0; text: qsTr("Synchroniser avec cet appareil")
                visible: root.direct.stage !== "waiting"; enabled: root.direct.stage !== "working" && !root.backend.busy && root.backend.directSync.isLink(link.text)
                onClicked: { root.backend.directSync.join(link.text); link.clear() }
            }
            TButton {
                objectName: "directOpen"; accent: !link.text.length; visible: root.direct.stage !== "waiting"
                enabled: root.direct.stage !== "working" && !root.backend.busy; text: qsTr("Afficher un code")
                onClicked: root.backend.directSync.open()
            }
            TButton { visible: root.direct.stage === "waiting"; text: qsTr("Annuler"); onClicked: root.backend.directSync.close() }
        }
        Label {
            objectName: "directState"; visible: root.straight && text !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap
            color: root.direct.error ? root.backend.preferences.bad : palette.text
            text: root.direct.error || (root.direct.stage === "waiting" ? qsTr("Scannez ce code avec l’appareil photo du téléphone, ou recopiez le lien sur l’autre ordinateur. Il sert une seule fois, pendant dix minutes.")
                : root.direct.stage === "working" ? qsTr("Échange en cours…") : root.direct.stage === "done" ? qsTr("Les deux appareils ont maintenant le même contenu.") : "")
        }
        Flow {
            visible: !root.straight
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

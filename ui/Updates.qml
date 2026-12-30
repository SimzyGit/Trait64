// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    property var backend
    // Le contrôleur, pour la traduction : `backend` est le module de mise à jour.
    property var app
    readonly property var info: backend.state
    readonly property real zoom: controller.preferences.textScale
    readonly property bool offer: info.available && info.status !== "installed"
    // Trait64 se remplace lui-même, ou renvoie à la page de la version.
    readonly property bool byHand: info.kind === "page"
    title: qsTr("Versions et mises à jour")
    width: Math.min(640, parent ? parent.width - 32 : 640)
    height: Math.min(root.info.available ? 560 : 340, parent ? parent.height - 32 : 560)
    anchors.centerIn: parent
    modal: true
    closePolicy: info.status === "installing" ? Popup.NoAutoClose : Popup.CloseOnEscape

    ColumnLayout {
        anchors.fill: parent
        spacing: 12
        Label {
            Layout.fillWidth: true
            text: root.info.available ? (root.offer ? qsTr("Trait64 %1 est disponible") : qsTr("Trait64 %1 est installé")).arg(String(root.info.version).replace(/^v/, "")) : qsTr("Version installée : ") + root.info.current
            font.weight: Font.DemiBold
            font.pixelSize: Math.round(20 * root.zoom)
            wrapMode: Text.WordWrap
        }
        Label {
            Layout.fillWidth: true
            visible: root.info.available
            text: qsTr("Version installée : ") + root.info.current
            color: controller.preferences.muted
        }
        // Les messages du module sont écrits en français : on les traduit ici, où ils passent tous.
        Label {
            objectName: "updateMessage"
            Layout.fillWidth: true
            visible: text.length > 0 && root.info.status !== "available"
            text: root.info.message ? root.app.uiText(root.info.message) : ""
            wrapMode: Text.WordWrap
        }
        ProgressBar { visible: root.info.status === "downloading"; Layout.fillWidth: true; value: root.info.progress; Accessible.name: qsTr("Téléchargement") }
        ScrollView {
            id: notes
            visible: root.info.available
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true
            Label {
                width: notes.availableWidth
                // Le titre de la version est déjà au-dessus.
                text: String(root.info.notes).replace(/^Trait64 .*\n+/, "").replace(/^## .*\n+/, "").split("\n## ")[0]
                textFormat: Text.MarkdownText
                wrapMode: Text.WordWrap
                onLinkActivated: link => Qt.openUrlExternally(link)
            }
        }
        Label {
            Layout.fillWidth: true
            visible: root.offer
            text: root.byHand ? qsTr("Cette installation ne vient pas d’un paquet que Trait64 sait remplacer. Téléchargez la nouvelle version sur sa page, ou passez par votre gestionnaire de paquets.")
                              : qsTr("Vos données sont sauvegardées avant l’installation.")
            wrapMode: Text.WordWrap
            color: controller.preferences.muted
        }
        Flow {
            Layout.fillWidth: true
            visible: !root.info.available
            spacing: 8
            TButton { text: qsTr("Vérifier maintenant"); accent: true; enabled: !root.info.busy; onClicked: root.backend.check() }
            TComboBox {
                Accessible.name: qsTr("Canal")
                model: [qsTr("Versions stables"), qsTr("Versions bêta"), qsTr("Versions de développement")]
                width: 220 * controller.preferences.uiScale
                currentIndex: ["stable", "beta", "development"].indexOf(root.info.channel)
                enabled: !root.info.busy
                onActivated: root.backend.setChannel(["stable", "beta", "development"][currentIndex])
            }
        }
        TCheckBox { visible: !root.info.available; text: qsTr("Prévenir quand une version paraît"); checked: root.info.automatic; onToggled: root.backend.setAutomatic(checked) }
        Item { visible: !root.info.available; Layout.fillHeight: true }
    }
    // Hors de la zone qui défile : dans une petite fenêtre, « Mettre à jour » se retrouvait coupé.
    footer: Item {
        implicitHeight: actions.implicitHeight + 24
        Rectangle { width: parent.width; height: 1; color: controller.preferences.line; opacity: .7 }
        RowLayout {
            id: actions
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 16 }
            spacing: 8
            TButton { visible: root.offer; flat: true; text: qsTr("Ignorer"); enabled: !root.info.busy; onClicked: { root.backend.ignore(); root.close() } }
            Item { Layout.fillWidth: true }
            TButton { visible: root.info.busy && root.info.status !== "installing"; text: qsTr("Annuler"); onClicked: root.backend.cancel() }
            TButton { visible: root.offer; text: qsTr("Plus tard"); enabled: !root.info.busy; onClicked: { root.backend.later(); root.close() } }
            TButton { visible: !root.offer; text: qsTr("Fermer"); enabled: root.info.status !== "installing"; onClicked: root.close() }
            TButton {
                objectName: "installUpdate"
                visible: root.offer
                accent: true
                enabled: !root.info.busy
                text: root.byHand ? qsTr("Voir la page de la version") : qsTr("Mettre à jour")
                onClicked: root.byHand ? Qt.openUrlExternally(root.info.page) : root.backend.downloadAndInstall()
            }
            TButton { visible: root.info.status === "installed" && root.info.target.length > 0; text: qsTr("Redémarrer"); accent: true; onClicked: root.backend.restart() }
        }
    }
}

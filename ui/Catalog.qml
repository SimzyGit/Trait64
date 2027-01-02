// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qui se télécharge : les moteurs d'un côté, les bases de l'autre. La page Bases le montre
// à côté des bases déjà là ; la fenêtre Downloads.qml, partout ailleurs.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

ColumnLayout {
    id: root
    required property var backend
    property bool engines: false
    // La page Bases choisit la catégorie dans sa colonne de gauche.
    property bool picker: !engines
    property string category: engines ? "Moteurs" : "Grandes bases"
    readonly property var manager: backend.content
    CatalogShelves { id: shelves }
    readonly property bool listed: ["history", "syzygy", "reference"].indexOf(category) < 0 || search.text.trim() !== ""
    signal configureEngines()
    spacing: 10

    property string removeId: ""
    property string removeTitle: ""
    property var received: []
    function sizeText(bytes, approx) { return bytes > 0 ? (bytes / 1048576).toLocaleString(Qt.locale(), "f", 1) + " Mio" : approx > 0 ? "≈ " + Math.round(approx / 1048576) + " Mio" : qsTr("Taille indiquée au téléchargement") }
    // Un texte du catalogue dans la langue de l'interface, ses mots remplis ensuite.
    function said(item, key) {
        let text = controller.uiText((item.texts || {})[key] || item[key] || "")
        for (const word in item.words || {}) text = text.replace("{" + word + "}", item.words[word])
        return text
    }
    function refresh() { received = engines ? [] : backend.receivedArchives() }
    onVisibleChanged: if (visible) refresh()
    Component.onCompleted: refresh()
    Connections { target: Qt.application; function onStateChanged() { if (root.visible && Qt.application.state === Qt.ApplicationActive) root.refresh() } }
    function imported(id) {
        const base = backend.sources.find(b => b.slug === id)
        return base ? base.games : -1
    }

    Flow {
        Layout.fillWidth: true; spacing: 8
        TComboBox {
            objectName: "contentCategory"; visible: root.picker
            width: Math.min(parent.width, 245 * controller.preferences.textScale)
            translateOptions: false; model: shelves.list.map(c => c.text)
            currentIndex: Math.max(0, shelves.list.findIndex(c => c.key === root.category))
            onActivated: root.category = shelves.list[currentIndex].key
        }
        TTextField { id: search; objectName: "contentSearch"; width: Math.min(parent.width, 260 * controller.preferences.textScale); placeholderText: qsTr("Chercher dans le catalogue…") }
        TButton { visible: root.engines; text: qsTr("Profils moteurs"); onClicked: root.configureEngines() }
    }
    Label {
        visible: root.listed; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize:Math.round(11*controller.preferences.textScale)
        text: root.engines ? qsTr("Chaque moteur est vérifié avant son installation, et ne démarre que si vous le choisissez.")
                           : qsTr("Un clic télécharge la base et la range parmi les vôtres, où elle reste lisible sans réseau.")
    }
    ListView {
        id: list; objectName: root.engines ? "engineList" : "contentList"
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight:180
        clip: true; spacing: 8; visible: root.listed
        // Un mot cherché l'est dans tout le catalogue, quelle que soit la catégorie ouverte.
        model: {
            const text = search.text.trim().toLocaleLowerCase()
            return root.manager.catalog.filter(item => (item.kind === "engine") === root.engines
                && (text ? (root.said(item, "title") + " " + root.said(item, "description")).toLocaleLowerCase().indexOf(text) >= 0 : item.category === root.category))
        }
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            required property var modelData
            width: list.width; height: column.implicitHeight + 24
            color: root.palette.alternateBase; radius: 4
            ColumnLayout {
                id: column; anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 12
                spacing: 6
                RowLayout {
                    Layout.fillWidth: true
                    Label { wrapMode: Text.WordWrap; text: root.said(modelData, "title") + (modelData.kind === "engine" ? " " + modelData.version : ""); font.bold: true; Layout.fillWidth: true }
                    Label {text: root.sizeText(modelData.bytes || modelData.downloadedBytes, modelData.approxBytes || 0); font.pixelSize:Math.round(11*controller.preferences.textScale)}
                }
                Label {text: root.said(modelData, "description"); wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize:Math.round(11*controller.preferences.textScale)}
                Label {text: root.said(modelData, "license"); wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize:Math.round(11*controller.preferences.textScale); opacity: .75}
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize:Math.round(11*controller.preferences.textScale)
                    visible: modelData.kind !== "external"
                    text: modelData.kind === "engine" ? (modelData.compatible ? qsTr("SHA-256 épinglé au catalogue · ") + (modelData.installed ? qsTr("Version installée : ") + modelData.installedVersion : qsTr("Non installé")) : qsTr("Binaire incompatible avec ce système ; glibc ≥ ") + modelData.minGlibc)
                          : (root.imported(modelData.id) >= 0 ? root.imported(modelData.id) + qsTr(" parties dans cette base locale.") : qsTr("Pas encore importée.")) + qsTr(" Empreinte enregistrée à réception ; le fournisseur ne publie pas de SHA-256.")
                }
                Flow {
                    Layout.fillWidth: true; spacing: 8
                    TButton {
                        text: qsTr("Ouvrir la page de téléchargement"); accent: true
                        visible: modelData.kind === "external"
                        onClicked: controller.openLink(modelData.url)
                    }
                    // L'archive reçue par le navigateur est reconnue dans le dossier Téléchargements.
                    Repeater {
                        model: modelData.kind === "external" ? root.received : []
                        TButton {
                            required property var modelData
                            text: qsTr("Importer « %1 »").arg(modelData.name); accent: true
                            enabled: !root.manager.busy && !root.backend.busy
                            onClicked: root.backend.importFile(modelData.url)
                        }
                    }
                    TButton {
                        text: qsTr("Importer l’archive téléchargée")
                        visible: modelData.kind === "external"
                        enabled: !root.manager.busy && !root.backend.busy
                        onClicked: archiveDialog.open()
                    }
                    TButton {
                        visible: modelData.kind !== "external"
                        readonly property bool known: modelData.kind === "database" && !!modelData.importedVersion && root.imported(modelData.id) > 0
                        text: known ? (modelData.importedVersion !== modelData.version ? qsTr("Mettre à jour") : qsTr("Actualiser la base"))
                            : modelData.installed ? (modelData.update ? qsTr("Mettre à jour") : modelData.kind === "engine" ? qsTr("Installé") : qsTr("Actualiser la base")) : qsTr("Télécharger")
                        enabled: !root.manager.busy && !root.backend.busy && modelData.compatible && (!modelData.installed || modelData.update || modelData.kind !== "engine")
                        // La base est déjà là : seuls les fichiers parus depuis se téléchargent.
                        onClicked: root.manager.install(modelData.id, known && modelData.importedVersion !== modelData.version)
                    }
                    TButton {
                        text: modelData.kind === "engine" ? qsTr("Ouvrir les profils") : qsTr("Importer le PGN local")
                        visible: modelData.installed
                        enabled: !root.manager.busy && !root.backend.busy
                        onClicked: {
                            root.manager.useInstalled(modelData.id)
                            if (modelData.kind === "engine") root.configureEngines()
                        }
                    }
                    TButton {text: qsTr("Source et conditions"); onClicked: controller.openLink(modelData.source)}
                    TButton {
                        text: modelData.kind === "engine" ? qsTr("Supprimer le moteur") : qsTr("Effacer le PGN téléchargé")
                        visible: modelData.installed
                        enabled: !root.manager.busy && !root.backend.busy
                        onClicked: {root.removeId = modelData.id; root.removeTitle = root.said(modelData, "title"); confirmRemove.open()}
                    }
                }
            }
        }
        EmptyState {anchors.centerIn: parent; visible: list.count === 0; icon: "qrc:/assets/icons/search.svg"; title: qsTr("Aucun contenu correspondant.")}
    }
    ListView {
        id: history
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight:180; visible: root.category === "history" && !root.listed
        clip: true; spacing: 10; model: root.backend.importHistory
        ScrollBar.vertical: ScrollBar {}
        delegate: ColumnLayout {
            required property var modelData
            width: history.width
            Label {Layout.fillWidth: true; wrapMode: Text.WordWrap; text: (root.backend.uiText(modelData.title || "") || qsTr("Import PGN local")) + " · " + modelData.date; font.bold: true}
            Label {text: controller.counted(qsTr("%1 partie(s) lue(s), %2 nouvelle(s).").arg(modelData.processed).arg(modelData.added)); font.pixelSize:Math.round(11*controller.preferences.textScale)}
            Label {text: modelData.file; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; font.pixelSize:Math.round(10*controller.preferences.textScale)}
            Label {text: modelData.sha256 ? "SHA-256 : " + modelData.sha256 : qsTr("Empreinte non enregistrée pour cet import local."); Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; font.pixelSize:Math.round(10*controller.preferences.textScale)}
        }
        EmptyState {anchors.centerIn: parent; visible: history.count === 0; icon: "qrc:/assets/icons/file.svg"; title: qsTr("Aucun import PGN enregistré depuis cette version.")}
    }
    Loader {
        active: root.category === "reference"; visible: active && !root.listed
        Layout.fillWidth: true; Layout.fillHeight: true
        sourceComponent: ReferenceShelf { backend: root.backend }
    }
    SyzygyTables {
        visible: root.category === "syzygy" && !root.listed
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop
    }
    Item { visible: root.category === "syzygy" && !root.listed; Layout.fillHeight: true }
    ProgressBar {Layout.fillWidth: true; visible: root.manager.busy; from: 0; to: Math.max(1,root.manager.total); value: root.manager.received; indeterminate: root.manager.total <= 0 || root.manager.received >= root.manager.total}
    RowLayout {
        Layout.fillWidth: true
        Label {text: root.backend.busy ? qsTr("Import : ") + root.backend.taskProgress + qsTr(" parties traitées…") : root.manager.busy ? controller.uiText(root.manager.status).replace(root.manager.active.title, root.said(root.manager.active, "title")) : controller.uiText(root.manager.status); Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize:Math.round(11*controller.preferences.textScale)}
        TButton {text: root.backend.resumableImport ? qsTr("Mettre en pause") : qsTr("Annuler"); visible: root.manager.busy || root.backend.busy; onClicked: root.manager.busy ? root.manager.cancel() : root.backend.cancelTask()}
    }
    Native.FileDialog {
        id: archiveDialog; title: qsTr("Importer une grande base")
        nameFilters: [qsTr("Bases de parties (*.7z *.zip *.pgn *.zst *.gz *.bz2 *.xz)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.importFile(selectedFile.toString())
    }
    TDialog {
        id: confirmRemove; parent: Overlay.overlay; anchors.centerIn: parent; title: qsTr("Supprimer ") + root.removeTitle + " ?"
        width: Math.min(560, parent ? parent.width - 40 : 560); height: 205; modal: true; standardButtons: Dialog.Yes | Dialog.No
        contentItem: Label {wrapMode: Text.WordWrap; text: qsTr("Les fichiers téléchargés seront supprimés. Les parties importées et les réglages des profils seront conservés. Un profil dont le moteur est supprimé nécessitera un nouvel exécutable.")}
        onAccepted: root.manager.remove(root.removeId)
    }
}

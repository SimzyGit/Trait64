// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    property var manager: backend.content
    signal configureEngines()
    title: qsTr("Moteurs et bases de parties")
    width: Math.min(980, parent.width - 32)
    height: Math.min(780, parent.height - 32)
    anchors.centerIn: parent
    modal: true
    standardButtons: Dialog.Close
    property string removeId: ""
    property string removeTitle: ""
    function sizeText(bytes, approx) { return bytes > 0 ? (bytes / 1048576).toFixed(1) + " Mio" : approx > 0 ? "≈ " + Math.round(approx / 1048576) + " Mio" : qsTr("Taille indiquée au téléchargement") }
    property var received: []
    onOpened: received = backend.receivedArchives()
    Connections { target: Qt.application; function onStateChanged() { if (root.visible && Qt.application.state === Qt.ApplicationActive) root.received = root.backend.receivedArchives() } }
    readonly property bool historyShown: category.currentText === "Historique des imports"
    function imported(id) {
        var bases = root.backend.sources
        for (var i = 0; i < bases.length; ++i) if (bases[i].slug === id) return bases[i].games
        return -1
    }
    ScrollView {id:downloadsViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
ColumnLayout {width:downloadsViewport.availableWidth;height:Math.max(downloadsViewport.availableHeight,implicitHeight);
        spacing: 10
        Flow {Layout.fillWidth:true;spacing:8
            TComboBox { id: category; objectName:"contentCategory"; model: ["Moteurs", "Grandes bases", "Bases par année", "Champions du monde", "Championnes du monde", "Histoire", "Ouvertures", "Problèmes", "Historique des imports"]; width:Math.min(parent.width,245*controller.preferences.fontScale*controller.preferences.uiScale) }
            TTextField { id: search; width:Math.min(parent.width,260*controller.preferences.fontScale*controller.preferences.uiScale); placeholderText: qsTr("Chercher dans le catalogue…"); visible: !root.historyShown }
            TButton {text: qsTr("Profils moteurs"); onClicked: {root.close(); root.configureEngines()} }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)
            text: qsTr("Téléchargements à la demande. Les moteurs sont vérifiés avant installation et ne démarrent pas automatiquement. Les bases importées sont utilisables hors ligne.")
        }
        ListView {
            id: list; objectName:"contentList"
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight:180
            clip: true; spacing: 8; visible: !root.historyShown
            model: root.manager.catalog.filter(function(item) { return item.category === category.currentText && (item.title + " " + item.description).toLowerCase().indexOf(search.text.toLowerCase()) >= 0 })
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
                        Label { text: modelData.title + (modelData.kind === "engine" ? " " + modelData.version : ""); font.bold: true; Layout.fillWidth: true }
                        Label {text: root.sizeText(modelData.bytes || modelData.downloadedBytes, modelData.approxBytes || 0); font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                    }
                    Label {text: modelData.description; wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                    Label {text: modelData.license; wrapMode: Text.WordWrap; Layout.fillWidth: true; font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale); opacity: .75}
                    Label {
                        Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)
                        visible: modelData.kind !== "external"
                        text: modelData.kind === "engine" ? (modelData.compatible ? qsTr("SHA-256 épinglé au catalogue · ") + (modelData.installed ? qsTr("Version installée : ") + modelData.installedVersion : qsTr("Non installé")) : qsTr("Binaire incompatible avec ce système ; glibc ≥ ") + modelData.minGlibc + " requise.")
                              : (root.imported(modelData.id) >= 0 ? root.imported(modelData.id) + qsTr(" parties dans cette base locale.") : qsTr("Pas encore importée.")) + qsTr(" Empreinte enregistrée à réception ; le fournisseur ne publie pas de SHA-256.")
                    }
                    Flow {
                        Layout.fillWidth: true; spacing: 8
                        TButton {
                            text: qsTr("Ouvrir la page de téléchargement"); accent: true
                            visible: modelData.kind === "external"
                            onClicked: Qt.openUrlExternally(modelData.url)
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
                                if (modelData.kind === "engine") {root.close(); root.configureEngines()}
                            }
                        }
                        TButton {text: qsTr("Source et conditions"); onClicked: Qt.openUrlExternally(modelData.source)}
                        TButton {
                            text: modelData.kind === "engine" ? qsTr("Supprimer le moteur") : qsTr("Effacer le PGN téléchargé")
                            visible: modelData.installed
                            enabled: !root.manager.busy && !root.backend.busy
                            onClicked: {root.removeId = modelData.id; root.removeTitle = modelData.title; confirmRemove.open()}
                        }
                    }
                }
            }
            EmptyState {anchors.centerIn: parent; visible: list.count === 0; icon: "qrc:/assets/icons/search.svg"; title: qsTr("Aucun contenu correspondant.")}
        }
        ListView {
            id: history
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight:180; visible: root.historyShown
            clip: true; spacing: 10; model: root.backend.importHistory
            ScrollBar.vertical: ScrollBar {}
            delegate: ColumnLayout {
                required property var modelData
                width: history.width
                Label {text: (modelData.title || qsTr("Import PGN local")) + " · " + modelData.date; font.bold: true}
                Label {text: controller.counted(qsTr("%1 partie(s) lue(s), %2 nouvelle(s).").arg(modelData.processed).arg(modelData.added)); font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                Label {text: modelData.file; Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale)}
                Label {text: modelData.sha256 ? "SHA-256 : " + modelData.sha256 : qsTr("Empreinte non enregistrée pour cet import local."); Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale)}
            }
            EmptyState {anchors.centerIn: parent; visible: history.count === 0; icon: "qrc:/assets/icons/file.svg"; title: qsTr("Aucun import PGN enregistré depuis cette version.")}
        }
        ProgressBar {Layout.fillWidth: true; visible: root.manager.busy; from: 0; to: Math.max(1,root.manager.total); value: root.manager.received; indeterminate: root.manager.total <= 0 || root.manager.received >= root.manager.total}
        RowLayout {
            Layout.fillWidth: true
            Label {text: root.backend.busy ? qsTr("Import : ") + root.backend.taskProgress + qsTr(" parties traitées…") : root.manager.status; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
            TButton {text: root.backend.resumableImport ? qsTr("Mettre en pause") : qsTr("Annuler"); visible: root.manager.busy || root.backend.busy; onClicked: root.manager.busy ? root.manager.cancel() : root.backend.cancelTask()}
        }
    }
}
    Native.FileDialog {
        id: archiveDialog; title: qsTr("Importer une grande base")
        nameFilters: [qsTr("Bases de parties (*.7z *.zip *.pgn *.zst *.gz *.bz2 *.xz)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.importFile(selectedFile.toString())
    }
    TDialog {
        id: confirmRemove; anchors.centerIn: parent; title: qsTr("Supprimer ") + root.removeTitle + " ?"
        width: Math.min(560, root.width-40); height: 205; modal: true; standardButtons: Dialog.Yes | Dialog.No
        contentItem: Label {wrapMode: Text.WordWrap; text: qsTr("Les fichiers téléchargés seront supprimés. Les parties importées et les réglages des profils seront conservés. Un profil dont le moteur est supprimé nécessitera un nouvel exécutable.")}
        onAccepted: root.manager.remove(root.removeId)
    }
}

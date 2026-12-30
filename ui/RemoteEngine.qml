// SPDX-License-Identifier: AGPL-3.0-or-later
// Un moteur qui tourne sur un autre ordinateur, joint par SSH.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    title: qsTr("Moteur d’un autre ordinateur"); modal: true; anchors.centerIn: parent
    width: Math.min(560, parent ? parent.width - 32 : 560)
    // Une adresse refusée laisse la fenêtre ouverte : la saisie n'est pas perdue.
    footer: Pane {
        padding: 12; topPadding: 8
        background: Rectangle { color: "transparent"; Rectangle { width: parent.width; height: 1; color: root.palette.mid; opacity: .7 } }
        contentItem: Flow {
            layoutDirection: Qt.RightToLeft; spacing: 8
            TButton { objectName: "remoteAdd"; text: qsTr("Ajouter"); accent: true; enabled: host.text.trim().length > 0
                      onClicked: if (root.backend.addRemoteEngine(host.text, command.text, threads.value, hash.value)) root.close() }
            TButton { text: qsTr("Annuler"); onClicked: root.close() }
        }
    }
    ColumnLayout {
        anchors.left: parent.left; anchors.right: parent.right; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: qsTr("L’autre ordinateur calcule, celui-ci affiche. Il doit accepter les connexions SSH et connaître votre clé : « ssh nom@adresse » doit s’ouvrir sans demander de mot de passe.")
        }
        Label { text: qsTr("Ordinateur"); color: palette.placeholderText }
        TTextField { id: host; objectName: "remoteHost"; Layout.fillWidth: true; placeholderText: "nom@192.168.1.20" }
        Label { text: qsTr("Moteur sur cet ordinateur"); color: palette.placeholderText }
        TTextField { id: command; objectName: "remoteCommand"; Layout.fillWidth: true; placeholderText: "stockfish" }
        Flow {
            Layout.fillWidth: true; spacing: 8
            Label { text: qsTr("Cœurs"); height: threads.height; verticalAlignment: Text.AlignVCenter }
            TSpinBox { id: threads; objectName: "remoteThreads"; from: 1; to: 1024; value: 4; editable: true }
            Label { text: qsTr("Mémoire (Mio)"); height: threads.height; verticalAlignment: Text.AlignVCenter }
            TSpinBox { id: hash; objectName: "remoteHash"; from: 16; to: 4096; stepSize: 256; value: 1024; editable: true }
        }
    }
}

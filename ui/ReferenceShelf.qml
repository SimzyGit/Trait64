// SPDX-License-Identifier: AGPL-3.0-or-later
// Le rayon « Bases de référence » : les diffusions de Lichess et les tournois français, tenus à
// jour sans doublon, et l'import d'un fichier qu'on a déjà.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

ScrollView {
    id: root
    required property var backend
    readonly property var ref: backend.reference
    property string importKind: "elite"
    objectName: "referenceShelf"
    contentWidth: availableWidth; clip: true
    ColumnLayout {
        width: root.availableWidth; spacing: 10
        Label { text: qsTr("Diffusions Lichess"); font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Les rondes terminées des tournois retransmis sur Lichess (licence CC BY-SA 4.0), ajoutées sans doublon à la base « Référence — diffusions Lichess ». Seules les nouvelles rondes sont téléchargées.")
        }
        Label {
            objectName: "referenceLast"; Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: (root.ref.last > 0
                   ? qsTr("Dernière mise à jour : %1").arg(new Date(root.ref.last).toLocaleString(Qt.locale(controller.preferences.language === "auto" ? "" : controller.preferences.language), Locale.ShortFormat))
                   : qsTr("Jamais mise à jour."))
                  + (root.ref.status ? " · " + root.ref.status : "")
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TButton {
                objectName: "updateReference"; accent: true
                text: root.ref.running ? qsTr("Mise à jour…") : qsTr("Mettre à jour maintenant")
                enabled: !root.ref.running && !root.backend.busy
                onClicked: root.backend.updateReference()
            }
            TCheckBox {
                text: qsTr("Au démarrage"); checked: !!root.ref.atStartup
                onToggled: root.backend.setReferenceAtStartup(checked)
            }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: palette.mid; opacity: .4 }
        // La base FFE : tous les tournois français retransmis, réunis dans une seule base.
        Label { text: qsTr("Base FFE"); font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Toutes les parties des tournois français retransmis sur Lichess — championnats de France, Top 12, Top Jeunes, Coupe de France, Nationale 1, opens en France — réunies dans la base « FFE — tournois français », sans doublon. La FFE ne publie pas elle-même ses parties en PGN.")
        }
        Label {
            objectName: "ffeStatus"; Layout.fillWidth: true; wrapMode: Text.WordWrap
            visible: text !== ""
            text: (root.ref.ffeTours > 0 ? controller.counted(qsTr("%1 tournoi(s) terminé(s) déjà dans la base.").arg(root.ref.ffeTours)) : "")
                  + (root.ref.ffeStatus ? (root.ref.ffeTours > 0 ? " · " : "") + root.ref.ffeStatus : "")
        }
        TButton {
            objectName: "updateFfe"; accent: true
            text: root.ref.ffeRunning ? qsTr("Téléchargement…") : qsTr("Télécharger les parties de la FFE")
            enabled: !root.ref.ffeRunning && !root.backend.busy
            onClicked: root.backend.updateFfe()
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: palette.mid; opacity: .4 }
        Label { text: qsTr("Un fichier déjà téléchargé"); font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("La base élite de Lichess et TWIC s’installent d’un clic dans « Grandes bases ». Si vous avez déjà leur fichier, importez-le ici : il rejoint sa base de référence sans doublon.")
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TButton { objectName: "importElite"; text: qsTr("Importer la base élite…"); enabled: !root.backend.busy; onClicked: { root.importKind = "elite"; file.open() } }
            TButton { text: qsTr("Importer TWIC…"); enabled: !root.backend.busy; onClicked: { root.importKind = "twic"; file.open() } }
        }
    }
    Native.FileDialog {
        id: file; title: qsTr("Fichier PGN à importer")
        nameFilters: [qsTr("Parties (*.pgn *.zip *.gz *.zst *.bz2 *.xz)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.importReferenceFile(selectedFile.toString(), root.importKind)
    }
}

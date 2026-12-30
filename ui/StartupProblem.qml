// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qui s'affiche quand Trait64 ne peut pas s'ouvrir, au lieu de se fermer sans un mot. Rien
// ici ne dépend du reste de l'interface : elle n'est pas chargée.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "Spoken.js" as Spoken
ApplicationWindow {
    id: root
    required property var startup
    readonly property bool space: startup.kind === "space"
    readonly property bool running: startup.kind === "running"
    width: 560; height: body.implicitHeight + 48; minimumWidth: 360; visible: true
    title: "Trait64"
    color: "#1b1e24"
    component Choice: Button { Accessible.name:Spoken.inside(contentItem)
        id: choice
        property bool main: false
        padding: 10; leftPadding: 16; rightPadding: 16
        contentItem: Text { text: choice.text; color: choice.main ? "#171b21" : "#e8eaed"; font.pixelSize: 14; font.weight: Font.Medium; horizontalAlignment: Text.AlignHCenter }
        background: Rectangle { radius: 8; color: choice.main ? "#d9a94e" : "#2b3038"; opacity: choice.down ? .8 : 1; border.width: choice.activeFocus ? 2 : 0; border.color: "#e8eaed" }
    }
    ColumnLayout {
        id: body
        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top; anchors.margins: 24
        spacing: 14
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#e8eaed"; font.pixelSize: 19; font.weight: Font.DemiBold
            text: root.space ? qsTr("Le disque est plein") : root.running ? qsTr("Trait64 est encore ouvert") : qsTr("Trait64 n’a pas pu ouvrir votre bibliothèque")
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: "#c3c8d0"; font.pixelSize: 14; lineHeight: 1.25
            text: root.space ? qsTr("Trait64 a besoin d’un peu de place pour travailler. Vos parties sont intactes : libérez de l’espace, puis réessayez.")
                : root.running ? qsTr("Une autre fenêtre utilise ces bases, ou le lancement précédent finit de se fermer. Attendez un instant, puis réessayez.")
                : qsTr("Rien n’a été effacé. Le détail ci-dessous et le fichier journal.txt du dossier de données aident à comprendre.")
        }
        TextArea {
            Layout.fillWidth: true; visible: text.length > 0 && !root.space; text: root.startup.detail; readOnly: true; selectByMouse: true
            wrapMode: Text.Wrap; color: "#c3c8d0"; font.pixelSize: 12; padding: 10
            background: Rectangle { color: "#14161a"; radius: 8 }
        }
        Flow {
            Layout.fillWidth: true; spacing: 8
            Choice { objectName: "startupFree"; visible: root.space && root.startup.copies !== ""; text: qsTr("Effacer les anciennes sauvegardes automatiques (%1)").arg(root.startup.copies); onClicked: root.startup.freeSpace() }
            Choice { text: qsTr("Dossier des données"); onClicked: root.startup.openFolder() }
            Choice { objectName: "startupRetry"; main: true; focus: true; text: qsTr("Réessayer"); onClicked: root.startup.retry() }
        }
    }
}

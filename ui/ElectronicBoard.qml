// SPDX-License-Identifier: AGPL-3.0-or-later
// Relier un échiquier électronique : DGT, Chessnut ou Millennium.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    readonly property var link: backend.electronicBoard
    title: qsTr("Échiquier électronique")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(620, parent.width - 32); height: Math.min(560, parent.height - 32)
    onOpened: if (!link.connected) backend.searchElectronicBoards()
    ColumnLayout {
        anchors.fill: parent; spacing: 12
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; visible: !root.link.connected
            text: !root.link.serial && !root.link.bluetooth
                ? qsTr("Cette version de Trait64 est construite sans la liaison aux échiquiers électroniques.")
                : qsTr("Branchez l’échiquier, ou allumez son Bluetooth, puis choisissez-le ici. DGT et Millennium par USB, Chessnut et Millennium par Bluetooth.")
        }
        ListView {
            id: list; objectName: "electronicBoards"; visible: !root.link.connected
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
            model: root.link.devices || []; ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: row
                required property var modelData
                width: list.width; spacing: 8
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 0
                    Label {Layout.fillWidth: true; elide: Text.ElideRight; font.bold: true; text: row.modelData.name}
                    Label {Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.muted; text: row.modelData.detail}
                }
                TComboBox {id: kind; Layout.preferredWidth: 150 * root.p.uiScale; translateOptions: false; model: ["DGT", "Chessnut", "Millennium"]; currentIndex: row.modelData.kind}
                TButton {accent: true; text: qsTr("Relier"); onClicked: root.backend.connectElectronicBoard(row.modelData, kind.currentIndex)}
            }
            Label {
                anchors.centerIn: parent; visible: list.count === 0; color: root.p.muted
                text: root.link.searching ? qsTr("Recherche…") : qsTr("Aucun échiquier trouvé.")
            }
        }
        RowLayout {
            visible: !!root.link.connected; Layout.fillWidth: true; Layout.fillHeight: true; spacing: 16
            MiniBoard {
                Layout.preferredWidth: 260 * root.p.uiScale; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
                visible: !!root.link.fen; fen: root.link.fen || ""
            }
            ColumnLayout {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
                Label {
                    objectName: "electronicStatus"; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.bold: true
                    text: !root.link.ready ? qsTr("Relié. En attente de la position…")
                        : root.link.same ? qsTr("Le plateau et l’écran sont d’accord.") : qsTr("Remettez les pièces comme à l’écran.")
                }
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                    text: qsTr("Un coup joué sur le plateau se joue à l’écran, en partie comme en analyse. Au roque, déplacez le roi d’abord. Les coups de l’ordinateur s’allument sur les plateaux qui ont des diodes.")
                }
                TButton {text: qsTr("Couper la liaison"); onClicked: root.backend.disconnectElectronicBoard()}
            }
        }
        TButton {visible: !root.link.connected; enabled: !root.link.searching; text: qsTr("Chercher de nouveau"); onClicked: root.backend.searchElectronicBoards()}
    }
}

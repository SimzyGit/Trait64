// SPDX-License-Identifier: AGPL-3.0-or-later
// Les parties par correspondance d'un serveur Xfcc (ICCF…) : les relever, les ouvrir, répondre.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    readonly property var c: backend.correspondence
    property var reply: ({})
    signal shown()
    title: qsTr("Parties par correspondance")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(720, parent.width - 32); height: Math.min(640, parent.height - 32)
    onOpened: reply = backend.correspondenceMove()
    Connections {target: root.backend; function onCorrespondenceChanged() {root.reply = root.backend.correspondenceMove()}}
    function fetch() {root.backend.fetchCorrespondence(server.text, user.text, password.text); password.clear()}
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        GridLayout {
            columns: 2; Layout.fillWidth: true; columnSpacing: 10
            Label {text: qsTr("Serveur")}
            TTextField {id: server; objectName: "xfccServer"; Layout.fillWidth: true; text: root.c.server}
            Label {text: qsTr("Identifiant")}
            TTextField {id: user; objectName: "xfccUser"; Layout.fillWidth: true; text: root.c.user || ""}
            Label {text: qsTr("Mot de passe")}
            RowLayout {
                TTextField {id: password; objectName: "xfccPassword"; Layout.fillWidth: true; echoMode: TextInput.Password; placeholderText: qsTr("gardé le temps de la session seulement"); onAccepted: root.fetch()}
                TButton {objectName: "xfccFetch"; accent: true; enabled: !root.c.busy; text: root.c.busy ? qsTr("Un instant…") : qsTr("Relever"); onClicked: root.fetch()}
            }
        }
        // La réponse prête : le coup joué au bout de la partie ouverte. Rien ne part sans ce bouton.
        Rectangle {
            visible: !!root.reply.san; Layout.fillWidth: true; radius: 6; color: root.p.raised; implicitHeight: answer.implicitHeight + 20
            ColumnLayout {
                id: answer; anchors.fill: parent; anchors.margins: 10; spacing: 8
                Label {Layout.fillWidth: true; wrapMode: Text.WordWrap; font.bold: true; text: qsTr("Votre coup contre %1 : %2").arg(root.reply.opponent || "").arg(root.reply.text || "")}
                TTextField {id: note; objectName: "xfccNote"; Layout.fillWidth: true; maximumLength: 500; placeholderText: qsTr("Message pour l’adversaire (facultatif)")}
                RowLayout {
                    TCheckBox {id: draw; text: qsTr("Proposer nulle")}
                    Item {Layout.fillWidth: true}
                    TButton {objectName: "xfccSend"; accent: true; enabled: !root.c.busy; text: qsTr("Envoyer ce coup"); onClicked: {root.backend.sendCorrespondence(note.text, draw.checked); note.clear(); draw.checked = false}}
                }
            }
        }
        ListView {
            id: list; objectName: "xfccGames"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 4
            model: root.c.games; ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: list.width; height: 56 * root.p.uiScale
                Accessible.name: modelData.white + " – " + modelData.black
                onClicked: {root.backend.openCorrespondence(modelData.id); root.close(); root.shown()}
                background: Rectangle {radius: 4; color: row.hovered || row.visualFocus ? root.p.raised : root.palette.alternateBase}
                contentItem: RowLayout {
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 0
                        Label {Layout.fillWidth: true; elide: Text.ElideRight; font.bold: true; text: row.modelData.white + " – " + row.modelData.black}
                        Label {Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.muted
                               text: [row.modelData.event, row.modelData.drawOffered ? qsTr("nulle proposée") : "", row.modelData.message].filter(t => !!t).join(" · ")}
                    }
                    Label {
                        color: row.modelData.myTurn ? root.accent : root.p.muted; font.bold: row.modelData.myTurn
                        text: !row.modelData.ongoing ? qsTr("Terminée") : row.modelData.myTurn ? qsTr("À vous · %1 j %2 h").arg(row.modelData.days).arg(row.modelData.hours) : qsTr("À l’adversaire")
                    }
                }
            }
            Label {
                anchors.centerIn: parent; width: parent.width - 40; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; visible: list.count === 0; color: root.p.muted
                text: qsTr("Ouvrez une partie, jouez votre coup sur l’échiquier, puis revenez ici pour l’envoyer. L’ICCF limite l’aide des moteurs selon les tournois : vérifiez le règlement du vôtre.")
            }
        }
    }
}

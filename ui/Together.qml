// SPDX-License-Identifier: AGPL-3.0-or-later
// Analyser à plusieurs, chacun chez soi : on envoie l'invitation, l'autre la colle dans son
// Trait64, et l'échiquier suit les deux.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    readonly property var info: backend.together
    readonly property var p: backend.preferences
    readonly property var voice: backend.voiceCall.state
    property string offered: "" // une invitation scannée
    property var kept: ({})
    title: qsTr("Analyser à plusieurs")
    width: Math.min(540 * p.uiScale, parent.width - 24); height: Math.min((info.on ? 640 : 520) * p.uiScale, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    onAboutToShow: { kept = backend.togetherSettings(); name.text = kept.name || ""; relay.text = kept.relay || ""; if (offered) code.text = offered; offered = "" }
    ScrollView {
        id: page
        anchors.fill: parent; clip: true; contentWidth: availableWidth
        ColumnLayout {
            width: page.availableWidth - 8; spacing: 12
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: root.info.on
                    ? (root.info.here ? qsTr("Vos coups, vos variantes et vos commentaires apparaissent chez l’autre, et les siens ici. Les autres onglets restent chez vous.")
                                      : qsTr("L’analyse partagée attend dans son onglet : revenez-y pour continuer."))
                    : qsTr("Partagez l’étude ouverte avec un ami, un élève ou votre entraîneur, par Internet et sans compte. Les messages sont chiffrés : le relais qui les passe ne voit ni les coups ni les noms.")
            }
            ColumnLayout {
                visible: !root.info.on; Layout.fillWidth: true; spacing: 12
                TTextField { id: name; objectName: "togetherName"; Layout.fillWidth: true; maximumLength: 40; placeholderText: qsTr("Votre prénom, pour que l’autre sache qui joue") }
                TButton {
                    objectName: "togetherStart"; Layout.fillWidth: true; accent: true; text: qsTr("Inviter quelqu’un à voir cette étude")
                    onClicked: root.backend.startTogether("", name.text)
                }
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: palette.mid; opacity: .4 }
                Label { text: qsTr("Vous avez reçu une invitation ?"); font.weight: Font.DemiBold }
                TTextField { id: code; objectName: "togetherCode"; Layout.fillWidth: true; placeholderText: qsTr("Collez-la ici"); onAccepted: join.clicked() }
                TButton {
                    id: join; objectName: "togetherJoin"; text: qsTr("Rejoindre"); enabled: code.text.trim() !== ""
                    onClicked: { root.backend.startTogether(code.text, name.text); if (root.info.on) { code.clear(); root.close() } }
                }
                TCheckBox { id: advanced; text: qsTr("Utiliser mon propre relais"); checked: relay.text !== "" }
                TTextField {
                    id: relay; visible: advanced.checked; Layout.fillWidth: true; placeholderText: "https://ntfy.sh"
                    onEditingFinished: root.backend.setTogetherRelay(text)
                }
            }
            ColumnLayout {
                visible: !!root.info.on; Layout.fillWidth: true; spacing: 12
                Label { text: qsTr("L’invitation"); font.weight: Font.DemiBold }
                RowLayout {
                    Layout.fillWidth: true; spacing: 8
                    TTextField { id: shown; objectName: "togetherInvite"; Layout.fillWidth: true; readOnly: true; selectByMouse: true; text: root.info.code || "" }
                    TButton { text: qsTr("Copier"); accent: true; onClicked: { shown.selectAll(); shown.copy(); shown.deselect() } }
                }
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: qsTr("Envoyez-la par un message privé : qui la possède voit l’étude et peut la modifier.")
                }
                Image {
                    Layout.alignment: Qt.AlignHCenter; source: root.info.image || ""; smooth: false; fillMode: Image.PreserveAspectFit
                    Layout.preferredWidth: 180 * root.p.uiScale; Layout.preferredHeight: Layout.preferredWidth
                }
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                    TButton { objectName: "togetherPage"; text: qsTr("Inviter quelqu’un sans Trait64…"); onClicked: pageFile.open() }
                    TButton {
                        objectName: "togetherCall"; visible: Qt.platform.os !== "android"
                        accent: root.voice.stage === "ringing"
                        text: root.voice.stage === "ringing" ? qsTr("Répondre à %1").arg(root.voice.who) : root.voice.stage ? qsTr("Raccrocher") : qsTr("Parler")
                        onClicked: !root.voice.stage || root.voice.stage === "ringing" ? root.backend.callTogether() : root.backend.voiceCall.hangUp()
                    }
                    TCheckBox { visible: root.voice.stage === "talking"; text: qsTr("Couper mon micro"); checked: !!root.voice.muted; onToggled: root.backend.voiceCall.mute(checked) }
                }
                Label {
                    visible: text !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.voice.error ? root.p.caution : palette.placeholderText
                    text: root.voice.error || (root.voice.stage === "calling" ? qsTr("Appel en cours : l’autre doit ouvrir cette fenêtre et répondre.")
                        : root.voice.stage === "talking" ? qsTr("Vous vous entendez, directement d’un ordinateur à l’autre. Un casque évite l’écho.")
                        : Qt.platform.os === "android" ? "" : qsTr("La voix passe chiffrée d’un ordinateur à l’autre ; chacun voit alors l’adresse Internet de l’autre."))
                }
                Label {
                    objectName: "togetherState"; Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; font.weight: Font.DemiBold
                    color: root.info.error ? controller.preferences.bad : palette.text
                    text: root.info.error || (!root.info.linked ? qsTr("Connexion au relais…")
                        : (root.info.others || []).length ? qsTr("Avec %1").arg(root.info.others.join(", ")) : qsTr("En attente de l’autre…"))
                }
                TButton { objectName: "togetherStop"; text: qsTr("Arrêter le partage"); onClicked: root.backend.stopTogether() }
            }
        }
    }
    Native.FileDialog {
        id: pageFile; title: qsTr("Page d’invitation"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "html"
        nameFilters: [qsTr("Page web (*.html)")]
        onAccepted: root.backend.saveTogetherPage(selectedFile.toString())
    }
}

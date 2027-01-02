// SPDX-License-Identifier: AGPL-3.0-or-later
// L'incrustation pour le direct : une adresse à donner à OBS, et ce qu'elle montre.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var push: backend.broadcastPush.state
    readonly property bool on: backend.overlayUrl !== ""
    readonly property string address: {
        if (!on) return ""
        const hidden = [[board, "board"], [names, "names"], [clocks, "clocks"], [evaluation, "eval"]].filter(p => !p[0].checked).map(p => p[1] + "=0")
        return backend.overlayUrl + (hidden.length ? "?" + hidden.join("&") : "")
    }
    title: qsTr("Incrustation pour le direct")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close; width: Math.min(560, parent.width - 32)
    ColumnLayout {
        width: root.availableWidth; spacing: 12
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Dans OBS, ajoutez une « source navigateur » avec cette adresse, en 520 × 600. Elle suit l’échiquier affiché dans Trait64, sur fond transparent, et ne s’ouvre que depuis cet ordinateur.") }
        TCheckBox { objectName: "overlayOn"; text: qsTr("Diffuser l’échiquier"); checked: root.on; onToggled: root.backend.setOverlay(checked) }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 10; enabled: root.on
            TCheckBox { id: board; text: qsTr("Échiquier"); checked: true }
            TCheckBox { id: names; text: qsTr("Noms"); checked: true }
            TCheckBox { id: clocks; text: qsTr("Pendules"); checked: true }
            TCheckBox { id: evaluation; text: qsTr("Barre d’évaluation"); checked: true }
        }
        RowLayout {
            Layout.fillWidth: true; enabled: root.on
            TTextField { id: field; objectName: "overlayAddress"; Layout.fillWidth: true; readOnly: true; text: root.address; placeholderText: qsTr("L’adresse apparaît ici") }
            TButton { text: qsTr("Copier"); onClicked: { field.selectAll(); field.copy(); field.deselect() } }
            TButton { text: qsTr("Voir"); onClicked: controller.openLink(root.address) }
        }
        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: palette.mid; opacity: .4 }
        Label { text: qsTr("Diffuser cette partie sur Lichess"); font.weight: Font.DemiBold }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Pour l’organisateur d’un tournoi : créez la ronde sur lichess.org/broadcast, sans source, et collez son adresse. Chaque coup joué dans cet onglet y part aussitôt, avec votre jeton Lichess.")
        }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            TTextField { id: round; objectName: "broadcastRound"; Layout.fillWidth: true; enabled: !root.push.on; text: root.push.round || ""; placeholderText: "https://lichess.org/broadcast/…" }
            TButton { objectName: "broadcastStart"; text: root.push.on ? qsTr("Arrêter la diffusion") : qsTr("Diffuser"); accent: !root.push.on && round.text !== ""; enabled: root.push.on || round.text.trim() !== ""
                onClicked: root.push.on ? root.backend.broadcastPush.stop() : root.backend.startBroadcastPush(round.text) }
        }
        Label {
            visible: !!root.push.on; Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText; color: root.push.error ? root.backend.preferences.bad : palette.text
            text: root.push.error || (root.push.sent ? root.backend.counted(qsTr("En direct : %1 envoi(s).").arg(root.push.sent)) : qsTr("Premier envoi…"))
        }
    }
}

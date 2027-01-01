// SPDX-License-Identifier: AGPL-3.0-or-later
// Rattacher au profil un classement national : on cherche son nom à la FFE, ou son numéro de
// membre à l'US Chess, et on choisit sa fiche.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    property int profileIndex: -1
    property var national: ({})
    property string suggestion: ""
    property var players: []
    property string error: ""
    property bool searching: false
    readonly property bool french: federation.currentIndex === 0
    function line(player) { return [player.name, player.club, player.standard].filter(Boolean).join(" · ") }
    function search() { players = []; error = ""; searching = true; backend.searchNational(french ? "FFE" : "USCF", wanted.text || (french ? suggestion.replace(/,.*/, "") : "")) }
    spacing: 6
    onProfileIndexChanged: { players = []; error = "" }
    Connections { target: root.backend; function onNationalFound(players, error) { root.players = players; root.error = error; root.searching = false } }
    Label { text: qsTr("Elo national"); font.bold: true }
    RowLayout {
        visible: !!root.national.id; Layout.fillWidth: true; spacing: 8
        Label { text: (root.national.federation || "") + " · " + root.line(root.national); Layout.fillWidth: true; elide: Text.ElideRight }
        TButton { text: qsTr("Retirer"); flat: true; onClicked: root.backend.setNational(root.profileIndex, {}) }
    }
    RowLayout {
        Layout.fillWidth: true; spacing: 8
        TComboBox { id: federation; model: [qsTr("France (FFE)"), qsTr("États-Unis (USCF)")]; Layout.preferredWidth: 150; onActivated: { root.players = []; root.error = "" } }
        TTextField {
            id: wanted; objectName: "nationalQuery"; Layout.fillWidth: true; selectByMouse: true
            placeholderText: root.french ? root.suggestion || qsTr("Nom de famille") : qsTr("Numéro de membre")
            onAccepted: root.search()
        }
        TButton { text: qsTr("Chercher"); enabled: !root.searching && (wanted.text.trim().length > 1 || (root.french && root.suggestion.length > 1)); onClicked: root.search() }
    }
    Label { visible: root.error !== ""; text: root.error; color: palette.placeholderText; Layout.fillWidth: true; wrapMode: Text.WordWrap }
    Rows {
        model: root.players.slice(0, 12)
        TButton {
            required property var modelData
            Layout.fillWidth: true; text: root.line(modelData)
            onClicked: { root.backend.setNational(root.profileIndex, modelData); root.players = [] }
        }
    }
}

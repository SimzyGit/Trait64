// SPDX-License-Identifier: AGPL-3.0-or-later
// La prochaine ronde : quand, contre qui, avec quelle couleur. L'accueil et le widget du
// téléphone la rappellent ; la date passée, elle s'efface d'elle-même.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    readonly property var kept: backend.preferences.nextRound || ({})
    readonly property date when: new Date(Date.now() + day.value * 864e5)
    signal prepareRequested()
    title: qsTr("Ma prochaine ronde")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(460, parent.width - 24)
    onAboutToShow: {
        const at = kept.when ? new Date(kept.when) : null, midnight = date => new Date(date).setHours(12, 0, 0, 0)
        event.text = kept.event || ""; opponent.text = kept.opponent || ""; round.value = kept.round || 1
        colour.currentIndex = kept.colour === "white" ? 1 : kept.colour === "black" ? 2 : 0
        day.value = at ? Math.max(0, Math.round((midnight(at) - midnight(new Date())) / 864e5)) : 1
        hour.value = at ? at.getHours() * 60 + at.getMinutes() : 14 * 60
    }
    function save() {
        const at = new Date(when); at.setHours(0, hour.value, 0, 0)
        backend.setPreference("nextRound", {event: event.text, opponent: opponent.text, round: round.value,
            colour: ["", "white", "black"][colour.currentIndex], when: Qt.formatDateTime(at, "yyyy-MM-ddTHH:mm")})
        backend.updateWidget()
    }
    readonly property var watch: backend.pairingWatch
    Connections { target: root.backend; function onRoundPaired() { if (root.opened) root.aboutToShow() } }
    GridLayout {
        anchors.fill: parent; columns: 2; columnSpacing: 12; rowSpacing: 8
        Label { text: qsTr("Jour") }
        TSpinBox { id: day; objectName: "roundDay"; Layout.fillWidth: true; from: 0; to: 365
            textFromValue: v => v === 0 ? qsTr("Aujourd’hui") : new Date(Date.now() + v * 864e5).toLocaleDateString(Qt.locale(root.backend.preferences.language), "ddd d MMMM"); valueFromText: t => value }
        Label { text: qsTr("Heure") }
        TSpinBox { id: hour; Layout.fillWidth: true; from: 0; to: 1435; stepSize: 15; textFromValue: v => Math.floor(v / 60) + ":" + String(v % 60).padStart(2, "0")
            valueFromText: t => { const parts = t.split(":"); return (parseInt(parts[0]) || 0) * 60 + (parseInt(parts[1]) || 0) } }
        Label { text: qsTr("Ronde") }
        TSpinBox { id: round; Layout.fillWidth: true; from: 1; to: 30 }
        Label { text: qsTr("Adversaire") }
        TTextField { id: opponent; objectName: "roundOpponent"; Layout.fillWidth: true; placeholderText: qsTr("Nom (facultatif)") }
        Label { text: qsTr("Couleur") }
        TComboBox { id: colour; Layout.fillWidth: true; model: [qsTr("Inconnue"), qsTr("Blancs"), qsTr("Noirs")] }
        Label { text: qsTr("Tournoi") }
        TTextField { id: event; Layout.fillWidth: true; placeholderText: qsTr("Nom (facultatif)") }
        Label { Layout.columnSpan: 2; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: wrong.length ? root.backend.preferences.bad : palette.placeholderText
            property string wrong: ""
            id: watchText
            text: wrong || root.watch.error || (root.watch.url ? (root.watch.round ? qsTr("Appariements suivis : ronde %1 lue.").arg(root.watch.round) : qsTr("Appariements suivis : rien de publié encore."))
                : qsTr("Sur chess-results.com, l’adresse de votre fiche suffit : vous serez prévenu dès que votre adversaire est connu, tant que Trait64 est ouvert.")) }
        TTextField { id: address; objectName: "pairingAddress"; visible: !root.watch.url; Layout.columnSpan: 2; Layout.fillWidth: true; placeholderText: "https://chess-results.com/tnr….aspx?…&snr=12" }
        TButton { objectName: "pairingWatch"; Layout.columnSpan: 2; visible: !!root.watch.url || address.text.trim().length > 0
            text: root.watch.url ? qsTr("Arrêter le suivi") : qsTr("Suivre mes appariements")
            onClicked: { if (root.watch.url) root.backend.stopWatchingPairings(); else watchText.wrong = root.backend.watchPairings(address.text) } }
        Flow {
            Layout.columnSpan: 2; Layout.fillWidth: true; spacing: 8
            TButton { objectName: "roundSave"; accent: true; text: qsTr("Enregistrer"); onClicked: { root.save(); root.close() } }
            TButton { text: qsTr("Préparer l’adversaire"); enabled: opponent.text.trim().length > 0; onClicked: { root.save(); root.close(); root.prepareRequested() } }
            TButton { visible: !!root.kept.when; text: qsTr("Effacer"); onClicked: { root.backend.setPreference("nextRound", {}); root.backend.updateWidget(); root.close() } }
        }
    }
}

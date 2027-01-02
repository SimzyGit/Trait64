// SPDX-License-Identifier: AGPL-3.0-or-later
// La ligue : le classement, la ronde du jour, et le bouton qui la joue.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var league: backend.league
    readonly property var prefs: backend.preferences
    readonly property real ui: prefs.uiScale
    readonly property bool member: !!league.players
    readonly property bool finished: member && league.round >= league.rounds
    readonly property var table: league.players ? backend.leagueTable() : []
    readonly property var pairs: league.players ? backend.leaguePairs() : []
    readonly property var mine: pairs.find(p => league.players[p.white].me || league.players[p.black].me)
    readonly property bool white: !!mine && !!league.players[mine.white].me
    readonly property var rival: mine ? league.players[white ? mine.black : mine.white] : null
    readonly property var cadences: [{m: 0, i: 0}, {m: 3, i: 2}, {m: 5, i: 3}, {m: 10, i: 5}, {m: 15, i: 10}, {m: 30, i: 0}]
    signal started()
    function points(value) { return (Math.floor(value) || value % 1 === 0 ? Math.floor(value) : "") + (value % 1 ? "½" : "") }
    function name(player) { return player.me ? qsTr("Vous") : player.name }
    title: member ? qsTr("Ligue, saison %1").arg(league.season) : qsTr("Ligue")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(620, parent.width - 32); height: Math.min(member ? 720 : implicitHeight, parent.height - 32)
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        // L'entrée : un niveau de départ, et neuf rivaux autour.
        Label { visible: !root.member; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Neuf rivaux inventés, à peu près de votre force, et neuf rondes. Vous jouez la vôtre quand vous voulez ; les autres résultats tombent en même temps. Les deux premiers montent, les deux derniers descendent.") }
        RowLayout {
            visible: !root.member; spacing: 10
            Label { text: qsTr("Votre niveau") }
            TSpinBox { id: level; objectName: "leagueLevel"; from: 400; to: 2900; stepSize: 50; editable: true; value: root.prefs.playElo > 0 ? root.prefs.playElo : 1500 }
            Label { text: qsTr("Elo"); color: root.prefs.muted }
        }
        TButton { objectName: "leagueStart"; visible: !root.member; Layout.fillWidth: true; accent: true; text: qsTr("Entrer dans la ligue"); onClicked: root.backend.startLeague(level.value) }
        // La prochaine partie.
        Rectangle {
            visible: root.member; Layout.fillWidth: true; implicitHeight: next.implicitHeight + 24; radius: 12; color: root.prefs.raised
            ColumnLayout {
                id: next
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 14 }
                spacing: 8
                Label {
                    objectName: "leagueNext"; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold; font.pixelSize: Math.round(15 * root.ui)
                    text: root.finished ? qsTr("La saison est finie : %1e sur %2.").arg(root.table.findIndex(p => p.me) + 1).arg(root.table.length)
                                        : root.rival ? qsTr("Ronde %1 sur %2 : %3 (%4)").arg(root.league.round + 1).arg(root.league.rounds).arg(root.rival.name).arg(Math.round(root.rival.elo)) : ""
                }
                Label { visible: !root.finished; text: root.white ? qsTr("Vous avez les Blancs.") : qsTr("Vous avez les Noirs."); color: root.prefs.muted }
                Flow {
                    Layout.fillWidth: true; visible: !root.finished; spacing: 8
                    TComboBox { id: cadence; objectName: "leagueClock"; currentIndex: 3; translateOptions: false; model: root.cadences.map(c => c.m ? c.m + " + " + c.i : qsTr("Sans pendule")) }
                    TButton {
                        objectName: "leaguePlay"; accent: true; text: qsTr("Jouer la ronde"); enabled: !!root.prefs.enginePath && !root.backend.state.playing && !root.backend.state.training
                        onClicked: { const c = root.cadences[cadence.currentIndex]; root.backend.playLeagueRound(c.m, c.i); root.close(); root.started() }
                    }
                }
                TButton { objectName: "leagueNextSeason"; visible: root.finished; accent: true; text: qsTr("Saison suivante"); onClicked: root.backend.nextLeagueSeason() }
            }
        }
        Label { visible: root.member && !root.prefs.enginePath; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.muted; text: qsTr("Aucun moteur trouvé : installez-en un pour jouer contre l’ordinateur.") }
        ListView {
            objectName: "leagueTable"; visible: root.member; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.table
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                required property var modelData
                required property int index
                width: ListView.view.width; height: 34 * root.ui
                color: modelData.me ? Qt.alpha(root.prefs.accentColor, .16) : "transparent"; radius: 8
                // Un filet de couleur dit qui monte et qui descend.
                Rectangle { width: 3; height: parent.height - 8; y: 4; radius: 1; color: parent.index < 2 ? "#3f9a5a" : parent.index >= root.table.length - 2 ? controller.preferences.bad : "transparent" }
                RowLayout {
                    anchors { fill: parent; leftMargin: 12; rightMargin: 14 }
                    spacing: 10
                    Label { text: index + 1; color: root.prefs.muted; Layout.preferredWidth: 22 * root.ui }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: root.name(modelData); font.weight: modelData.me ? Font.DemiBold : Font.Normal }
                    Label { text: Math.round(modelData.elo); color: root.prefs.muted }
                    Label { text: root.points(modelData.points); font.weight: Font.DemiBold; horizontalAlignment: Text.AlignRight; Layout.preferredWidth: 34 * root.ui }
                }
            }
        }
        Label {
            visible: root.member && (root.league.last || []).length > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.muted; font.pixelSize: Math.round(12 * root.ui)
            text: qsTr("Dernière ronde : %1").arg((root.league.last || []).filter(g => !g.mine).map(g => g.white + " " + (g.score === 1 ? "1-0" : g.score === 0 ? "0-1" : "½-½") + " " + g.black).join(" · "))
        }
        Label {
            visible: root.member && (root.league.history || []).length > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.muted; font.pixelSize: Math.round(12 * root.ui)
            text: qsTr("Saisons passées : %1").arg((root.league.history || []).slice(-6).map(h => h.rank + (h.step > 0 ? " ↑" : h.step < 0 ? " ↓" : "") + " (" + h.elo + ")").join(" · "))
        }
        TButton { visible: root.member; flat: true; text: leaving ? qsTr("Quitter pour de bon ?") : qsTr("Quitter la ligue"); property bool leaving: false; onClicked: { if (leaving) root.backend.leaveLeague(); leaving = !leaving } }
        Item { visible: !root.member; Layout.fillHeight: true }
    }
}

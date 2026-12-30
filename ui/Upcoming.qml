// SPDX-License-Identifier: AGPL-3.0-or-later
// Les tournois à venir d'une fédération. Un clic ouvre la fiche officielle, avec la cadence,
// l'arbitre et le moyen de s'inscrire.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    readonly property real ui: p.uiScale
    readonly property var info: backend.upcoming
    readonly property var countries: backend.federations()
    readonly property var rows: (info.rows || []).filter(t => {
        const words = filter.text.trim().toLowerCase()
        const kind = ["", "slow", "rapid", "blitz"][cadence.currentIndex]
        return (!words || (t.name + " " + t.city).toLowerCase().includes(words))
            && (!kind || (kind === "slow" ? t.cadence === "" : t.cadence === kind)) && (teams.checked || !t.team)
    })
    function day(date) { return new Date(date).toLocaleDateString(Qt.locale(uiLanguage), "d MMM") }
    title: qsTr("Tournois à venir")
    width: Math.min(760 * ui, parent.width - 32); height: Math.min(700 * ui, parent.height - 32)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    onOpened: {
        const home = backend.homeFederation()
        country.currentIndex = Math.max(0, countries.findIndex(c => c.code === home))
        backend.fetchTournaments(countries[country.currentIndex].code)
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 8
        Flow {
            Layout.fillWidth: true; spacing: 8
            TComboBox {
                id: country; objectName: "tournamentCountry"; width: Math.min(parent.width, 240 * root.ui); model: root.countries; textRole: "name"
                onActivated: root.backend.fetchTournaments(root.countries[currentIndex].code)
            }
            TTextField { id: filter; objectName: "tournamentFilter"; width: Math.min(parent.width, 220 * root.ui); placeholderText: qsTr("Ville ou nom du tournoi") }
            TComboBox { id: cadence; width: 150 * root.ui; model: [qsTr("Toutes cadences"), qsTr("Cadence lente"), qsTr("Rapide"), qsTr("Blitz")] }
            TCheckBox { id: teams; text: qsTr("Par équipes"); checked: true }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.info.error ? controller.preferences.bad : palette.placeholderText
            text: root.info.error || (root.info.running ? qsTr("Lecture de la liste…")
                : controller.counted(qsTr("%1 tournoi(s) déclaré(s) à la FIDE. Les organisateurs les déclarent souvent quelques semaines avant : revenez-y.").arg(root.rows.length)))
        }
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: running; running: !!root.info.running }
        ListView {
            id: list; objectName: "tournamentList"
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.rows; reuseItems: true
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width
                onClicked: Qt.openUrlExternally("https://ratings.fide.com/tournament_information.phtml?event=" + modelData.id)
                contentItem: RowLayout {
                    spacing: 12
                    ColumnLayout {
                        Layout.preferredWidth: 78 * root.ui; Layout.maximumWidth: 78 * root.ui; spacing: 0
                        Label { text: root.day(row.modelData.from); font.bold: true }
                        Label { visible: row.modelData.days > 1; text: "→ " + root.day(row.modelData.to); color: palette.placeholderText }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 0
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: row.modelData.name }
                        Label {
                            Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; color: palette.placeholderText
                            text: [row.modelData.city, row.modelData.cadence === "blitz" ? qsTr("Blitz") : row.modelData.cadence === "rapid" ? qsTr("Rapide") : "",
                                   row.modelData.team ? qsTr("Par équipes") : ""].filter(Boolean).join(" · ")
                        }
                    }
                    TButton {
                        text: qsTr("Agenda"); flat: true; Accessible.name: qsTr("Ajouter ce tournoi à l’agenda")
                        onClicked: { calendar.tournament = row.modelData; calendar.open() }
                    }
                }
            }
        }
    }
    Native.FileDialog {
        id: calendar; property var tournament: ({})
        title: qsTr("Ajouter ce tournoi à l’agenda"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "ics"
        nameFilters: [qsTr("Agenda (*.ics)")]
        onAccepted: root.backend.saveTournament(tournament, selectedFile.toString())
    }
}

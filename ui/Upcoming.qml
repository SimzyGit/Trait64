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
    readonly property var kept: backend.myTournaments
    readonly property bool mine: tabs.currentIndex === 1
    readonly property var keptIds: kept.map(t => t.id)
    // Ce que coûtent les tournois de la saison en cours, de septembre à août.
    readonly property var season: {
        const now = new Date(), year = now.getMonth() >= 8 ? now.getFullYear() : now.getFullYear() - 1
        const rows = kept.filter(t => { const d = new Date(t.from); return d >= new Date(year, 8, 1) && d < new Date(year + 1, 8, 1) })
        return {name: year + "-" + (year + 1), count: rows.length, cost: rows.reduce((sum, t) => sum + t.entry + t.travel + t.lodging, 0)}
    }
    readonly property var rows: mine ? kept : (info.rows || []).filter(t => {
        const words = filter.text.trim().toLowerCase()
        const kind = ["", "slow", "rapid", "blitz"][cadence.currentIndex]
        return (!words || (t.name + " " + t.city).toLowerCase().includes(words))
            && (!kind || (kind === "slow" ? t.cadence === "" : t.cadence === kind)) && (teams.checked || !t.team)
    })
    // Le prochain des miens : celui que l'accueil compte à rebours.
    readonly property var next: kept.filter(t => new Date(t.to) >= new Date(new Date().setHours(0, 0, 0, 0))).sort((a, b) => new Date(a.from) - new Date(b.from))[0] || null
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
        TTabBar {
            id: tabs; Layout.fillWidth: true
            TTabButton { text: qsTr("Déclarés à la FIDE") }
            TTabButton { objectName: "myTournaments"; text: qsTr("Les miens") + (root.kept.length ? " · " + root.kept.length : "") }
        }
        Flow {
            visible: root.mine; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TButton { objectName: "addTournament"; text: qsTr("Ajouter un tournoi…"); onClicked: plan.edit({}) }
            TButton { objectName: "travelFile"; text: qsTr("Dossier à emporter…"); onClicked: travel_.prepare(root.next || {}) }
        }
        Flow {
            visible: !root.mine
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
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: !root.mine && root.info.error ? controller.preferences.bad : palette.placeholderText
            text: root.mine ? (root.kept.length ? controller.counted(qsTr("Saison %1 : %2 tournoi(s), %3 de frais prévus.").arg(root.season.name).arg(root.season.count).arg(root.season.cost))
                                                : qsTr("Gardez un tournoi de la liste, ou ajoutez le vôtre : dates, inscription et frais restent ici."))
                : root.info.error || (root.info.running ? qsTr("Lecture de la liste…")
                : controller.counted(qsTr("%1 tournoi(s) déclaré(s) à la FIDE. Les organisateurs les déclarent souvent quelques semaines avant : revenez-y.").arg(root.rows.length)))
        }
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: running; running: !root.mine && !!root.info.running }
        ListView {
            id: list; objectName: "tournamentList"
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.rows; reuseItems: true
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width
                opacity: root.mine && new Date(modelData.to) < new Date(new Date().setHours(0, 0, 0, 0)) ? .55 : 1
                onClicked: root.mine ? plan.edit(modelData) : controller.openLink("https://ratings.fide.com/tournament_information.phtml?event=" + modelData.id)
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
                                   row.modelData.team ? qsTr("Par équipes") : "", root.mine ? (row.modelData.registered ? qsTr("inscrit") : qsTr("pas encore inscrit")) : "",
                                   root.mine && row.modelData.entry + row.modelData.travel + row.modelData.lodging > 0 ? qsTr("%1 de frais").arg(row.modelData.entry + row.modelData.travel + row.modelData.lodging) : ""].filter(Boolean).join(" · ")
                        }
                    }
                    TButton {
                        readonly property bool known: root.keptIds.includes(row.modelData.id)
                        visible: !root.mine; text: known ? qsTr("Gardé") : qsTr("Garder"); flat: true; enabled: !known
                        onClicked: root.backend.keepTournament(row.modelData)
                    }
                    TButton {
                        text: qsTr("Agenda"); flat: true; Accessible.name: qsTr("Ajouter ce tournoi à l’agenda")
                        onClicked: { calendar.tournament = row.modelData; calendar.open() }
                    }
                }
            }
        }
    }
    TravelFile { id: travel_; objectName: "travelDialog"; parent: Overlay.overlay; backend: root.backend }
    TDialog {
        id: plan; objectName: "tournamentPlan"; property var kept: ({})
        function edit(tournament) {
            kept = tournament
            const start = tournament.from ? new Date(tournament.from) : new Date(), end = tournament.to ? new Date(tournament.to) : start
            planName.text = tournament.name || ""; planCity.text = tournament.city || ""
            planFrom.text = Qt.formatDate(start, "yyyy-MM-dd"); planTo.text = Qt.formatDate(end, "yyyy-MM-dd")
            registered.checked = !!tournament.registered; entry.value = tournament.entry || 0; travel.value = tournament.travel || 0; lodging.value = tournament.lodging || 0
            open()
        }
        function day(text) { const m = text.match(/^(\d{4})-(\d\d?)-(\d\d?)$/); return m ? new Date(m[1], m[2] - 1, m[3], 12) : null }
        readonly property bool ready: planName.text.trim().length > 0 && !!day(planFrom.text)
        parent: Overlay.overlay; anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
        title: kept.id ? qsTr("Ce tournoi") : qsTr("Ajouter un tournoi"); width: Math.min(460, parent.width - 24)
        GridLayout {
            width: parent.width; columns: 2; columnSpacing: 12; rowSpacing: 8
            Label { text: qsTr("Nom") }
            TTextField { id: planName; objectName: "planName"; Layout.fillWidth: true }
            Label { text: qsTr("Ville") }
            TTextField { id: planCity; Layout.fillWidth: true }
            Label { text: qsTr("Du") }
            TTextField { id: planFrom; Layout.fillWidth: true; placeholderText: "2027-04-12" }
            Label { text: qsTr("Au") }
            TTextField { id: planTo; Layout.fillWidth: true; placeholderText: "2027-04-18" }
            Label { text: qsTr("Inscription") }
            TSpinBox { id: entry; Layout.fillWidth: true; from: 0; to: 100000; stepSize: 5; editable: true }
            Label { text: qsTr("Voyage") }
            TSpinBox { id: travel; Layout.fillWidth: true; from: 0; to: 100000; stepSize: 5; editable: true }
            Label { text: qsTr("Logement") }
            TSpinBox { id: lodging; Layout.fillWidth: true; from: 0; to: 100000; stepSize: 5; editable: true }
            TCheckBox { id: registered; Layout.columnSpan: 2; text: qsTr("Inscription faite") }
            Flow {
                Layout.columnSpan: 2; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                TButton {
                    objectName: "planKeep"; accent: true; text: qsTr("Enregistrer"); enabled: plan.ready
                    onClicked: {
                        root.backend.keepTournament({id: plan.kept.id || "", name: planName.text, city: planCity.text, from: plan.day(planFrom.text), to: plan.day(planTo.text) || plan.day(planFrom.text),
                            cadence: plan.kept.cadence || "", registered: registered.checked, entry: entry.value, travel: travel.value, lodging: lodging.value})
                        plan.close()
                    }
                }
                TButton { visible: !!plan.kept.id; text: qsTr("Dossier à emporter…"); onClicked: { plan.close(); travel_.prepare(plan.kept) } }
                TButton {
                    objectName: "planCountdown"; visible: !!plan.kept.id && new Date(plan.kept.from) > new Date(); text: qsTr("M’y préparer")
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Un compte à rebours sur l’accueil et un programme jour par jour jusqu’à la première ronde.")
                    onClicked: {
                        const old = root.p.programme || {}
                        root.backend.setPreference("programme", {event: plan.kept.name.slice(0, 120), start: Qt.formatDate(new Date(), "yyyy-MM-dd"), date: Qt.formatDate(new Date(plan.kept.from), "yyyy-MM-dd"),
                                                                 rhythm: old.rhythm || 5, minutes: old.minutes || 30, done: []})
                        root.backend.message(qsTr("Le programme jusqu’à « %1 » est sur l’accueil.").arg(plan.kept.name), false); plan.close()
                    }
                }
                TButton { visible: !!plan.kept.id; text: qsTr("Retirer"); onClicked: { root.backend.dropTournament(plan.kept.id); plan.close() } }
                TButton { visible: /^[0-9]+$/.test(plan.kept.id || ""); text: qsTr("Fiche officielle"); onClicked: controller.openLink("https://ratings.fide.com/tournament_information.phtml?event=" + plan.kept.id) }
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

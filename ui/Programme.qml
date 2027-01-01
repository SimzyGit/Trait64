// SPDX-License-Identifier: AGPL-3.0-or-later
// Le programme jusqu'au tournoi : chaque semaine a son dosage, et chaque jour ses séances.
// Loin de l'échéance, le calcul et les points faibles ; ensuite les finales et le répertoire ;
// la dernière semaine, on révise sans rien apprendre de neuf, et la veille on se repose.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    property var plan // DayPlan : les mêmes exercices que le programme du jour
    readonly property var p: backend.preferences
    readonly property var goal: p.programme || ({})
    readonly property bool planned: !!goal.date && left >= 0
    readonly property int left: goal.date ? Math.round((new Date(goal.date + "T12:00") - noon()) / 864e5) : -1
    readonly property var days: planned ? schedule() : []
    title: qsTr("Préparer un tournoi")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(620, parent.width - 32); height: Math.min(660, parent.height - 32)

    function noon() { const d = new Date(); d.setHours(12, 0, 0, 0); return d }
    function iso(date) { return date.getFullYear() + "-" + String(date.getMonth() + 1).padStart(2, "0") + "-" + String(date.getDate()).padStart(2, "0") }
    readonly property var works: ({
        weak: {name: qsTr("Point faible"), run: () => { const w = plan.weak; backend.startPuzzle(w ? w.tag : "", "") }},
        puzzles: {name: qsTr("Puzzles variés"), run: () => backend.startPuzzle("", "")},
        mistakes: {name: qsTr("Vos erreurs"), run: () => backend.startPuzzle("", "mine")},
        endgames: {name: qsTr("Finales"), run: () => plan.tool("endgames")},
        openings: {name: qsTr("Répertoire"), run: () => plan.tool("repertoires")},
        sprint: {name: qsTr("Répertoire contre la montre"), run: () => plan.tool("repertoires")},
        mind: {name: qsTr("Calcul de tête"), run: () => plan.tool("mind")},
        play: {name: qsTr("Une partie à votre cadence"), run: () => plan.tool("play")},
        review: {name: qsTr("Bilan d’une partie"), run: () => plan.tool("review")},
        rest: {name: qsTr("Repos"), run: null}})
    // Le dosage selon ce qui reste : [jours restants au plus, suite des séances].
    readonly property var phases: [
        [1, ["rest"]],
        [7, ["openings", "puzzles", "sprint", "mistakes", "openings", "puzzles"]],
        [21, ["openings", "endgames", "weak", "play", "review", "sprint", "mistakes"]],
        [400, ["weak", "puzzles", "mind", "endgames", "play", "review", "openings"]]]
    function schedule() {
        const out = [], start = new Date(goal.start + "T12:00"), total = Math.round((new Date(goal.date + "T12:00") - start) / 864e5)
        let session = 0
        for (let day = 0; day < total; ++day) {
            const date = new Date(start); date.setDate(start.getDate() + day)
            const remaining = total - day, suite = phases.find(x => remaining <= x[0])[1]
            // Les jours de repos se répartissent sur la semaine, selon le rythme choisi.
            const works = remaining > 1 && Math.floor((day + 1) * goal.rhythm / 7) === Math.floor(day * goal.rhythm / 7) ? ["rest"]
                : goal.minutes >= 40 && remaining > 1 ? [suite[session % suite.length], suite[(session + 3) % suite.length]] : [suite[session % suite.length]]
            if (works[0] !== "rest") ++session
            out.push({date: iso(date), works: works, phase: remaining <= 7 ? qsTr("Dernière semaine : réviser") : remaining <= 21 ? qsTr("Ouvertures et finales") : qsTr("Calcul et points faibles")})
        }
        return out
    }
    readonly property var today: days.find(d => d.date === iso(new Date())) || null
    readonly property var done: goal.done || []
    function keep(change) { backend.setPreference("programme", Object.assign({}, goal, change)) }
    function toggle(key) { keep({done: done.includes(key) ? done.filter(d => d !== key) : done.concat(key)}) }

    ColumnLayout {
        anchors.fill: parent; spacing: 12
        ColumnLayout {
            visible: !root.planned; Layout.fillWidth: true; spacing: 12
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: qsTr("Donnez la date du tournoi et votre rythme. Trait64 répartit le travail : points faibles d’abord, ouvertures et finales ensuite, puis révision et repos.") }
            GridLayout {
                Layout.fillWidth: true; columns: 2; columnSpacing: 12; rowSpacing: 8
                Label { text: qsTr("Tournoi") }
                TTextField { id: event; Layout.fillWidth: true; Layout.maximumWidth: 260; placeholderText: qsTr("Nom (facultatif)") }
                Label { text: qsTr("Première ronde dans") }
                TSpinBox { id: weeks; objectName: "programmeWeeks"; from: 1; to: 26; value: 6; textFromValue: v => root.backend.counted(qsTr("%1 semaine(s)").arg(v)); valueFromText: t => parseInt(t) || 6 }
                Label { text: qsTr("Jours par semaine") }
                TSpinBox { id: rhythm; from: 2; to: 7; value: 5 }
                Label { text: qsTr("Temps par jour") }
                TSpinBox { id: minutes; from: 10; to: 180; stepSize: 10; value: 30; textFromValue: v => qsTr("%1 min").arg(v); valueFromText: t => parseInt(t) || 30 }
            }
            TButton {
                objectName: "programmeStart"; accent: true; text: qsTr("Établir le programme")
                onClicked: {
                    const date = root.noon(); date.setDate(date.getDate() + 7 * weeks.value)
                    root.backend.setPreference("programme", {event: event.text.trim().slice(0, 120), start: root.iso(new Date()), date: root.iso(date), rhythm: rhythm.value, minutes: minutes.value, done: []})
                }
            }
        }
        RowLayout {
            visible: root.planned; Layout.fillWidth: true; spacing: 8
            ColumnLayout {
                Layout.fillWidth: true; spacing: 0
                Label { Layout.fillWidth: true; elide: Text.ElideRight; font.weight: Font.DemiBold; font.pixelSize: Math.round(17 * root.p.textScale); text: root.goal.event || qsTr("Votre tournoi") }
                Label { color: palette.placeholderText; text: root.left === 0 ? qsTr("C’est aujourd’hui. Bonne partie !") : root.backend.counted(qsTr("dans %1 jour(s) · %2 séance(s) faite(s)").arg(root.left).arg(root.done.length)) }
            }
            TSpinBox {
                Accessible.name: qsTr("Jours restants"); from: 0; to: 400; value: Math.max(0, root.left)
                textFromValue: v => root.backend.counted(qsTr("%1 jour(s)").arg(v)); valueFromText: t => parseInt(t) || 0
                onValueModified: { const date = root.noon(); date.setDate(date.getDate() + value); root.keep({date: root.iso(date)}) }
            }
            TButton { text: qsTr("Abandonner le programme"); flat: true; onClicked: root.backend.setPreference("programme", {}) }
        }
        ListView {
            id: list; objectName: "programmeDays"
            visible: root.planned; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.days
            ScrollBar.vertical: ScrollBar {}
            section.property: "modelData.phase"
            section.delegate: Label { required property string section; text: section; topPadding: 12; bottomPadding: 4; font.weight: Font.DemiBold }
            onCountChanged: Qt.callLater(() => positionViewAtIndex(Math.max(0, root.days.findIndex(d => d.date === root.iso(new Date())) - 1), ListView.Beginning))
            delegate: RowLayout {
                id: line
                required property var modelData
                readonly property bool now: modelData.date === root.iso(new Date())
                width: ListView.view.width - 12; height: Math.max(34, 34 * root.p.textScale); spacing: 10
                Label {
                    Layout.preferredWidth: 96 * root.p.textScale; elide: Text.ElideRight
                    font.weight: line.now ? Font.DemiBold : Font.Normal; color: line.now ? palette.windowText : palette.placeholderText
                    text: new Date(line.modelData.date + "T12:00").toLocaleDateString(Qt.locale(root.p.language), "ddd d MMM")
                }
                Rows {
                    model: line.modelData.works
                    RowLayout {
                        required property string modelData
                        readonly property string key: line.modelData.date + ":" + modelData
                        readonly property var work: root.works[modelData]
                        spacing: 2
                        TCheckBox { visible: !!work.run; Accessible.name: work.name; checked: root.done.includes(key); onToggled: root.toggle(key) }
                        TButton { visible: !!work.run && line.now; text: work.name; accent: true; onClicked: { root.close(); work.run() } }
                        Label { visible: !work.run || !line.now; text: work.name; color: work.run ? palette.windowText : palette.placeholderText }
                    }
                }
                Item { Layout.fillWidth: true }
            }
        }
        Item { visible: !root.planned; Layout.fillHeight: true }
    }
}

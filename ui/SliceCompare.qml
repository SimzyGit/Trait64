// SPDX-License-Identifier: AGPL-3.0-or-later
// Deux tranches de vos parties face à face : l'échiquier et l'écran, ou deux périodes. En
// dessous, le rapport du mois en PDF.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

ScrollView {
    id: root
    required property var backend
    property int profileIndex: 0
    property var slices: ({})
    property bool stale: true
    readonly property real ui: backend.preferences.uiScale
    readonly property bool narrow: width < 520 * ui
    readonly property var first: slices.first || ({})
    readonly property var second: slices.second || ({})
    readonly property bool ready: (first.games || 0) + (second.games || 0) > 0
    readonly property var sides: choices[Math.max(0, picker.currentIndex)]
    function stamp(days) { const d = new Date(); d.setDate(d.getDate() - days); return Qt.formatDate(d, "yyyy.MM.dd") }
    readonly property var choices: {
        const year = new Date().getFullYear()
        const span = (from, to) => ({from: from, to: to})
        return [
            {title: qsTr("En ligne et devant l’échiquier"), names: [qsTr("En ligne"), qsTr("Échiquier")], parts: [{place: "online"}, {place: "board"}]},
            {title: qsTr("Ces 30 jours et les 30 d’avant"), names: [qsTr("30 derniers jours"), qsTr("30 d’avant")], parts: [span(stamp(29), ""), span(stamp(59), stamp(30))]},
            {title: qsTr("Ces 3 mois et les 3 d’avant"), names: [qsTr("3 derniers mois"), qsTr("3 d’avant")], parts: [span(stamp(90), ""), span(stamp(181), stamp(91))]},
            {title: qsTr("Cette année et l’année passée"), names: [String(year), String(year - 1)], parts: [span(year + ".01.01", ""), span((year - 1) + ".01.01", (year - 1) + ".12.31")]},
            {title: qsTr("Deux années au choix"), names: [String(left.value), String(right.value)], years: true,
             parts: [span(left.value + ".01.01", left.value + ".12.31"), span(right.value + ".01.01", right.value + ".12.31")]}]
    }
    // [texte, clé, unité, décimales, sens : 1 plus c'est haut mieux c'est, -1 l'inverse, 0 ni l'un ni l'autre]
    readonly property var lines: [
        [qsTr("Parties"), "games", "", 0, 0], [qsTr("Score"), "score", " %", 0, 1],
        [qsTr("Score avec les Blancs"), "whiteScore", " %", 0, 1], [qsTr("Score avec les Noirs"), "blackScore", " %", 0, 1],
        [qsTr("Votre Elo moyen"), "elo", "", 0, 0], [qsTr("Elo moyen des adversaires"), "opponents", "", 0, 0], [qsTr("Performance"), "performance", "", 0, 1],
        [qsTr("Parties passées en revue"), "reviewed", "", 0, 0], [qsTr("Précision"), "accuracy", "", 1, 1],
        [qsTr("Précision dans l’ouverture"), "opening", "", 1, 1], [qsTr("Précision en milieu de partie"), "middlegame", "", 1, 1], [qsTr("Précision en finale"), "endgame", "", 1, 1],
        [qsTr("Gaffes pour 100 coups"), "blunders", "", 1, -1], [qsTr("Fautes pour 100 coups"), "mistakes", "", 1, -1],
        [qsTr("Tactiques punies"), "tactics", " %", 0, 1], [qsTr("Positions gagnantes gagnées"), "conversion", " %", 0, 1],
        [qsTr("Positions perdues sauvées"), "defense", " %", 0, 1], [qsTr("Score en finale"), "endings", " %", 0, 1],
        [qsTr("Coups joués en zeitnot"), "pressure", " %", 0, -1]
    ].filter(l => known(first[l[1]]) || known(second[l[1]]))
    // Les ouvertures des deux côtés, les plus jouées d'abord.
    readonly property var openings: {
        const all = {}
        const put = (rows, side) => { for (const o of rows || []) { const k = o.eco + o.white; all[k] = all[k] || {eco: o.eco, name: o.name, white: o.white, sides: [null, null], games: 0}; all[k].sides[side] = o; all[k].games += o.games } }
        put(first.openings, 0); put(second.openings, 1)
        return Object.values(all).sort((a, b) => b.games - a.games).slice(0, 14)
    }
    function known(v) { return v !== undefined && v !== null }
    function shown(line, slice) { const v = slice[line[1]]; return known(v) ? Number(v).toLocaleString(Qt.locale(), "f", line[3]) + line[2] : "—" }
    function share(o) { return o ? controller.counted(qsTr("%1 % sur %2 partie(s)").arg(o.score).arg(o.games)) : "—" }
    function refresh() { stale = false; backend.compareSlices(profileIndex, sides.parts[0], sides.parts[1]) }
    function touch() { if (visible) refresh(); else stale = true }
    onVisibleChanged: if (visible && stale) refresh()
    onProfileIndexChanged: { slices = {}; touch() }
    Component.onCompleted: if (visible) refresh()
    Connections {
        target: root.backend
        function onSlicesReady(profile, slices) { if (profile === root.profileIndex) root.slices = slices }
        function onLibraryChanged() { later.restart() }
    }
    Timer { id: later; interval: 1500; onTriggered: root.touch() }
    implicitHeight: 0; contentWidth: availableWidth; clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    ColumnLayout {
        x: 10; width: root.availableWidth - 20; spacing: 8
        Flow {
            Layout.fillWidth: true; Layout.topMargin: 6; spacing: 8
            TComboBox {
                id: picker; objectName: "slicePicker"
                Accessible.name: qsTr("Ce qu’il faut comparer")
                width: Math.min(300 * root.ui, parent.width); model: root.choices.map(c => c.title)
                onActivated: root.refresh()
            }
            component Year: TSpinBox { visible: !!root.sides.years; from: 1900; to: 2100; editable: true; textFromValue: v => String(v); valueFromText: t => parseInt(t) || value; onValueModified: root.refresh() }
            Year { id: left; Accessible.name: qsTr("Première année"); value: new Date().getFullYear() }
            Year { id: right; Accessible.name: qsTr("Seconde année"); value: new Date().getFullYear() - 2 }
        }
        Label {
            visible: !root.ready; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Aucune partie de ce profil sur ces deux périodes.")
        }
        GridLayout {
            objectName: "sliceTable"
            visible: root.ready; Layout.fillWidth: true; columns: 3; columnSpacing: 14; rowSpacing: 5
            component Head: Label { font.weight: Font.DemiBold; Layout.alignment: Qt.AlignRight }
            Item { Layout.fillWidth: true }
            Head { text: root.sides.names[0] }
            Head { text: root.sides.names[1] }
            Rows {
                model: root.lines.length * 3
                Label {
                    required property int index
                    readonly property int column: index % 3
                    readonly property var line: root.lines[Math.floor(index / 3)] || ["", "", "", 0, 0]
                    readonly property real gap: root.known(root.first[line[1]]) && root.known(root.second[line[1]]) ? (root.first[line[1]] - root.second[line[1]]) * line[4] : 0
                    Layout.fillWidth: column === 0; Layout.alignment: column ? Qt.AlignRight : Qt.AlignLeft
                    elide: column ? Text.ElideNone : Text.ElideRight
                    text: column === 0 ? line[0] : root.shown(line, column === 1 ? root.first : root.second)
                    font.weight: column && gap !== 0 && (gap > 0) === (column === 1) ? Font.DemiBold : Font.Normal
                    color: column && gap !== 0 && (gap > 0) === (column === 1) ? controller.preferences.good : palette.windowText
                }
            }
        }
        Label { visible: root.openings.length > 0; Layout.topMargin: 8; text: qsTr("Ouvertures des deux côtés"); font.weight: Font.DemiBold }
        Rows {
            model: root.openings.length
            GridLayout {
                id: played
                required property int index
                readonly property var row: root.openings[index] || ({sides: []})
                Layout.fillWidth: true; columns: root.narrow ? 2 : 4; columnSpacing: 12; rowSpacing: 1
                RowLayout {
                    Layout.fillWidth: true; Layout.columnSpan: root.narrow ? 2 : 1; spacing: 8
                    Rectangle { implicitWidth: 10; implicitHeight: 10; radius: 5; color: played.row.white ? "#f4f1ea" : "#26231f"; border.color: palette.mid
                                Accessible.name: played.row.white ? qsTr("Blancs") : qsTr("Noirs") }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: (played.row.eco || "") + " " + (played.row.name || "") }
                }
                Label { Layout.preferredWidth: 150 * root.ui; Layout.fillWidth: root.narrow; horizontalAlignment: Text.AlignRight; text: root.share(played.row.sides[0]) }
                Label { Layout.preferredWidth: 150 * root.ui; Layout.fillWidth: root.narrow; horizontalAlignment: Text.AlignRight; text: root.share(played.row.sides[1]) }
            }
        }
        Label {
            visible: root.ready; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("La précision, les fautes et les domaines de jeu viennent des parties passées en revue par le moteur ; une mesure qui repose sur trop peu de parties n’est pas donnée.")
        }
        Label { Layout.topMargin: 10; text: qsTr("Rapport du mois"); font.weight: Font.DemiBold }
        Flow {
            Layout.fillWidth: true; Layout.bottomMargin: 12; spacing: 8
            TComboBox {
                id: month; objectName: "reportMonth"
                Accessible.name: qsTr("Mois du rapport")
                readonly property var months: { const now = new Date(); return Array.from({length: 24}, (_, i) => new Date(now.getFullYear(), now.getMonth() - i, 1)) }
                width: Math.min(200 * root.ui, parent.width)
                // Les premiers jours, c'est le mois fini qu'on veut lire.
                currentIndex: new Date().getDate() < 15 ? 1 : 0
                model: months.map(m => m.toLocaleDateString(Qt.locale(), "MMMM yyyy"))
            }
            TButton { objectName: "exportMonth"; text: qsTr("Enregistrer le PDF…"); onClicked: reportFile.open() }
        }
    }
    Native.FileDialog {
        id: reportFile; title: qsTr("Enregistrer le rapport du mois"); fileMode: Native.FileDialog.SaveFile
        defaultSuffix: "pdf"; nameFilters: ["PDF (*.pdf)"]
        onAccepted: root.backend.exportMonthlyReport(root.profileIndex, Qt.formatDate(month.months[month.currentIndex], "yyyy-MM"), selectedFile.toString())
    }
}

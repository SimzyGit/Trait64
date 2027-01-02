// SPDX-License-Identifier: AGPL-3.0-or-later
// Le portrait d'une base : ses années, ses résultats, la force des joueurs, ses ouvertures.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    property double source: 0
    property string baseName: ""
    property var report: ({})
    property bool reading: false
    signal showOpening(string eco)
    readonly property real ui: backend.preferences.uiScale
    readonly property int games: report.games || 0
    readonly property var decades: {
        // Une barre par an jusqu'à trente ans, sinon par décennie.
        const years = (report.years || []).filter(y => /^[12]\d{3}$/.test(y.year))
        if (years.length <= 30) return years.map(y => ({label: y.year, count: y.count}))
        const all = {}
        for (const y of years) { const d = y.year.slice(0, 3) + "0"; all[d] = (all[d] || 0) + y.count }
        return Object.keys(all).sort().map(d => ({label: d + "–" + (Number(d) + 9), count: all[d]}))
    }
    function of(result) { const r = (report.results || []).find(r => r.result === result); return r ? r.count : 0 }
    function show(id, name) { source = id; baseName = name; report = {}; reading = true; open(); backend.requestBaseReport(id) }
    title: baseName || qsTr("Portrait de la base")
    width: Math.min(640, parent.width - 24); height: Math.min(720, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    Connections {
        target: root.backend
        function onBaseReportReady(report) { if (Number(report.source) === root.source) { root.report = report; root.reading = false } }
    }
    component Bars: ColumnLayout {
        id: bars
        property string heading
        property var rows: []
        property bool clickable: false
        readonly property real most: Math.max(1, ...rows.map(r => r.count))
        Layout.fillWidth: true; spacing: 3; visible: rows.length > 0
        Label { text: bars.heading; font.weight: Font.DemiBold }
        Rows {
            model: bars.rows.length
            delegate: AbstractButton {
                id: bar
                required property int index
                readonly property var row: bars.rows[index] || ({label: "", count: 0})
                Layout.fillWidth: true; enabled: bars.clickable; hoverEnabled: bars.clickable
                Accessible.name: row.label + " : " + row.count
                onClicked: root.showOpening(row.label)
                background: Rectangle { radius: 4; color: bar.hovered || bar.visualFocus ? root.backend.preferences.raised : "transparent" }
                contentItem: RowLayout {
                    spacing: 8
                    Label { text: bar.row.label; Layout.preferredWidth: 92 * root.ui; horizontalAlignment: Text.AlignRight; opacity: .75 }
                    Item { Layout.fillWidth: true; Layout.preferredHeight: 14 * root.ui
                           Rectangle { height: parent.height; radius: 4; color: root.backend.preferences.accentColor; width: Math.max(2, parent.width * bar.row.count / bars.most) } }
                    Label { text: bar.row.count.toLocaleString(Qt.locale(), "f", 0) + (bar.row.note || ""); Layout.preferredWidth: 104 * root.ui; opacity: .75 }
                }
            }
        }
    }
    ScrollView {
        id: view
        anchors.fill: parent; clip: true; contentWidth: availableWidth
        ColumnLayout {
            width: view.availableWidth; spacing: 16
            BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: root.reading; running: visible && root.visible }
            Label {
                objectName: "baseReportCount"
                visible: !root.reading; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(20 * root.backend.preferences.textScale); font.weight: Font.DemiBold
                text: root.games ? root.backend.counted(qsTr("%1 partie(s)").arg(root.games)) : qsTr("Cette base est vide.")
            }
            ColumnLayout {
                visible: root.games > 0; Layout.fillWidth: true; spacing: 4
                Label { text: qsTr("Résultats"); font.weight: Font.DemiBold }
                ResultBar { Layout.fillWidth: true; fontSize: 12 * root.ui; white: root.of("1-0"); draw: root.of("1/2-1/2"); black: root.of("0-1") }
                Label { visible: root.of("*") > 0; opacity: .7; text: root.backend.counted(qsTr("%1 partie(s) sans résultat").arg(root.of("*"))) }
            }
            Label {
                visible: (root.report.doubles || 0) > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.backend.preferences.caution
                text: root.backend.counted(qsTr("%1 partie(s) semble(nt) en double : mêmes joueurs, même date, même longueur.").arg(root.report.doubles || 0))
            }
            Bars { heading: qsTr("Ouvertures les plus jouées"); clickable: true
                   rows: (root.report.openings || []).map(o => ({label: o.eco, count: o.count, note: " · " + Math.round(o.score || 0) + " %"})) }
            Label { visible: root.games > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; opacity: .7; text: qsTr("Le pourcentage est le score des Blancs. Un clic montre les parties de l’ouverture.") }
            Bars { heading: qsTr("Par époque"); rows: root.decades }
            Bars { heading: qsTr("Elo moyen des deux joueurs"); rows: (root.report.elo || []).map(e => ({label: e.elo + "–" + (e.elo + 199), count: e.count})) }
        }
    }
}

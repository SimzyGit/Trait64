// SPDX-License-Identifier: AGPL-3.0-or-later
// Le carnet de tournoi : le sommeil, la forme et l'humeur de chaque ronde en face du résultat.
// Après quelques rondes, il dit ce qui va avec vos bons et vos mauvais jours.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    readonly property var rows: backend.journal
    readonly property var played: rows.filter(r => typeof r.result === "number")
    property var draft: null // la page qu'on écrit
    property string problem: ""
    title: qsTr("Carnet de tournoi")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(700, parent.width - 32); height: Math.min(680, parent.height - 32)
    function average(list) { return list.length ? list.reduce((s, r) => s + r.result, 0) / list.length : 0 }
    function percent(list) { return Math.round(100 * average(list)) }
    // Cinq rondes de chaque côté au moins : en dessous, un écart ne veut rien dire.
    readonly property var findings: [
        [qsTr("Sept heures de sommeil ou plus"), qsTr("moins de sept heures"), r => typeof r.sleep === "number" ? r.sleep >= 7 : null],
        [qsTr("En forme (4 ou 5)"), qsTr("fatigué (1 à 3)"), r => typeof r.energy === "number" ? r.energy >= 4 : null],
        [qsTr("Bonne humeur (4 ou 5)"), qsTr("humeur moyenne ou mauvaise"), r => typeof r.mood === "number" ? r.mood >= 4 : null]]
        .map(f => ({yes: f[0], no: f[1], a: played.filter(r => f[2](r) === true), b: played.filter(r => f[2](r) === false)})).filter(f => f.a.length >= 5 && f.b.length >= 5)
    function write(entry) { problem = ""; draft = Object.assign({}, entry) }
    function put(key, value) { const d = Object.assign({}, draft); d[key] = value; draft = d }
    component Scale: RowLayout {
        id: scale
        property string key
        property string label
        readonly property int value: root.draft && typeof root.draft[key] === "number" ? root.draft[key] : 0
        spacing: 4
        Label { text: scale.label; Layout.preferredWidth: 90 * root.p.textScale }
        Repeater {
            model: 5
            TChip { required property int index; text: index + 1; Accessible.name: scale.label + " " + text; checked: scale.value === index + 1; onClicked: root.put(scale.key, scale.value === index + 1 ? null : index + 1) }
        }
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        ColumnLayout {
            visible: !!root.draft; Layout.fillWidth: true; spacing: 8
            Flow {
                Layout.fillWidth: true; spacing: 8
                TTextField { id: date; width: 120; text: root.draft ? root.draft.date || "" : ""; placeholderText: qsTr("Date"); inputMethodHints: Qt.ImhDate; onTextEdited: root.put("date", text) }
                TTextField { width: Math.min(240, parent.width); text: root.draft ? root.draft.event || "" : ""; placeholderText: qsTr("Tournoi"); onTextEdited: root.put("event", text) }
                TTextField { width: 80; text: root.draft ? root.draft.round || "" : ""; placeholderText: qsTr("Ronde"); onTextEdited: root.put("round", text) }
                TTextField { width: 120; text: root.draft && root.draft.opponent ? root.draft.opponent : ""; placeholderText: qsTr("Elo adverse"); inputMethodHints: Qt.ImhDigitsOnly; onTextEdited: root.put("opponent", parseInt(text) || null) }
            }
            RowLayout {
                spacing: 4
                Label { text: qsTr("Résultat"); Layout.preferredWidth: 90 * root.p.textScale }
                Rows { model: [[1, qsTr("Gain")], [.5, qsTr("Nulle")], [0, qsTr("Perte")]]
                    TChip { required property var modelData; text: modelData[1]; checked: !!root.draft && root.draft.result === modelData[0]; onClicked: root.put("result", modelData[0]) } }
            }
            RowLayout {
                spacing: 8
                Label { text: qsTr("Sommeil"); Layout.preferredWidth: 82 * root.p.textScale }
                TSpinBox { objectName: "journalSleep"; from: 0; to: 28; value: root.draft && typeof root.draft.sleep === "number" ? root.draft.sleep * 2 : 15
                           textFromValue: v => qsTr("%1 h").arg((v / 2).toLocaleString(Qt.locale(root.p.language), "f", v % 2 ? 1 : 0)); valueFromText: t => Math.round(parseFloat(t.replace(",", ".")) * 2) || 0; onValueModified: root.put("sleep", value / 2) }
            }
            Scale { key: "energy"; label: qsTr("Forme") }
            Scale { key: "mood"; label: qsTr("Humeur") }
            TTextArea { Layout.fillWidth: true; Layout.preferredHeight: 70; wrapMode: TextEdit.Wrap; text: root.draft ? root.draft.note || "" : ""; placeholderText: qsTr("Ce que vous voulez retenir de cette ronde"); onEditingFinished: if (root.draft) root.put("note", text); onTextChanged: if (root.draft) root.draft.note = text }
            Label { visible: root.problem !== ""; color: root.p.bad; text: root.problem }
            RowLayout {
                spacing: 8
                TButton { objectName: "journalSave"; accent: true; text: qsTr("Enregistrer"); onClicked: { root.problem = root.backend.saveJournalEntry(root.draft); if (!root.problem) root.draft = null } }
                TButton { text: qsTr("Annuler"); onClicked: root.draft = null }
            }
        }
        RowLayout {
            visible: !root.draft; Layout.fillWidth: true; spacing: 8
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: root.played.length ? root.backend.counted(qsTr("%1 ronde(s) notée(s), %2 % des points").arg(root.played.length).arg(root.percent(root.played))) : qsTr("Notez chaque ronde en une minute : sommeil, forme, humeur, résultat.") }
            TButton { objectName: "journalNew"; accent: true; text: qsTr("Noter une ronde"); onClicked: root.write(root.backend.journalDraft()) }
        }
        Rows {
            model: root.draft ? [] : root.findings
            RowLayout {
                id: finding
                required property var modelData
                readonly property int gap: root.percent(modelData.a) - root.percent(modelData.b)
                Layout.fillWidth: true; spacing: 10
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("%1 : %2 % des points ; %3 : %4 %.").arg(finding.modelData.yes).arg(root.percent(finding.modelData.a)).arg(finding.modelData.no).arg(root.percent(finding.modelData.b)) }
                Label { text: (finding.gap > 0 ? "+" : "") + finding.gap; font.weight: Font.DemiBold; color: finding.gap > 0 ? root.p.good : finding.gap < 0 ? root.p.bad : palette.windowText }
            }
        }
        Label { visible: !root.draft && root.played.length > 0 && !root.findings.length; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Les comparaisons arrivent quand vous avez au moins cinq rondes de chaque côté.") }
        ListView {
            id: list; objectName: "journalList"; visible: !root.draft; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.rows; ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: ListView.view.width - 10
                onClicked: root.write(modelData)
                contentItem: RowLayout {
                    spacing: 10
                    Label { text: ({1: "1", 0.5: "½", 0: "0"})[row.modelData.result] ?? "–"; font.weight: Font.Bold; Layout.preferredWidth: 20; horizontalAlignment: Text.AlignHCenter
                            color: row.modelData.result === 1 ? root.p.good : row.modelData.result === 0 ? root.p.bad : palette.windowText }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 0
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: [row.modelData.event, row.modelData.round ? qsTr("ronde %1").arg(row.modelData.round) : ""].filter(Boolean).join(" · ") || row.modelData.date }
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; color: palette.placeholderText
                                text: [row.modelData.date, typeof row.modelData.sleep === "number" ? qsTr("%1 h de sommeil").arg(row.modelData.sleep) : "", row.modelData.energy ? qsTr("forme %1/5").arg(row.modelData.energy) : "", row.modelData.mood ? qsTr("humeur %1/5").arg(row.modelData.mood) : "", row.modelData.note].filter(Boolean).join(" · ") }
                    }
                    TButton { text: "×"; flat: true; Accessible.name: qsTr("Supprimer cette page"); onClicked: root.backend.removeJournalEntry(row.modelData.id) }
                }
            }
        }
        Item { visible: !!root.draft; Layout.fillHeight: true }
    }
}

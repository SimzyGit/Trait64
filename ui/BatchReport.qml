// SPDX-License-Identifier: AGPL-3.0-or-later
// Les parties affichées dans la bibliothèque — un tournoi, un mois, un adversaire — résumées sur
// une page que l'on peut imprimer.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    readonly property var batch: backend.batch || ({})
    readonly property bool ready: !batch.running && (batch.games || 0) > 0
    title: qsTr("Bilan du lot")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(680, parent.width - 24); height: Math.min(700, parent.height - 24)
    onAboutToShow: backend.requestBatch()
    function number(value, unit) { return value === undefined || value === null ? "–" : Number(value).toLocaleString(Qt.locale(), "f", 1) + (unit || "") }
    component Figure: ColumnLayout {
        id: figure
        property string value
        property string label
        spacing: 0
        Label { text: figure.value; font.weight: Font.DemiBold; font.pixelSize: Math.round(20 * root.p.textScale) }
        Label { text: figure.label; color: palette.placeholderText; font.pixelSize: Math.round(12 * root.p.textScale) }
    }
    component Ranking: ColumnLayout {
        id: ranking
        property string heading
        property string field
        property var rows: []
        Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop; spacing: 3; visible: rows.length > 0
        Label { text: ranking.heading; font.weight: Font.DemiBold; Layout.fillWidth: true; wrapMode: Text.WordWrap }
        Rows {
            model: ranking.rows
            RowLayout {
                id: line
                required property var modelData
                Layout.fillWidth: true; spacing: 8
                Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: [ranking.field === "eco" ? line.modelData.eco : "", line.modelData.name].filter(t => t).join(" ") }
                Label { text: line.modelData.games; color: palette.placeholderText }
                Label { Layout.preferredWidth: Math.max(implicitWidth, 46 * root.p.textScale); horizontalAlignment: Text.AlignRight; text: line.modelData.score === undefined || line.modelData.score === null ? "" : line.modelData.score + " %" }
            }
        }
    }
    Native.FileDialog {
        id: target; title: qsTr("Enregistrer le bilan"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pdf"; nameFilters: ["PDF (*.pdf)"]
        onAccepted: root.backend.exportBatch(selectedFile.toString(), heading.text)
    }
    BusyIndicator { anchors.centerIn: parent; visible: !!root.batch.running; running: visible }
    Label {
        anchors.centerIn: parent; width: parent.width - 32; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; visible: !root.batch.running && !root.ready
        text: root.batch.error ? root.backend.uiText(root.batch.error) : qsTr("Aucune partie affichée dans la bibliothèque : cherchez un tournoi, un joueur ou une période, puis revenez ici.")
    }
    ScrollView {
        id: view; anchors.fill: parent; visible: root.ready; clip: true; contentWidth: availableWidth
        ColumnLayout {
            width: view.availableWidth - 8; spacing: 14
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                TTextField { id: heading; objectName: "batchTitle"; Layout.fillWidth: true; placeholderText: qsTr("Titre du bilan (un tournoi, un mois…)") }
                TButton { objectName: "batchPrint"; accent: true; text: qsTr("Imprimer en PDF…"); onClicked: target.open() }
            }
            Label {
                visible: !!root.batch.capped; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Les %1 premières sont affichées.").arg(root.batch.games || 0)
            }
            Flow {
                objectName: "batchFigures"; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 26
                Figure { value: root.batch.games || 0; label: root.batch.from ? root.batch.from === root.batch.to ? root.batch.from : root.batch.from + " – " + root.batch.to : qsTr("parties") }
                Figure { value: [root.batch.white, root.batch.draws, root.batch.black].join(" / "); label: qsTr("Blancs / nulles / Noirs") }
                Figure { visible: root.batch.mine > 0; value: root.batch.score + " %"; label: qsTr("Votre score") }
                Figure { visible: !!root.batch.elo; value: Math.round(root.batch.elo || 0); label: qsTr("Elo moyen des adversaires") }
                Figure { value: root.number(root.batch.moves); label: qsTr("Coups par partie") }
            }
            ColumnLayout {
                visible: root.batch.reviewed > 0; Layout.fillWidth: true; spacing: 6
                Label { text: qsTr("Précision"); font.weight: Font.DemiBold }
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 26
                    Figure { value: root.number(root.batch.accuracy, " %"); label: qsTr("Partie") }
                    Figure { value: root.number(root.batch.opening, " %"); label: qsTr("Ouverture") }
                    Figure { value: root.number(root.batch.middlegame, " %"); label: qsTr("Milieu de partie") }
                    Figure { value: root.number(root.batch.endgame, " %"); label: qsTr("Finale") }
                    Figure { value: root.number(root.batch.blunders); label: qsTr("Gaffes pour 100 coups") }
                }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: root.backend.counted(qsTr("D’après %1 partie(s) passée(s) au bilan.").arg(root.batch.reviewed || 0)) }
            }
            GridLayout {
                Layout.fillWidth: true; columns: root.width < 560 ? 1 : 2; columnSpacing: 24; rowSpacing: 14
                Ranking { heading: qsTr("Ouvertures, et score des Blancs"); field: "eco"; rows: root.batch.openings || [] }
                Ranking { heading: qsTr("Joueurs, et leur score"); field: "name"; rows: root.batch.players || [] }
            }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                Repeater {
                    model: [[root.batch.shortest, qsTr("La plus courte : %1 coups")], [root.batch.longest, qsTr("La plus longue : %1 coups")]].filter(g => g[0] && g[0].id)
                    TButton { required property var modelData; text: modelData[1].arg(modelData[0].moves); ToolTip.visible: hovered; ToolTip.text: modelData[0].white + " – " + modelData[0].black
                              onClicked: { root.close(); root.backend.loadGame(modelData[0].id) } }
                }
            }
        }
    }
}

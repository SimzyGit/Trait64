// SPDX-License-Identifier: AGPL-3.0-or-later
// Les nouveautés de la semaine : parmi les dernières parties arrivées (TWIC, retransmissions),
// les coups que personne n'avait joués, ceux de vos ouvertures en tête.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken
TDialog {
    id: root
    property var backend
    signal importRequested()
    readonly property var found: backend.novelties
    readonly property var rows: found.rows || []
    readonly property real ui: backend.preferences.uiScale
    property int current: 0
    readonly property var row: rows[current] || ({})
    title: qsTr("Nouveautés des forts joueurs")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(900, parent.width - 32); height: Math.min(620, parent.height - 32)
    onAboutToShow: if (!found.running && !found.rows) search()
    function search() { current = 0; backend.requestNovelties([2000, 2300, 2500, 2600][level.currentIndex], [1000, 3000, 10000][depth.currentIndex]) }
    function number(ply) { return Math.floor(ply / 2) + 1 + (ply % 2 ? "… " : ". ") }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        RowLayout {
            spacing: 8
            Label { text: qsTr("Elo minimum") }
            TComboBox { id: level; objectName: "noveltyLevel"; model: ["2000", "2300", "2500", "2600"]; currentIndex: 1; onActivated: root.search() }
            Label { text: qsTr("Parmi les") }
            TComboBox { id: depth; implicitWidth: 190 * root.ui; model: [qsTr("1 000 dernières parties"), qsTr("3 000 dernières parties"), qsTr("10 000 dernières parties")]; currentIndex: 1; onActivated: root.search() }
            Item { Layout.fillWidth: true }
            TButton { text: qsTr("Importer TWIC…"); onClicked: { root.close(); root.importRequested() } }
        }
        Label {
            objectName: "noveltyStatus"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: root.found.running ? qsTr("Lecture des dernières parties…") : root.found.error ? root.backend.uiText(root.found.error)
                : root.rows.length ? controller.counted(qsTr("%1 nouveauté(s). Un point signale celles qui passent par vos répertoires.").arg(root.rows.length))
                : qsTr("Rien de nouveau : importez les parties de la semaine, ou baissez l’Elo.")
        }
        TCheckBox {
            text: qsTr("Me prévenir à chaque import quand une nouveauté tombe dans mes lignes")
            checked: root.backend.preferences.watchNovelties; onToggled: root.backend.setPreference("watchNovelties", checked)
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 16
            ListView {
                id: list
                objectName: "noveltyList"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.rows; ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                    id: item
                    required property var modelData
                    required property int index
                    width: list.width - 10; highlighted: root.current === index
                    onClicked: root.current = index
                    onDoubleClicked: { root.backend.loadGameAtPly(modelData.id, modelData.ply + 1); root.close() }
                    contentItem: ColumnLayout {
                        spacing: 1
                        RowLayout {
                            spacing: 8
                            Label { text: (item.modelData.inside >= 6 ? "• " : "") + root.number(item.modelData.ply) + root.backend.moveLabel(item.modelData.san); font.weight: Font.DemiBold; color: item.modelData.inside >= 6 ? palette.highlight : palette.text }
                            Label { text: item.modelData.white + " – " + item.modelData.black; Layout.fillWidth: true; elide: Text.ElideRight }
                            Label { text: item.modelData.elo; color: palette.placeholderText }
                        }
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText
                            text: qsTr("position vue %1 fois").arg(item.modelData.reached) + ((item.modelData.known || []).length ? qsTr(", on jouait %1").arg(item.modelData.known.map(k => root.backend.moveLabel(k.san)).join(", ")) : "") + " · " + item.modelData.event }
                    }
                }
            }
            ColumnLayout {
                visible: root.rows.length > 0; Layout.alignment: Qt.AlignTop; Layout.fillWidth: false; spacing: 8
                MiniBoard { Layout.preferredWidth: 280 * root.ui; Layout.preferredHeight: 280 * root.ui; fen: root.row.fen || ""; lastMove: root.row.uci || ""; flipped: (root.row.ply || 0) % 2 === 1 }
                TButton { objectName: "noveltyOpen"; text: qsTr("Ouvrir la partie à ce coup"); accent: true; Layout.fillWidth: true; onClicked: { root.backend.loadGameAtPly(root.row.id, root.row.ply + 1); root.close() } }
            }
        }
    }
}

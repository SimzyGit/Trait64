// SPDX-License-Identifier: AGPL-3.0-or-later
// Les parties à montrer, d'après leur bilan : chaque raison se vérifie sur l'échiquier.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    readonly property var found: backend.interesting || ({})
    readonly property var reasons: ({sacrifice: qsTr("sacrifice"), swing: qsTr("chacun a été gagnant"), comeback: qsTr("position perdue, partie gagnée"), precise: qsTr("les deux camps très précis"),
        upset: qsTr("victoire du moins bien classé"), mate: qsTr("finie par un mat"), long: qsTr("plus de 80 coups"), "short": qsTr("courte"), underpromotion: qsTr("sous-promotion"), ending: qsTr("finale rare")})
    property string wanted: ""
    readonly property var rows: (found.games || []).filter(g => !wanted || g.reasons.indexOf(wanted) >= 0)
    signal gameOpened()
    title: qsTr("Parties intéressantes")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(760, parent.width - 24); height: Math.min(660, parent.height - 24)
    onOpened: backend.requestInteresting(mine.currentIndex === 0)
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TComboBox { id: mine; objectName: "interestingWhose"; model: [qsTr("Mes parties"), qsTr("Toute la bibliothèque")]; onActivated: root.backend.requestInteresting(currentIndex === 0) }
            TComboBox { model: [qsTr("Toutes les raisons")].concat(Object.keys(root.reasons).map(k => root.reasons[k])); onActivated: index => root.wanted = index ? Object.keys(root.reasons)[index - 1] : "" }
            BusyIndicator { visible: !!root.found.running; running: visible; width: 26; height: 26 }
        }
        ListView {
            id: list; objectName: "interestingList"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 2; model: root.rows
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: list.width - 12; padding: 8; Accessible.name: who.text + ", " + why.text
                onClicked: { root.backend.loadGame(modelData.id); root.close(); root.gameOpened() }
                contentItem: RowLayout {
                    spacing: 12
                    Label { text: row.modelData.interest; font.weight: Font.DemiBold; horizontalAlignment: Text.AlignRight; Layout.preferredWidth: 34 * root.p.uiScale }
                    ColumnLayout {
                        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 1
                        Label { id: who; Layout.fillWidth: true; elide: Text.ElideRight; text: row.modelData.white + " – " + row.modelData.black + "   " + row.modelData.result }
                        Label { id: why; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: row.modelData.reasons.map(r => root.reasons[r]).join(" · ") }
                    }
                    Label { text: (row.modelData.date || "").substring(0, 10); color: palette.placeholderText }
                }
            }
            Label { anchors.centerIn: parent; width: parent.width - 40; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; visible: !list.count && !root.found.running; color: palette.placeholderText
                    text: qsTr("Seules les parties passées au bilan peuvent être classées. Lancez des bilans, puis revenez.") }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Les coups pratiques : presque aussi bons que le meilleur, et bien plus durs à parer.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken

TDialog {
    id: root
    required property var backend
    readonly property var info: backend.practical
    readonly property var moves: info.moves || []
    title: qsTr("Coups pratiques")
    width: Math.min(560, parent.width - 24); height: Math.min((moves.length ? 520 : 260) * backend.preferences.uiScale, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    onOpened: backend.findPractical()
    function verdict(m) {
        return m.good <= 1 && m.replies > 1 ? qsTr("une seule bonne réponse : %1").arg(m.reply || "")
            : m.cost > 1.2 ? qsTr("%1 bonnes réponses, les autres coûtent cher").arg(m.good)
            : m.cost > .4 ? qsTr("%1 bonnes réponses, à condition de les voir").arg(m.good)
            : qsTr("facile à parer")
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Les meilleurs coups de la position, du plus difficile au plus facile à parer pour votre adversaire.")
        }
        BusyIndicator { running: !!root.info.running; visible: running; Layout.alignment: Qt.AlignHCenter }
        ListView {
            objectName: "practicalMoves"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.moves
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                id: row
                required property var modelData
                width: ListView.view.width - 10
                onClicked: { root.close(); root.backend.move(modelData.uci) }
                contentItem: RowLayout {
                    spacing: 12
                    Label { text: row.modelData.san; font.weight: Font.DemiBold; Layout.preferredWidth: 70 * root.backend.preferences.uiScale }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.verdict(row.modelData) }
                    Label { text: row.modelData.eval; color: palette.placeholderText }
                }
            }
        }
    }
}

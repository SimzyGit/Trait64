// SPDX-License-Identifier: AGPL-3.0-or-later
// Les arènes de Lichess : celles qui se jouent, celles qui approchent, et l'inscription.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    signal play()
    readonly property var p: backend.preferences
    readonly property var info: backend.arenas
    readonly property var rows: (info.rows || []).filter(t => all.checked || t.playable)
    title: qsTr("Arènes Lichess")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(700, parent.width - 32); height: Math.min(640, parent.height - 32)
    onOpened: backend.fetchArenas()
    Timer { interval: 60000; running: root.visible; repeat: true; onTriggered: root.backend.fetchArenas() }
    function when(t) {
        const minutes = Math.round(((t.started ? t.ends : t.starts) - Date.now()) / 60000)
        return t.started ? backend.counted(qsTr("encore %1 minute(s)").arg(Math.max(0, minutes))) : minutes < 60 ? backend.counted(qsTr("dans %1 minute(s)").arg(Math.max(0, minutes))) : new Date(t.starts).toLocaleString(Qt.locale(p.language), "ddd d MMM, HH:mm")
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 8
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.info.error ? root.p.bad : palette.placeholderText
                text: root.info.error || qsTr("Inscrivez-vous, puis gardez la fenêtre « Jouer sur Lichess » ouverte : chaque partie s’y ouvre. Trait64 coupe les moteurs pendant que vous jouez.") }
        TCheckBox { id: all; Layout.fillWidth: true; text: qsTr("Montrer aussi les cadences bullet, à jouer sur le site") }
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: running; running: !!root.info.running && !root.rows.length }
        ListView {
            objectName: "arenaList"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.rows; ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: row
                required property var modelData
                readonly property bool mine: root.info.joined === modelData.id
                width: ListView.view.width - 12; height: Math.max(46, 46 * root.p.textScale); spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 0
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; font.weight: Font.DemiBold; text: row.modelData.name }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText
                            text: [row.modelData.clock, qsTr("%1 min").arg(row.modelData.minutes), root.backend.counted(qsTr("%1 joueur(s)").arg(row.modelData.players)), root.when(row.modelData), row.modelData.rated ? "" : qsTr("amicale")].filter(Boolean).join(" · ") }
                }
                TButton { visible: row.modelData.playable; accent: !row.mine && row.modelData.started; text: row.mine ? qsTr("Quitter") : qsTr("S’inscrire"); onClicked: root.backend.joinArena(row.modelData.id, !row.mine) }
                TButton { visible: row.mine; accent: true; text: qsTr("Jouer"); onClicked: { root.close(); root.play() } }
                TButton { visible: !row.modelData.playable; flat: true; text: qsTr("Sur le site"); onClicked: root.backend.openLink("https://lichess.org/tournament/" + row.modelData.id) }
            }
        }
    }
}

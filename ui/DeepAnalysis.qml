// SPDX-License-Identifier: AGPL-3.0-or-later
// L'analyse profonde : l'arbre des suites qui comptent, construit par le moteur pendant
// qu'on fait autre chose. Fermer la fenêtre ne l'arrête pas.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    readonly property var info: backend.deepAnalysis
    readonly property bool running: !!info.running
    readonly property bool here: info.fen === backend.state.fen
    title: qsTr("Analyse profonde")
    width: Math.min(860 * p.uiScale, parent.width - 24)
    height: Math.min(620 * p.uiScale, parent.height - 24)
    anchors.centerIn: parent; modal: false; standardButtons: Dialog.Close
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
            text: qsTr("Le moteur étudie une position après l’autre et construit l’arbre des suites qui comptent. Laissez-le tourner : l’analyse se met en pause, se reprend, et reste après la fermeture du logiciel.")
        }
        Flow {
            Layout.fillWidth: true; spacing: 8
            Label { text: qsTr("Coups par position"); height: lines.height; verticalAlignment: Text.AlignVCenter }
            TSpinBox { id: lines; objectName: "deepLines"; from: 2; to: 8; value: 3; enabled: !root.running; Accessible.name: qsTr("Coups par position") }
            Label { text: qsTr("Secondes par position"); height: lines.height; verticalAlignment: Text.AlignVCenter }
            TSpinBox { id: seconds; from: 1; to: 10; value: 2; enabled: !root.running; Accessible.name: qsTr("Secondes par position") }
            Label { text: qsTr("Positions"); height: lines.height; verticalAlignment: Text.AlignVCenter }
            TSpinBox { id: most; from: 50; to: 20000; stepSize: 50; value: 500; editable: true; enabled: !root.running; Accessible.name: qsTr("Positions") }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: false; spacing: 8
            TButton {
                objectName: "deepStart"
                accent: !root.running
                text: root.running ? qsTr("Pause") : root.here && root.info.studied > 0 ? qsTr("Reprendre") : qsTr("Analyser la position affichée")
                onClicked: root.running ? root.backend.pauseDeepAnalysis() : root.backend.startDeepAnalysis(lines.value, seconds.value, most.value)
            }
            TButton { objectName: "deepInsert"; text: qsTr("Ajouter à l’étude"); enabled: (root.info.studied || 0) > 0; onClicked: { root.backend.insertDeepAnalysis(); root.close() } }
            TButton { text: qsTr("Effacer"); flat: true; enabled: !root.running && !!root.info.fen; onClicked: root.backend.clearDeepAnalysis() }
            Item { Layout.fillWidth: true }
            BusyIndicator { running: root.running; visible: running; implicitWidth: 20; implicitHeight: 20 }
            Label {
                visible: !!root.info.fen; color: root.p.muted
                text: root.backend.counted(qsTr("%1 position(s) étudiée(s) · jusqu’à %2 demi-coups").arg(root.info.studied || 0).arg(root.info.depth || 0))
            }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12
            visible: !!root.info.fen
            MiniBoard {
                Layout.preferredWidth: Math.round(200 * root.p.uiScale); Layout.preferredHeight: Layout.preferredWidth
                Layout.alignment: Qt.AlignTop
                fen: root.info.fen || ""
                flipped: !!root.backend.state.flipped
            }
            ListView {
                id: rows
                objectName: "deepRows"
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true; spacing: 2; reuseItems: true
                model: root.info.rows || []
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    required property var modelData
                    width: rows.width - 12; spacing: 8
                    Item { implicitWidth: 18 * modelData.level * root.p.uiScale; implicitHeight: 1 }
                    Label { text: modelData.eval; font.weight: Font.DemiBold; Layout.preferredWidth: Math.round(52 * root.p.textScale); horizontalAlignment: Text.AlignRight }
                    LinePreview {
                        Layout.fillWidth: true
                        text: modelData.line; fen: modelData.fen; line: modelData.uci
                        color: modelData.level ? root.p.foreground : root.p.accentColor
                        font.weight: modelData.level ? Font.Normal : Font.DemiBold
                    }
                    Label { text: modelData.size || ""; color: root.p.muted; font.pixelSize: Math.round(11 * root.p.textScale) }
                }
            }
        }
        Item {
            visible: !root.info.fen
            Layout.fillWidth: true; Layout.fillHeight: true
            EmptyState {
                anchors.centerIn: parent
                icon: "qrc:/assets/icons/openings.svg"; muted: root.p.muted
                hint: qsTr("Placez-vous sur une position qui le mérite : une nouveauté d’ouverture, une finale, un sacrifice à vérifier.")
            }
        }
    }
}

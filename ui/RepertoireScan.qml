// SPDX-License-Identifier: AGPL-3.0-or-later
// Angles morts et pièges d'un répertoire : ce que l'on joue vraiment à votre niveau et que
// vous n'avez pas préparé, et les coups naturels qui perdent.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property double repertoireId: 0
    property string repertoireName: ""
    readonly property var scan: backend.repertoireScan
    readonly property bool current: Number(scan.repertoire || 0) === repertoireId
    readonly property var rows: current ? (section.currentIndex === 0 ? scan.spots : scan.traps) || [] : []
    readonly property var p: backend.preferences
    signal positionOpened()
    title: qsTr("Angles morts et pièges — %1").arg(repertoireName)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(820, parent.width - 32); height: Math.min(700, parent.height - 32)
    function percent(x) { return Number(x * 100).toLocaleString(Qt.locale(), "f", x < 0.1 ? 1 : 0) }
    function launch() { backend.scanRepertoire(repertoireId, source.currentIndex === 0, level.model[level.currentIndex].values) }
    // Le niveau proposé est celui de vos dernières parties, un peu au-dessous sur Lichess.
    onOpened: {
        var elo = backend.usualElo()
        level.currentIndex = elo <= 0 ? 0 : elo < 1200 ? 1 : elo < 1600 ? 2 : elo < 2000 ? 3 : 4
    }
    onClosed: backend.cancelRepertoireScan()
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Flow {
            Layout.fillWidth: true; spacing: 8
            TComboBox {
                id: source; objectName: "scanSource"; width: 230 * root.p.uiScale; enabled: !root.scan.running
                model: [qsTr("Parties Lichess"), qsTr("Ma bibliothèque")]
            }
            TComboBox {
                id: level; objectName: "scanLevel"; width: 180 * root.p.uiScale; visible: source.currentIndex === 0
                enabled: !root.scan.running; textRole: "label"; translateOptions: false
                model: [{label: qsTr("Tous niveaux"), values: []},
                        {label: qsTr("Moins de 1200"), values: ["0", "1000"]},
                        {label: qsTr("De 1200 à 1600"), values: ["1200", "1400"]},
                        {label: qsTr("De 1600 à 2000"), values: ["1600", "1800"]},
                        {label: qsTr("2000 et plus"), values: ["2000", "2200", "2500"]}]
            }
            TButton {
                objectName: "scanStart"; accent: !root.scan.running
                text: root.scan.running ? qsTr("Arrêter") : qsTr("Chercher")
                onClicked: root.scan.running ? root.backend.cancelRepertoireScan() : root.launch()
            }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
            visible: root.current
            text: root.scan.error ? root.scan.error
                : root.scan.running ? (root.scan.online ? qsTr("Position %1 sur %2 au plus, de la plus fréquente à la moins fréquente…").arg(root.scan.asked || 0).arg(root.scan.limit) : qsTr("Recherche…"))
                : controller.counted(qsTr("%1 position(s) examinée(s).").arg(root.scan.asked || 0))
        }
        TTabBar {
            id: section; Layout.fillWidth: true
            background: Rectangle {color: "transparent"; Rectangle {anchors.bottom: parent.bottom; width: parent.width; height: 1; color: palette.mid}}
            TTabButton {text: qsTr("Angles morts") + (root.current && root.scan.spots ? " · " + root.scan.spots.length : "")}
            TTabButton {objectName: "scanTraps"; text: qsTr("Pièges") + (root.current && root.scan.traps ? " · " + root.scan.traps.length : "")}
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
            text: section.currentIndex === 0 ? qsTr("Réponses fréquentes que vous n’avez pas préparées, de celle que vous rencontrerez le plus souvent à la plus rare.")
                                             : qsTr("Coups joués souvent et qui rapportent peu : ceux de l’adversaire à punir, les vôtres à éviter.")
        }
        ListView {
            id: list; objectName: "scanRows"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
            model: root.rows; ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                width: list.width; height: 116 * root.p.uiScale; radius: 4; color: root.palette.alternateBase
                RowLayout {
                    anchors.fill: parent; anchors.margins: 8; spacing: 12
                    MiniBoard {
                        Layout.preferredWidth: 100 * root.p.uiScale; Layout.preferredHeight: Layout.preferredWidth
                        fen: row.modelData.fen; lastMove: row.modelData.uci
                    }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 3
                        Label {
                            Layout.fillWidth: true; font.bold: true; elide: Text.ElideRight
                            text: row.modelData.san + (section.currentIndex === 0 ? "" : row.modelData.mine ? qsTr(" · à éviter") : qsTr(" · à punir"))
                        }
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.WordWrap
                            text: controller.counted(qsTr("Joué dans %1 % des cas (%2 partie(s)), marque %3 %").arg(root.percent(row.modelData.share)).arg(Number(row.modelData.count).toLocaleString(Qt.locale(), "f", 0)).arg(root.percent(row.modelData.score)))
                        }
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                            text: qsTr("Vous le verrez dans %1 % des parties de ce répertoire").arg(root.percent(row.modelData.chance))
                                  + (section.currentIndex === 1 && !row.modelData.mine && !row.modelData.prepared ? qsTr(" · réponse à préparer") : "")
                        }
                    }
                    TButton {
                        text: qsTr("Ouvrir"); enabled: !root.backend.busy
                        onClicked: {root.backend.openRepertoirePosition(root.repertoireId, row.modelData.fen); root.close(); root.positionOpened()}
                    }
                }
            }
            Label {
                anchors.centerIn: parent; width: parent.width - 40; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                visible: list.count === 0 && root.current && !root.scan.running && !root.scan.error && root.scan.asked !== undefined
                text: root.scan.asked ? qsTr("Rien à signaler.") : qsTr("Aucune position à examiner dans ce répertoire.")
            }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// L'examen du répertoire : une seule liste, la faute la plus coûteuse d'abord, et pour
// chacune ce qu'il y a à faire.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property double repertoireId: 0
    property string repertoireName: ""
    readonly property var p: backend.preferences
    readonly property var exam: Number(backend.repertoireExam.repertoire || 0) === repertoireId ? backend.repertoireExam : ({})
    readonly property var counts: exam.counts || ({})
    property string kind: ""
    readonly property var kinds: [
        {key: "", name: qsTr("Tout")}, {key: "refuted", name: qsTr("Réfutées")}, {key: "changed", name: qsTr("Moins bien jugées")},
        {key: "missing", name: qsTr("Réponses manquantes")}, {key: "forgotten", name: qsTr("Oubliées")}, {key: "rare", name: qsTr("Jamais jouées")}]
    readonly property var rows: (exam.rows || []).filter(r => !kind || r.kind === kind)
    signal positionOpened()
    signal reviewAsked()
    title: qsTr("Examen — %1").arg(repertoireName)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(820, parent.width - 24); height: Math.min(720, parent.height - 24)
    onAboutToShow: { kind = ""; backend.examineRepertoire(repertoireId) }
    onClosed: backend.stopJudging()
    function pawns(x) { return (x > 0 ? "+" : "") + Number(x).toLocaleString(Qt.locale(), "f", 1) }
    function percent(x) { return Number(x * 100).toLocaleString(Qt.locale(), "f", x < .1 ? 1 : 0) }
    function reason(r) {
        if (r.kind === "refuted") return qsTr("%1 donne %2 ; le moteur préfère %3, à %4.").arg(r.san).arg(pawns(r.score)).arg(r.bestSan).arg(pawns(r.best))
        if (r.kind === "changed") return qsTr("%1 : %2 pour %3, %4 pour %5.").arg(r.san).arg(pawns(r.oldScore)).arg(r.oldEngine).arg(pawns(r.score)).arg(r.engine)
        if (r.kind === "missing") return controller.counted(qsTr("%1, joué dans %2 partie(s), n’a pas de réponse préparée.").arg(r.san).arg(r.count))
        if (r.kind === "rare") return controller.counted(qsTr("%1 : %2 partie(s) sur %3. Cette suite vous prend du temps pour rien.").arg(r.san).arg(r.count).arg(r.total))
        return r.late > 30 ? controller.counted(qsTr("%1, à revoir depuis %2 jour(s).").arg(r.san).arg(r.late)) : controller.counted(qsTr("%1, manqué %2 fois sur %3.").arg(r.san).arg(r.missed).arg(r.reviews))
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.exam.error ? root.p.bad : root.p.muted
            text: root.exam.error ? root.exam.error
                : root.exam.judging ? (root.exam.total ? controller.counted(qsTr("Le moteur juge vos coups : %1 sur %2. Vous pouvez continuer à travailler.").arg(root.exam.done).arg(root.exam.total)) : qsTr("Le moteur démarre…"))
                : root.exam.loading ? qsTr("Lecture du répertoire…")
                : controller.counted(qsTr("%1 coup(s) sur %2 jugés%3.").arg(root.exam.judged || 0).arg(root.exam.moves || 0).arg(root.exam.engine ? qsTr(" par %1").arg(root.exam.engine) : ""))
        }
        ProgressBar { Layout.fillWidth: true; visible: !!root.exam.judging; from: 0; to: Math.max(1, root.exam.total || 1); value: root.exam.done || 0 }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
            Repeater {
                model: root.kinds
                TChip {
                    required property var modelData
                    readonly property int amount: modelData.key ? root.counts[modelData.key] || 0 : (root.exam.rows || []).length
                    visible: !modelData.key || amount > 0
                    text: modelData.name + " · " + amount; checked: root.kind === modelData.key; onToggled: root.kind = modelData.key
                }
            }
            TButton {
                objectName: "examJudge"; accent: !root.exam.judging
                text: root.exam.judging ? qsTr("Arrêter") : qsTr("Faire juger par le moteur")
                onClicked: root.exam.judging ? root.backend.stopJudging() : root.backend.judgeRepertoire(root.repertoireId)
            }
            TButton { visible: (root.counts.forgotten || 0) > 0; text: qsTr("Réviser les oubliées"); enabled: !root.backend.busy && !root.backend.state.training; onClicked: { root.close(); root.reviewAsked() } }
        }
        ListView {
            id: list; objectName: "examRows"
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6; model: root.rows
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                width: list.width; height: Math.max(104 * root.p.uiScale, body.implicitHeight + 16); radius: 4; color: root.palette.alternateBase
                RowLayout {
                    id: body
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 8 }
                    spacing: 12
                    MiniBoard { Layout.preferredWidth: 88 * root.p.uiScale; Layout.preferredHeight: Layout.preferredWidth; fen: row.modelData.fen; lastMove: row.modelData.uci; flipped: root.backend.repertoireState.white === false }
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 3
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; font.weight: Font.DemiBold
                                color: row.modelData.kind === "refuted" || row.modelData.kind === "changed" ? root.p.bad : palette.text
                                text: (root.kinds.find(k => k.key === row.modelData.kind) || {name: ""}).name }
                        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.reason(row.modelData) }
                        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Atteinte dans %1 % des parties de ce répertoire").arg(root.percent(row.modelData.chance || 0)) }
                    }
                    TButton { text: qsTr("Ouvrir"); enabled: !root.backend.busy; onClicked: { root.backend.openRepertoirePosition(root.repertoireId, row.modelData.fen); root.close(); root.positionOpened() } }
                }
            }
            Label {
                anchors.centerIn: parent; width: parent.width - 40; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                visible: list.count === 0 && !root.exam.loading && !root.exam.judging && !root.exam.error
                text: (root.exam.judged || 0) < (root.exam.moves || 0) ? qsTr("Rien à signaler pour l’instant. Le moteur n’a pas encore jugé tous vos coups.") : qsTr("Rien à signaler.")
            }
        }
    }
}

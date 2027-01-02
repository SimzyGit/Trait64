// SPDX-License-Identifier: AGPL-3.0-or-later
// Organiser un répertoire : ses lignes de la plus fréquente à la plus rare et ce qui reste à
// préparer, les ordres de coups qui y ramènent, un second choix par position, et son histoire.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property double repertoireId: 0
    readonly property var p: backend.preferences
    readonly property var plan: backend.repertoirePlan || ({})
    readonly property var parts: ["lines", "orders", "backup", "unmet", "history"]
    readonly property string part: parts[tabs.currentIndex]
    readonly property bool ready: plan.part === part && !plan.running
    // Une partie sur N : les lignes et les trous plus rares que l'objectif se laissent de côté.
    readonly property int goal: [20, 50, 100, 200, 500][aim.currentIndex]
    readonly property var lines: (ready && part === "lines" ? plan.lines : []) || []
    readonly property var gaps: ((ready && part === "lines" ? plan.gaps : []) || []).filter(g => g.chance * goal >= 1)
    readonly property int worth: lines.filter(l => !l.reserve && l.chance * goal >= 1).length
    signal positionOpened()
    title: qsTr("Organiser le répertoire")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(880, parent.width - 24); height: Math.min(680, parent.height - 24)
    function load() { if (visible) backend.planRepertoire(repertoireId, part) }
    function oneIn(chance) { return qsTr("1 partie sur %1").arg(Math.max(1, Math.round(1 / Math.max(chance, .0001)))) }
    function open_(fen) { backend.openRepertoirePosition(repertoireId, fen); close(); positionOpened() }
    function move(m) { return m.games ? qsTr("%1 · %2 % en %3").arg(m.san).arg(m.score).arg(backend.counted(qsTr("%1 partie(s)").arg(m.games))) : m.san }
    onOpened: load()
    onPartChanged: load() // et non sur l’onglet : « part » n’y serait pas encore à jour
    Connections { target: root.backend; enabled: root.visible; function onRepertoiresChanged() { again.restart() } }
    Timer { id: again; interval: 400; onTriggered: root.load() }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        TTabBar {
            id: tabs; objectName: "planTabs"; Layout.fillWidth: true
            TTabButton { text: qsTr("Lignes et objectif") }
            TTabButton { text: qsTr("Ordres de coups") }
            TTabButton { text: qsTr("Plan B") }
            TTabButton { text: qsTr("Jamais vues") }
            TTabButton { text: qsTr("Historique") }
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8; visible: root.part === "lines"
            Label { text: qsTr("Tout préparer de ce qui arrive au moins"); height: aim.height; verticalAlignment: Text.AlignVCenter }
            TComboBox { id: aim; objectName: "planGoal"; currentIndex: 2; translateOptions: false; model: [20, 50, 100, 200, 500].map(n => qsTr("1 partie sur %1").arg(n)) }
        }
        ColumnLayout {
            Layout.fillWidth: true; visible: root.ready && root.part === "lines"; spacing: 4
            Label {
                objectName: "planSummary"; Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Le répertoire répond à %1 % des parties de la bibliothèque.").arg(Math.round(100 * (root.plan.coverage || 0))) + " "
                    + (root.gaps.length ? root.backend.counted(qsTr("Il manque %1 réponse(s) pour l’objectif.").arg(root.gaps.length)) : qsTr("L’objectif est atteint."))
            }
            ProgressBar { Layout.fillWidth: true; value: root.worth / Math.max(1, root.worth + root.gaps.length) }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; visible: root.part === "unmet"
            text: qsTr("Vos parties passent souvent à côté de ces coups sans qu’ils soient jamais joués contre vous. Mettre une ligne de côté allège vos révisions ; rien n’est perdu, elle passe dans un second répertoire.")
        }
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: !root.ready; running: visible }
        ListView {
            id: list; objectName: "planList"; Layout.fillWidth: true; Layout.fillHeight: true; visible: root.ready; clip: true; spacing: 2
            ScrollBar.vertical: ScrollBar {}
            // Les trous d'abord : c'est ce qui reste à faire.
            model: !root.ready ? [] : root.part === "lines" ? root.gaps.map(g => Object.assign({gap: true}, g)).concat(root.lines) : (root.plan.rows || [])
            delegate: ItemDelegate {
                id: row
                required property var modelData
                required property int index
                width: list.width - 12; padding: 8
                Accessible.name: first.text + ", " + second.text
                onClicked: if (modelData.fen) root.open_(modelData.fen)
                contentItem: RowLayout {
                    spacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 2
                        Label {
                            id: first; Layout.fillWidth: true; wrapMode: Text.WordWrap; maximumLineCount: 3; elide: Text.ElideRight
                            color: row.modelData.gap ? root.p.bad : palette.text
                            text: root.part === "lines" ? (row.modelData.gap ? qsTr("À préparer : %1").arg(row.modelData.san) : row.modelData.line)
                                : root.part === "orders" ? row.modelData.line
                                : root.part === "backup" ? qsTr("Principal : %1").arg(root.move(row.modelData.main || {})) + "\n" + qsTr("Second : %1").arg(root.move(row.modelData.second || {}))
                                : root.part === "unmet" ? row.modelData.line + (row.modelData.line ? " " : "") + (row.modelData.san || "")
                                : new Date(row.modelData.day + "T12:00:00").toLocaleDateString(Qt.locale(root.p.language || ""), Locale.LongFormat)
                        }
                        Label {
                            id: second; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; visible: text !== ""
                            text: root.part === "lines" ? [root.oneIn(row.modelData.chance), row.modelData.reserve ? qsTr("second choix") : "",
                                                           row.modelData.due ? root.backend.counted(qsTr("%1 position(s) à revoir").arg(row.modelData.due)) : ""].filter(t => t).join(" · ")
                                : root.part === "orders" ? root.backend.counted(qsTr("Cet ordre mène à une position préparée dans %1 partie(s) sur %2.").arg(row.modelData.count).arg(row.modelData.total))
                                : root.part === "backup" ? root.oneIn(row.modelData.chance) + (row.modelData.ready ? "" : " · " + qsTr("proposé d’après la bibliothèque"))
                                : root.part === "unmet" ? root.backend.counted(qsTr("%1 occasion(s) dans vos parties, jamais ce coup").arg(row.modelData.occasions)) + " · " + root.backend.counted(qsTr("%1 carte(s) à réviser").arg(row.modelData.cards))
                                : [row.modelData.added ? qsTr("Ajoutés : %1").arg(row.modelData.added) : "", row.modelData.removed ? qsTr("Retirés : %1").arg(row.modelData.removed) : "",
                                   row.modelData.changed ? qsTr("Modifiés : %1").arg(row.modelData.changed) : ""].filter(t => t).join(" · ")
                                  + ((row.modelData.changes || []).length ? "\n" + row.modelData.changes.map(c => (c.kind > 0 ? "+" : c.kind < 0 ? "−" : "~") + c.san).join("  ") : "")
                        }
                    }
                    TButton {
                        visible: root.part === "orders"; flat: true; text: qsTr("Voir la partie"); onClicked: { root.backend.loadGameAt(row.modelData.game, row.modelData.fen); root.close(); root.positionOpened() }
                    }
                    TButton {
                        objectName: "planAside" + row.index; visible: root.part === "unmet"; text: qsTr("Mettre de côté")
                        Accessible.name: qsTr("Mettre de côté") + " : " + first.text
                        onClicked: root.backend.setRepertoireAside(root.repertoireId, row.modelData.fen, row.modelData.uci)
                    }
                    TButton {
                        objectName: "planSecond" + row.index; visible: root.part === "backup"
                        text: row.modelData.ready ? qsTr("Jouer le second") : qsTr("Ajouter")
                        ToolTip.visible: hovered; ToolTip.text: row.modelData.ready ? qsTr("Le second choix devient le coup principal ; l’autre reste en réserve.") : qsTr("Le coup entre au répertoire comme second choix.")
                        onClicked: row.modelData.ready ? root.backend.editRepertoireMove(root.repertoireId, row.modelData.fen, row.modelData.second.uci, row.modelData.second.note || "", true)
                                                       : root.backend.addBackupMove(root.repertoireId, row.modelData.fen, row.modelData.second.uci)
                    }
                }
            }
            Label {
                anchors.centerIn: parent; width: parent.width - 40; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; color: palette.placeholderText
                visible: root.ready && list.count === 0
                text: root.part === "lines" ? qsTr("Ce répertoire n’a pas encore de ligne.")
                    : root.part === "orders" ? qsTr("Aucune partie de la bibliothèque n’arrive dans ce répertoire par un autre chemin.")
                    : root.part === "backup" ? qsTr("Aucun second choix à proposer : il faut dix parties au moins d’un autre coup.")
                    : root.part === "unmet" ? qsTr("Rien à alléger : chaque ligne s’est présentée, ou n’a pas encore eu cinq occasions.")
                    : qsTr("L’historique commence aujourd’hui : chaque coup ajouté, retiré ou modifié s’y inscrira.")
            }
        }
    }
}

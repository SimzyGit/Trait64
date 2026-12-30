// SPDX-License-Identifier: AGPL-3.0-or-later
// Où l'on gagne et où l'on perd : le résultat par structure de pions et par type de position,
// comparé à ce que l'Elo des adversaires laissait attendre. Pour soi, ou pour l'adversaire
// que l'on prépare (`profileIndex` négatif) : on y lit alors quoi viser et quoi éviter.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken

Item {
    id: root
    required property var backend
    property int profileIndex: 0
    readonly property bool opponent: profileIndex < 0
    readonly property var p: backend.preferences
    readonly property real ui: p.textScale
    property var report: ({})
    property bool reading: false
    property string open: "" // la ligne dont les parties sont dépliées
    property int order: 0    // 0 du plus faible au plus fort, 1 par nombre de parties
    property bool formationsOnly: false
    readonly property var rows: {
        var kept = (report.rows || []).filter(r => !formationsOnly || r.index < 16)
        return order === 1 ? kept.slice().sort((a, b) => b.games - a.games) : kept
    }
    signal gameOpened()

    function refresh() { if (visible && backend) { reading = true; backend.requestTerrains(profileIndex) } }
    onVisibleChanged: refresh()
    onProfileIndexChanged: { report = {}; refresh() }
    Component.onCompleted: refresh()
    Connections {
        target: root.backend
        function onTerrainsReady(profile, report) { if (profile === root.profileIndex) { root.report = report; root.reading = false } }
        function onLibraryChanged() { later.restart() }
        function onOpponentChanged() { if (root.opponent) { root.report = {}; later.restart() } }
    }
    Timer { id: later; interval: 1500; onTriggered: root.refresh() }

    function label(row) {
        var name = backend.terrainName(row.index)
        if (row.role === "own") return opponent ? qsTr("%1, pour lui").arg(name) : qsTr("%1, pour vous").arg(name)
        if (row.role === "against") return opponent ? qsTr("%1, contre lui").arg(name) : qsTr("%1, contre vous").arg(name)
        return name
    }
    function signed(value) { return (value > 0 ? "+" : value < 0 ? "−" : "") + Math.abs(value) }
    readonly property color good: !p.lightTheme ? "#7fb685" : controller.preferences.good
    readonly property color bad: !p.lightTheme ? "#d98a7c" : controller.preferences.bad
    function tint(row) { return !row.sure ? p.muted : row.gap > 0 ? good : bad }
    function train(index) { trainer.open(); trainer.item.pick(index) }

    LazyDialog { id: trainer; parent: Overlay.overlay; Formations { backend: root.backend; profileIndex: Math.max(0, root.profileIndex) } }

    component Summary: Rectangle {
        id: card
        property string title
        property var entries: []
        property string none
        property color accent: root.p.muted
        Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop
        implicitHeight: lines.implicitHeight + 20
        color: root.p.panel; border.color: root.p.line; radius: 4
        Rectangle { width: 3; height: parent.height; color: card.accent; radius: 4 }
        ColumnLayout {
            id: lines
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10; leftMargin: 14 }
            spacing: 5
            Label { text: card.title; font.weight: Font.DemiBold }
            Label { visible: card.entries.length === 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: card.none }
            Repeater {
                model: card.entries.length
                RowLayout {
                    id: line
                    required property int index
                    readonly property var row: card.entries[index] || ({})
                    Layout.fillWidth: true; spacing: 6
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 0
                        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.label(line.row) }
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; font.pixelSize: Math.round(11 * root.ui)
                            text: controller.counted(qsTr("%1 % en %2 partie(s) · %3 pts").arg(line.row.score).arg(line.row.games).arg(root.signed(line.row.gap)))
                                  + ((line.row.openings || []).length ? " · " + line.row.openings.join(", ") : "")
                                  + (line.row.mine && line.row.mine.games ? "\n" + controller.counted(qsTr("Vous : %1 % en %2 partie(s)").arg(line.row.mine.score).arg(line.row.mine.games)) : "")
                        }
                    }
                    TButton { visible: line.row.index < 16; text: qsTr("Travailler"); onClicked: root.train(line.row.index) }
                }
            }
        }
    }

    EmptyState {
        anchors.centerIn: parent; width: Math.min(420, parent.width - 24)
        visible: !root.reading && !(root.report.games > 0)
        icon: "qrc:/assets/icons/board.svg"
        title: root.report.error ? root.backend.uiText(root.report.error) : qsTr("Aucune partie terminée à lire.")
        hint: root.opponent ? "" : qsTr("Rattachez un compte Lichess ou Chess.com à ce profil, ou importez vos parties.")
    }
    BusyIndicator { anchors.centerIn: parent; running: root.reading && !(root.report.games > 0); visible: running }

    ScrollView {
        id: view
        anchors.fill: parent; visible: root.report.games > 0; clip: true; contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: view.availableWidth - 8; spacing: 12
            Label {
                objectName: "terrainHeadline"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                text: controller.counted(qsTr("%1 partie(s) lue(s), score %2 %.").arg(root.report.games || 0).arg(root.report.score || 0)) + " "
                      + qsTr("L’écart, en points de pourcentage, tient compte de l’Elo des adversaires ; en gris, trop peu de parties pour conclure.")
                      + (root.report.unread > 0 ? " " + controller.counted(qsTr("%1 partie(s) reste(nt) à classer.").arg(root.report.unread)) : "")
            }
            GridLayout {
                Layout.fillWidth: true; columns: view.availableWidth < 560 ? 1 : 2; columnSpacing: 12; rowSpacing: 12
                Summary { objectName: "terrainAim"; visible: root.opponent; title: qsTr("À viser contre lui"); accent: root.good; entries: root.report.aim || []; none: qsTr("Rien ne ressort encore : il faut au moins cinq parties par structure.") }
                Summary { objectName: "terrainAvoid"; visible: root.opponent; title: qsTr("À éviter contre lui"); accent: root.bad; entries: root.report.avoid || []; none: qsTr("Aucun terrain où il fait nettement mieux que vous.") }
                Summary { objectName: "terrainWeak"; title: root.opponent ? qsTr("Ses points faibles") : qsTr("Vos points faibles"); accent: root.opponent ? root.good : root.bad; entries: root.report.weaknesses || []; none: qsTr("Aucune structure nettement en dessous de la moyenne.") }
                Summary { objectName: "terrainStrong"; title: root.opponent ? qsTr("Ses points forts") : qsTr("Vos points forts"); accent: root.opponent ? root.bad : root.good; entries: root.report.strengths || []; none: qsTr("Aucune structure nettement au-dessus de la moyenne.") }
            }
            Flow {
                Layout.fillWidth: true; spacing: 6
                TChip { text: qsTr("Du plus faible au plus fort"); checked: root.order === 0; onClicked: { root.order = 0; checked = true } }
                TChip { text: qsTr("Les plus jouées"); checked: root.order === 1; onClicked: { root.order = 1; checked = true } }
                TChip { text: qsTr("Structures de pions seulement"); checked: root.formationsOnly; onToggled: root.formationsOnly = checked }
            }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 0
                Repeater {
                    objectName: "terrainRows"; model: root.rows.length
                    ColumnLayout {
                        id: entry
                        required property int index
                        readonly property var row: root.rows[index] || ({})
                        readonly property string key: row.index + "/" + row.role
                        Layout.fillWidth: true; spacing: 0
                        ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                            Layout.fillWidth: true; padding: 6; implicitHeight: 32 * root.ui
                            onClicked: root.open = root.open === entry.key ? "" : entry.key
                            contentItem: RowLayout {
                                spacing: 10
                                Label { Layout.preferredWidth: view.availableWidth * (view.availableWidth < 560 ? .46 : .38); elide: Text.ElideRight; text: root.label(entry.row) }
                                // L'écart, à gauche ou à droite de sa moyenne.
                                Item {
                                    Layout.fillWidth: true; Layout.minimumWidth: 40; implicitHeight: 10
                                    Rectangle { x: parent.width / 2; width: 1; height: parent.height; color: root.p.line }
                                    Rectangle {
                                        readonly property real part: Math.min(1, Math.abs(entry.row.gap || 0) / 40) * parent.width / 2
                                        x: entry.row.gap < 0 ? parent.width / 2 - part : parent.width / 2
                                        y: 2; width: part; height: parent.height - 4; radius: 4; color: root.tint(entry.row)
                                    }
                                }
                                Label { Layout.preferredWidth: 34 * root.ui; horizontalAlignment: Text.AlignRight; text: root.signed(entry.row.gap || 0); color: root.tint(entry.row) }
                                Label { Layout.preferredWidth: 40 * root.ui; horizontalAlignment: Text.AlignRight; text: (entry.row.score || 0) + " %" }
                                Label { Layout.preferredWidth: 40 * root.ui; horizontalAlignment: Text.AlignRight; text: entry.row.games || 0; color: root.p.muted }
                            }
                        }
                        ColumnLayout {
                            visible: root.open === entry.key; Layout.fillWidth: true; Layout.leftMargin: 14; Layout.bottomMargin: 6; spacing: 2
                            Label {
                                visible: entry.row.accuracy !== undefined && entry.row.accuracy !== null; color: root.p.muted
                                text: qsTr("Précision : %1 % (%2 % en moyenne)").arg(entry.row.accuracy).arg(root.report.accuracy)
                            }
                            Repeater {
                                model: root.open === entry.key ? (entry.row.samples || []).length : 0
                                ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                                    id: sample
                                    required property int index
                                    readonly property var game: entry.row.samples[index] || ({})
                                    Layout.fillWidth: true; padding: 4
                                    contentItem: Label { textFormat: Text.PlainText; elide: Text.ElideRight; text: sample.game.date + " · " + sample.game.white + " – " + sample.game.black + " · " + sample.game.result }
                                    onClicked: { root.backend.loadGameAtPly(sample.game.id, sample.game.ply); root.gameOpened() }
                                }
                            }
                        }
                        Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.p.line; opacity: .6 }
                    }
                }
            }
        }
    }
}

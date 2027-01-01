// SPDX-License-Identifier: AGPL-3.0-or-later
// Les interclubs : l'effectif d'une équipe, la composition dans l'ordre des Elo, le score du match.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    readonly property var teams: backend.clubSquads
    property int current: 0
    readonly property var team: teams[current] || null
    readonly property var players: team ? team.players || [] : []
    readonly property var matches: team ? team.matches || [] : []
    property int shown: 0
    readonly property var match: matches[shown] || null
    title: qsTr("Interclubs")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(820, parent.width - 32); height: Math.min(680, parent.height - 32)
    function keep(change) { backend.saveClubTeam(Object.assign({}, team, change)) }
    function keepMatch(change) { keep({matches: matches.map((m, i) => i === shown ? Object.assign({}, m, change) : m)}) }
    function keepBoard(index, change) { keepMatch({boards: match.boards.map((b, i) => i === index ? Object.assign({}, b, change) : b)}) }
    function points(m, ours) { return (m.boards || []).reduce((s, b) => typeof b.result === "number" ? s + (ours ? b.result : 1 - b.result) : s, 0) }
    function text(v) { return Math.floor(v) + (v % 1 ? "½" : "") }
    // Un joueur ne passe pas devant un mieux classé de plus de `tolerance` points.
    function misplaced(boards) {
        const limit = team.tolerance ?? 100
        for (let i = 0; i < boards.length; ++i) for (let k = i + 1; k < boards.length; ++k)
            if (boards[i].elo && boards[k].elo && boards[k].elo - boards[i].elo > limit)
                return qsTr("%1 (échiquier %2) a plus de %3 points de plus que %4 (échiquier %5).").arg(boards[k].name).arg(k + 1).arg(limit).arg(boards[i].name).arg(i + 1)
        return ""
    }
    readonly property string warning: match ? misplaced(match.boards) : ""
    readonly property var season: players.map(player => {
        const games = [].concat(...matches.map(m => (m.boards || []).filter(b => b.name === player.name && typeof b.result === "number")))
        return Object.assign({games: games.length, score: games.reduce((s, b) => s + b.result, 0)}, player)
    })
    function readPlayers(text) {
        return text.split("\n").map(l => l.trim()).filter(Boolean).slice(0, 60).map(l => { const m = l.match(/^(.*?)[\s;,]+(\d{3,4})$/); return m ? {name: m[1].trim().slice(0, 80), elo: Number(m[2])} : {name: l.slice(0, 80), elo: 0} }).sort((a, b) => b.elo - a.elo)
    }
    function lineup() { return match.boards.map((b, i) => (i + 1) + ". " + b.name + (b.elo ? " (" + b.elo + ")" : "") + " – " + (b.rival || "…") + (b.rivalElo ? " (" + b.rivalElo + ")" : "") + (typeof b.result === "number" ? "  " + (b.result === .5 ? "½-½" : b.result + "-" + (1 - b.result)) : "")).join("\n") }
    TDialog {
        id: editor; anchors.centerIn: parent; modal: true; width: Math.min(460, root.width - 32); height: Math.min(460, root.height - 32); standardButtons: Dialog.Cancel | Dialog.Ok
        property bool fresh: true
        title: fresh ? qsTr("Nouvelle équipe") : qsTr("Modifier l’équipe")
        function start(isNew) { fresh = isNew; label.text = isNew ? "" : root.team.name; list.text = isNew ? "" : root.players.map(x => x.name + (x.elo ? " " + x.elo : "")).join("\n"); limit.value = isNew ? 100 : root.team.tolerance ?? 100; open() }
        ColumnLayout {
            anchors.fill: parent; spacing: 8
            TTextField { id: label; objectName: "teamName"; Layout.fillWidth: true; placeholderText: qsTr("Nom de l’équipe") }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Un joueur par ligne, suivi de son Elo.") }
            TTextArea { id: list; objectName: "teamPlayers"; Layout.fillWidth: true; Layout.fillHeight: true; placeholderText: "Dupont Jeanne 1850\nMartin Paul 1720" }
            RowLayout { Label { text: qsTr("Écart toléré dans l’ordre des échiquiers"); Layout.fillWidth: true; wrapMode: Text.WordWrap } TSpinBox { id: limit; from: 0; to: 400; stepSize: 10; value: 100 } }
        }
        onAccepted: {
            const value = {name: label.text.trim().slice(0, 120) || qsTr("Mon équipe"), players: root.readPlayers(list.text), tolerance: limit.value}
            if (fresh) { root.backend.saveClubTeam(Object.assign({matches: []}, value)); root.current = root.teams.length - 1; root.shown = 0 } else root.keep(value)
        }
    }
    TextEdit { id: copied; visible: false }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Flow {
            Layout.fillWidth: true; spacing: 8
            TComboBox { visible: root.teams.length > 0; width: 220 * root.p.uiScale; model: root.teams.map(t => t.name); currentIndex: root.current; onActivated: { root.current = currentIndex; root.shown = 0 } }
            TButton { objectName: "newTeam"; text: qsTr("Nouvelle équipe…"); accent: !root.teams.length; onClicked: editor.start(true) }
            TButton { visible: !!root.team; text: qsTr("Modifier…"); onClicked: editor.start(false) }
            TButton { visible: !!root.team; text: qsTr("Supprimer"); flat: true; onClicked: confirm.open() }
        }
        Label { visible: !root.team; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Créez votre équipe avec ses joueurs et leurs Elo. Trait64 propose la composition, vérifie l’ordre des échiquiers et tient le score du match et de la saison.") }
        ScrollView {
            id: page; visible: !!root.team; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth; ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                width: page.availableWidth - 10; spacing: 8
                Flow {
                    Layout.fillWidth: true; spacing: 8
                    TComboBox { visible: root.matches.length > 0; width: 240 * root.p.uiScale; model: root.matches.map(m => (m.rival || qsTr("Match")) + " · " + m.date); currentIndex: root.shown; onActivated: root.shown = currentIndex }
                    TSpinBox { id: size; Accessible.name: qsTr("Nombre d’échiquiers"); from: 2; to: 16; value: 8; textFromValue: v => qsTr("%1 échiquiers").arg(v); valueFromText: t => parseInt(t) || 8 }
                    TButton {
                        objectName: "newMatch"; text: qsTr("Nouveau match"); enabled: root.players.length > 1
                        onClicked: {
                            const boards = root.players.slice(0, size.value).map(x => ({name: x.name, elo: x.elo, rival: "", rivalElo: 0, result: null}))
                            root.keep({matches: [{date: new Date().toISOString().slice(0, 10), rival: "", white: true, boards: boards}].concat(root.matches)}); root.shown = 0
                        }
                    }
                }
                Flow {
                    visible: !!root.match; Layout.fillWidth: true; spacing: 8
                    TTextField { width: 220 * root.p.uiScale; placeholderText: qsTr("Équipe adverse"); text: root.match ? root.match.rival : ""; onEditingFinished: root.keepMatch({rival: text.trim().slice(0, 120)}) }
                    TCheckBox { text: qsTr("Blancs au premier échiquier"); checked: !!root.match && !!root.match.white; onToggled: root.keepMatch({white: checked}) }
                    Label { objectName: "matchScore"; height: 30 * root.p.uiScale; verticalAlignment: Text.AlignVCenter; font.weight: Font.Bold; font.pixelSize: Math.round(18 * root.p.textScale); text: root.match ? root.text(root.points(root.match, true)) + " – " + root.text(root.points(root.match, false)) : "" }
                    TButton { text: qsTr("Copier la feuille"); onClicked: { copied.text = root.lineup(); copied.selectAll(); copied.copy() } }
                    TButton { text: qsTr("Supprimer le match"); flat: true; onClicked: { root.keep({matches: root.matches.filter((m, i) => i !== root.shown)}); root.shown = 0 } }
                }
                Label { visible: root.warning !== ""; objectName: "boardOrderWarning"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.bad; text: root.warning }
                Rows {
                    model: root.match ? root.match.boards.length : 0
                    RowLayout {
                        id: board
                        required property int index
                        readonly property var b: root.match && root.match.boards[index] || ({})
                        Layout.fillWidth: true; spacing: 8
                        Rectangle { implicitWidth: 14; implicitHeight: 14; radius: 3; border.color: palette.mid; color: (board.index % 2 === 0) === !!(root.match && root.match.white) ? "#f4f1e8" : "#2b2b2b"; Accessible.name: qsTr("Échiquier %1").arg(board.index + 1) }
                        TComboBox { Layout.fillWidth: true; Layout.minimumWidth: 90; model: root.players.map(x => x.name + (x.elo ? " · " + x.elo : "")); currentIndex: root.players.findIndex(x => x.name === board.b.name)
                                    onActivated: root.keepBoard(board.index, {name: root.players[currentIndex].name, elo: root.players[currentIndex].elo}) }
                        TTextField { Layout.fillWidth: true; Layout.minimumWidth: 80; placeholderText: qsTr("Adversaire"); text: board.b.rival || ""; onEditingFinished: root.keepBoard(board.index, {rival: text.trim().slice(0, 80)}) }
                        TTextField { Layout.preferredWidth: 60; placeholderText: qsTr("Elo"); inputMethodHints: Qt.ImhDigitsOnly; text: board.b.rivalElo || ""; onEditingFinished: root.keepBoard(board.index, {rivalElo: Math.min(3500, parseInt(text) || 0)}) }
                        TComboBox { objectName: "boardResult" + board.index; Layout.preferredWidth: 74 * root.p.uiScale; model: ["–", "1", "½", "0"]; Accessible.name: qsTr("Résultat"); currentIndex: typeof board.b.result === "number" ? [1, .5, 0].indexOf(board.b.result) + 1 : 0
                                    onActivated: root.keepBoard(board.index, {result: [null, 1, .5, 0][currentIndex]}) }
                    }
                }
                Label { visible: root.matches.length > 0; Layout.topMargin: 10; font.weight: Font.DemiBold; text: qsTr("La saison") }
                Rows {
                    model: root.matches.length ? root.season.filter(s => s.games > 0) : []
                    RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; text: modelData.name }
                        Label { text: root.text(modelData.score) + "/" + modelData.games }
                    }
                }
            }
        }
        Item { visible: !root.team; Layout.fillHeight: true }
    }
    TDialog { id: confirm; anchors.centerIn: parent; modal: true; width: Math.min(420, parent.width - 32); title: qsTr("Supprimer l’équipe"); standardButtons: Dialog.Cancel | Dialog.Ok
        ColumnLayout { anchors.fill: parent; Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("L’équipe, ses matchs et ses résultats seront effacés.") } }
        onAccepted: { root.backend.removeClubTeam(root.team.id); root.current = 0; root.shown = 0 } }
}

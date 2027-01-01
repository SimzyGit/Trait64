// SPDX-License-Identifier: AGPL-3.0-or-later
// Quand vous jouez bien, et quand vous feriez mieux d'aller dormir : score et fautes selon le
// moment de la journée, le rang dans la session, la ronde et la partie d'avant.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    property var habits: ({})
    readonly property real ui: backend.preferences.uiScale
    readonly property bool narrow: width < 460 * ui
    readonly property var all: habits.overall || ({})
    // [titre, [[texte, ligne]…]], sans les lignes trop maigres pour dire quelque chose.
    readonly property var groups: {
        const h = habits, moments = h.moments || [], ranks = h.sessionRanks || [], rounds = h.rounds || []
        return [
            [qsTr("Moment de la journée"), [[qsTr("Matin (6 h à midi)"), moments[1]], [qsTr("Après-midi"), moments[2]],
                                            [qsTr("Soir (après 18 h)"), moments[3]], [qsTr("Nuit (minuit à 6 h)"), moments[0]]]],
            [qsTr("Dans une session"), [[qsTr("1re partie"), ranks[0]], [qsTr("2e et 3e"), ranks[1]], [qsTr("4e à 6e"), ranks[2]], [qsTr("7e et au-delà"), ranks[3]],
                                        [qsTr("Juste après une victoire"), h.afterWin], [qsTr("Juste après une défaite"), h.afterLoss]]],
            [qsTr("En tournoi"), [[qsTr("Rondes 1 à 3"), rounds[0]], [qsTr("Rondes 4 à 6"), rounds[1]], [qsTr("Ronde 7 et après"), rounds[2]],
                                  [qsTr("Première partie du jour"), h.firstOfDay], [qsTr("Autres parties du jour"), h.laterOfDay],
                                  [qsTr("Après une défaite à la ronde d’avant"), h.afterBoardLoss]]]
        ].map(g => [g[0], g[1].filter(r => r[1] && r[1].games >= 3)]).filter(g => g[1].length > 1)
    }
    // Le moment le plus cher : la ligne où le score tombe le plus bas sous votre moyenne.
    readonly property var worst: {
        let found = null
        for (const group of groups)
            for (const row of group[1])
                if (row[1].games >= 10 && all.score - row[1].score >= 8 && (!found || row[1].score < found[1].score)) found = row
        return found
    }
    visible: groups.length > 0; spacing: 4
    Label { text: qsTr("Heure et fatigue"); font.weight: Font.DemiBold }
    Label {
        objectName: "fatigueAdvice"
        Layout.fillWidth: true; wrapMode: Text.WordWrap
        text: root.worst ? qsTr("Votre point faible : « %1 », %2 % contre %3 % en moyenne.").arg(root.worst[0]).arg(root.worst[1].score).arg(root.all.score)
                         : qsTr("Aucun moment ne vous coûte nettement des points.")
    }
    Rows {
        model: root.groups.length
        GridLayout {
            id: group
            required property int index
            readonly property var entry: root.groups[index] || ["", []]
            Layout.fillWidth: true; Layout.topMargin: 6; columns: 4; columnSpacing: 12; rowSpacing: 3
            component Cell: Label { Layout.alignment: Qt.AlignRight; horizontalAlignment: Text.AlignRight }
            Label { Layout.fillWidth: true; text: group.entry[0]; color: palette.placeholderText; elide: Text.ElideRight }
            Cell { text: qsTr("Parties"); color: palette.placeholderText }
            Cell { text: qsTr("Score"); color: palette.placeholderText }
            Cell {
                text: root.narrow ? qsTr("Fautes") : qsTr("Fautes pour 100 coups"); color: palette.placeholderText
                HoverHandler { id: errorsHover }
                ToolTip.visible: errorsHover.hovered; ToolTip.text: qsTr("Fautes et gaffes relevées par le moteur, pour cent de vos coups, dans les parties passées en revue.")
            }
            Rows {
                model: group.entry[1].length * 4
                Cell {
                    required property int index
                    readonly property int column: index % 4
                    readonly property var line: group.entry[1][Math.floor(index / 4)] || ["", {}]
                    readonly property var data: line[1]
                    Layout.fillWidth: column === 0; Layout.alignment: column === 0 ? Qt.AlignLeft : Qt.AlignRight
                    horizontalAlignment: column === 0 ? Text.AlignLeft : Text.AlignRight
                    elide: column === 0 ? Text.ElideRight : Text.ElideNone
                    text: [line[0], data.games, data.score + " %", data.errors === undefined || data.errors === null ? "—" : data.errors.toLocaleString(Qt.locale(), "f", 1)][column]
                    color: column !== 2 || data.games < 10 ? palette.windowText
                         : data.score - root.all.score >= 5 ? controller.preferences.good : root.all.score - data.score >= 5 ? controller.preferences.bad : palette.windowText
                }
            }
        }
    }
}

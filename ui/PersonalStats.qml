// SPDX-License-Identifier: AGPL-3.0-or-later
// Les statistiques d'un profil, tous ses comptes réunis : force par cadence (en ligne et
// FIDE), performance par ouverture, régularité des douze dernières semaines.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: root
    required property var backend
    property int profileIndex: 0
    property var stats: ({})
    readonly property var names: ({bullet: qsTr("Bullet"), blitz: qsTr("Blitz"), rapid: qsTr("Rapide"),
                                   classical: qsTr("Lente"), correspondence: qsTr("Par correspondance")})
    function refresh() { stats = backend.personalStats(profileIndex) }
    onProfileIndexChanged: refresh()
    Component.onCompleted: refresh()
    Connections { target: root.backend; function onLibraryChanged() { root.refresh() } }
    contentWidth: availableWidth; clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ColumnLayout {
        width: root.availableWidth; spacing: 12
        Label {
            visible: !root.stats.ready || ((root.stats.cadences || []).length === 0)
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Aucune partie de ce profil dans la bibliothèque : rattachez-lui un compte et synchronisez-le.")
        }
        Label { text: qsTr("Force par cadence"); font.weight: Font.DemiBold; visible: (root.stats.cadences || []).length > 0 }
        GridLayout {
            columns: 5; columnSpacing: 16; rowSpacing: 4; Layout.fillWidth: true
            visible: (root.stats.cadences || []).length > 0
            Label { text: qsTr("Cadence"); color: palette.placeholderText }
            Label { text: qsTr("Classement"); color: palette.placeholderText }
            Label { text: qsTr("Moyenne récente"); color: palette.placeholderText }
            Label { text: qsTr("Parties"); color: palette.placeholderText }
            Label { text: qsTr("Score"); color: palette.placeholderText }
            Repeater {
                model: (root.stats.cadences || []).length * 5
                Label {
                    required property int index
                    readonly property var row: root.stats.cadences[Math.floor(index / 5)]
                    readonly property int column: index % 5
                    text: column === 0 ? (root.names[row.cadence] || row.cadence)
                        : column === 1 ? (row.rating > 0 ? row.rating : "—")
                        : column === 2 ? (row.recent > 0 ? row.recent : "—")
                        : column === 3 ? row.games
                        : (row.score >= 0 ? row.score + " %" : "—")
                    font.weight: column === 1 ? Font.DemiBold : Font.Normal
                }
            }
        }
        Label {
            visible: Object.keys(root.stats.fide || {}).length > 0
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: qsTr("FIDE : %1").arg(Object.keys(root.stats.fide || {}).filter(k => !!root.stats.fide[k]).map(k => ({standard: qsTr("lente"), rapid: qsTr("rapide"), blitz: qsTr("blitz")})[k] + " " + root.stats.fide[k]).join(" · "))
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            visible: (root.stats.cadences || []).length > 0
            text: qsTr("Classement : le dernier inscrit dans vos parties ; moyenne récente : celle des vingt derniers. La cadence se lit dans le contrôle du temps de chaque partie.")
        }
        // L'historique de chaque cadence : courbe mensuelle, record, plancher, meilleure
        // série, et l'écart entre sites mesuré sur vos propres parties.
        Label { text: qsTr("Historique du classement"); font.weight: Font.DemiBold
                visible: (root.stats.cadences || []).some(c => (c.history || []).length > 1) }
        Repeater {
            model: (root.stats.cadences || []).filter(c => (c.history || []).length > 1 || c.peak > 0)
            ColumnLayout {
                required property var modelData
                Layout.fillWidth: true; spacing: 2
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: qsTr("%1 : record %2 (%3), plancher %4, meilleure série %5 victoire(s)")
                              .arg(root.names[modelData.cadence] || modelData.cadence).arg(modelData.peak)
                              .arg((modelData.peakDate || "").substring(0, 10)).arg(modelData.low).arg(modelData.bestStreak)
                }
                RatingHistory { Layout.fillWidth: true; points: modelData.history || []; visible: (modelData.history || []).length > 1 }
                Label {
                    readonly property var sites: modelData.sites || ({})
                    visible: sites.lichess > 0 && sites.chesscom > 0
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: qsTr("Lichess %1 · Chess.com %2 : écart de %3 point(s), mesuré sur vos vingt dernières parties de chaque site.")
                              .arg(sites.lichess).arg(sites.chesscom).arg(Math.abs(sites.lichess - sites.chesscom))
                }
            }
        }
        // Habitudes : à quelle heure, quel jour, à quel moment de la session vous jouez le
        // mieux, et ce que donne la partie qui suit une défaite.
        Label { text: qsTr("Habitudes de jeu"); font.weight: Font.DemiBold; visible: habitHours.played > 0 }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            visible: habitHours.played > 0
            text: qsTr("Score selon l’heure de début (heure locale) ; la hauteur suit le nombre de parties, la couleur le score.")
        }
        Row {
            id: habitHours
            objectName: "habitHours"
            readonly property var rows: (root.stats.habits || {}).hours || []
            readonly property int played: rows.reduce((n, r) => n + r.games, 0)
            readonly property int most: Math.max(1, ...rows.map(r => r.games))
            visible: played > 0; spacing: 2; Layout.preferredHeight: 64
            Repeater {
                model: habitHours.rows
                Item {
                    required property var modelData
                    required property int index
                    width: 16; height: 64
                    Rectangle {
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 14; width: parent.width
                        height: modelData.games ? Math.max(3, 46 * modelData.games / habitHours.most) : 2; radius: 2
                        color: !modelData.games ? palette.mid : modelData.score >= 55 ? "#3f9a5c" : modelData.score <= 45 ? "#c05b4d" : "#c9a43a"
                        opacity: modelData.games ? .9 : .3
                        HoverHandler { id: hourHover }
                        ToolTip.visible: hourHover.hovered && modelData.games > 0
                        ToolTip.text: qsTr("%1 h : %2 partie(s), %3 %").arg(index).arg(modelData.games).arg(modelData.score)
                    }
                    Label { anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                            visible: index % 3 === 0; text: index; font.pixelSize: 10; color: palette.placeholderText }
                }
            }
        }
        Label {
            objectName: "habitDays"
            readonly property var days: [qsTr("lun."), qsTr("mar."), qsTr("mer."), qsTr("jeu."), qsTr("ven."), qsTr("sam."), qsTr("dim.")]
            readonly property var rows: (root.stats.habits || {}).weekdays || []
            visible: habitHours.played > 0
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: rows.map((r, i) => r.games ? days[i] + " " + r.score + " %" : "").filter(t => t).join(" · ")
        }
        Label {
            objectName: "habitSessions"
            readonly property var ranks: (root.stats.habits || {}).sessionRanks || []
            readonly property var labels: [qsTr("1re partie"), qsTr("2e et 3e"), qsTr("4e à 6e"), qsTr("7e et au-delà")]
            visible: habitHours.played > 0
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: qsTr("Dans une session (parties à moins de 45 min d’écart) : %1").arg(
                      ranks.map((r, i) => r.games ? labels[i] + " " + r.score + " % (" + r.games + ")" : "").filter(t => t).join(" · "))
        }
        Label {
            objectName: "habitTilt"
            readonly property var loss: (root.stats.habits || {}).afterLoss || ({})
            readonly property var win: (root.stats.habits || {}).afterWin || ({})
            visible: (loss.games || 0) >= 3
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: qsTr("Juste après une défaite : %1 % sur %2 partie(s) ; après une victoire : %3 %. Un écart net invite à faire une pause après une défaite.")
                      .arg(loss.score).arg(loss.games).arg(win.score === undefined ? "—" : win.score)
        }
        // Rivaux : les adversaires rencontrés au moins trois fois.
        Label { text: qsTr("Rivaux"); font.weight: Font.DemiBold; visible: (root.stats.rivals || []).length > 0 }
        Repeater {
            model: root.stats.rivals || []
            RowLayout {
                required property var modelData
                Layout.fillWidth: true; spacing: 12
                Label { text: modelData.name; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.preferredWidth: 180 }
                Label { text: qsTr("+%1 =%2 −%3").arg(modelData.wins).arg(modelData.draws).arg(modelData.losses); Layout.preferredWidth: 90 }
                ProgressBar { from: 0; to: 100; value: modelData.score; Layout.fillWidth: true }
                Label { text: modelData.score + " %"; Layout.preferredWidth: 50; horizontalAlignment: Text.AlignRight }
            }
        }
        Label { text: qsTr("Régularité des douze dernières semaines"); font.weight: Font.DemiBold; visible: (root.stats.weeks || []).length > 0 }
        Row {
            objectName: "activityWeeks"; spacing: 4; Layout.preferredHeight: 70
            visible: (root.stats.weeks || []).length > 0
            readonly property int most: Math.max(1, ...(root.stats.weeks || []).map(w => w.games))
            Repeater {
                model: root.stats.weeks || []
                Item {
                    required property var modelData
                    width: 22; height: 70
                    Rectangle {
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 14; width: parent.width
                        height: Math.max(2, 52 * modelData.games / parent.parent.most); radius: 2
                        color: modelData.games > 0 ? palette.highlight : palette.mid; opacity: modelData.games > 0 ? .8 : .3
                        ToolTip.visible: barHover.hovered
                        ToolTip.text: modelData.weeksAgo === 0 ? qsTr("Cette semaine : %1 partie(s)").arg(modelData.games)
                                                               : qsTr("Il y a %1 semaine(s) : %2 partie(s)").arg(modelData.weeksAgo).arg(modelData.games)
                        HoverHandler { id: barHover }
                    }
                    Label { anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                            text: modelData.games; font.pixelSize: 10; color: palette.placeholderText }
                }
            }
        }
        Label { text: qsTr("Performance par ouverture"); font.weight: Font.DemiBold; visible: (root.stats.openings || []).length > 0 }
        Repeater {
            model: root.stats.openings || []
            RowLayout {
                required property var modelData
                Layout.fillWidth: true; spacing: 12
                // Le nom de l'ouverture d'abord, son code ECO à côté, plus discret.
                Label { text: modelData.name || modelData.eco; font.weight: Font.DemiBold; elide: Text.ElideRight
                        Layout.preferredWidth: 230; Layout.minimumWidth: 80
                        ToolTip.visible: nameHover.hovered && truncated; ToolTip.text: text
                        HoverHandler { id: nameHover } }
                Label { text: modelData.name ? modelData.eco : ""; color: palette.placeholderText; Layout.preferredWidth: 34 }
                Label { text: qsTr("%1 partie(s)").arg(modelData.games); Layout.preferredWidth: 90; color: palette.placeholderText }
                ProgressBar { from: 0; to: 100; value: modelData.score; Layout.fillWidth: true }
                Label { text: modelData.score + " %"; Layout.preferredWidth: 50; horizontalAlignment: Text.AlignRight }
                Label {
                    text: modelData.performance ? qsTr("perf. %1").arg(modelData.performance) : ""
                    Layout.preferredWidth: 80; horizontalAlignment: Text.AlignRight; color: palette.placeholderText
                }
            }
        }
    }
}

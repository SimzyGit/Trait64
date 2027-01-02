// SPDX-License-Identifier: AGPL-3.0-or-later
// La fiche de performances d'un profil, sur ses parties à la pendule : la performance FIDE
// par période avec sa marge d'erreur, tournoi par tournoi sur une courbe, par couleur, puis
// les adversaires les plus rencontrés et les plus belles victoires.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken

ScrollView {
    id: root
    required property var backend
    property int profileIndex: 0
    property var report: ({})
    property bool answered: false
    property int speed: 0 // 0 classique, 1 rapide, 2 blitz
    readonly property var record: backend.fideRecord || ({})
    readonly property bool reading: !!record.busy && record.profile === profileIndex
    readonly property var speedNames: [qsTr("Standard"), qsTr("Rapide"), qsTr("Blitz")]
    readonly property bool ready: (report.periods || []).length > 0
    readonly property var profile: backend.profiles[profileIndex] || ({})
    readonly property real ui: backend.preferences.uiScale
    readonly property real textUnit: ui * backend.preferences.fontScale
    readonly property color good: controller.preferences.good
    readonly property color bad: controller.preferences.bad
    readonly property var periodNames: ({"12m": qsTr("12 derniers mois"), "6m": qsTr("6 derniers mois"), "3m": qsTr("3 derniers mois"),
        "1m": qsTr("Dernier mois"), event: qsTr("Dernier tournoi"), last10: qsTr("10 dernières parties"), last25: qsTr("25 dernières parties"),
        last50: qsTr("50 dernières parties"), all: qsTr("Toutes les parties")})
    signal calculatorRequested()
    function refresh() { if (visible) backend.requestPerformances(profileIndex, speed) }
    function percent(row) { return row.games ? Math.round(100 * (row.wins + row.draws / 2) / row.games) + " %" : "—" }
    // « 1867 », « ≥ 1650 » quand le score est parfait, « ≤ 2100 » quand il est nul.
    function level(row) {
        if (!row.performance) return "—"
        return row.high === 0 ? "≥ " + row.low : row.low === 0 ? "≤ " + row.high : String(row.performance)
    }
    onVisibleChanged: refresh()
    onProfileIndexChanged: { report = {}; answered = false; refresh() }
    Component.onCompleted: refresh()
    Connections {
        target: root.backend
        function onPerformancesReady(profile, report) { if (profile === root.profileIndex) { root.report = report; root.answered = true } }
        function onFideRecordChanged() { if (!root.record.busy) root.refresh() }
        function onLibraryChanged() { root.refresh() }
    }
    contentWidth: availableWidth; leftPadding: 12 * ui; clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component Heading: Label { font.weight: Font.DemiBold; font.pixelSize: Math.round(13 * root.textUnit); Layout.topMargin: 14 }
    component Cell: Label {
        property real span: 70
        Layout.preferredWidth: span * root.ui; horizontalAlignment: Text.AlignRight; elide: Text.ElideRight
    }
    component Rule: Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: palette.mid; opacity: .6 }
    component Victories: ColumnLayout {
        id: list
        property string title
        property var rows: []
        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; Layout.preferredWidth: 1; spacing: 0
        Heading { text: list.title; Layout.bottomMargin: 4 }
        Rule {}
        Label { visible: list.rows.length === 0; text: "—"; color: palette.placeholderText; topPadding: 6 }
        Rows {
            model: list.rows
            ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                id: win
                required property var modelData
                Layout.fillWidth: true; implicitHeight: 28 * root.ui; padding: 0
                hoverEnabled: win.modelData.id > 0; enabled: win.modelData.id > 0
                onClicked: root.backend.loadGame(modelData.id)
                GamePeek { gameId: win.modelData.id; hovered: win.hovered && win.modelData.id > 0; text: win.modelData.event + " · " + win.modelData.date }
                contentItem: RowLayout {
                    spacing: 8
                    Label { text: win.modelData.opponent; Layout.fillWidth: true; elide: Text.ElideRight }
                    Cell { text: win.modelData.opponentElo; span: 40 }
                    Cell { text: win.modelData.gap ? (win.modelData.gap > 0 ? "+" : "−") + Math.abs(win.modelData.gap) : ""; span: 40; color: win.modelData.gap > 0 ? root.good : palette.placeholderText }
                }
            }
        }
    }

    ColumnLayout {
        width: root.availableWidth; spacing: 0
        RowLayout {
            Layout.fillWidth: true; Layout.topMargin: 6; spacing: 22
            Rows {
                id: ratings
                property var rows: [{name: qsTr("Standard"), key: "fideStandard"}, {name: qsTr("Rapide"), key: "fideRapid"}, {name: qsTr("Blitz"), key: "fideBlitz"}]
                model: rows.length
                ColumnLayout {
                    required property int index; readonly property var modelData: ratings.rows[index]
                    spacing: 0
                    Label { text: root.profile[parent.modelData.key] || "—"; font.pixelSize: Math.round(24 * root.textUnit); font.weight: Font.DemiBold }
                    Label { text: parent.modelData.name; color: palette.placeholderText; font.pixelSize: Math.round(11 * root.textUnit) }
                }
            }
            ColumnLayout {
                objectName: "nationalRating"
                readonly property var national: root.profile.national || ({})
                visible: !!national.standard; spacing: 0
                Label { text: parent.national.standard || ""; font.pixelSize: Math.round(24 * root.textUnit); font.weight: Font.DemiBold }
                Label { text: parent.national.federation || ""; color: palette.placeholderText; font.pixelSize: Math.round(11 * root.textUnit)
                    HoverHandler { id: nationalHover }
                    ToolTip.visible: nationalHover.hovered; ToolTip.text: [parent.national.name, parent.national.rapid ? qsTr("Rapide") + " " + parent.national.rapid : "", parent.national.blitz ? qsTr("Blitz") + " " + parent.national.blitz : ""].filter(Boolean).join(" · ") }
            }
            ColumnLayout {
                objectName: "liveRating"
                readonly property var live: root.report.live || ({})
                visible: !!live.games; spacing: 0
                RowLayout {
                    spacing: 6
                    Label { text: parent.parent.live.rating || ""; font.pixelSize: Math.round(24 * root.textUnit); font.weight: Font.DemiBold }
                    Label {
                        readonly property real change: parent.parent.live.change || 0
                        text: (change > 0 ? "+" : change < 0 ? "−" : "") + Math.abs(change).toLocaleString(Qt.locale(), "f", 1)
                        color: change > 0 ? root.good : change < 0 ? root.bad : palette.placeholderText
                    }
                }
                Label { text: qsTr("Aujourd’hui, estimé"); color: palette.placeholderText; font.pixelSize: Math.round(11 * root.textUnit)
                    HoverHandler { id: liveHover }
                    ToolTip.visible: liveHover.hovered
                    ToolTip.text: qsTr("La dernière liste publiée (%1), plus les tournois finis depuis.").arg(parent.live.published || "") }
            }
            Item { Layout.fillWidth: true }
            TButton { objectName: "openEloCalculator"; text: qsTr("Calculer mon Elo…"); onClicked: root.calculatorRequested() }
        }
        Flow {
            Layout.fillWidth: true; Layout.topMargin: 10; spacing: 8
            TButton {
                objectName: "fetchFideRecord"; visible: !!root.profile.fideId
                enabled: root.reading || !root.record.busy
                text: root.reading ? qsTr("Interrompre") : qsTr("Reprendre mes tournois FIDE")
                onClicked: root.reading ? root.backend.cancelFideRecord() : root.backend.fetchFideRecord(root.profileIndex)
            }
            Repeater {
                model: (root.report.speeds || []).filter(n => n > 0).length > 1 ? root.report.speeds : []
                TButton {
                    required property int index
                    required property var modelData
                    objectName: "performanceSpeed" + index
                    visible: modelData > 0; text: root.speedNames[index] + " · " + modelData; accent: root.report.speed === index
                    onClicked: { root.speed = index; root.refresh() }
                }
            }
        }
        Label {
            objectName: "fideRecordStatus"
            Layout.fillWidth: true; Layout.topMargin: 6; wrapMode: Text.WordWrap; color: palette.placeholderText; font.pixelSize: Math.round(11 * root.textUnit)
            text: root.reading ? (root.record.count ? qsTr("Lecture des fiches FIDE : %1 sur %2").arg(root.record.done + 1).arg(root.record.count) : qsTr("Lecture des fiches FIDE…"))
                : !root.profile.fideId ? qsTr("Ajoutez votre identifiant FIDE au profil : vos tournois sans parties retransmises compteront aussi.")
                : root.report.official ? qsTr("Parties classées par la FIDE : %1, dont %2 jamais retransmises. Relevé du %3.").arg(root.report.official).arg(root.report.unseen).arg(new Date(root.report.updated + "T12:00").toLocaleDateString(Qt.locale(), Locale.ShortFormat))
                : qsTr("Le site de la FIDE détaille toutes vos parties classées, même jamais retransmises : elles compléteront cette page et vos tournois.")
        }
        TCheckBox {
            objectName: "fideMonthly"; visible: !!root.profile.fideId; text: qsTr("Relire ma fiche chaque mois et m’annoncer la variation")
            checked: !!root.backend.preferences.fideMonthly
            onToggled: root.backend.setPreference("fideMonthly", checked)
        }
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; Layout.topMargin: 40; running: root.visible && !root.answered; visible: running }
        Label {
            visible: root.answered && !root.ready
            Layout.fillWidth: true; Layout.topMargin: 14; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Aucune partie à la pendule : ajoutez les vôtres depuis le profil (feuille de partie ou fichier PGN), ou reprenez votre nom FIDE pour trouver celles des bases.")
        }

        Heading { visible: root.ready; text: qsTr("Performance FIDE") }
        RowLayout {
            visible: root.ready; Layout.fillWidth: true; Layout.topMargin: 6; spacing: 8
            Label { text: qsTr("Période"); color: palette.placeholderText; Layout.fillWidth: true }
            Cell { text: qsTr("Parties"); color: palette.placeholderText; span: 50 }
            Cell { text: qsTr("G–N–P"); color: palette.placeholderText; span: 110 }
            Cell { text: qsTr("Score"); color: palette.placeholderText; span: 50 }
            Cell { text: qsTr("Adversaires"); color: palette.placeholderText; span: 76 }
            Cell { text: qsTr("Performance"); color: palette.placeholderText; span: 80 }
            Cell { text: qsTr("Marge à 95 %"); color: palette.placeholderText; span: 96 }
        }
        Rows {
            objectName: "performancePeriods"
            model: root.ready ? root.report.periods.concat([Object.assign({key: "white"}, root.report.white), Object.assign({key: "black"}, root.report.black)]) : []
            ColumnLayout {
                id: period
                required property var modelData
                Layout.fillWidth: true; spacing: 0
                opacity: modelData.games ? 1 : .5
                Rule {}
                RowLayout {
                    Layout.fillWidth: true; Layout.preferredHeight: 28 * root.ui; spacing: 8
                    Label {
                        Layout.fillWidth: true; elide: Text.ElideRight
                        text: period.modelData.key === "white" ? "○ " + qsTr("Avec les Blancs") : period.modelData.key === "black" ? "● " + qsTr("Avec les Noirs") : root.periodNames[period.modelData.key]
                    }
                    Cell { text: period.modelData.games || "—"; span: 50 }
                    Cell { text: period.modelData.games ? period.modelData.wins + "–" + period.modelData.draws + "–" + period.modelData.losses : ""; span: 110 }
                    Cell { text: root.percent(period.modelData); span: 50 }
                    Cell { text: period.modelData.average || "—"; span: 76 }
                    Cell { text: root.level(period.modelData); span: 80; font.weight: Font.DemiBold }
                    Cell { text: period.modelData.low && period.modelData.high ? period.modelData.low + " – " + period.modelData.high : ""; span: 96; color: palette.placeholderText }
                }
            }
        }
        Label {
            visible: root.ready
            Layout.fillWidth: true; Layout.topMargin: 6; wrapMode: Text.WordWrap; color: palette.placeholderText; font.pixelSize: Math.round(11 * root.textUnit)
            text: qsTr("La performance est l’Elo moyen des adversaires plus l’écart que vaut le score dans la table de la FIDE. Peu de parties donnent une marge large ; les adversaires non classés sont laissés de côté (%1).").arg(root.ready ? root.report.periods[root.report.periods.length - 1].unrated : 0)
        }

        RowLayout {
            Layout.fillWidth: true; Layout.topMargin: 14; spacing: 12
            Label { visible: careerCurve.visible; text: qsTr("Votre classement, mois par mois"); font.weight: Font.DemiBold; font.pixelSize: Math.round(13 * root.textUnit) }
            Item { Layout.fillWidth: true }
            TButton { objectName: "pasteNational"; visible: root.profileIndex >= 0 && root.report.speed === 0; flat: true; text: qsTr("Ajouter mon Elo national…"); onClicked: pasted.open() }
        }
        RatingCareer { id: careerCurve; objectName: "ratingCareer"; backend: root.backend; months: root.report.career || []; national: root.report.national || []
            tournaments: root.report.curve || []; volume: root.report.volume || [] }

        Heading { visible: curve.visible; text: qsTr("Elo et performance par tournoi") }
        Canvas {
            id: curve
            objectName: "performanceCurve"
            readonly property var points: root.report.curve || []
            readonly property var hovered: hover.hovered && points.length ? points[Math.max(0, Math.min(points.length - 1, Math.round((hover.point.position.x - margin) / Math.max(1, width - margin - 10) * (points.length - 1))))] : null
            readonly property real margin: 38 * root.ui
            visible: points.length > 1
            Layout.fillWidth: true; Layout.topMargin: 6; implicitHeight: 170 * root.ui
            onPointsChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHoveredChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.reset()
                if (points.length < 2) return
                const values = points.map(p => p.elo).concat(points.map(p => p.performance)).filter(v => v > 0)
                const step = Math.max(50, Math.ceil((Math.max(...values) - Math.min(...values)) / 200) * 50)
                const low = Math.floor(Math.min(...values) / step) * step, high = Math.max(low + step, Math.ceil(Math.max(...values) / step) * step)
                const bottom = height - 18 * root.ui
                const x = i => margin + (width - margin - 10) * i / (points.length - 1)
                const y = v => bottom - (bottom - 8) * (v - low) / (high - low)
                ctx.font = Math.round(10 * root.textUnit) + "px '" + root.backend.preferences.fontFamily + "'"
                for (let v = low; v <= high; v += step) {
                    ctx.strokeStyle = Qt.rgba(palette.mid.r, palette.mid.g, palette.mid.b, .5); ctx.lineWidth = 1
                    ctx.beginPath(); ctx.moveTo(margin, Math.round(y(v)) + .5); ctx.lineTo(width - 10, Math.round(y(v)) + .5); ctx.stroke()
                    ctx.fillStyle = palette.placeholderText; ctx.fillText(v, 0, y(v) + 4)
                }
                ctx.strokeStyle = palette.highlight; ctx.lineWidth = 2; ctx.beginPath()
                let started = false
                points.forEach((p, i) => { if (p.elo > 0) { started ? ctx.lineTo(x(i), y(p.elo)) : ctx.moveTo(x(i), y(p.elo)); started = true } })
                ctx.stroke()
                points.forEach((p, i) => {
                    if (!p.performance) return
                    ctx.fillStyle = !p.elo || p.performance >= p.elo ? root.good : root.bad
                    ctx.beginPath(); ctx.arc(x(i), y(p.performance), p === hovered ? 6 : Math.min(5, 2.5 + p.games / 4), 0, 2 * Math.PI); ctx.fill()
                })
                ctx.fillStyle = palette.placeholderText
                const last = points[points.length - 1].date.substring(0, 7)
                ctx.fillText(points[0].date.substring(0, 7), margin, height - 3)
                ctx.fillText(last, width - 10 - ctx.measureText(last).width, height - 3)
            }
            HoverHandler { id: hover }
        }
        Label {
            visible: curve.visible; Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText; font.pixelSize: Math.round(11 * root.textUnit)
            text: curve.hovered ? [curve.hovered.date, curve.hovered.event, curve.hovered.elo ? qsTr("Elo %1").arg(curve.hovered.elo) : "", curve.hovered.performance ? qsTr("Perf. %1").arg(curve.hovered.performance) : ""].filter(Boolean).join(" · ")
                                : qsTr("Trait : votre Elo. Points : la performance de chaque tournoi, verte au-dessus de votre Elo, rouge en dessous.")
        }

        Heading { visible: seasons.visible; text: qsTr("Saison par saison") }
        Rows {
            id: seasons; objectName: "performanceSeasons"
            visible: (root.report.seasons || []).length > 1
            model: visible ? root.report.seasons : []
            ColumnLayout {
                id: season
                required property var modelData
                Layout.fillWidth: true; spacing: 0
                Rule {}
                RowLayout {
                    Layout.fillWidth: true; Layout.preferredHeight: 28 * root.ui; spacing: 8
                    Label { text: season.modelData.season; Layout.fillWidth: true; elide: Text.ElideRight }
                    Cell { text: root.backend.counted(qsTr("%1 tournoi(s)").arg(season.modelData.tournaments)); span: 90; color: palette.placeholderText }
                    Cell { text: season.modelData.games; span: 50 }
                    Cell { text: root.percent(season.modelData); span: 50 }
                    Cell { text: root.level(season.modelData); span: 80; font.weight: Font.DemiBold }
                    Cell { text: season.modelData.change ? (season.modelData.change > 0 ? "+" : "−") + Math.abs(season.modelData.change).toFixed(0) : "="; span: 50
                        color: season.modelData.change > 0 ? root.good : season.modelData.change < 0 ? root.bad : palette.placeholderText }
                }
            }
        }
        Heading { visible: together.visible; text: qsTr("Par équipes et en individuel") }
        Rows {
            id: together; objectName: "performanceTeams"
            visible: root.ready && root.report.team.games > 0 && root.report.solo.games > 0
            model: visible ? [Object.assign({name: qsTr("Matchs par équipes")}, root.report.team), Object.assign({name: qsTr("Tournois individuels")}, root.report.solo)] : []
            ColumnLayout {
                id: kind
                required property var modelData
                Layout.fillWidth: true; spacing: 0
                Rule {}
                RowLayout {
                    Layout.fillWidth: true; Layout.preferredHeight: 28 * root.ui; spacing: 8
                    Label { text: kind.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                    Cell { text: kind.modelData.games; span: 50 }
                    Cell { text: kind.modelData.wins + "–" + kind.modelData.draws + "–" + kind.modelData.losses; span: 110 }
                    Cell { text: root.percent(kind.modelData); span: 50 }
                    Cell { text: root.level(kind.modelData); span: 80; font.weight: Font.DemiBold }
                }
            }
        }
        Heading { visible: bestEvents.visible; text: qsTr("Vos meilleurs tournois") }
        Rows {
            id: bestEvents; objectName: "bestTournaments"
            visible: (root.report.best || []).length > 1
            model: visible ? root.report.best : []
            ColumnLayout {
                id: event
                required property var modelData
                Layout.fillWidth: true; spacing: 0
                Rule {}
                RowLayout {
                    Layout.fillWidth: true; Layout.preferredHeight: 28 * root.ui; spacing: 8
                    Label { text: event.modelData.event; Layout.fillWidth: true; elide: Text.ElideRight }
                    Cell { text: event.modelData.date.substring(0, 7).replace(".", "-"); span: 70; color: palette.placeholderText }
                    Cell { text: Math.floor(event.modelData.score) + (event.modelData.score % 1 ? "½" : "") + "/" + event.modelData.games; span: 60 }
                    Cell { text: event.modelData.performance; span: 60; font.weight: Font.DemiBold }
                }
            }
        }

        RowLayout {
            visible: root.ready; Layout.fillWidth: true; spacing: 26
            Victories { objectName: "bestWins"; title: qsTr("Plus belles victoires"); rows: root.report.wins || [] }
            Victories { title: qsTr("Plus grandes surprises"); rows: root.report.upsets || [] }
        }
        Heading { visible: root.ready; text: qsTr("Adversaires les plus rencontrés"); Layout.bottomMargin: 4 }
        Rows {
            model: root.report.opponents || []
            ColumnLayout {
                id: rival
                required property var modelData
                Layout.fillWidth: true; spacing: 0
                Rule {}
                RowLayout {
                    Layout.fillWidth: true; Layout.preferredHeight: 28 * root.ui; spacing: 8
                    Label { text: rival.modelData.name; Layout.fillWidth: true; elide: Text.ElideRight }
                    Cell { text: rival.modelData.elo || "—"; span: 50 }
                    Cell { text: rival.modelData.wins + "–" + rival.modelData.draws + "–" + rival.modelData.losses; span: 90 }
                    Cell { text: root.percent(rival.modelData); span: 50 }
                    Cell { text: rival.modelData.last; span: 86; color: palette.placeholderText }
                }
            }
        }
        Item { implicitHeight: 16 }
    }
    TDialog {
        id: pasted; objectName: "nationalHistory"; parent: Overlay.overlay; anchors.centerIn: parent; modal: true
        title: qsTr("Mon Elo national"); width: Math.min(560, parent.width - 32); standardButtons: Dialog.Close
        onOpened: { table.text = ""; wrong.text = "" }
        ColumnLayout {
            width: parent.width; spacing: 8
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Copiez le tableau de votre fiche nationale et collez-le ici : chaque ligne avec une date et un Elo devient un point de la courbe. Rien n’est envoyé.") }
            TTextArea { id: table; objectName: "nationalText"; Layout.fillWidth: true; Layout.preferredHeight: 190 * root.ui; placeholderText: "09/2025   1710\n10/2025   1735" }
            Label { id: wrong; visible: text.length > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.bad }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                TButton {
                    objectName: "nationalKeep"; accent: true; text: qsTr("Ajouter à la courbe"); enabled: table.text.trim().length > 0
                    onClicked: { wrong.text = root.backend.pasteNationalHistory(root.profileIndex, table.text); if (!wrong.text) { pasted.close(); root.refresh() } }
                }
                TButton { text: qsTr("Effacer cette courbe"); visible: (root.report.national || []).length > 0; onClicked: { root.backend.pasteNationalHistory(root.profileIndex, ""); pasted.close(); root.refresh() } }
            }
        }
    }
}

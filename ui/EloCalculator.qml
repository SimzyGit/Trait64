// SPDX-License-Identifier: AGPL-3.0-or-later
// Le calculateur Elo : on saisit ses adversaires (ou on reprend un tournoi du carnet), les
// résultats connus et ceux qu'on espère ; la variation, la performance et les normes de
// titre suivent aussitôt, d'après le règlement de la FIDE.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    property var backend
    property int profileIndex: 0
    property var games: [] // [{elo, title, federation, score}], score −1 : à jouer
    property var events: []
    readonly property var profile: backend && backend.profiles[profileIndex] || ({})
    readonly property real ui: backend ? backend.preferences.uiScale : 1
    readonly property var forecast: backend.ratingForecast({elo: elo.value, k: [0, 40, 20, 10][coefficient.currentIndex], federation: federation.text,
        newcomer: newcomer.checked, junior: junior.checked, reached2400: false}, games)
    readonly property bool enoughForNorm: games.length >= 5
    readonly property var titles: ["", "GM", "IM", "FM", "CM", "WGM", "WIM", "WFM", "WCM"]
    title: qsTr("Calculateur Elo et normes")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(820, parent.width - 32); height: Math.min(680, parent.height - 32)
    function change(index, key, value) { const copy = games.slice(); copy[index] = Object.assign({}, copy[index], {[key]: value}); games = copy }
    function signed(value) { return (value > 0 ? "+" : value < 0 ? "−" : "") + Math.abs(value).toLocaleString(Qt.locale(), "f", 1) }
    function scoreText(value) { return Number.isInteger(value) ? String(value) : value === .5 ? "½" : Math.floor(value) + "½" }
    onAboutToShow: {
        events = []; backend.requestTournaments(profileIndex)
        if (profile.fideStandard) elo.value = profile.fideStandard
        if (profile.fideCountry) federation.text = profile.fideCountry
        if (!games.length) games = [{elo: elo.value, title: "", federation: "", score: -1}]
    }
    Connections { target: root.backend; function onTournamentsReady(profile, events) { if (profile === root.profileIndex) {
        root.events = events
        // Son dernier coefficient publié ; un K abaissé par le nombre de parties ne dit rien.
        const latest = events.find(e => e.official && e.speed === 0 && e.k > 0)
        coefficient.currentIndex = latest ? Math.max(0, [0, 40, 20, 10].indexOf(latest.k)) : 0
    } } }
    function useEvent(event) {
        games = event.rounds.map(r => ({elo: r.opponentElo, title: r.title, federation: r.federation, score: r.points}))
        if (event.elo > 0) elo.value = event.elo
    }

    ScrollPage {
        anchors.fill: parent
        Flow {
            Layout.fillWidth: true; spacing: 8
            Label { text: qsTr("Mon Elo"); height: elo.height; verticalAlignment: Text.AlignVCenter }
            TSpinBox { id: elo; objectName: "calculatorElo"; from: 0; to: 3000; stepSize: 10; value: 1500; editable: true }
            Label { text: qsTr("Fédération"); height: elo.height; verticalAlignment: Text.AlignVCenter; leftPadding: 8 }
            TTextField { id: federation; width: 60 * root.ui; maximumLength: 3; placeholderText: "FRA"; font.capitalization: Font.AllUppercase }
            Label { text: "K"; height: elo.height; verticalAlignment: Text.AlignVCenter; leftPadding: 8 }
            TComboBox { id: coefficient; width: 130 * root.ui; model: [qsTr("Selon le règlement"), "40", "20", "10"] }
            TCheckBox { id: junior; text: qsTr("Moins de 18 ans"); enabled: coefficient.currentIndex === 0 }
            TCheckBox { id: newcomer; text: qsTr("Moins de 30 parties"); enabled: coefficient.currentIndex === 0 }
        }
        GridLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; columnSpacing: 20; rowSpacing: 10; columns: root.width < 620 ? 1 : 3
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 3; spacing: 6
                RowLayout {
                    Layout.fillWidth: true
                    Label { text: qsTr("Adversaires"); font.weight: Font.DemiBold; Layout.fillWidth: true }
                    TComboBox {
                        objectName: "calculatorEvent"; visible: root.events.length > 0; Layout.preferredWidth: 200 * root.ui
                        model: [qsTr("Reprendre un tournoi…")].concat(root.events.map(e => e.event))
                        onActivated: index => { if (index > 0) root.useEvent(root.events[index - 1]) }
                    }
                }
                ListView {
                    id: list
                    objectName: "calculatorGames"
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredHeight: Math.min(contentHeight, 240 * root.ui); clip: true; spacing: 4
                    model: root.games.length
                    ScrollBar.vertical: ScrollBar {}
                    delegate: GridLayout {
                        id: row
                        required property int index
                        readonly property var game: root.games[index] || ({})
                        width: list.width - 12; columnSpacing: 6; rowSpacing: 4; columns: root.width < 620 ? 4 : 7
                        Label { text: row.index + 1; Layout.preferredWidth: 20 * root.ui; color: palette.placeholderText; horizontalAlignment: Text.AlignRight }
                        TSpinBox { objectName: "gameElo" + row.index; Accessible.name: qsTr("Adversaire") + " " + (row.index + 1) + ", Elo"; from: 0; to: 3000; stepSize: 10; editable: true; value: row.game.elo || 0; onValueModified: root.change(row.index, "elo", value) }
                        TComboBox { Layout.preferredWidth: 72 * root.ui; model: root.titles.map(t => t || "—"); currentIndex: Math.max(0, root.titles.indexOf(row.game.title)); onActivated: i => root.change(row.index, "title", root.titles[i]); Accessible.name: qsTr("Titre") }
                        TTextField { Layout.preferredWidth: 52 * root.ui; maximumLength: 3; text: row.game.federation || ""; placeholderText: qsTr("Féd."); font.capitalization: Font.AllUppercase; onEditingFinished: root.change(row.index, "federation", text.toUpperCase()) }
                        Row {
                            Layout.columnSpan: root.width < 620 ? 3 : 1; Layout.leftMargin: root.width < 620 ? 26 * root.ui : 0
                            spacing: -1
                            Repeater {
                                model: [{text: "1", score: 1}, {text: "½", score: .5}, {text: "0", score: 0}]
                                TButton {
                                    required property var modelData
                                    required property int index
                                    objectName: "score" + row.index + "_" + index
                                    text: modelData.text; accent: row.game.score === modelData.score
                                    ToolTip.text: modelData.score === 1 ? qsTr("Gain") : modelData.score === 0 ? qsTr("Perte") : qsTr("Nulle")
                                    onClicked: root.change(row.index, "score", accent ? -1 : modelData.score)
                                }
                            }
                        }
                        Item { visible: root.width >= 620; Layout.fillWidth: true }
                        TButton { flat: true; text: "×"; Accessible.name: qsTr("Retirer"); onClicked: root.games = root.games.filter((g, i) => i !== row.index) }
                    }
                }
                TButton { objectName: "calculatorAdd"; text: qsTr("Ajouter une partie"); enabled: root.games.length < 30
                    onClicked: { root.games = root.games.concat([{elo: root.games.length ? root.games[root.games.length - 1].elo : elo.value, title: "", federation: "", score: -1}]); list.positionViewAtEnd() } }
            }
            Rectangle { visible: root.width >= 620; Layout.fillHeight: true; implicitWidth: 1; color: palette.mid; opacity: .6 }
            ColumnLayout {
                Layout.preferredWidth: 2; Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 4
                Label {
                    objectName: "calculatorChange"
                    text: elo.value > 0 ? root.signed(root.forecast.change) : "—"
                    font.pixelSize: Math.round(30 * root.ui * root.backend.preferences.fontScale); font.weight: Font.DemiBold
                    color: root.forecast.change > 0 ? controller.preferences.good : root.forecast.change < 0 ? controller.preferences.bad : palette.text
                }
                Label { text: elo.value > 0 ? qsTr("Nouvel Elo : %1 (K = %2)").arg(root.forecast.rating).arg(root.forecast.k) : root.forecast.initial > 0 ? qsTr("Premier Elo estimé : %1").arg(root.forecast.initial) : qsTr("Sans Elo, la FIDE en calcule un après cinq parties classées.") ; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: controller.counted(qsTr("%1 point(s) sur %2 ; %3 attendu(s) sur l’ensemble.").arg(root.scoreText(root.forecast.score)).arg(root.forecast.finished).arg(root.forecast.expected.toLocaleString(Qt.locale(), "f", 1))) }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; visible: root.forecast.performance > 0
                    text: qsTr("Performance %1, adversaires à %2 de moyenne").arg(root.forecast.performance).arg(root.forecast.average) }
                // Ce que vaudrait chaque score final, du pire au meilleur.
                ColumnLayout {
                    id: simulator
                    objectName: "calculatorSimulator"
                    readonly property var outcomes: root.forecast.outcomes || []
                    readonly property var chosen: outcomes[Math.round(finalScore.value)] || null
                    visible: outcomes.length > 1; spacing: 0; Layout.fillWidth: true; Layout.topMargin: 12
                    Label { text: qsTr("Et si je finis à…"); font.weight: Font.DemiBold }
                    Slider {
                        id: finalScore
                        objectName: "finalScore"; Layout.fillWidth: true; stepSize: 1; snapMode: Slider.SnapAlways
                        from: 0; to: Math.max(1, simulator.outcomes.length - 1); Accessible.name: qsTr("Score final")
                        readonly property int likely: root.forecast.likely
                        onLikelyChanged: value = likely
                        Component.onCompleted: value = likely
                    }
                    Label {
                        Layout.fillWidth: true; wrapMode: Text.WordWrap
                        text: simulator.chosen ? qsTr("%1 sur %2 : Elo %3 (%4), performance %5").arg(root.scoreText(simulator.chosen.score)).arg(root.games.filter(g => g.elo > 0).length)
                            .arg(simulator.chosen.rating).arg(root.signed(simulator.chosen.change)).arg(simulator.chosen.performance) : ""
                    }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; visible: Math.round(finalScore.value) === root.forecast.likely; text: qsTr("Le score le plus probable d’après les Elo.") }
                }
                // Un Elo à atteindre : ce qu'il faudrait marquer, et en combien de parties.
                ColumnLayout {
                    id: goal
                    readonly property var way: root.backend.ratingGoal(elo.value, target.value, rivals.value, span.value, root.forecast.k)
                    visible: elo.value > 0; spacing: 4; Layout.fillWidth: true; Layout.topMargin: 12
                    Label { text: qsTr("Atteindre un Elo"); font.weight: Font.DemiBold }
                    GridLayout {
                        columns: 2; columnSpacing: 8; rowSpacing: 4
                        Label { text: qsTr("Elo visé") }
                        TSpinBox { id: target; objectName: "goalElo"; from: 1000; to: 2900; stepSize: 10; editable: true; value: Math.floor(elo.value / 100) * 100 + 100 }
                        Label { text: qsTr("Adversaires") }
                        TSpinBox { id: rivals; from: 1000; to: 2900; stepSize: 10; editable: true; value: elo.value }
                        Label { text: qsTr("Parties") }
                        TSpinBox { id: span; from: 1; to: 60; value: 9; editable: true }
                    }
                    Label {
                        objectName: "goalAnswer"; Layout.fillWidth: true; wrapMode: Text.WordWrap
                        text: target.value <= elo.value ? qsTr("Cet Elo est déjà atteint.")
                            : goal.way.points < 0 ? qsTr("Hors d’atteinte en %1 parties, même sans perdre un demi-point.").arg(span.value)
                            : qsTr("Il faut %1 points sur %2, soit une performance de %3.").arg(root.scoreText(goal.way.points)).arg(span.value).arg(goal.way.performance)
                    }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; visible: goal.way.games > 0
                        text: controller.counted(qsTr("En jouant cent points au-dessus de cet objectif, comptez environ %1 partie(s).").arg(goal.way.games)) }
                }
                Label { text: qsTr("Normes"); font.weight: Font.DemiBold; Layout.topMargin: 12 }
                TComboBox {
                    id: control; objectName: "normControl"; visible: root.enoughForNorm; Layout.fillWidth: true; Accessible.name: qsTr("Cadence du tournoi")
                    model: [qsTr("90 min + 30 s, ou plus lent"), "60 min + 30 s", "45 min + 30 s"]
                }
                Label {
                    visible: root.enoughForNorm && control.currentIndex > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: control.currentIndex === 1 ? qsTr("Classée comme une partie longue et valable pour une norme. Deux rondes par jour au plus, et une seule norme de ce genre par titre.")
                        : qsTr("Admise pour le Circuit FIDE ou les tournois sans joueur au-dessus de 2400. Deux rondes par jour au plus, et une seule norme de ce genre par titre.")
                }
                Label { visible: !root.enoughForNorm; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Une norme se joue en neuf parties : le détail apparaît dès la cinquième.") }
                Rows {
                    objectName: "calculatorNorms"
                    model: root.enoughForNorm ? root.forecast.norms : []
                    ColumnLayout {
                        id: norm
                        required property var modelData
                        readonly property var missing: [
                            modelData.games ? "" : qsTr("neuf parties"), modelData.strong ? "" : qsTr("adversaires plus forts (%1 de moyenne)").arg(modelData.average),
                            modelData.titled ? "" : qsTr("la moitié de titrés"), modelData.masters ? "" : qsTr("un tiers de %1 ou mieux").arg(modelData.title),
                            modelData.countries ? "" : qsTr("deux fédérations étrangères, et pas plus de 3/5 de la vôtre")].filter(Boolean)
                        Layout.fillWidth: true; spacing: 0; Layout.bottomMargin: 6
                        Label {
                            Layout.fillWidth: true; wrapMode: Text.WordWrap
                            color: norm.modelData.achieved ? controller.preferences.good : palette.text
                            text: norm.modelData.title + " · " + (norm.modelData.achieved ? qsTr("norme réalisée") : norm.modelData.needed < 0 ? qsTr("hors de portée")
                                : norm.modelData.needed === 0 ? qsTr("score suffisant") : controller.counted(qsTr("encore %1 point(s) à prendre").arg(root.scoreText(norm.modelData.needed))))
                        }
                        Label { visible: norm.missing.length > 0 && norm.modelData.needed >= 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                            text: qsTr("Il manque : %1").arg(norm.missing.join(", ")) }
                    }
                }
            }
        }
    }
}

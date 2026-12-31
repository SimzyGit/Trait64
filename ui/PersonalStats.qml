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
    property string openEco: "" // l'ouverture dont on déplie les lignes
    readonly property var names: ({bullet: qsTr("Bullet"), blitz: qsTr("Blitz"), rapid: qsTr("Rapide"),
                                   classical: qsTr("Lente"), correspondence: qsTr("Par correspondance")})
    property var style: ({})
    readonly property var endingKinds: [["mate", qsTr("Mat")], ["resign", qsTr("Abandon")], ["time", qsTr("Temps écoulé")], ["left", qsTr("Partie quittée")],
        ["agreement", qsTr("Nulle convenue")], ["repetition", qsTr("Répétition")], ["stalemate", qsTr("Pat")], ["material", qsTr("Matériel ou 50 coups")], ["draw", qsTr("Autre nulle")], ["unknown", qsTr("Fin non précisée")]]
    property bool stale: false // la bibliothèque a changé pendant que la page était cachée
    // Ce qu'on garde des parties ; vide, tout.
    property var filter: ({})
    readonly property bool filtered: Object.keys(filter).some(k => !!filter[k])
    function keep(key, value) { filter = Object.assign({}, filter, {[key]: value}); backend.requestStats(profileIndex, filter) }
    function refresh() { stale = false; backend.requestStats(profileIndex, filter); backend.requestStyle(profileIndex) }
    onVisibleChanged: if (visible && stale) refresh()
    readonly property var styleLabels: ({
        checks: qsTr("Échecs donnés, pour 100 coups"), captures: qsTr("Prises, pour 100 coups"),
        pawnPushes: qsTr("Pions poussés loin avant le 25e coup, par partie"),
        shortCastle: qsTr("Petit roque (% des parties)"), longCastle: qsTr("Grand roque (% des parties)"),
        oppositeCastle: qsTr("Roques opposés (% des parties)"), queensOff: qsTr("Dames échangées avant le 25e coup (%)"),
        endgames: qsTr("Finales atteintes (%)"), length: qsTr("Longueur moyenne (coups)"),
        decisive: qsTr("Parties décisives (%)")})
    readonly property var traitLabels: ({
        attacker: qsTr("Joueur d’attaque : plus d’échecs, de poussées de pions et de roques opposés que la moyenne"),
        positional: qsTr("Joueur positionnel : peu d’échecs et de prises, le jeu se construit lentement"),
        queenTrader: qsTr("Échange volontiers les dames tôt"),
        endgame: qsTr("Mène souvent la partie jusqu’à la finale"),
        patient: qsTr("Patient : des parties plus longues que la moyenne"),
        fighter: qsTr("Combatif : peu de nulles"),
        solid: qsTr("Solide : beaucoup de nulles"),
        longCastler: qsTr("Roque souvent du côté dame")})
    onProfileIndexChanged: { filter = ({}); refresh() }
    Component.onCompleted: refresh()
    Connections { target: root.backend
        function onLibraryChanged() { if (root.visible) root.refresh(); else root.stale = true }
        function onStatsReady(index, stats) { if (index === root.profileIndex) root.stats = stats }
        function onStyleReady(index, style) { if (index === root.profileIndex) root.style = style }
    }
    // La page remplit sa place et défile : la hauteur du contenu, qui change quand les chiffres
    // arrivent, n'a pas à remettre en forme ce qui l'entoure.
    implicitHeight: 0
    contentWidth: availableWidth; clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    ColumnLayout {
        x: 10; width: root.availableWidth - 10; spacing: 12
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; Layout.topMargin: 40; running: root.visible && root.stats.cadences === undefined && root.stats.ready === undefined; visible: running }
        Flow {
            objectName: "statsFilters"; Layout.fillWidth: true; spacing: 8; visible: root.filtered || (root.stats.cadences || []).length > 0
            component Choice: TComboBox {
                required property string key
                required property var options // [valeur, texte]
                width: 170 * root.backend.preferences.uiScale; model: options.map(o => o[1])
                currentIndex: Math.max(0, options.findIndex(o => o[0] === (root.filter[key] || options[0][0])))
                onActivated: root.keep(key, options[currentIndex][0])
            }
            Choice { objectName: "filterDays"; key: "days"; options: [[0, qsTr("Depuis toujours")], [30, qsTr("30 derniers jours")], [90, qsTr("3 derniers mois")], [365, qsTr("12 derniers mois")]] }
            Choice { objectName: "filterCadence"; key: "cadence"; options: [["", qsTr("Toutes les cadences")]].concat(Object.keys(root.names).map(k => [k, root.names[k]])) }
            Choice { objectName: "filterSide"; key: "side"; options: [[0, qsTr("Les deux couleurs")], [1, qsTr("Avec les Blancs")], [-1, qsTr("Avec les Noirs")]] }
            Choice { objectName: "filterStrength"; key: "strength"; options: [["", qsTr("Tous les adversaires")], ["weaker", qsTr("Plus faibles que moi")], ["equal", qsTr("De mon niveau")], ["stronger", qsTr("Plus forts que moi")]] }
            Choice { objectName: "filterEnding"; key: "ending"; options: [["", qsTr("Toutes les fins")]].concat(root.endingKinds.filter(k => k[0] !== "unknown")) }
            Choice { objectName: "filterAccount"; key: "account"; visible: (root.stats.accounts || []).length > 1; options: [["", qsTr("Tous les comptes")]].concat((root.stats.accounts || []).map(a => [a, a])) }
            TButton { objectName: "filterReset"; visible: root.filtered; flat: true; text: qsTr("Tout afficher"); onClicked: { root.filter = ({}); root.refresh() } }
        }
        Label {
            visible: root.filtered && (root.stats.cadences || []).length === 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Aucune partie ne correspond à ces choix.")
        }
        Label {
            visible: !root.filtered && root.stats.ready !== undefined && (!root.stats.ready || ((root.stats.cadences || []).length === 0))
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Aucune partie de ce profil dans la bibliothèque : rattachez-lui un compte et synchronisez-le.")
        }
        Label { text: qsTr("Force par cadence"); font.weight: Font.DemiBold; visible: (root.stats.cadences || []).length > 0 }
        // Une carte par cadence, comme les tableaux de bord de ChessMonitor : le classement
        // en grand, la tendance, puis le volume et le score.
        Flow {
            objectName: "cadenceCards"
            Layout.fillWidth: true; spacing: 10
            visible: (root.stats.cadences || []).length > 0
            Repeater {
                model: root.stats.cadences || []
                Rectangle {
                    id: cadenceCard
                    required property var modelData
                    readonly property int trend: modelData.rating > 0 && modelData.recent > 0 ? modelData.rating - modelData.recent : 0
                    width: Math.max(170, cardBody.implicitWidth + 24); height: cardBody.implicitHeight + 20
                    radius: 8; color: palette.base; border.color: palette.mid
                    ColumnLayout {
                        id: cardBody
                        anchors.fill: parent; anchors.margins: 12; spacing: 2
                        Label { text: root.names[cadenceCard.modelData.cadence] || cadenceCard.modelData.cadence; color: palette.placeholderText }
                        RowLayout {
                            spacing: 8
                            Label {
                                text: cadenceCard.modelData.rating > 0 ? cadenceCard.modelData.rating : "—"
                                font.pixelSize: Math.round(24 * root.backend.preferences.textScale)
                                font.weight: Font.Bold
                            }
                            // Dernier classement face à la moyenne des vingt dernières parties : ▲ en progrès.
                            Label {
                                visible: cadenceCard.trend !== 0
                                Layout.alignment: Qt.AlignBottom; bottomPadding: 4
                                text: (cadenceCard.trend > 0 ? "▲ " : "▼ ") + Math.abs(cadenceCard.trend)
                                color: cadenceCard.trend > 0 ? controller.preferences.good : controller.preferences.bad
                                ToolTip.visible: trendHover.hovered
                                ToolTip.text: qsTr("Moyenne récente : %1").arg(cadenceCard.modelData.recent)
                                HoverHandler { id: trendHover }
                            }
                        }
                        Label {
                            color: palette.placeholderText
                            text: qsTr("%1 parties").arg(cadenceCard.modelData.games)
                                  + (cadenceCard.modelData.score >= 0 ? " · " + qsTr("score %1 %").arg(cadenceCard.modelData.score) : "")
                        }
                    }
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
        Rows {
            model: (root.stats.cadences || []).filter(c => (c.history || []).length > 1 || c.peak > 0)
            ColumnLayout {
                required property var modelData
                Layout.fillWidth: true; spacing: 2
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: controller.counted(qsTr("%1 : record %2 (%3), plancher %4, meilleure série %5 victoire(s)")
                              .arg(root.names[modelData.cadence] || modelData.cadence).arg(modelData.peak)
                              .arg((modelData.peakDate || "").substring(0, 10)).arg(modelData.low).arg(modelData.bestStreak))
                }
                RatingHistory { Layout.fillWidth: true; points: modelData.history || []; visible: (modelData.history || []).length > 1 }
                Label {
                    readonly property var sites: modelData.sites || ({})
                    visible: sites.lichess > 0 && sites.chesscom > 0
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: controller.counted(qsTr("Lichess %1 · Chess.com %2 : écart de %3 point(s), mesuré sur vos vingt dernières parties de chaque site.")
                              .arg(sites.lichess).arg(sites.chesscom).arg(Math.abs(sites.lichess - sites.chesscom)))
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
                        height: modelData.games ? Math.max(3, 46 * modelData.games / habitHours.most) : 2; radius: 4
                        color: !modelData.games ? palette.mid : modelData.score >= 55 ? controller.preferences.good : modelData.score <= 45 ? controller.preferences.bad : controller.preferences.caution
                        opacity: modelData.games ? .9 : .3
                        HoverHandler { id: hourHover }
                        ToolTip.visible: hourHover.hovered && modelData.games > 0
                        ToolTip.text: controller.counted(qsTr("%1 h : %2 partie(s), %3 %").arg(index).arg(modelData.games).arg(modelData.score))
                    }
                    Label { anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                            visible: index % 3 === 0; text: index; font.pixelSize: Math.round(10 * controller.preferences.textScale); color: palette.placeholderText }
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
        // L'écart d'Elo : ce que vous marquez face à plus faible et à plus fort, et ce que la
        // formule d'Elo en attendait.
        Label { text: qsTr("Selon l’écart d’Elo"); font.weight: Font.DemiBold; visible: gapRows.visible }
        ColumnLayout {
            id: gapRows
            objectName: "eloGaps"
            readonly property var rows: (root.stats.habits || {}).gaps || []
            visible: rows.some(r => r.games > 0)
            Layout.fillWidth: true; spacing: 3
            Rows {
                model: gapRows.rows
                RowLayout {
                    id: gapRow
                    required property var modelData
                    required property int index
                    visible: modelData.games > 0; Layout.fillWidth: true; spacing: 10
                    Label {
                        Layout.preferredWidth: 170 * root.backend.preferences.uiScale
                        text: gapRow.index === 0 ? qsTr("Plus faible de 250 et plus") : gapRow.index === 6 ? qsTr("Plus fort de 250 et plus")
                            : gapRow.index === 3 ? qsTr("De même niveau (± 50)")
                            : gapRow.modelData.from < 0 ? qsTr("Plus faible de %1 à %2").arg(-gapRow.modelData.from - 100).arg(-gapRow.modelData.from)
                                                        : qsTr("Plus fort de %1 à %2").arg(gapRow.modelData.from).arg(gapRow.modelData.from + 100)
                    }
                    Rectangle {
                        Layout.preferredWidth: 160; Layout.preferredHeight: 10; radius: 4; color: palette.mid
                        Rectangle {
                            height: parent.height; radius: 4; width: parent.width * gapRow.modelData.score / 100
                            color: gapRow.modelData.score >= gapRow.modelData.expected ? controller.preferences.good : controller.preferences.bad
                        }
                        // Le trait : le score attendu.
                        Rectangle { x: parent.width * gapRow.modelData.expected / 100 - 1; width: 2; height: 14; y: -2; color: palette.windowText }
                    }
                    Label {
                        Layout.fillWidth: true; elide: Text.ElideRight
                        text: controller.counted(qsTr("%1 % (attendu %2 %) · %3 partie(s)").arg(gapRow.modelData.score).arg(gapRow.modelData.expected).arg(gapRow.modelData.games))
                    }
                }
            }
        }
        Label {
            objectName: "habitTilt"
            readonly property var loss: (root.stats.habits || {}).afterLoss || ({})
            readonly property var win: (root.stats.habits || {}).afterWin || ({})
            visible: (loss.games || 0) >= 3
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: controller.counted(qsTr("Juste après une défaite : %1 % sur %2 partie(s) ; après une victoire : %3 %. Un écart net invite à faire une pause après une défaite.")
                      .arg(loss.score).arg(loss.games).arg(win.score === undefined ? "—" : win.score))
        }
        // La pendule : où part le temps selon la phase, combien de parties finissent en
        // zeitnot ou perdues au temps, et les longues réflexions. Lu dans les [%clk].
        Label { text: qsTr("Gestion de la pendule"); font.weight: Font.DemiBold; visible: clockRows.count > 0 }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            visible: clockRows.count > 0
            text: qsTr("Secondes par coup en ouverture, milieu de partie et finale ; la barre montre la part du temps dépensée dans chaque phase.")
        }
        Rows {
            id: clockRows
            objectName: "clockRows"
            model: (root.stats.clock || {}).cadences || []
            delegate: RowLayout {
                required property var modelData
                readonly property var names: ({bullet: qsTr("Bullet"), blitz: qsTr("Blitz"), rapid: qsTr("Rapide"), classical: qsTr("Lente")})
                Layout.fillWidth: true; spacing: 12
                Label { text: names[modelData.cadence]; font.weight: Font.DemiBold; Layout.preferredWidth: 70 }
                Label { text: controller.counted(qsTr("%1 partie(s)").arg(modelData.games)); Layout.preferredWidth: 90; color: palette.placeholderText }
                Label {
                    Layout.preferredWidth: 130
                    text: modelData.perMove.map(v => v === null || v === undefined ? "—" : v.toLocaleString(Qt.locale(), "f", 1) + " s").join(" · ")
                }
                // La part du temps par phase, en trois teintes.
                Row {
                    Layout.preferredWidth: 120; Layout.preferredHeight: 10
                    Repeater {
                        model: modelData.share
                        Rectangle {
                            required property int modelData
                            required property int index
                            width: 120 * modelData / 100; height: 10
                            color: ["#7fb2d9", "#3f7fb5", "#1f4f7a"][index]
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    color: modelData.zeitnot >= 40 || modelData.flaggedShare >= 25 ? controller.preferences.bad : palette.windowText
                    text: controller.counted(qsTr("zeitnot dans %1 % des parties · %2 perdue(s) au temps (%3 % des défaites) · %4 longue(s) réflexion(s) par partie, la plus longue %5 s")
                              .arg(modelData.zeitnot).arg(modelData.flagged).arg(modelData.flaggedShare)
                              .arg(modelData.longThinks.toLocaleString(Qt.locale(), "f", 1)).arg(modelData.longest))
                }
            }
        }
        // Comment les parties finissent : gagnées d'un côté, perdues de l'autre.
        Label { text: qsTr("Comment vos parties finissent"); font.weight: Font.DemiBold; visible: (root.stats.endings || []).length > 0 }
        Rows {
            model: root.stats.endings || []
            ColumnLayout {
                id: fate
                required property var modelData
                readonly property var rows: root.endingKinds.map(k => ({name: k[1], n: modelData.kinds[k[0]] || [0, 0, 0]})).filter(r => r.n[0] + r.n[1] + r.n[2] > 0)
                readonly property int most: Math.max(1, ...rows.map(r => Math.max(r.n[0], r.n[1], r.n[2])))
                objectName: "endings_" + modelData.cadence
                Layout.fillWidth: true; Layout.maximumWidth: 620; spacing: 2
                Label { text: root.names[fate.modelData.cadence] || fate.modelData.cadence; color: palette.placeholderText }
                Rows {
                    model: fate.rows
                    RowLayout {
                        id: how
                        required property var modelData
                        readonly property bool drawn: modelData.n[1] > 0
                        Layout.fillWidth: true; spacing: 8
                        component Bar: Item {
                            property int count
                            property color tint
                            property bool leftward: false
                            Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.preferredHeight: 12
                            Rectangle { x: parent.leftward ? parent.width - width : 0; width: parent.width * parent.count / fate.most; height: parent.height; radius: 3; color: parent.tint }
                        }
                        Label { text: how.drawn ? "" : how.modelData.n[0]; Layout.preferredWidth: 40; horizontalAlignment: Text.AlignRight }
                        Bar { count: how.drawn ? 0 : how.modelData.n[0]; tint: controller.preferences.good; leftward: true }
                        Label { text: how.modelData.name + (how.drawn ? " · " + how.modelData.n[1] : ""); Layout.preferredWidth: 160 * root.backend.preferences.uiScale; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight }
                        Bar { count: how.drawn ? 0 : how.modelData.n[2]; tint: controller.preferences.bad }
                        Label { text: how.drawn ? "" : how.modelData.n[2]; Layout.preferredWidth: 40 }
                    }
                }
            }
        }
        Label {
            visible: (root.stats.endings || []).length > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            font.pixelSize: Math.round(11 * controller.preferences.textScale); text: qsTr("À gauche, vos victoires ; à droite, vos défaites.")
        }
        // Rivaux : les adversaires rencontrés au moins trois fois.
        Label { text: qsTr("Rivaux"); font.weight: Font.DemiBold; visible: (root.stats.rivals || []).length > 0 }
        Rows {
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
        // Les titrés affrontés : par titre, puis les plus joués.
        Label { text: qsTr("Joueurs titrés affrontés"); font.weight: Font.DemiBold; visible: (root.stats.titles || []).length > 0 }
        Flow {
            Layout.fillWidth: true; spacing: 8; visible: (root.stats.titles || []).length > 0
            Repeater {
                model: root.stats.titles || []
                Label { required property var modelData
                        leftPadding: 10; rightPadding: 10; topPadding: 4; bottomPadding: 4
                        background: Rectangle { radius: height / 2; color: palette.alternateBase; border.color: palette.mid }
                        text: controller.counted(qsTr("%1 · %2 partie(s) · %3 %").arg(modelData.title).arg(modelData.games).arg(modelData.score)) }
            }
        }
        Rows {
            model: root.stats.titled || []
            RowLayout {
                required property var modelData
                Layout.fillWidth: true; spacing: 12
                Label { text: modelData.title; color: controller.preferences.caution; font.weight: Font.Bold; Layout.preferredWidth: 40 }
                Label { text: modelData.name; elide: Text.ElideRight; Layout.preferredWidth: 180 }
                Label { text: controller.counted(qsTr("%1 partie(s)").arg(modelData.games)); Layout.preferredWidth: 90; color: palette.placeholderText }
                ProgressBar { from: 0; to: 100; value: modelData.score; Layout.fillWidth: true }
                Label { text: modelData.score + " %"; Layout.preferredWidth: 50; horizontalAlignment: Text.AlignRight }
            }
        }
        // Les adversaires par pays : combien de joueurs différents, et le score contre eux.
        RowLayout {
            Layout.fillWidth: true; visible: root.stats.ready === true && (root.stats.cadences || []).length > 0
            Label { text: qsTr("Adversaires par pays"); font.weight: Font.DemiBold; Layout.fillWidth: true }
            TButton {
                objectName: "identifyCountries"; text: qsTr("Chercher leur pays")
                ToolTip.visible: hovered; ToolTip.delay: 400
                ToolTip.text: qsTr("Demande à Lichess et à Chess.com le pays de vos adversaires ; la réponse est gardée.")
                onClicked: root.backend.identifyOpponentCountries(root.profileIndex)
            }
        }
        Label {
            visible: root.stats.ready === true && (root.stats.cadences || []).length > 0 && (root.stats.countries || []).length === 0
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: qsTr("Pays inconnus pour l’instant : les PGN de Lichess et Chess.com ne les donnent pas.")
        }
        WorldMap { objectName: "worldMap"; Layout.fillWidth: true; Layout.maximumWidth: 900; visible: countries.length > 0; backend: root.backend; countries: root.stats.countries || [] }
        Rows {
            model: (root.stats.countries || []).slice(0, 15)
            RowLayout {
                required property var modelData
                Layout.fillWidth: true; spacing: 12
                Label { text: root.backend.countryName(modelData.country); elide: Text.ElideRight; Layout.preferredWidth: 180 }
                Label { text: controller.counted(qsTr("%n joueur(s)", "", modelData.players)); Layout.preferredWidth: 90 }
                Label { text: controller.counted(qsTr("%1 partie(s)").arg(modelData.games)); Layout.preferredWidth: 90; color: palette.placeholderText }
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
                        height: Math.max(2, 52 * modelData.games / parent.parent.most); radius: 4
                        color: modelData.games > 0 ? palette.highlight : palette.mid; opacity: modelData.games > 0 ? .8 : .3
                        ToolTip.visible: barHover.hovered
                        ToolTip.text: modelData.weeksAgo === 0 ? controller.counted(qsTr("Cette semaine : %1 partie(s)").arg(modelData.games))
                                                               : controller.counted(qsTr("Il y a %1 semaine(s) : %2 partie(s)").arg(modelData.weeksAgo).arg(modelData.games))
                        HoverHandler { id: barHover }
                    }
                    Label { anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                            text: modelData.games; font.pixelSize: Math.round(10 * controller.preferences.textScale); color: palette.placeholderText }
                }
            }
        }
        Label { text: qsTr("Style de jeu"); font.weight: Font.DemiBold; visible: !!root.style.ready && !root.filtered }
        Label {
            visible: !!root.style.ready; Layout.fillWidth: true; wrapMode: Text.WordWrap
            color: palette.placeholderText; font.pixelSize: Math.round(11 * controller.preferences.textScale)
            text: qsTr("Mesuré dans vos %1 dernières parties, comparé à %2 parties de la bibliothèque.").arg(root.style.games || 0).arg(root.style.referenceGames || 0)
        }
        Rows {
            model: root.style.ready ? root.style.traits : []
            Label { required property string modelData; objectName: "styleTrait"; Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: "• " + (root.traitLabels[modelData] || modelData) }
        }
        GridLayout {
            visible: !!root.style.ready; columns: 3; columnSpacing: 12; rowSpacing: 2; Layout.fillWidth: true
            Rows {
                model: root.style.ready ? root.style.metrics : []
                delegate: Label {
                    required property var modelData
                    required property int index
                    Layout.row: index; Layout.column: 0; Layout.fillWidth: true; elide: Text.ElideRight
                    text: root.styleLabels[modelData.key] || modelData.key
                }
            }
            Rows {
                model: root.style.ready ? root.style.metrics : []
                delegate: Label {
                    required property var modelData
                    required property int index
                    Layout.row: index; Layout.column: 1; font.weight: Font.DemiBold
                    color: modelData.value > modelData.reference * 1.15 ? controller.preferences.good : modelData.value < modelData.reference * 0.85 ? controller.preferences.bad : palette.windowText
                    text: modelData.value
                }
            }
            Rows {
                model: root.style.ready ? root.style.metrics : []
                delegate: Label {
                    required property var modelData
                    required property int index
                    Layout.row: index; Layout.column: 2; color: palette.placeholderText
                    text: qsTr("moyenne %1").arg(modelData.reference)
                }
            }
        }
        // Celles qui coûtent le plus : les points promis par l'écart d'Elo, moins les points marqués.
        Label { text: qsTr("Vos pires ouvertures"); font.weight: Font.DemiBold; visible: (root.stats.leaks || []).length > 0 }
        Rows {
            model: root.stats.leaks || []
            RowLayout {
                required property var modelData
                required property int index
                Layout.fillWidth: true; spacing: 12
                Rectangle { Layout.preferredWidth: 12; Layout.preferredHeight: 12; radius: 6; color: modelData.white ? "#ffffff" : "#1d2125"; border.color: palette.mid }
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 0
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; font.weight: Font.DemiBold; text: (modelData.name || modelData.eco) + " · " + modelData.eco }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; color: palette.placeholderText
                            text: controller.counted(qsTr("%1 partie(s) · %2 % · %3 point(s) de moins qu’attendu").arg(modelData.games).arg(modelData.score).arg(Number(modelData.lost).toLocaleString(Qt.locale(), "f", 1))) }
                }
                TButton { objectName: "leak" + index; text: qsTr("Travailler"); onClicked: ApplicationWindow.window.rehearseOpening(modelData.eco, modelData.white) }
            }
        }
        Label { text: qsTr("Performance par ouverture"); font.weight: Font.DemiBold; visible: (root.stats.openings || []).length > 0 }
        Label {
            visible: (root.stats.openings || []).length > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap
            color: palette.placeholderText; font.pixelSize: Math.round(11 * controller.preferences.textScale)
            text: qsTr("Cliquez sur une ouverture pour voir les lignes jouées, leur fréquence et votre score sur chacune.")
        }
        Rows {
            model: root.stats.openings || []
            ColumnLayout {
                required property var modelData
                Layout.fillWidth: true; spacing: 2
                RowLayout {
                    Layout.fillWidth: true; spacing: 12
                    HoverHandler { cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: root.openEco = root.openEco === modelData.eco ? "" : modelData.eco }
                    Label { text: root.openEco === modelData.eco ? "▾" : "▸"; color: palette.placeholderText }
                    // Le nom de l'ouverture d'abord, son code ECO à côté, plus discret.
                    Label { text: modelData.name || modelData.eco; font.weight: Font.DemiBold; elide: Text.ElideRight
                            Layout.preferredWidth: 230; Layout.minimumWidth: 80
                            ToolTip.visible: nameHover.hovered && truncated; ToolTip.text: text
                            HoverHandler { id: nameHover } }
                    Label { text: modelData.name ? modelData.eco : ""; color: palette.placeholderText; Layout.preferredWidth: 34 }
                    Label { text: controller.counted(qsTr("%1 partie(s)").arg(modelData.games)); Layout.preferredWidth: 90; color: palette.placeholderText }
                    ProgressBar { from: 0; to: 100; value: modelData.score; Layout.fillWidth: true }
                    Label { text: modelData.score + " %"; Layout.preferredWidth: 50; horizontalAlignment: Text.AlignRight }
                    Label {
                        text: modelData.performance ? qsTr("perf. %1").arg(modelData.performance) : ""
                        Layout.preferredWidth: 80; horizontalAlignment: Text.AlignRight; color: palette.placeholderText
                    }
                }
                Loader {
                    Layout.fillWidth: true; active: root.openEco === modelData.eco; visible: active
                    sourceComponent: OpeningLines { backend: root.backend; profileIndex: root.profileIndex; eco: modelData.eco }
                }
            }
        }
    }
}

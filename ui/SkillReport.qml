// SPDX-License-Identifier: AGPL-3.0-or-later
// Le bilan d'un profil, sans habillage : la référence est le joueur lui-même (son mois
// le plus récent contre ses mois antérieurs) et ses adversaires des mêmes parties.
// Trait64 travaille sur votre machine et n'a aucune moyenne mondiale à opposer — et
// comparer à des chiffres inventés vaudrait moins que de ne rien comparer.
// Extrait de la boîte de dialogue pour servir aussi la page des profils : deux copies
// auraient fini par diverger.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    required property var backend
    property int profileIndex: 0
    // Les chiffres viennent d'une requête, pas d'une propriété observable : une liaison
    // ne saurait pas quand les relire. Ils sont donc lus explicitement à l'apparition,
    // au changement de profil, et quand un bilan vient d'alimenter la base.
    // (« data » est un nom pris : c'est une propriété finale de QML.)
    property var report: ({})
    property var wasted: []
    property var saved: []
    // « scale » appartient au type de base : un nom à soi évite de l'écraser.
    readonly property real uiZoom: controller.preferences.textScale

    readonly property var skills: report.skills || ({})
    readonly property var rivals: skills.opponents || ({})
    // Les joueurs d'un classement donné, mesurés une fois pour toutes sur des parties publiques
    // de Lichess : le niveau est deviné d'après les parties relues, et se change.
    property int peerElo: 0
    property bool peerRapid: false
    readonly property var peers: peerElo ? backend.peerMarks(peerRapid, peerElo) : ({})
    readonly property var peerKey: ({endgame: "endings", openingExit: "", blunderRate: "blunders", mistakeRate: "mistakes", inaccuracyRate: ""})
    function guessPeers() {
        const level = backend.reviewedLevel(profileIndex)
        peerRapid = !!level.rapid
        peerElo = Math.max(800, Math.min(2400, 100 * Math.round((level.elo || 1500) / 100)))
    }
    function peer(key, suffix) { return qsTr("À %1 : %2").arg(peerElo).arg(reading(peers[key], suffix)) }
    function refresh() { backend.requestSkills(profileIndex); backend.requestWastedWins(profileIndex) }
    onVisibleChanged: if (visible) { refresh(); if (!peerElo) guessPeers() }
    Component.onCompleted: if (visible) { refresh(); guessPeers() }
    onProfileIndexChanged: { peerElo = 0; if (visible) guessPeers(); report = {}; wasted = []; saved = []; if (visible) refresh() }
    Connections {
        target: root.backend
        function onSkillsReady(profile, report) { if (profile === root.profileIndex) root.report = report }
        function onWastedWinsReady(profile, games, saved) { if (profile === root.profileIndex) { root.wasted = games; root.saved = saved } }
        // Inutile de recalculer un écran masqué : la lecture parcourt toute la base.
        function onLibraryChanged() { if (root.visible) root.refresh() }
    }
    // Chaque partie qui sort de la file de bilan change les chiffres : sans cela, le
    // rapport restait figé sur les premières parties analysées. Une lecture au plus
    // toutes les deux secondes, la base entière étant parcourue.
    readonly property int pending: (backend.analysisQueue.state || {}).pending || 0
    onPendingChanged: refreshLater.restart()
    Timer { id: refreshLater; interval: 2000; onTriggered: if (root.visible) root.refresh() }

    function reading(value, suffix) {
        return value === undefined || value === null ? "—" : value.toLocaleString(Qt.locale(), "f", 1) + (suffix || "")
    }
    function month(period) {
        if (!period || period.length < 7) return qsTr("date inconnue")
        const names = [qsTr("janv."), qsTr("févr."), qsTr("mars"), qsTr("avr."), qsTr("mai"),
                       qsTr("juin"), qsTr("juil."), qsTr("août"), qsTr("sept."), qsTr("oct."),
                       qsTr("nov."), qsTr("déc.")]
        const index = parseInt(period.substring(5, 7), 10) - 1
        return index >= 0 && index < 12 ? names[index] + " " + period.substring(0, 4) : period
    }

    ScrollView {
        id: viewport; anchors.fill: parent; contentWidth: availableWidth; clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: viewport.availableWidth; spacing: 12

            RowLayout {
                Layout.fillWidth: true; spacing: 8
                Label { text: qsTr("Profil"); visible: root.backend.profiles.length > 1 }
                TComboBox {
                    objectName: "dashboardProfile"
                    visible: root.backend.profiles.length > 1
                    Layout.preferredWidth: 200
                    model: root.backend.profiles.map(p => p.name)
                    currentIndex: root.profileIndex
                    onActivated: function(chosen) { root.profileIndex = chosen }
                }
                Item { Layout.fillWidth: true }
            }

            BusyIndicator { Layout.alignment: Qt.AlignHCenter; Layout.topMargin: 40; running: root.visible && root.report.ready === undefined; visible: running }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                visible: root.report.ready === false
                // Les trois cas attendus arrivent sous forme de code ; tout autre texte
                // est le message d'une erreur, que l'on affiche tel quel.
                text: ({
                    noProfile: qsTr("Choisissez un profil."),
                    noAccount: qsTr("Rattachez un compte à ce profil pour mesurer vos parties."),
                    noReview: qsTr("Aucune partie passée en revue. Lancez un bilan depuis l’écran Comptes.")
                })[root.report.reason] || root.report.reason
                       || qsTr("Créez un profil pour suivre vos progrès.")
            }

            ColumnLayout {
                Layout.fillWidth: true; spacing: 12
                visible: !!root.report.ready

                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    font.pixelSize: Math.round(11 * root.uiZoom); opacity: .75
                    text: controller.counted(qsTr("%1 partie(s) passée(s) en revue sur %2, %3 coup(s) mesuré(s), sous %4.")
                              .arg(root.report.games || 0).arg(root.report.profileGames || root.report.games || 0)
                              .arg(root.report.moves || 0).arg((root.report.accounts || []).join(", ")))
                }
                Label {
                    objectName: "skillPending"
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; visible: root.pending > 0
                    font.pixelSize: Math.round(11 * root.uiZoom); color: root.backend.preferences.accentColor
                    text: controller.counted(qsTr("Bilan en cours : %1 partie(s) encore dans la file d’analyse.").arg(root.pending))
                }

                // Note d'ensemble, et l'écart avec les mois précédents.
                Rectangle {
                    Layout.fillWidth: true; implicitHeight: headline.implicitHeight + 20
                    color: root.backend.preferences.panel; radius:8
                    RowLayout {
                        id: headline
                        anchors.fill: parent; anchors.margins: 10; spacing: 16
                        ColumnLayout {
                            spacing: 2
                            Label { text: qsTr("Précision"); opacity: .7
                                    font.pixelSize: Math.round(11 * root.uiZoom) }
                            Label {
                                text: root.reading(root.report.all, " %")
                                font.bold: true; font.pixelSize: Math.round(24 * root.uiZoom)
                            }
                        }
                        ColumnLayout {
                            spacing: 2
                            visible: root.report.trend !== undefined && root.report.trend !== null
                            Label { text: qsTr("Ce mois-ci"); opacity: .7
                                    font.pixelSize: Math.round(11 * root.uiZoom) }
                            Label {
                                readonly property real delta: root.report.trend || 0
                                text: (delta >= 0 ? "+" : "−") + Math.abs(delta).toLocaleString(Qt.locale(), "f", 1) + " pt"
                                color: delta >= 0 ? controller.preferences.good : controller.preferences.bad
                                font.bold: true; font.pixelSize: Math.round(18 * root.uiZoom)
                                ToolTip.visible: hovered.hovered
                                ToolTip.text: qsTr("Écart entre votre mois le plus récent et la moyenne de vos mois précédents.")
                                HoverHandler { id: hovered }
                            }
                        }
                        ColumnLayout {
                            objectName: "estimatedStrength"
                            spacing: 2
                            readonly property var strength: root.report.strength || ({})
                            Label { text: qsTr("Force estimée"); opacity: .7
                                    font.pixelSize: Math.round(11 * root.uiZoom) }
                            Label {
                                text: parent.strength.elo ? "≈ " + parent.strength.elo + " ± " + parent.strength.spread : "—"
                                font.bold: true; font.pixelSize: Math.round(18 * root.uiZoom)
                                ToolTip.visible: strengthHover.hovered
                                ToolTip.text: parent.strength.elo
                                    ? qsTr("L’Elo qu’ont, dans votre bibliothèque, les joueurs aussi précis que vous (%1 camps de parties analysées). La marge est l’écart type autour de cette droite.").arg(parent.strength.samples)
                                    : qsTr("Il faut au moins 30 camps de parties analysées avec un Elo connu, et des Elo assez variés, pour étalonner cette estimation (%1 pour l’instant).").arg(parent.strength.samples || 0)
                                HoverHandler { id: strengthHover }
                            }
                        }
                        Item { Layout.fillWidth: true }
                        ColumnLayout {
                            spacing: 2
                            Label { text: qsTr("Exercices"); opacity: .7
                                    font.pixelSize: Math.round(11 * root.uiZoom) }
                            Label {
                                text: (root.report.tactics && root.report.tactics.solved > 0)
                                      ? root.report.tactics.recentSuccess + " %" : "—"
                                font.bold: true; font.pixelSize: Math.round(18 * root.uiZoom)
                                ToolTip.visible: puzzles.hovered
                                ToolTip.text: (root.report.tactics && root.report.tactics.solved > 0)
                                    ? controller.counted(qsTr("Réussite sur vos 50 derniers exercices, %1 résolu(s) en tout.")
                                          .arg(root.report.tactics.solved))
                                    : qsTr("Résolvez des exercices pour mesurer votre tactique.")
                                HoverHandler { id: puzzles }
                            }
                        }
                    }
                }

                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                    Label { text: qsTr("Comparer aux joueurs de Lichess classés"); height: peerPick.height; verticalAlignment: Text.AlignVCenter; wrapMode: Text.WordWrap }
                    TSpinBox { id: peerPick; objectName: "peerElo"; from: 800; to: 2400; stepSize: 100; value: root.peerElo || 1500; onValueModified: root.peerElo = value; Accessible.name: qsTr("Classement des joueurs comparés") }
                    TChip { text: qsTr("Blitz"); checkable: true; checked: !root.peerRapid; onClicked: root.peerRapid = false }
                    TChip { text: qsTr("Rapide"); checkable: true; checked: root.peerRapid; onClicked: root.peerRapid = true }
                    HoverHandler { id: peerHover }
                    ToolTip.visible: peerHover.hovered
                    ToolTip.text: qsTr("Moyennes mesurées sur des parties publiques de Lichess déjà analysées (juin 2024). Un classement FIDE, ou d’un autre site, est souvent plus bas de cent à trois cents points.")
                }

                Label { text: qsTr("Par phase de la partie"); font.bold: true }
                RowLayout {
                    Layout.fillWidth: true; spacing: 8
                    Rows {
                        id: phases
                        property var rows: [{key: "opening", label: qsTr("Ouverture")},
                                {key: "middlegame", label: qsTr("Milieu de jeu")},
                                {key: "endgame", label: qsTr("Finale")}]
                        model: rows.length
                        delegate: Rectangle {
                            required property int index; readonly property var modelData: phases.rows[index]
                            Layout.fillWidth: true; implicitHeight: phase.implicitHeight + 16
                            color: root.backend.preferences.panel; radius:8
                            ColumnLayout {
                                id: phase
                                anchors.centerIn: parent; width: parent.width - 8; spacing: 2
                                Label {
                                    text: root.reading(root.report[modelData.key], " %")
                                    font.bold: true; font.pixelSize: Math.round(18 * root.uiZoom)
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                Label {
                                    text: modelData.label; opacity: .7
                                    font.pixelSize: Math.round(11 * root.uiZoom)
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                Label {
                                    text: root.peer(modelData.key, " %"); opacity: .7
                                    font.pixelSize: Math.round(10 * root.uiZoom)
                                    Layout.alignment: Qt.AlignHCenter; Layout.maximumWidth: parent.width; elide: Text.ElideRight
                                }
                            }
                        }
                    }
                }

                // Domaines de jeu, à la manière d'Aimchess : chaque chiffre est mis en face
                // de celui des adversaires des mêmes parties, seule référence honnête hors ligne.
                Label { text: qsTr("Domaines de jeu"); font.bold: true }
                Label {
                    objectName: "skillVerdict"
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    visible: !!root.skills.strongest
                    readonly property var names: ({tactics: qsTr("la tactique"), strategy: qsTr("la stratégie"),
                        conversion: qsTr("la conversion de l’avantage"), defense: qsTr("la défense"),
                        endgame: qsTr("les finales"), openingExit: qsTr("l’ouverture")})
                    text: qsTr("Point fort : %1. À travailler : %2.").arg(names[root.skills.strongest] || "")
                                                                   .arg(names[root.skills.weakest] || "")
                }
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; opacity: .75
                    font.pixelSize: Math.round(11 * root.uiZoom)
                    visible: (root.skills.pending || 0) > 0
                    text: controller.counted(qsTr("%1 partie(s) passée(s) en revue avant cette version : relancez un bilan pour les compter ici.").arg(root.skills.pending || 0))
                }
                GridLayout {
                    id: skillGrid
                    objectName: "skillDomains"
                    Layout.fillWidth: true
                    columns: Math.max(1, Math.min(3, Math.floor(width / (200 * root.uiZoom))))
                    columnSpacing: 8; rowSpacing: 8
                    Rows {
                        id: skills
                        property var rows: [
                            {key: "tactics", label: qsTr("Tactique"), unit: " %",
                             help: qsTr("Fautes adverses (au moins 10 % de chances cédées) que vous avez punies en gardant le gain.")},
                            {key: "strategy", label: qsTr("Stratégie"), unit: " %",
                             help: qsTr("Précision de vos coups en position calme et équilibrée, sans faute adverse à punir.")},
                            {key: "conversion", label: qsTr("Conversion"), unit: " %",
                             help: qsTr("Parties gagnées parmi celles où vous avez eu une position gagnante (75 % de chances ou plus).")},
                            {key: "defense", label: qsTr("Défense"), unit: " %",
                             help: qsTr("Parties sauvées (nulle ou gain) parmi celles où votre position était perdue (25 % de chances ou moins).")},
                            {key: "endgame", label: qsTr("Finales"), unit: " %",
                             help: qsTr("Score des parties arrivées en finale (un point par gain, un demi par nulle).")},
                            {key: "openingExit", label: qsTr("Sortie d’ouverture"), unit: " %",
                             help: qsTr("Vos chances de gain moyennes à la sortie de l’ouverture ; 50 % est l’égalité.")}]
                        model: rows.length
                        delegate: Rectangle {
                            required property int index; readonly property var modelData: skills.rows[index]
                            readonly property var mine: root.skills[modelData.key]
                            readonly property var theirs: root.rivals[modelData.key]
                            readonly property bool known: mine !== undefined && mine !== null
                            Layout.fillWidth: true; implicitHeight: domain.implicitHeight + 16
                            color: root.backend.preferences.panel; radius: 8
                            HoverHandler { id: domainHover }
                            ToolTip.visible: domainHover.hovered
                            ToolTip.text: modelData.help
                            ColumnLayout {
                                id: domain
                                anchors.fill: parent; anchors.margins: 8; spacing: 3
                                Label { text: modelData.label; opacity: .7; font.pixelSize: Math.round(11 * root.uiZoom) }
                                Label {
                                    text: known ? mine.toLocaleString(Qt.locale(), "f", 1) + modelData.unit : qsTr("pas assez de données")
                                    font.bold: known; font.pixelSize: Math.round((known ? 20 : 11) * root.uiZoom)
                                }
                                // Deux barres superposées : la vôtre, et un trait pour l'adversaire.
                                Item {
                                    Layout.fillWidth: true; implicitHeight: 6; visible: known
                                    Rectangle { anchors.fill: parent; radius: 4; color: palette.windowText; opacity: .12 }
                                    Rectangle {
                                        width: parent.width * Math.max(0, Math.min(1, (mine || 0) / 100)); height: parent.height; radius: 4
                                        color: theirs === undefined || theirs === null || mine >= theirs ? controller.preferences.good : controller.preferences.bad
                                    }
                                    Rectangle {
                                        visible: theirs !== undefined && theirs !== null
                                        x: parent.width * Math.max(0, Math.min(1, (theirs || 0) / 100)) - 1
                                        width: 2; height: parent.height + 4; y: -2; color: palette.windowText
                                    }
                                }
                                Label {
                                    visible: known && theirs !== undefined && theirs !== null
                                    text: qsTr("Adversaires : %1").arg((theirs || 0).toLocaleString(Qt.locale(), "f", 1) + modelData.unit)
                                    opacity: .7; font.pixelSize: Math.round(10 * root.uiZoom)
                                }
                                Label {
                                    readonly property string key: root.peerKey[modelData.key] ?? modelData.key
                                    visible: known && key !== ""
                                    text: root.peer(key, modelData.unit)
                                    opacity: .7; font.pixelSize: Math.round(10 * root.uiZoom)
                                }
                            }
                        }
                    }
                    // Le temps ne se lit pas en pourcentage de réussite : fautes pour cent
                    // coups, pendule basse contre le reste de la partie.
                    Rectangle {
                        id: timeCard
                        objectName: "timeDomain"
                        readonly property var time: root.skills.time || ({})
                        readonly property bool known: time.pressureErrors !== undefined && time.calmErrors !== undefined
                        Layout.fillWidth: true; implicitHeight: timeColumn.implicitHeight + 16
                        color: root.backend.preferences.panel; radius: 8
                        HoverHandler { id: timeHover }
                        ToolTip.visible: timeHover.hovered
                        ToolTip.text: qsTr("Erreurs et gaffes pour cent coups joués avec moins de 10 % du temps initial (ou moins de 30 secondes), contre le reste de la partie. Lu dans les pendules [%clk] des parties en ligne.")
                        ColumnLayout {
                            id: timeColumn
                            anchors.fill: parent; anchors.margins: 8; spacing: 3
                            Label { text: qsTr("Gestion du temps"); opacity: .7; font.pixelSize: Math.round(11 * root.uiZoom) }
                            Label {
                                text: timeCard.known ? timeCard.time.pressureErrors.toLocaleString(Qt.locale(), "f", 1) + " / " + timeCard.time.calmErrors.toLocaleString(Qt.locale(), "f", 1)
                                                          : qsTr("pas assez de données")
                                font.bold: timeCard.known; font.pixelSize: Math.round((timeCard.known ? 20 : 11) * root.uiZoom)
                                color: timeCard.known && timeCard.time.pressureErrors > 1.5 * timeCard.time.calmErrors ? controller.preferences.bad : palette.windowText
                            }
                            Label {
                                visible: timeCard.known
                                text: qsTr("fautes / 100 coups, pendule basse puis le reste ; %1 % des coups en zeitnot")
                                          .arg((timeCard.time.pressureShare || 0).toLocaleString(Qt.locale(), "f", 1))
                                opacity: .7; font.pixelSize: Math.round(10 * root.uiZoom); wrapMode: Text.WordWrap; Layout.fillWidth: true
                            }
                            Label {
                                visible: timeCard.known
                                text: qsTr("À %1 : %2").arg(root.peerElo).arg(root.reading(root.peers.pressureErrors) + " / " + root.reading(root.peers.calmErrors))
                                opacity: .7; font.pixelSize: Math.round(10 * root.uiZoom)
                            }
                        }
                    }
                }

                LossFindings {
                    objectName: "lossFindings"
                    Layout.fillWidth: true
                    backend: root.backend
                    findings: root.report.findings || ({})
                    wasted: root.wasted; saved: root.saved
                    uiZoom: root.uiZoom
                }

                SquareHeatmaps {
                    objectName: "squareHeatmaps"
                    Layout.fillWidth: true
                    backend: root.backend
                    heatmaps: root.report.heatmaps || ({})
                    uiZoom: root.uiZoom
                }

                Label { text: qsTr("Fautes pour cent coups"); font.bold: true }
                RowLayout {
                    Layout.fillWidth: true; spacing: 8
                    Rows {
                        id: faults
                        property var rows: [{key: "blunderRate", label: qsTr("Gaffes"), total: "blunders"},
                                {key: "mistakeRate", label: qsTr("Erreurs"), total: "mistakes"},
                                {key: "inaccuracyRate", label: qsTr("Imprécisions"), total: "inaccuracies"}]
                        model: rows.length
                        delegate: Rectangle {
                            required property int index; readonly property var modelData: faults.rows[index]
                            Layout.fillWidth: true; implicitHeight: 58
                            color: root.backend.preferences.panel; radius:8
                            ColumnLayout {
                                anchors.centerIn: parent; spacing: 2
                                Label {
                                    text: root.reading(root.report[modelData.key])
                                    font.bold: true; font.pixelSize: Math.round(18 * root.uiZoom)
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                Label {
                                    text: modelData.label + " (" + (root.report[modelData.total] || 0) + ")"
                                    opacity: .7; font.pixelSize: Math.round(11 * root.uiZoom)
                                    Layout.alignment: Qt.AlignHCenter
                                }
                            }
                        }
                    }
                }

                Label {
                    text: qsTr("Mois par mois"); font.bold: true
                    visible: (root.report.history || []).length > 0
                }
                // Une barre par mois, du plus ancien au plus récent : c'est le sens de
                // lecture d'une progression. La hauteur part de 50 %, plancher au-dessous
                // duquel une partie n'est plus vraiment jouée.
                Rectangle {
                    Layout.fillWidth: true; Layout.preferredHeight: 150
                    visible: (root.report.history || []).length > 0
                    color: root.backend.preferences.panel; radius:8
                    RowLayout {
                        anchors.fill: parent; anchors.margins: 10; spacing: 4
                        Rows {
                            model: (root.report.history || []).slice().reverse()
                            delegate: ColumnLayout {
                                required property var modelData
                                Layout.fillWidth: true; Layout.fillHeight: true; spacing: 3
                                Label {
                                    text: modelData.accuracy === undefined || modelData.accuracy === null
                                          ? "—" : modelData.accuracy.toLocaleString(Qt.locale(), "f", 0)
                                    font.pixelSize: Math.round(10 * root.uiZoom); opacity: .8
                                    Layout.alignment: Qt.AlignHCenter
                                }
                                Item {
                                    Layout.fillWidth: true; Layout.fillHeight: true
                                    Rectangle {
                                        anchors.bottom: parent.bottom
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        width: Math.max(8, parent.width - 6)
                                        height: Math.max(2, parent.height *
                                                Math.max(0, Math.min(1, ((modelData.accuracy || 50) - 50) / 50)))
                                        color: root.backend.preferences.accentColor
                                        radius: 4
                                    }
                                }
                                Label {
                                    text: root.month(modelData.period)
                                    font.pixelSize: Math.round(10 * root.uiZoom); opacity: .7
                                    Layout.alignment: Qt.AlignHCenter
                                    elide: Text.ElideRight; Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignHCenter
                                }
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; opacity: .7
                    font.pixelSize: Math.round(10 * root.uiZoom)
                    text: qsTr("Les notes dépendent du moteur et de la profondeur demandée : comparez des bilans menés aux mêmes réglages. La précision d’ensemble est pondérée par le nombre de coups, celles des phases sont une moyenne par partie.")
                }
            }
        }
    }
}

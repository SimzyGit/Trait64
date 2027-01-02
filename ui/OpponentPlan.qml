// SPDX-License-Identifier: AGPL-3.0-or-later
// Le plan contre l'adversaire préparé : ce qu'il jouera sans doute, la ligne à viser, où il
// perd des points, son état de forme, et quoi revoir selon le temps qu'il reste.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: root
    required property var backend
    property bool shown: false
    signal boardOpened()
    readonly property var info: backend.opponent
    readonly property var data_: backend.opponentPlan
    readonly property bool computed: data_.scenarios !== undefined
    readonly property real ui: backend.preferences.uiScale
    readonly property var next: backend.preferences.nextRound || ({})
    property bool white: next.colour !== "black"
    property int months: 0
    property string place: ""
    property int speed: -1
    property int strength: 0
    property bool recent: true
    property int minutes: 30
    property string outcomeFor: ""
    readonly property var outcome: shown && info.planned ? backend.planOutcome() : ({})
    contentWidth: availableWidth; clip: true
    function ask() {
        if (!shown) return
        const elo = data_.level || 0
        backend.planOpponent(white, {months: months, place: place, speeds: speed < 0 ? [] : [speed], recent: recent,
            eloMin: strength > 0 && elo ? elo : 0, eloMax: strength < 0 && elo ? elo : 0})
    }
    function gap(row) { return (row.gap > 0 ? "+" : row.gap < 0 ? "−" : "±") + Math.abs(row.gap) }
    function gapColor(value, mine) { return Math.abs(value) < 4 ? palette.text : (value > 0) === mine ? backend.preferences.good : backend.preferences.bad }
    function openLine(row) { backend.openLine(row.path); boardOpened() }
    onShownChanged: if (shown && !computed && !data_.loading) ask()
    onWhiteChanged: ask()
    Connections {
        target: root.backend
        // Un autre joueur, ou un compte de plus : le plan d'avant ne vaut plus.
        function onOpponentPlanChanged() { if (root.shown && !root.computed && !root.data_.loading) Qt.callLater(root.ask) }
    }

    component Title: Label { Layout.fillWidth: true; Layout.topMargin: 8; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
    component Note: Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText }
    component LineCard: Rectangle {
        id: card
        property var row: ({})
        property string heading: ""
        property string action: ""
        signal kept()
        Layout.fillWidth: true; implicitHeight: content.implicitHeight + 20; radius: 8
        color: palette.alternateBase; border.color: palette.mid
        RowLayout {
            id: content
            // Pas d'ancrage en bas : la hauteur suit le texte, sans aller-retour de mise en page.
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10 }
            spacing: 12
            MiniBoard { Layout.preferredWidth: 92 * root.ui; Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop; fen: card.row.fen || ""; flipped: !root.white }
            ColumnLayout {
                Layout.fillWidth: true; spacing: 3
                Label { Layout.fillWidth: true; text: card.heading; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
                Label { Layout.fillWidth: true; text: card.row.line || ""; wrapMode: Text.WordWrap }
                Note { visible: text !== ""; text: [card.row.eco, card.row.name].filter(Boolean).join(" · ") }
                Note {
                    visible: !!card.row.his && card.row.his.games > 0
                    text: card.row.his ? controller.counted(qsTr("Lui : %1 partie(s), %2 %, %3 par rapport à son niveau").arg(card.row.his.games).arg(card.row.his.score).arg(root.gap(card.row.his))) : ""
                }
                Note {
                    visible: !!card.row.mine && card.row.mine.games > 0
                    text: card.row.mine ? controller.counted(qsTr("Vous : %1 partie(s), %2 %, %3 par rapport à votre niveau").arg(card.row.mine.games).arg(card.row.mine.score).arg(root.gap(card.row.mine))) : ""
                }
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
                    TButton { text: qsTr("Ouvrir sur l’échiquier"); flat: true; enabled: (card.row.path || []).length > 0; onClicked: root.openLine(card.row) }
                    TButton { objectName: "sparHere"; text: qsTr("Jouer d’ici contre lui"); flat: true; visible: root.info.status === "ready"; enabled: (card.row.path || []).length > 0; onClicked: { root.backend.sparOpponent(root.white, 15, 10, card.row.path); root.boardOpened() } }
                    TButton { visible: card.action !== ""; objectName: "keepPlan"; text: card.action; flat: true; onClicked: card.kept() }
                }
            }
        }
    }
    component Fact: RowLayout {
        id: fact
        property var row: ({})
        property string label: ""
        Layout.fillWidth: true; spacing: 10
        Label { Layout.fillWidth: true; text: fact.label; elide: Text.ElideRight }
        Label { text: controller.counted(qsTr("%1 partie(s)").arg(fact.row.games)); color: palette.placeholderText }
        Label { Layout.preferredWidth: 48 * root.ui; horizontalAlignment: Text.AlignRight; text: fact.row.score + " %" }
        Label {
            Layout.preferredWidth: 64 * root.ui; horizontalAlignment: Text.AlignRight; font.weight: Font.DemiBold
            text: root.gap(fact.row); color: root.gapColor(fact.row.gap, false)
            HoverHandler { id: over }
            ToolTip.visible: over.hovered; ToolTip.text: qsTr("Points pour 100 parties, au-dessus ou au-dessous de ce que son Elo laissait attendre (à ± %1 près).").arg(fact.row.margin)
        }
    }

    ColumnLayout {
        width: root.availableWidth; spacing: 6
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
            TChip { objectName: "planWhite"; text: qsTr("J’ai les Blancs"); checked: root.white; onToggled: root.white = true }
            TChip { objectName: "planBlack"; text: qsTr("J’ai les Noirs"); checked: !root.white; onToggled: root.white = false }
            TComboBox {
                objectName: "planMonths"; implicitWidth: 170 * root.ui; Accessible.name: qsTr("Période")
                model: [qsTr("Toutes ses années"), qsTr("3 dernières années"), qsTr("12 derniers mois"), qsTr("6 derniers mois")]
                onActivated: index => { root.months = [0, 36, 12, 6][index]; root.ask() }
            }
            TComboBox {
                objectName: "planPlace"; implicitWidth: 170 * root.ui; Accessible.name: qsTr("Lieu des parties")
                model: [qsTr("Partout"), qsTr("À l’échiquier"), qsTr("En ligne")]
                onActivated: index => { root.place = ["", "board", "online"][index]; root.ask() }
            }
            TComboBox {
                objectName: "planSpeed"; implicitWidth: 170 * root.ui; Accessible.name: qsTr("Cadence")
                model: [qsTr("Toutes les cadences"), qsTr("Bullet"), qsTr("Blitz"), qsTr("Rapide"), qsTr("Classique")]
                onActivated: index => { root.speed = index || -1; root.ask() }
            }
            TComboBox {
                objectName: "planStrength"; implicitWidth: 200 * root.ui; visible: (root.data_.level || 0) > 0; Accessible.name: qsTr("Force de ses adversaires")
                model: [qsTr("Tous ses adversaires"), qsTr("Contre plus fort que lui"), qsTr("Contre plus faible que lui")]
                onActivated: index => { root.strength = [0, 1, -1][index]; root.ask() }
            }
            TChip {
                text: qsTr("Le récent compte plus"); checked: root.recent; onToggled: { root.recent = checked; root.ask() }
                ToolTip.visible: hovered; ToolTip.text: qsTr("Une partie d’il y a un an pèse moitié moins qu’une partie d’aujourd’hui.")
            }
        }
        Note {
            objectName: "planTrust"
            color: root.computed && root.data_.trust === 0 ? root.backend.preferences.bad : palette.placeholderText
            text: !root.computed ? qsTr("Lecture de ses parties…")
                : [qsTr("Trop peu de parties pour conclure : à prendre comme une piste."), qsTr("À prendre avec prudence : peu de parties de cette couleur."), qsTr("Assez de parties pour s’y fier.")][root.data_.trust]
                  + " " + controller.counted(qsTr("%1 partie(s) lue(s), dont %2 avec la couleur qu’il aura.").arg(root.data_.games).arg(root.data_.colourGames))
                  + (root.data_.crowd ? " " + qsTr("Les habitudes des joueurs autour de %1 Elo complètent les siennes.").arg(root.data_.level) : "")
        }

        // Ce qu'il est advenu du plan gardé.
        LineCard {
            objectName: "planOutcome"; visible: !!root.info.planned && !!root.outcome && (root.outcome.waiting || root.outcome.id > 0)
            row: root.info.planned ? ({line: root.info.planned.line, path: root.info.planned.path}) : ({})
            heading: !root.outcome || root.outcome.waiting ? qsTr("Votre plan gardé. La partie jouée, importez-la : le dossier dira jusqu’où il a tenu.")
                : root.outcome.held ? qsTr("Le plan a tenu jusqu’au bout de la ligne.")
                : root.outcome.mine ? qsTr("Vous avez quitté le plan au coup %1 : %2.").arg(Math.floor(root.outcome.kept / 2) + 1).arg(root.outcome.played || "—")
                : qsTr("Il a quitté la ligne attendue au coup %1 : %2.").arg(Math.floor(root.outcome.kept / 2) + 1).arg(root.outcome.played || "—")
        }

        Title { visible: root.computed && !!root.data_.plan.main; text: qsTr("La ligne à viser") }
        LineCard {
            objectName: "planMain"; visible: root.computed && !!root.data_.plan.main
            row: visible ? root.data_.plan.main : ({})
            heading: qsTr("D’après vos résultats et les siens"); action: qsTr("Garder ce plan")
            onKept: root.backend.keepPlan(root.white, row.path, row.line)
        }
        LineCard {
            visible: root.computed && !!root.data_.plan.backup
            row: visible ? root.data_.plan.backup : ({})
            heading: qsTr("En réserve"); action: qsTr("Garder ce plan")
            onKept: root.backend.keepPlan(root.white, row.path, row.line)
        }
        LineCard {
            visible: root.computed && !!root.data_.plan.avoid
            row: visible ? root.data_.plan.avoid : ({})
            heading: visible ? qsTr("À éviter : cette suite lui rapporte %1 points de plus que prévu pour 100 parties").arg(root.data_.plan.avoid.loss) : ""
        }

        Title { visible: root.computed && root.data_.scenarios.length > 0; text: qsTr("Ce qui arrivera sans doute") }
        Rows {
            objectName: "planScenarios"
            model: root.computed ? root.data_.scenarios : []
            LineCard { required property var modelData; row: modelData; heading: qsTr("%1 % de chances").arg(modelData.chance) }
        }
        Note { visible: root.computed && root.data_.scenarios.length > 0; text: qsTr("Ces suites couvrent %1 % de ce qui peut arriver ; le reste est trop dispersé pour être préparé.").arg(root.data_.followed || 0) }

        Title { visible: root.computed && root.data_.weak.length > 0; text: qsTr("Où il perd des points") }
        Rows {
            objectName: "planWeak"
            model: root.computed ? root.data_.weak : []
            Fact { required property var modelData; row: modelData; label: (modelData.white ? "○ " : "● ") + modelData.eco + " · " + modelData.name + (modelData.sure ? "" : " (?)") }
        }
        Title { visible: root.computed && root.data_.strong.length > 0; text: qsTr("Où il en gagne") }
        Rows {
            model: root.computed ? root.data_.strong : []
            Fact { required property var modelData; row: modelData; label: (modelData.white ? "○ " : "● ") + modelData.eco + " · " + modelData.name + (modelData.sure ? "" : " (?)") }
        }

        Title { visible: root.computed && root.data_.changes.length > 0; text: qsTr("Ce qu’il a changé ces huit derniers mois") }
        Rows {
            model: root.computed ? root.data_.changes : []
            Label {
                required property var modelData
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: (modelData.white ? "○ " : "● ") + (modelData.line ? qsTr("Après %1, il joue %2 (%3 %) au lieu de %4").arg(modelData.line).arg(modelData.new).arg(modelData.newShare).arg(modelData.old)
                    : qsTr("Il ouvre par %1 (%2 %) au lieu de %3").arg(modelData.new).arg(modelData.newShare).arg(modelData.old))
            }
        }

        Title { visible: root.computed && root.data_.byStrength.length > 1; text: qsTr("Selon la force d’en face") }
        Rows {
            model: root.computed && root.data_.byStrength.length > 1 ? root.data_.byStrength : []
            Fact {
                required property var modelData; row: modelData
                label: [qsTr("Contre plus faible que lui"), qsTr("À force égale"), qsTr("Contre plus fort que lui")][modelData.kind] + " · " + modelData.move + " (" + modelData.share + " %)"
            }
        }

        Title { visible: root.computed && !!root.data_.form.results; text: qsTr("Sa forme et sa pendule") }
        Label {
            visible: root.computed && !!root.data_.form.results; Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: visible ? controller.counted(qsTr("%1 point(s) sur ses %2 dernières parties").arg(root.data_.form.points).arg(root.data_.form.results.length))
                + (root.data_.form.performance > 0 ? " · " + qsTr("performance %1").arg(root.data_.form.performance) : "") + " · "
                + root.data_.form.results.map(r => r === 1 ? "1" : r === 0 ? "0" : "½").join(" ") : ""
        }
        Label {
            visible: root.computed && !!root.data_.clock.games; Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: visible ? qsTr("À la pendule : il descend sous le dixième de son temps avant le 40e coup dans %1 % de ses parties.").arg(root.data_.clock.trouble)
                + (root.data_.clock.left >= 0 ? " " + qsTr("Au 20e coup, il lui reste %1 % de son temps.").arg(root.data_.clock.left) : "")
                + (root.data_.clock.flagged > 0 ? " " + qsTr("Il perd au temps dans %1 % des cas.").arg(root.data_.clock.flagged) : "") : ""
        }

        Title { visible: root.computed; text: qsTr("Ce que le moteur a vu dans ses parties") }
        Note {
            visible: root.computed && !(root.data_.skills.reviewed > 0)
            text: qsTr("Aucune de ses parties n’est encore passée au moteur. Une fois le bilan fait, ses fautes qui reviennent, sa tenue sous pression et ses gains gâchés s’affichent ici.")
        }
        Rows {
            model: {
                const s = root.computed ? root.data_.skills : ({}), rows = []
                if (!(s.reviewed > 0)) return rows
                const put = (label, value, unit) => { if (value !== null && value !== undefined) rows.push({label: label, value: value + unit}) }
                put(qsTr("Précision dans l’ouverture"), s.opening, " %")
                put(qsTr("Précision en milieu de partie"), s.middlegame, " %")
                put(qsTr("Précision en finale"), s.endgame, " %")
                put(qsTr("Gaffes pour 100 coups"), s.blunders, "")
                put(qsTr("Précision sous pression"), s.pressure, " %")
                put(qsTr("Positions gagnées converties"), s.conversion, " %")
                put(qsTr("Positions perdues sauvées"), s.defense, " %")
                const names = {undefended: qsTr("Perd par une pièce en prise"), tactic: qsTr("Perd sur un coup tactique"), mate: qsTr("Perd par un mat"), positional: qsTr("Perd petit à petit")}
                for (const cause of (root.data_.losses.causes || [])) if (cause.count > 0) put(names[cause.key], cause.count, "")
                if (root.data_.wasted.length) put(qsTr("Parties gagnées puis gâchées"), root.data_.wasted.length, "")
                return rows
            }
            RowLayout {
                required property var modelData
                Layout.fillWidth: true
                Label { Layout.fillWidth: true; text: modelData.label; elide: Text.ElideRight }
                Label { text: modelData.value; font.weight: Font.DemiBold }
            }
        }
        TButton { objectName: "reviewOpponent"; visible: root.computed; text: qsTr("Passer ses 40 dernières parties au moteur"); onClicked: root.backend.reviewOpponent(40) }

        Title { text: qsTr("Selon le temps qu’il vous reste") }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
            Repeater {
                model: [10, 30, 120]
                TChip { required property int modelData; text: modelData < 60 ? qsTr("%1 min").arg(modelData) : qsTr("%1 h").arg(modelData / 60); checked: root.minutes === modelData; onToggled: root.minutes = modelData }
            }
        }
        Rows {
            objectName: "planSteps"
            model: [
                {at: 10, text: qsTr("Rejouer la ligne à viser, sans échiquier puis sur l’échiquier.")},
                {at: 10, text: qsTr("Lire les deux scénarios les plus probables et votre coup dans chacun.")},
                {at: 30, text: qsTr("Revoir « Dix positions à revoir » dans l’onglet Face à mon répertoire.")},
                {at: 30, text: qsTr("Regarder une de ses défaites dans l’ouverture où il perd le plus de points.")},
                {at: 120, text: qsTr("Jouer une partie d’essai contre lui dans l’onglet S’entraîner, avec votre couleur.")},
                {at: 120, text: qsTr("Compléter votre répertoire là où il en sort le plus souvent.")},
                {at: 120, text: qsTr("Finir par une promenade : dix minutes de repos valent mieux qu’une variante de plus.")}
            ].filter(step => step.at <= root.minutes)
            Label { required property var modelData; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: "– " + modelData.text }
        }

        Title { text: qsTr("Mes notes sur lui") }
        TTextArea {
            objectName: "opponentNotes"
            Layout.fillWidth: true; Layout.minimumHeight: 84 * root.ui; wrapMode: TextEdit.Wrap
            text: root.info.notes || ""
            placeholderText: qsTr("Avant : ce que vous voulez retenir. Après : comment il a joué, son temps, ce qu’il évite…")
            onEditingFinished: if (text !== (root.info.notes || "")) root.backend.setOpponentNotes(text)
        }
    }
}

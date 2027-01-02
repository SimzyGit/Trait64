// SPDX-License-Identifier: AGPL-3.0-or-later
// Les séries de puzzles : en composer une et la garder, passer un examen blanc, retravailler ses
// erreurs sur des positions semblables, ou relever le défi du club. Le bilan s'affiche ici.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    property var backend
    PuzzleThemes { id: puzzleThemes }
    readonly property var themes: puzzleThemes.list.filter(t => t.tag)
    readonly property var p: backend.preferences
    readonly property var puzzles: backend.puzzles
    readonly property var challenge: backend.challenge || ({})
    readonly property var report: { const last = puzzles.series || {}; return last.results && !last.active ? last : null }
    property var saved: []
    property var tags: []
    readonly property var lengths: [0, 1, 2, 3, 4]
    title: qsTr("Séries et examen")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(760, parent.width - 24); height: Math.min(700, parent.height - 24)
    function refresh() { saved = backend.savedSeries(); tags = backend.puzzleTags() }
    function begun() { if ((backend.puzzles.series || {}).active) close() }
    function showReport() { tabs.currentIndex = 2; open() }
    function showChallenge() { tabs.currentIndex = 1; open() }
    function wish() {
        const out = {kind: "custom", name: name_.text.trim(), count: count_.value, min: low.value, max: Math.max(low.value, high.value), moves: lengths[length_.currentIndex], minutes: minutes_.value}
        if (theme.currentIndex > 0) out.themes = [themes[theme.currentIndex - 1].tag]
        if (source.currentIndex > 0) out.source = ["lichess", "mine", "library", "recent", "book"][source.currentIndex - 1]
        if (missed.checked) out.missed = true
        if (tag.currentIndex > 0) out.tag = tags[tag.currentIndex - 1].tag
        return out
    }
    function clock(seconds) { return Math.floor(seconds / 60) + ":" + String(Math.round(seconds) % 60).padStart(2, "0") }
    onAboutToShow: refresh()
    Connections { target: root.backend; enabled: root.visible; function onPuzzlesChanged() { root.refresh() } }

    component Title: Label { Layout.fillWidth: true; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
    component Hint: Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted }
    component Offer: RowLayout {
        property string name
        property string text
        property string label: qsTr("Commencer")
        property string tool
        signal asked()
        Layout.fillWidth: true; spacing: 12
        ColumnLayout { Layout.fillWidth: true; spacing: 1; Title { text: name } Hint { text: parent.parent.text } }
        TButton { objectName: tool; text: label; enabled: !root.backend.busy; Accessible.name: name + " : " + label; onClicked: asked() }
    }

    ColumnLayout {
        anchors.fill: parent; spacing: 10
        TTabBar {
            id: tabs; objectName: "seriesTabs"; Layout.fillWidth: true
            TTabButton { text: qsTr("Séries") }
            TTabButton { text: qsTr("Défi du club") }
            TTabButton { text: qsTr("Dernier bilan") }
        }
        ScrollView {
            id: page; visible: tabs.currentIndex === 0; Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                width: page.availableWidth; spacing: 14
                Offer { tool: "startExam"; name: qsTr("Examen blanc"); text: qsTr("Tactique, finales, stratégie et calcul : vingt positions en 45 minutes, une seule réponse chacune."); onAsked: { root.backend.startExam(); root.begun() } }
                Offer { tool: "startTwins"; name: qsTr("Erreurs jumelles"); text: qsTr("Dix positions qui ressemblent à votre dernière erreur, prises dans d’autres parties."); onAsked: { root.backend.startTwins(); root.begun() } }
                Offer {
                    tool: "startDefence"; name: qsTr("Défenseur"); text: qsTr("Des positions sous pression, tirées de vos parties quand il y en a : trouvez le coup qui tient.")
                    onAsked: {
                        const own = (root.puzzles.mistakes || []).find(m => m.tag === "defensiveMove")
                        root.backend.startSeries({kind: "defence", name: name, themes: ["defensiveMove"], source: own && own.left > 4 ? "mine" : "", count: 15})
                        root.begun()
                    }
                }
                Offer { tool: "importBook"; name: qsTr("Un livre d’exercices"); text: qsTr("Un PGN de positions avec leur solution devient une série Woodpecker."); label: qsTr("Choisir…"); onAsked: book.open() }
                Offer { tool: "lichessHistory"; name: qsTr("Vos puzzles Lichess"); text: qsTr("Reprend ceux que vous avez faits sur le site ; les manqués reviennent ici à réviser."); label: qsTr("Reprendre"); onAsked: root.backend.fetchPuzzleHistory() }
                Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: root.p.line }
                Title { text: qsTr("Composer une série") }
                GridLayout {
                    Layout.fillWidth: true; columns: page.availableWidth > 560 * root.p.uiScale ? 4 : 2; columnSpacing: 10; rowSpacing: 8
                    Label { text: qsTr("Thème") }
                    TComboBox { id: theme; objectName: "seriesTheme"; Layout.fillWidth: true; Layout.preferredWidth: 1; model: [qsTr("Tous")].concat(root.themes.map(t => t.label)) }
                    Label { text: qsTr("Origine") }
                    TComboBox { id: source; objectName: "seriesSource"; Layout.fillWidth: true; Layout.preferredWidth: 1; model: [qsTr("Toutes"), qsTr("Base Lichess"), qsTr("Mes erreurs"), qsTr("Mats de la bibliothèque"), qsTr("Parties récentes"), qsTr("Livres d’exercices")] }
                    Label { text: qsTr("Niveau de") }
                    TSpinBox { id: low; objectName: "seriesLow"; Accessible.name: qsTr("Niveau de"); Layout.fillWidth: true; from: 400; to: 3000; stepSize: 50; editable: true; value: Math.max(400, (root.puzzles.rating || 1500) - 200) }
                    Label { text: qsTr("à") }
                    TSpinBox { id: high; objectName: "seriesHigh"; Accessible.name: qsTr("à"); Layout.fillWidth: true; from: 400; to: 3500; stepSize: 50; editable: true; value: (root.puzzles.rating || 1500) + 200 }
                    Label { text: qsTr("Longueur") }
                    TComboBox { id: length_; objectName: "seriesLength"; Layout.fillWidth: true; Layout.preferredWidth: 1; model: [qsTr("Toutes"), qsTr("1 coup"), qsTr("2 coups"), qsTr("3 coups"), qsTr("4 coups")] }
                    Label { text: qsTr("Étiquette") }
                    TComboBox { id: tag; objectName: "seriesTag"; Layout.fillWidth: true; Layout.preferredWidth: 1; translateOptions: false; model: [qsTr("Toutes")].concat(root.tags.map(t => t.tag + " (" + t.count + ")")) }
                    Label { text: qsTr("Puzzles") }
                    TSpinBox { id: count_; objectName: "seriesCount"; Accessible.name: qsTr("Puzzles"); Layout.fillWidth: true; from: 5; to: 200; stepSize: 5; value: 20; editable: true }
                    Label { text: qsTr("Minutes") }
                    TSpinBox { id: minutes_; objectName: "seriesMinutes"; Accessible.name: qsTr("Minutes"); Layout.fillWidth: true; from: 0; to: 180; stepSize: 5; value: 0; editable: true; textFromValue: v => v ? String(v) : qsTr("sans limite"); valueFromText: t => parseInt(t) || 0 }
                }
                TCheckBox { id: missed; objectName: "seriesMissed"; text: qsTr("Seulement ceux que j’ai déjà manqués") }
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                    TButton { objectName: "startSeries"; text: qsTr("Commencer"); accent: true; enabled: !root.backend.busy; onClicked: { root.backend.startSeries(root.wish()); root.begun() } }
                    TTextField { id: name_; objectName: "seriesName"; placeholderText: qsTr("Nom de la série"); implicitWidth: 200 * root.p.uiScale; maximumLength: 80 }
                    TButton { objectName: "saveSeries"; text: qsTr("Garder cette série"); enabled: name_.text.trim() !== ""; onClicked: { root.backend.saveSeries(root.wish()); name_.clear() } }
                }
                Title { visible: root.saved.length > 0; text: qsTr("Séries gardées") }
                Rows {
                    model: root.saved.length
                    RowLayout {
                        id: line
                        required property int index
                        readonly property var one: root.saved[index] || ({})
                        Layout.fillWidth: true; spacing: 8
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; text: line.one.name || "" }
                        Label { color: root.p.muted; text: (line.one.min || 400) + " – " + (line.one.max || 3500) + " · " + root.backend.counted(qsTr("%1 puzzle(s)").arg(line.one.count || 20)) }
                        TButton { objectName: "playSaved" + line.index; text: qsTr("Jouer"); enabled: !root.backend.busy; Accessible.name: text + " " + line.one.name; onClicked: { root.backend.startSeries(line.one); root.begun() } }
                        TButton { text: "✕"; flat: true; Accessible.name: qsTr("Supprimer") + " " + line.one.name; onClicked: root.backend.removeSeries(line.one.name) }
                    }
                }
            }
        }
        ScrollView {
            id: club; visible: tabs.currentIndex === 1; Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                width: club.availableWidth; spacing: 12
                Hint { text: qsTr("Les mêmes positions pour tout le club, dans un fichier. Chacun l’ouvre, joue une seule fois, puis renvoie le fichier : les résultats se réunissent en les ouvrant l’un après l’autre.") }
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                    TTextField { id: title_; objectName: "challengeTitle"; placeholderText: qsTr("Titre (facultatif)"); implicitWidth: 180 * root.p.uiScale; maximumLength: 120 }
                    Label { text: qsTr("Puzzles"); height: title_.height; verticalAlignment: Text.AlignVCenter }
                    TSpinBox { id: size_; Accessible.name: qsTr("Puzzles"); from: 5; to: 50; value: 10 }
                    Label { text: qsTr("Niveau"); height: title_.height; verticalAlignment: Text.AlignVCenter }
                    TSpinBox { id: level_; Accessible.name: qsTr("Niveau"); from: 600; to: 2600; stepSize: 100; value: 1500 }
                    TButton { objectName: "newChallenge"; text: qsTr("Créer le défi…"); onClicked: creating.open() }
                    TButton { objectName: "openChallenge"; text: qsTr("Ouvrir un défi…"); onClicked: opening.open() }
                }
                Title { visible: !!root.challenge.uuid; text: (root.challenge.title || "") + " · " + root.backend.counted(qsTr("%1 puzzle(s)").arg((root.challenge.puzzles || []).length)) }
                Flow {
                    visible: !!root.challenge.uuid; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                    TTextField { id: player; objectName: "challengePlayer"; placeholderText: qsTr("Votre nom"); implicitWidth: 180 * root.p.uiScale; maximumLength: 80 }
                    TButton { objectName: "playChallenge"; text: qsTr("Relever le défi"); accent: true; enabled: player.text.trim() !== "" && !root.backend.busy; onClicked: { root.backend.playChallenge(player.text); root.begun() } }
                    TButton { objectName: "saveChallenge"; text: qsTr("Enregistrer avec les résultats…"); enabled: (root.challenge.results || []).length > 0; onClicked: saving.open() }
                }
                Rows {
                    model: (root.challenge.results || []).length
                    RowLayout {
                        id: rank
                        required property int index
                        readonly property var one: (root.challenge.results || [])[index] || ({})
                        Layout.fillWidth: true; spacing: 10
                        Label { text: (rank.index + 1) + "."; color: root.p.muted; Layout.preferredWidth: 26 * root.p.uiScale }
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; text: rank.one.name || ""; font.weight: rank.index ? Font.Normal : Font.DemiBold }
                        Label { text: (rank.one.solved || 0) + " / " + (root.challenge.puzzles || []).length }
                        Label { text: root.clock(rank.one.seconds || 0); color: root.p.muted; Layout.preferredWidth: 60 * root.p.uiScale; horizontalAlignment: Text.AlignRight }
                    }
                }
            }
        }
        ScrollView {
            id: last; visible: tabs.currentIndex === 2; Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                width: last.availableWidth; spacing: 12
                Hint { visible: !root.report; text: qsTr("Le bilan de votre prochaine série s’affichera ici.") }
                Title { objectName: "seriesReport"; visible: !!root.report; font.pixelSize: Math.round(18 * root.p.textScale); text: root.report ? (root.report.name || qsTr("Série")) + " · " + root.report.solved + " / " + root.report.count + " · " + root.clock(root.report.seconds || 0) : "" }
                // L'examen : une note par épreuve.
                Rows {
                    model: root.report ? (root.report.sections || []).length : 0
                    RowLayout {
                        id: part
                        required property int index
                        readonly property var one: ((root.report || {}).sections || [])[index] || ({})
                        readonly property var names: ({tactics: qsTr("Tactique"), endgame: qsTr("Finales"), strategy: qsTr("Stratégie"), calculation: qsTr("Calcul")})
                        Layout.fillWidth: true; spacing: 10
                        Label { Layout.preferredWidth: 110 * root.p.uiScale; text: part.names[part.one.key] || "" }
                        ProgressBar { Layout.fillWidth: true; from: 0; to: part.one.count || 1; value: part.one.solved || 0; Accessible.name: part.names[part.one.key] || "" }
                        Label { text: qsTr("%1 / 20").arg(Math.round(20 * (part.one.solved || 0) / (part.one.count || 1))) }
                    }
                }
                Flow {
                    visible: !!root.report; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
                    Repeater {
                        model: root.report ? root.report.results.length : 0
                        Rectangle {
                            id: box
                            required property int index
                            readonly property var one: ((root.report || {}).results || [])[index] || ({})
                            width: 46 * root.p.uiScale; height: 30 * root.p.uiScale; radius: 5
                            color: "transparent"; border.width: 1.5; border.color: one.ok ? root.p.good : root.p.bad
                            Label { anchors.centerIn: parent; text: (box.one.ok ? "✓ " : "✕ ") + (box.index + 1) }
                            HoverHandler { id: over }
                            ToolTip.visible: over.hovered; ToolTip.text: qsTr("Puzzle %1 · %2 s").arg(box.one.rating || "").arg(box.one.seconds || 0)
                        }
                    }
                }
                TButton {
                    objectName: "reportTwins"; visible: !!root.report && root.report.results.some(r => !r.ok); text: qsTr("Travailler les erreurs jumelles")
                    onClicked: { root.backend.startTwins(root.report.results.filter(r => !r.ok).pop().id); root.begun() }
                }
            }
        }
    }
    Native.FileDialog { id: book; title: qsTr("Un livre d’exercices"); nameFilters: ["PGN (*.pgn)"]; onAccepted: { root.backend.importWoodpecker(selectedFile.toString()); if (root.backend.puzzles.active) root.close() } }
    Native.FileDialog { id: creating; title: qsTr("Créer le défi…"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "t64d"; nameFilters: [qsTr("Défi Trait64 (*.t64d)")]; onAccepted: root.backend.newChallenge(selectedFile.toString(), title_.text, size_.value, level_.value) }
    Native.FileDialog { id: saving; title: qsTr("Enregistrer avec les résultats…"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "t64d"; nameFilters: [qsTr("Défi Trait64 (*.t64d)")]; onAccepted: root.backend.saveChallenge(selectedFile.toString()) }
    Native.FileDialog { id: opening; title: qsTr("Ouvrir un défi…"); nameFilters: [qsTr("Défi Trait64 (*.t64d)")]; onAccepted: root.backend.openHomework(selectedFile.toString()) }
}

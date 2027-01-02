// SPDX-License-Identifier: AGPL-3.0-or-later
// L'analyse avant moteur, comme la demandent les entraîneurs : on rejoue sa partie, on dit
// où l'on doutait et ce que l'on pensait, puis seulement on lance le bilan, qui répond à
// chaque note. Les symboles et les textes sont ceux de la partie : ils s'enregistrent avec.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken
TDialog {
    id: root
    property var backend
    property var line: []
    property int step: 0
    property bool white: true
    property bool compared: false
    readonly property bool narrow: width < 620 // téléphone : tout sur une colonne
    readonly property real boardSize: narrow ? Math.min(availableWidth, availableHeight * .38) : Math.min(440, (parent.width - 32) * .5, parent.height - 32 - 210 * ui)
    readonly property real ui: backend.preferences.uiScale
    readonly property var here: line[step] || ({})
    readonly property bool running: !!backend.reviewState.running
    readonly property var verdicts: compared ? (backend.review, backend.ownAnalysis(white)) : []
    readonly property var symbols: [{nag: 1, text: "!", help: qsTr("bon coup")}, {nag: 3, text: "!!", help: qsTr("coup brillant")}, {nag: 5, text: "!?", help: qsTr("coup intéressant")},
                                    {nag: 6, text: "?!", help: qsTr("je doutais")}, {nag: 2, text: "?", help: qsTr("erreur, je crois")}, {nag: 4, text: "??", help: qsTr("gaffe, je crois")}]
    // L'avis sur la position, à donner avant que le moteur ne donne le sien.
    readonly property var verdictSigns: [{nag: 18, text: "+−", help: qsTr("les Blancs gagnent")}, {nag: 16, text: "±", help: qsTr("les Blancs sont nettement mieux")}, {nag: 14, text: "⩲", help: qsTr("les Blancs sont un peu mieux")},
                                         {nag: 10, text: "=", help: qsTr("égalité")}, {nag: 15, text: "⩱", help: qsTr("les Noirs sont un peu mieux")}, {nag: 17, text: "∓", help: qsTr("les Noirs sont nettement mieux")}, {nag: 19, text: "−+", help: qsTr("les Noirs gagnent")}]
    readonly property int judged: verdicts.filter(v => v.judged).length
    title: qsTr("Mon analyse, avant le moteur")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(880, parent.width - 32); height: Math.min(650, parent.height - 32)
    onAboutToShow: { if (backend.state.analysis) backend.toggleAnalysis(); compared = false; reload(); go(0) }
    onClosed: keep()
    function reload() { line = backend.ownLine() }
    function keep() { if (!compared && here.node > 0 && note.text !== (here.comment || "")) { backend.navigate(here.node); backend.setComment(note.text); reload() } }
    function go(to) { keep(); step = Math.max(0, Math.min(line.length - 1, to)); note.text = here.comment || ""; moves.positionViewAtIndex(Math.max(0, step), ListView.Contain) }
    function mark(nag) { if (!(here.node > 0)) return; const text = note.text; backend.navigate(here.node); backend.setNag(nag); reload(); note.text = text }
    function compare() { keep(); compared = true; backend.analyseGame(1200, true, 22) }
    function count(verdict) { return verdicts.filter(v => v.verdict === verdict).length }
    function phrase(row) {
        switch (row.verdict) {
        case "seen": return qsTr("Bien vu : %1 centipions perdus.").arg(row.loss)
        case "worry": return qsTr("Doute inutile : le coup tenait.")
        case "overrated": return qsTr("Vous l’aimiez, il perd %1 centipions.").arg(row.loss)
        case "judged": return qsTr("Position bien jugée.")
        case "misjudged": return qsTr("Position mal jugée : vous l’estimiez %1.").arg((verdictSigns.find(s => s.nag === row.position) || {}).text || "")
        case "missed": return qsTr("Passé inaperçu : %1 centipions perdus.").arg(row.loss)
        }
        return qsTr("Bon coup, confirmé.")
    }
    readonly property var tints: ({seen: "#3f8f5a", good: "#3f8f5a", judged: "#3f8f5a", misjudged: controller.preferences.caution, worry: controller.preferences.caution, overrated: controller.preferences.bad, missed: controller.preferences.bad})
    ScrollPage {
        anchors.fill: parent
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: root.line.length < 2 ? qsTr("Ouvrez d’abord une partie : elle se rejouera ici.")
                : root.compared ? (root.running ? qsTr("Le moteur relit la partie…") : qsTr("Vu : %1 · passé inaperçu : %2 · doutes inutiles : %3").arg(root.count("seen")).arg(root.count("missed")).arg(root.count("worry")))
                : qsTr("Rejouez la partie, notez vos doutes et vos idées. Le moteur ne parlera qu’à la fin.")
        }
        ProgressBar { visible: root.running; Layout.fillWidth: true; to: Math.max(1, root.backend.reviewState.total); value: root.backend.reviewState.done || 0 }
        GridLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; columnSpacing: 16; rowSpacing: 8; columns: root.narrow ? 1 : 2
            ColumnLayout {
                Layout.alignment: root.narrow ? Qt.AlignHCenter : Qt.AlignTop; spacing: 8
                MiniBoard { objectName: "ownBoard"; Layout.preferredWidth: root.boardSize; Layout.preferredHeight: root.boardSize; fen: root.here.fen || ""; lastMove: root.here.uci || ""; flipped: !root.white }
                RowLayout {
                    spacing: 4
                    TButton { flat: true; glyph: "nav-first"; Accessible.name: qsTr("Début"); onClicked: root.go(0) }
                    TButton { flat: true; glyph: "nav-back"; Accessible.name: qsTr("Coup précédent"); onClicked: root.go(root.step - 1) }
                    TButton { objectName: "ownNext"; flat: true; glyph: "nav-forward"; Accessible.name: qsTr("Coup suivant"); onClicked: root.go(root.step + 1) }
                    Item { Layout.fillWidth: true }
                    TComboBox { objectName: "ownSide"; implicitWidth: 150 * root.ui; model: [qsTr("Je jouais les Blancs"), qsTr("Je jouais les Noirs")]; currentIndex: root.white ? 0 : 1; onActivated: index => root.white = index === 0 }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
                RowLayout {
                    visible: !root.compared; spacing: 4
                    Repeater {
                        // Un nombre et non la liste traduite : recréer les boutons au changement
                        // de langue laissait Qt mettre en page un bouton déjà détruit.
                        model: 6
                        TButton {
                            required property int index
                            readonly property var modelData: root.symbols[index]
                            objectName: "own" + modelData.nag; text: modelData.text; implicitWidth: 44 * root.ui
                            enabled: root.step > 0; accent: root.here.nag === modelData.nag
                            ToolTip.visible: hovered; ToolTip.text: modelData.help; Accessible.name: modelData.help
                            onClicked: root.mark(modelData.nag)
                        }
                    }
                }
                Flow {
                    visible: !root.compared; Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 4
                    Repeater {
                        model: 7
                        TButton {
                            required property int index
                            readonly property var sign: root.verdictSigns[index]
                            objectName: "ownPosition" + sign.nag; text: sign.text; implicitWidth: 40 * root.ui
                            enabled: root.step > 0; accent: root.here.position === sign.nag
                            ToolTip.visible: hovered; ToolTip.text: sign.help; Accessible.name: sign.help
                            onClicked: root.mark(sign.nag)
                        }
                    }
                }
                Label {
                    objectName: "ownJudged"; visible: root.compared && !root.running && root.judged > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: root.backend.counted(qsTr("Vous avez bien jugé %1 position(s) sur %2.").arg(root.verdicts.filter(v => v.judged && v.off < 2).length).arg(root.judged))
                }
                ScrollView {
                    visible: !root.compared; Layout.fillWidth: true; Layout.preferredHeight: 84 * root.ui
                    TTextArea { id: note; objectName: "ownNote"; enabled: root.step > 0; wrapMode: TextEdit.Wrap; placeholderText: qsTr("Ce que je calculais, ce que je craignais, le plan que je suivais…") }
                }
                ListView {
                    id: moves
                    objectName: "ownMoves"; visible: !root.compared
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredHeight: 120 * root.ui; clip: true
                    model: root.line; ScrollBar.vertical: ScrollBar {}
                    delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                        id: move
                        required property var modelData
                        required property int index
                        width: moves.width - 10; height: index ? 26 * root.ui : 0; visible: index > 0; highlighted: root.step === index
                        onClicked: root.go(index)
                        contentItem: RowLayout {
                            spacing: 8
                            Label { text: Math.ceil(move.index / 2) + (move.index % 2 ? "." : "…"); color: palette.placeholderText; Layout.preferredWidth: 34 * root.ui; horizontalAlignment: Text.AlignRight }
                            Label { text: move.modelData.san; font.weight: Font.DemiBold; Layout.preferredWidth: 64 * root.ui }
                            Label { text: (root.symbols.find(s => s.nag === move.modelData.nag) || {}).text || ""; color: palette.highlight; Layout.preferredWidth: 22 * root.ui; font.weight: Font.DemiBold }
                            Label { text: move.modelData.comment; color: palette.placeholderText; elide: Text.ElideRight; Layout.fillWidth: true }
                        }
                    }
                }
                ListView {
                    id: results
                    objectName: "ownResults"; visible: root.compared
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredHeight: 200 * root.ui; clip: true
                    model: root.verdicts; ScrollBar.vertical: ScrollBar {}
                    delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                        id: result
                        required property var modelData
                        width: results.width - 10
                        onClicked: root.step = modelData.ply
                        contentItem: ColumnLayout {
                            spacing: 1
                            RowLayout {
                                spacing: 8
                                Label { text: Math.ceil(result.modelData.ply / 2) + (result.modelData.ply % 2 ? ". " : "… ") + result.modelData.move + ((root.symbols.find(s => s.nag === result.modelData.nag) || {}).text || ""); font.weight: Font.DemiBold }
                                Label { text: root.phrase(result.modelData); color: root.tints[result.modelData.verdict]; Layout.fillWidth: true; elide: Text.ElideRight }
                                Label { text: result.modelData.eval; color: palette.placeholderText }
                            }
                            Label { visible: text !== ""; text: result.modelData.comment; color: palette.placeholderText; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Item { Layout.fillWidth: true }
                    TButton { visible: root.compared; text: root.running ? qsTr("Interrompre") : qsTr("Revenir à mes notes"); onClicked: { if (root.running) root.backend.cancelReview(); else { root.compared = false; root.reload() } } }
                    TButton { objectName: "ownCompare"; visible: !root.compared; text: qsTr("Comparer avec le moteur"); accent: true; enabled: root.line.length > 2 && !!root.backend.preferences.enginePath; onClicked: root.compare() }
                }
            }
        }
    }
}

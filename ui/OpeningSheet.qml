// SPDX-License-Identifier: AGPL-3.0-or-later
// La fiche de l'ouverture affichée : vos résultats, la suite des joueurs forts, les plans de la
// structure dessinés sur l'échiquier, et vos livres côte à côte.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    readonly property var strong: backend.strongLine || ({})
    readonly property var plans: backend.plans || ({})
    readonly property var mine: strong.mine || ({})
    readonly property bool narrow: width < 620
    property var books: []
    title: backend.state.opening || qsTr("Fiche de l’ouverture")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(900, parent.width - 24); height: Math.min(700, parent.height - 24)
    function load() { backend.requestStrongLine(level.value); backend.explorePlans(); books = backend.bookRows() }
    function tally(side) { const r = mine[side] || {}; return r.games ? qsTr("%1 % en %2").arg(Math.round(r.score)).arg(backend.counted(qsTr("%1 partie(s)").arg(r.games))) : qsTr("jamais jouée") }
    onOpened: load()
    Connections { target: root.backend; enabled: root.visible; function onBooksChanged() { root.books = root.backend.bookRows() } }
    ScrollView {
        id: view; anchors.fill: parent; contentWidth: availableWidth; clip: true
        GridLayout {
            width: view.availableWidth; columns: root.narrow ? 1 : 2; columnSpacing: 18; rowSpacing: 12
            MiniBoard {
                objectName: "sheetBoard"; Layout.alignment: Qt.AlignTop | Qt.AlignHCenter
                Layout.preferredWidth: Math.min(360, view.availableWidth * (root.narrow ? .9 : .42)); Layout.preferredHeight: Layout.preferredWidth
                fen: root.backend.state.fen || ""; flipped: !!root.backend.state.flipped
                // Les manœuvres les plus jouées dans cette structure : une couleur par camp.
                arrows: root.plans.fen !== root.backend.state.fen ? [] : (root.plans.white || []).slice(0, 4).filter(r => r.path).map(r => ({move: r.path, color: root.p.accentColor || "#599c46"}))
                    .concat((root.plans.black || []).slice(0, 4).filter(r => r.path).map(r => ({move: r.path, color: root.p.caution})))
            }
            ColumnLayout {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
                Label { text: qsTr("Vos résultats"); font.weight: Font.DemiBold }
                Label { objectName: "sheetMine"; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Avec les Blancs : %1").arg(root.tally("white")) + "\n" + qsTr("Avec les Noirs : %1").arg(root.tally("black")) }
                RowLayout {
                    Layout.fillWidth: true
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold; text: qsTr("La suite la plus jouée au-dessus de") }
                    TSpinBox { id: level; objectName: "strongLevel"; from: 1000; to: 2800; stepSize: 100; value: 2400; editable: true; Accessible.name: qsTr("Elo moyen de la partie"); onValueModified: root.backend.requestStrongLine(value) }
                }
                Label {
                    objectName: "strongText"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.strong.line ? palette.text : palette.placeholderText
                    text: root.strong.running ? "…" : root.strong.line ? root.strong.line + "  (" + root.backend.counted(qsTr("%1 partie(s)").arg(root.strong.games)) + ")" : qsTr("Aucune partie de ce niveau n’est passée par ici.")
                }
                TButton { objectName: "addStrong"; visible: !!root.strong.line; text: qsTr("Ajouter en variante"); onClicked: { root.backend.addStrongLine(); root.close() } }
                Label { text: qsTr("Plans de cette structure"); font.weight: Font.DemiBold }
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: root.plans.running ? "…" : !(root.plans.white || []).length && !(root.plans.black || []).length ? qsTr("Aucune partie de la bibliothèque n’a eu cette structure de pions.")
                        : qsTr("Blancs : %1").arg((root.plans.white || []).slice(0, 4).map(r => r.text).join(", ")) + "\n" + qsTr("Noirs : %1").arg((root.plans.black || []).slice(0, 4).map(r => r.text).join(", "))
                }
            }
            ColumnLayout {
                Layout.fillWidth: true; Layout.columnSpan: root.narrow ? 1 : 2; spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    Label { Layout.fillWidth: true; text: qsTr("Livres d’ouvertures côte à côte"); font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
                    TButton { objectName: "addBook"; text: qsTr("Ajouter un livre…"); enabled: root.books.length < 4; onClicked: picker.open() }
                }
                Label { visible: !root.books.length; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Jusqu’à quatre livres Polyglot, CTG, ABK ou BKT : ce que l’un joue et que l’autre ignore se voit d’un coup d’œil.") }
                GridLayout {
                    Layout.fillWidth: true; columns: root.narrow ? 2 : 4; columnSpacing: 12; rowSpacing: 10
                    Rows {
                        model: root.books
                        ColumnLayout {
                            id: book
                            required property var modelData
                            Layout.fillWidth: true; Layout.preferredWidth: 1; Layout.alignment: Qt.AlignTop; spacing: 2
                            RowLayout {
                                Layout.fillWidth: true
                                Label { Layout.fillWidth: true; elide: Text.ElideMiddle; text: book.modelData.name; font.weight: Font.DemiBold }
                                TButton { flat: true; text: "×"; Accessible.name: qsTr("Retirer ce livre"); onClicked: root.backend.removeComparedBook(book.modelData.path) }
                            }
                            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: book.modelData.moves.length ? book.modelData.moves.slice(0, 8).map(m => m.san + "  " + m.percent + " %").join("\n") : qsTr("Hors de ce livre") }
                        }
                    }
                }
            }
        }
    }
    Native.FileDialog { id: picker; title: qsTr("Ajouter un livre…"); nameFilters: [qsTr("Livres d’ouvertures") + " (*.bin *.ctg *.abk *.bkt)"]; onAccepted: root.backend.addComparedBook(selectedFile.toString()) }
}

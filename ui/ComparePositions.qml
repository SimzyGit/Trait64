// SPDX-License-Identifier: AGPL-3.0-or-later
// Deux positions côte à côte, souvent la même avant et après un plan : ce qui a changé, en chiffres
// que l'on peut recompter sur l'échiquier.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    property string first: ""
    readonly property string second: backend.state.fen || ""
    readonly property var facts: visible && first ? backend.comparePositions(first, second) : ({})
    readonly property var names: ({material: qsTr("Matériel (pion 1, pièce 3, tour 5, dame 9)"), activity: qsTr("Cases que les pièces atteignent"), centre: qsTr("Contrôles du centre"),
        shield: qsTr("Pions devant le roi"), pressure: qsTr("Attaques autour du roi"), weak: qsTr("Cases sans défense de pion")})
    title: qsTr("Comparer deux positions")
    anchors.centerIn: parent; modal: false; standardButtons: Dialog.Close
    width: Math.min(760, parent.width - 24); height: Math.min(680, parent.height - 24)
    onAboutToShow: if (!first) first = second
    component Side: ColumnLayout {
        id: side
        property string label
        property string position
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 4
        Label { text: side.label; font.weight: Font.DemiBold; Layout.fillWidth: true; elide: Text.ElideRight }
        MiniBoard {
            Layout.preferredWidth: Math.min(300, (root.availableWidth - 16) / 2); Layout.preferredHeight: Layout.preferredWidth
            fen: side.position; flipped: !!root.backend.state.flipped
            marks: { const m = {}; (root.facts.squares || []).forEach(s => m[s] = root.p.caution); return m }
        }
    }
    ScrollView {
        id: view; anchors.fill: parent; contentWidth: availableWidth; clip: true
        ColumnLayout {
            width: view.availableWidth; spacing: 10
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("La première position reste en place ; la seconde suit l’échiquier. Avancez dans la partie pour comparer.") }
            RowLayout { Layout.fillWidth: true; spacing: 16
                Side { label: qsTr("Position retenue"); position: root.first }
                Side { label: qsTr("Position affichée"); position: root.second } }
            RowLayout {
                TButton { glyph: "nav-back"; flat: true; Accessible.name: qsTr("Coup précédent"); onClicked: root.backend.step(-1) }
                TButton { glyph: "nav-forward"; flat: true; Accessible.name: qsTr("Coup suivant"); onClicked: root.backend.step(1) }
                TButton { objectName: "keepPosition"; text: qsTr("Retenir celle-ci"); enabled: root.first !== root.second; onClicked: root.first = root.second }
            }
            GridLayout {
                objectName: "compareFacts"; Layout.fillWidth: true; columns: 3; columnSpacing: 12; rowSpacing: 6
                Label { text: qsTr("Blancs / Noirs"); color: palette.placeholderText; Layout.fillWidth: true }
                Label { text: qsTr("retenue"); color: palette.placeholderText } Label { text: qsTr("affichée"); color: palette.placeholderText }
                Repeater {
                    model: 18
                    Label {
                        required property int index
                        readonly property var fact: (root.facts.rows || [])[Math.floor(index / 3)] || ({first: [], second: []})
                        readonly property bool moved: fact.first.join() !== fact.second.join()
                        Layout.fillWidth: index % 3 === 0; wrapMode: Text.WordWrap; font.weight: index % 3 === 2 && moved ? Font.DemiBold : Font.Normal
                        text: index % 3 === 0 ? root.names[fact.key] || "" : (index % 3 === 1 ? fact.first : fact.second).join(" / ")
                    }
                }
            }
        }
    }
}

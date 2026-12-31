// SPDX-License-Identifier: AGPL-3.0-or-later
// Jouer avec Maia : répéter une ouverture ou une finale contre des coups humains, ou faire
// équipe avec elle — l'un choisit la pièce, l'autre le coup.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    signal started()
    readonly property var modes: [
        {kind: "rehearse", name: qsTr("Répéter"), detail: qsTr("Quelques coups depuis l’ouverture ou la position choisie, contre des réponses de votre niveau, puis le bilan.")},
        {kind: "hand", name: qsTr("Être la main"), detail: qsTr("Maia, votre partenaire, annonce la pièce ; vous choisissez le coup.")},
        {kind: "brain", name: qsTr("Être le cerveau"), detail: qsTr("Vous annoncez la pièce ; Maia, votre partenaire, choisit le coup.")}]
    property int mode: 0
    title: qsTr("Jouer avec Maia"); objectName: "maiaDialog"
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(520, parent.width - 32); height: Math.min(620, parent.height - 32)
    onAboutToShow: level.value = root.backend.humanLevel()
    // Une ouverture à travailler : sa ligne la plus courte, et la couleur où elle coûte des points.
    function prepare(eco, white) {
        const lines = root.backend.openingChoices(eco).filter(o => o.eco === eco).sort((a, b) => a.moves.length - b.moves.length)
        mode = 0; opening.chosen = lines[0] || null; side.currentIndex = white ? 0 : 1
    }
    function start(kind) {
        const white = side.currentIndex === 2 ? Math.random() < .5 : side.currentIndex === 0, placed = !!opening.chosen
        if (!opening.apply()) return
        if (!placed && !here.checked) root.backend.newGame()
        root.close()
        root.backend.startMaia(kind, white, level.value, moves.value, !placed && here.checked)
        root.started()
    }
    ScrollView {
        id: page
        anchors.fill: parent; contentWidth: availableWidth; clip: true
        ColumnLayout {
            width: page.availableWidth; spacing: 12
            Repeater {
                model: root.modes
                TRadio {
                    required property var modelData
                    required property int index
                    objectName: "maiaMode" + index; Layout.fillWidth: true; text: modelData.name; checked: root.mode === index
                    onToggled: if (checked) root.mode = index
                }
            }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.appearance.muted; text: root.modes[root.mode].detail }
            OpeningPicker { id: opening; backend: root.backend; Layout.fillWidth: true }
            TCheckBox { id: here; objectName: "maiaHere"; visible: !opening.chosen; text: qsTr("Partir de la position affichée"); Layout.fillWidth: true }
            GridLayout {
                columns: 2; columnSpacing: 12; rowSpacing: 8; Layout.fillWidth: true
                Label { text: qsTr("Couleur") }
                TComboBox { id: side; objectName: "maiaSide"; Layout.fillWidth: true; model: [qsTr("Blancs"), qsTr("Noirs"), qsTr("Au hasard")] }
                Label { text: qsTr("Niveau des joueurs") }
                TSpinBox { id: level; objectName: "maiaLevel"; from: 600; to: 2600; stepSize: 100; editable: true; value: 1500 }
                Label { text: qsTr("Coups à jouer"); visible: root.mode === 0 }
                TSpinBox { id: moves; objectName: "maiaMoves"; visible: root.mode === 0; from: 3; to: 60; value: 12; editable: true }
            }
            TButton { objectName: "maiaStart"; Layout.alignment: Qt.AlignRight; accent: true; text: qsTr("Commencer"); onClicked: root.start(root.modes[root.mode].kind) }
        }
    }
}

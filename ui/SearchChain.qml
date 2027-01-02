// SPDX-License-Identifier: AGPL-3.0-or-later
// Des recherches enchaînées : chaque étape garde, ajoute ou retire des parties, et l'on voit
// tout de suite combien il en reste.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Understood.js" as Understood

TDialog {
    id: root
    required property var backend
    property var steps: []
    property var counts: []
    signal apply(var chain)
    readonly property var joins: ["and", "or", "not"]
    readonly property var saved: backend.savedSearches.filter(s => !(s.filters && s.filters.chain))
    title: qsTr("Enchaîner des recherches")
    width: Math.min(700, parent.width - 24); height: Math.min(600, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    function recount() { counts = []; if (steps.length) backend.countChain(steps.map(s => Object.assign({}, s.search, {join: s.join}))) }
    function add(label, search) { steps = steps.concat([{join: "and", label: label, search: search}]); recount() }
    function change(index, patch) { steps = steps.map((s, i) => i === index ? Object.assign({}, s, patch) : s); recount() }
    function addPhrase() {
        const words = phrase.text.trim()
        if (!words) return
        const read = backend.understandSearch(words)
        add(words, Understood.asSearch(read))
        phrase.text = ""
    }
    Connections { target: root.backend; enabled: root.visible; function onChainCounted(counts) { if (counts.length === root.steps.length) root.counts = counts } }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; opacity: .75; text: qsTr("Écrivez une étape avec vos mots, « mes défaites avec les Noirs depuis 2024 », ou reprenez une recherche enregistrée. Chaque étape part du résultat de la précédente.") }
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            TTextField { id: phrase; objectName: "chainPhrase"; Layout.fillWidth: true; placeholderText: qsTr("Une étape, avec vos mots"); onAccepted: root.addPhrase() }
            TButton { objectName: "chainAdd"; text: qsTr("Ajouter"); accent: true; enabled: phrase.text.trim() !== ""; onClicked: root.addPhrase() }
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6; visible: root.saved.length > 0
            Repeater {
                model: root.saved.length
                TButton { required property int index; flat: true; text: "+ " + root.saved[index].name; onClicked: root.add(root.saved[index].name, root.saved[index]) }
            }
        }
        ListView {
            id: list
            objectName: "chainSteps"
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 4; model: root.steps.length
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: step
                required property int index
                readonly property var row: root.steps[index] || ({})
                width: list.width; height: line.implicitHeight + 12; radius: 6; color: root.backend.preferences.raised
                RowLayout {
                    id: line
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 8 }
                    TComboBox {
                        visible: step.index > 0; translateOptions: false; Layout.preferredWidth: 130 * root.backend.preferences.uiScale
                        Accessible.name: qsTr("Lien avec l’étape précédente")
                        model: [qsTr("et aussi"), qsTr("ou bien"), qsTr("mais pas")]
                        currentIndex: root.joins.indexOf(step.row.join); onActivated: root.change(step.index, {join: root.joins[currentIndex]})
                    }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: step.row.label || "" }
                    Label { font.weight: Font.DemiBold; text: root.counts.length > step.index ? Number(root.counts[step.index]).toLocaleString(Qt.locale(), "f", 0) : "…" }
                    TButton { text: "×"; flat: true; Accessible.name: qsTr("Retirer cette étape"); onClicked: { root.steps = root.steps.filter((s, i) => i !== step.index); root.recount() } }
                }
            }
            EmptyState { anchors.centerIn: parent; visible: !list.count; width: parent.width; title: qsTr("Aucune étape"); hint: qsTr("La première choisit les parties, les suivantes les trient.") }
        }
        TButton {
            objectName: "chainApply"; Layout.alignment: Qt.AlignRight; accent: true; enabled: root.steps.length > 0
            text: root.counts.length ? root.backend.counted(qsTr("Voir %1 partie(s)").arg(root.counts[root.counts.length - 1])) : qsTr("Voir les parties")
            onClicked: { root.apply(root.steps.map(s => Object.assign({}, s.search, {join: s.join}))); root.close() }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Le ménage d'une bibliothèque, étape par étape : ce qui cloche, ce qui se corrige d'un
// clic, et les parties à regarder une à une pour le reste.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    property var found: ({})
    property bool reading: false
    property int step: 0
    signal openNames()
    signal showGame(double id)
    readonly property var kinds: ["date", "result", "same", "empty", "elo"]
    readonly property var steps: [
        {title: qsTr("Dates impossibles"), text: qsTr("Un treizième mois, un 31 avril, une année à venir. Quand le jour et le mois sont seulement inversés, Trait64 les remet dans l’ordre.")},
        {title: qsTr("Résultats manquants"), text: qsTr("Des parties de dix coups et plus, entre deux joueurs, sans résultat.")},
        {title: qsTr("Un joueur contre lui-même"), text: qsTr("Le même nom des deux côtés : un nom a été copié deux fois.")},
        {title: qsTr("Parties vides"), text: qsTr("Un résultat, mais un coup au plus : forfait, ou coups perdus en route.")},
        {title: qsTr("Classements impossibles"), text: qsTr("Un Elo sous 100 ou au-dessus de 3100.")},
        {title: qsTr("Noms écrits de plusieurs façons"), text: qsTr("« Dupont, J. » et « Jean Dupont » : Trait64 propose les rapprochements, vous décidez.")},
        {title: qsTr("Parties en double"), text: qsTr("Les mêmes coups entre les mêmes joueurs. La version la plus complète est gardée, l’autre part à la corbeille.")}]
    readonly property var group: step < 5 ? found[kinds[step]] || ({}) : ({})
    function amount(index) { const g = found[kinds[index]]; return g ? g.count : 0 }
    function refresh() { reading = true; backend.requestOddities() }
    title: qsTr("Faire le ménage")
    width: Math.min(820, parent.width - 24); height: Math.min(620, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    onOpened: { step = 0; refresh() }
    Connections {
        target: root.backend
        enabled: root.visible
        function onOdditiesReady(found) { root.found = found; root.reading = false }
        function onLibraryChanged() { root.refresh() }
    }
    GridLayout {
        anchors.fill: parent; columnSpacing: 18; rowSpacing: 10
        columns: root.width > 560 ? 2 : 1
        ColumnLayout {
            Layout.alignment: Qt.AlignTop; Layout.preferredWidth: 250 * root.backend.preferences.uiScale; Layout.fillWidth: root.width <= 560; spacing: 2
            Rows {
                model: root.steps.length
                ItemDelegate {
                    id: row
                    required property int index
                    objectName: "cleanupStep_" + index
                    Layout.fillWidth: true
                    background: Rectangle { radius: 6; color: root.step === row.index ? root.backend.preferences.raised : row.hovered || row.visualFocus ? Qt.alpha(root.backend.preferences.raised, .6) : "transparent" }
                    Accessible.name: root.steps[index].title
                    onClicked: root.step = index
                    contentItem: RowLayout {
                        Label { Layout.fillWidth: true; elide: Text.ElideRight; font.weight: root.step === row.index ? Font.DemiBold : Font.Normal; text: root.steps[row.index].title }
                        Label { visible: row.index < 5; font.weight: Font.DemiBold
                                text: root.reading && !root.amount(row.index) ? "…" : root.amount(row.index) || "✓"
                                color: root.amount(row.index) ? root.backend.preferences.caution : root.backend.preferences.good }
                    }
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 10
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold; text: root.steps[root.step].title }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; opacity: .75; text: root.steps[root.step].text }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                TButton { objectName: "fixDates"; visible: root.step === 0 && !!root.group.fixable; accent: true; enabled: !root.backend.busy
                          text: root.backend.counted(qsTr("Remettre %1 date(s) dans l’ordre").arg(root.group.fixable || 0)); onClicked: root.backend.fixSwappedDates() }
                TButton { visible: root.step === 5; accent: true; text: qsTr("Voir les rapprochements…"); onClicked: { root.close(); root.openNames() } }
                TButton { visible: root.step === 6; accent: true; enabled: !root.backend.busy; text: qsTr("Fusionner les doublons"); onClicked: root.backend.mergeDuplicates() }
                TButton { visible: root.step < 6; flat: true; text: qsTr("Étape suivante"); onClicked: ++root.step }
            }
            ListView {
                id: games
                objectName: "cleanupGames"
                visible: root.step < 5
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                model: root.group.rows || []
                ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    required property var modelData
                    width: games.width
                    text: modelData.white + " – " + modelData.black + "  ·  " + modelData.date + (modelData.fix ? " → " + modelData.fix : "") + "  ·  " + modelData.result
                    onClicked: { root.close(); root.showGame(modelData.id) }
                }
                Label { anchors.centerIn: parent; width: parent.width - 24; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; opacity: .7
                        visible: !games.count; text: root.reading ? qsTr("Lecture de la base…") : qsTr("Rien à corriger ici.") }
            }
            Label { visible: root.step < 5 && (root.group.count || 0) > games.count; opacity: .7; Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: qsTr("Les %1 premières sont affichées.").arg(games.count) }
            Item { visible: root.step > 4; Layout.fillHeight: true }
        }
    }
}

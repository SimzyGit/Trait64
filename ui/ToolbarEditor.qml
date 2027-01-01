// SPDX-License-Identifier: AGPL-3.0-or-later
// Composer sa barre : les commandes choisies, dans l'ordre voulu. La même fenêtre sert au
// ruban de l'ordinateur et aux raccourcis de l'accueil du téléphone.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    property var commands: []       // [{key, text, icon}]
    property var standard: []       // les clés d'origine
    property string preference: ""  // où la liste est gardée
    property int most: 12
    readonly property var p: backend.preferences
    readonly property var kept: p[preference] || []
    readonly property var chosen: (kept.length ? kept : standard).filter(k => commands.some(c => c.key === k))
    readonly property var found: commands.filter(c => !chosen.includes(c.key) && c.text.toLowerCase().includes(filter.text.trim().toLowerCase()))
    title: qsTr("Composer ma barre")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(560, parent.width - 24); height: Math.min(660, parent.height - 24)
    function keep(list) { backend.setPreference(preference, list) }
    function move(from, step) {
        const next = chosen.slice()
        next.splice(from + step, 0, next.splice(from, 1)[0])
        keep(next)
    }
    function command(key) { return commands.find(c => c.key === key) || ({text: "", icon: ""}) }
    component Line: RowLayout {
        property string glyph
        property string name
        Layout.fillWidth: true; spacing: 8
        T64Icon { Layout.preferredWidth: 18 * root.p.uiScale; Layout.preferredHeight: Layout.preferredWidth; source: glyph ? "qrc:/assets/icons/" + glyph + ".svg" : ""; color: root.p.accentColor }
        Label { Layout.fillWidth: true; elide: Text.ElideRight; text: name }
    }
    ScrollView {
        id: page
        anchors.fill: parent; clip: true; contentWidth: availableWidth
        ColumnLayout {
            width: page.availableWidth - 10; spacing: 4
            Label { visible: root.chosen.length === 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: qsTr("Ajoutez les commandes que vous utilisez le plus : elles restent visibles dans tous les onglets.") }
            Rows {
                model: root.chosen.length
                Line {
                    id: own
                    required property int index
                    readonly property string key: root.chosen[index] || ""
                    objectName: "toolbarOwn" + index
                    glyph: root.command(key).icon; name: root.command(key).text
                    TButton { flat: true; text: "↑"; enabled: own.index > 0; Accessible.name: qsTr("Avancer"); onClicked: root.move(own.index, -1) }
                    TButton { flat: true; text: "↓"; enabled: own.index < root.chosen.length - 1; Accessible.name: qsTr("Reculer"); onClicked: root.move(own.index, 1) }
                    TButton { text: qsTr("Retirer"); enabled: root.chosen.length > 1 || root.standard.length === 0; onClicked: root.keep(root.chosen.filter(k => k !== own.key)) }
                }
            }
            RowLayout {
                Layout.fillWidth: true; Layout.topMargin: 10; spacing: 8
                TTextField { id: filter; objectName: "toolbarFilter"; Layout.fillWidth: true; placeholderText: qsTr("Chercher une commande") }
                TButton { visible: root.kept.length > 0; text: qsTr("Barre d’origine"); onClicked: root.keep([]) }
            }
            Label { visible: root.chosen.length >= root.most; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: qsTr("La barre est pleine : retirez une commande pour en ajouter une autre.") }
            Rows {
                model: root.chosen.length >= root.most ? 0 : root.found.length
                Line {
                    id: other
                    required property int index
                    readonly property var command: root.found[index] || ({key: "", text: "", icon: ""})
                    objectName: "toolbarOther" + index
                    glyph: command.icon; name: command.text
                    TButton { text: qsTr("Ajouter"); Accessible.name: qsTr("Ajouter") + " " + other.command.text; onClicked: root.keep(root.chosen.concat(other.command.key)) }
                }
            }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Le mode tournoi : une seule fenêtre du matin au soir. La ronde et l'adversaire, ce que l'on a
// préparé, puis la partie à recopier et la ronde suivante. Tout est lu sur l'appareil.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    property var sheet: ({})
    readonly property bool known: !!sheet.opponent
    signal roundRequested()
    signal prepareRequested(string name)
    signal entryRequested()
    signal warmupRequested()
    title: qsTr("Mode tournoi")
    width: Math.min(560, parent.width - 24); height: Math.min(day.implicitHeight + implicitHeaderHeight + implicitFooterHeight + topPadding + bottomPadding, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    function reload() { sheet = backend.roundSheet() }
    onAboutToShow: reload()
    Connections { target: root.backend; enabled: root.visible; function onPreferencesChanged() { root.reload() } }
    component Title: Label { Layout.fillWidth: true; Layout.topMargin: 6; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
    component Body: Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText }
    ScrollView {
        id: page
        anchors.fill: parent; clip: true; contentWidth: availableWidth
        ColumnLayout {
            id: day
            width: page.availableWidth - 8; spacing: 8
            Label { objectName: "dayWhen"; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.pixelSize: Math.round(20 * root.p.textScale); font.weight: Font.DemiBold; text: (root.sheet.text || [])[0] || qsTr("Aucune ronde prévue") }
            Body { color: palette.placeholderText; text: (root.sheet.text || [])[1] || qsTr("Notez le jour, l’heure et l’adversaire : le reste de cette page se remplit tout seul.") }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                TButton { objectName: "dayRound"; accent: !root.known; text: root.known ? qsTr("Modifier la ronde") : qsTr("Noter ma prochaine ronde"); onClicked: root.roundRequested() }
                TButton { visible: root.known; accent: true; text: qsTr("Préparer l’adversaire"); onClicked: { root.close(); root.prepareRequested(root.sheet.opponent) } }
            }
            Title { visible: !!root.sheet.plan; text: qsTr("La ligne prévue") }
            Body { visible: !!root.sheet.plan; text: root.sheet.plan || "" }
            Title { visible: !!root.sheet.notes; text: qsTr("Vos notes sur %1").arg(root.sheet.opponent || "") }
            Body { visible: !!root.sheet.notes; text: root.sheet.notes || "" }
            Title { visible: root.known; text: qsTr("Vos rencontres") }
            Body { visible: root.known && !(root.sheet.met || []).length; color: palette.placeholderText; text: qsTr("Aucune partie contre ce joueur dans votre bibliothèque.") }
            Rows {
                model: root.sheet.met || []
                ItemDelegate {
                    id: met
                    required property var modelData
                    Layout.fillWidth: true; Accessible.name: meeting.text
                    contentItem: Label { id: meeting; elide: Text.ElideRight
                        text: [met.modelData.date, met.modelData.white ? qsTr("avec les Blancs") : qsTr("avec les Noirs"), ["0", "½", "1"][met.modelData.points * 2] || "*"].join(" · ") }
                    onClicked: { root.close(); root.backend.loadGame(modelData.id) }
                }
            }
            Title { text: qsTr("Avant et après la partie") }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                TButton { text: qsTr("M’échauffer aux puzzles"); onClicked: { root.close(); root.warmupRequested() } }
                TButton { objectName: "dayEntry"; text: qsTr("Recopier la partie"); onClicked: { root.close(); root.entryRequested() } }
                TButton {
                    objectName: "dayNext"; visible: root.known; text: qsTr("Passer à la ronde %1").arg((root.sheet.round || 0) + 1)
                    onClicked: {
                        const next = Object.assign({}, root.p.nextRound, {round: (root.sheet.round || 0) + 1, opponent: "", colour: ""})
                        root.backend.setPreference("nextRound", next); root.backend.updateWidget(); root.reload(); root.roundRequested()
                    }
                }
            }
        }
    }
}

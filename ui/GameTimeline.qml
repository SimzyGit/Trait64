// SPDX-License-Identifier: AGPL-3.0-or-later
// La partie d'un coup d'œil : ses phases, et les moments qui l'ont faite. Un clic y mène.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    property var story: ({})
    readonly property var phases: [qsTr("Ouverture"), qsTr("Milieu de jeu"), qsTr("Finale")]
    readonly property var kinds: ({castle: qsTr("roque"), queens: qsTr("dames échangées"), promotion: qsTr("promotion"), blunder: qsTr("gaffe"), mistake: qsTr("erreur"), think: qsTr("longue réflexion")})
    readonly property var marks: story.marks || []
    title: qsTr("Frise de la partie")
    anchors.centerIn: parent; modal: false; standardButtons: Dialog.Close
    width: Math.min(820, parent.width - 24); height: Math.min(560, parent.height - 24)
    onAboutToShow: story = backend.gameTimeline()
    Connections { target: root.backend; enabled: root.visible; function onReviewChanged() { later.restart() } function onChanged() { later.restart() } }
    Timer { id: later; interval: 250; onTriggered: root.story = root.backend.gameTimeline() }
    function tint(kind) { return kind === "blunder" ? p.bad : kind === "mistake" ? p.caution : p.accentColor }
    function more(mark) { return mark.kind === "think" ? root.backend.counted(qsTr("%1 minute(s)").arg(mark.more)) : mark.more ? qsTr("%1 centipions").arg(mark.more) : "" }
    ColumnLayout {
        anchors.fill: parent; spacing: 12
        Item {
            id: strip; objectName: "timelineStrip"; Layout.fillWidth: true; implicitHeight: 74 * root.p.uiScale; visible: !!root.story.plies
            readonly property real step: width / Math.max(1, (root.story.plies || 0) + 1)
            Repeater {
                model: root.story.phases || []
                Rectangle {
                    id: span
                    required property var modelData
                    x: modelData.from * strip.step; width: (modelData.to - modelData.from + 1) * strip.step - 2; height: 24 * root.p.uiScale; radius: 4
                    color: root.p.accentColor; opacity: [.28, .5, .75][modelData.phase]
                }
            }
            Repeater {
                model: root.story.phases || []
                Label { required property var modelData; x: modelData.from * strip.step + 6; width: (modelData.to - modelData.from + 1) * strip.step - 12; height: 24 * root.p.uiScale; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; text: root.phases[modelData.phase] }
            }
            Rectangle { y: 47 * root.p.uiScale; width: parent.width; height: 1; color: palette.placeholderText; opacity: .5 }
            // Au-dessus du trait, les Blancs ; en dessous, les Noirs.
            Repeater {
                model: root.marks
                Rectangle {
                    required property var modelData
                    width: 9 * root.p.uiScale; height: width; radius: width / 2; color: root.tint(modelData.kind)
                    x: (modelData.ply + .5) * strip.step - width / 2; y: (modelData.white ? 34 : 51) * root.p.uiScale
                }
            }
        }
        ListView {
            id: list; objectName: "timelineMarks"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.marks
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate {
                id: row
                required property var modelData
                width: list.width - 12; padding: 6; Accessible.name: modelData.move + ", " + root.kinds[modelData.kind]
                highlighted: root.backend.state.node === modelData.node
                onClicked: root.backend.navigate(modelData.node)
                contentItem: RowLayout {
                    spacing: 10
                    Rectangle { implicitWidth: 9; implicitHeight: 9; radius: 5; color: root.tint(row.modelData.kind) }
                    Label { text: row.modelData.move; font.weight: Font.DemiBold; Layout.preferredWidth: 90 * root.p.uiScale }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: root.kinds[row.modelData.kind] + (root.more(row.modelData) ? " · " + root.more(row.modelData) : "") }
                }
            }
            Label { anchors.centerIn: parent; width: parent.width - 40; wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; visible: !list.count; color: palette.placeholderText
                    text: root.story.plies ? qsTr("Rien de marquant pour l’instant.") : qsTr("Ouvrez d’abord une partie : elle se rejouera ici.") }
        }
        Label { visible: !!root.story.plies && !root.story.reviewed; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Un bilan y ajoutera les erreurs et les gaffes.") }
    }
}

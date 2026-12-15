// SPDX-License-Identifier: AGPL-3.0-or-later
// Précision par camp et par phase. Une note porte sur les coups réellement évalués :
// une phase que la partie n'a pas atteinte affiche un tiret, jamais un zéro, qui se
// lirait comme un mauvais résultat.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    readonly property var scores: backend.reviewAccuracy || ({})
    readonly property var parts: [
        {key: "opening", label: qsTr("Ouverture")},
        {key: "middlegame", label: qsTr("Milieu")},
        {key: "endgame", label: qsTr("Finale")},
        {key: "all", label: qsTr("Partie")}
    ]
    // « scale » appartient au type de base : un nom à soi évite de l'écraser.
    readonly property real uiZoom: controller.preferences.fontScale * controller.preferences.uiScale
    visible: !!(scores.white && scores.white.allMoves > 0)
    spacing: 4

    function reading(side, key) {
        const row = root.scores[side]
        const value = row ? row[key] : undefined
        return value === undefined || value === null ? "—" : value.toFixed(1) + " %"
    }
    function moves(side, key) {
        const row = root.scores[side]
        return (row ? row[key + "Moves"] : 0) || 0
    }

    Label { text: qsTr("Précision"); font.bold: true }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: table.implicitHeight + 16
        color: root.backend.preferences.panel; radius:6
        ColumnLayout {
            id: table
            anchors.fill: parent; anchors.margins: 8; spacing: 4

            RowLayout {
                Layout.fillWidth: true; spacing: 8
                Item { Layout.preferredWidth: 62 }
                Repeater {
                    model: root.parts
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter
                        text: modelData.label; opacity: .7; elide: Text.ElideRight
                        font.pixelSize: Math.round(11 * root.uiZoom)
                    }
                }
            }
            Repeater {
                model: [{key: "white", label: qsTr("Blancs")}, {key: "black", label: qsTr("Noirs")}]
                delegate: RowLayout {
                    id: line
                    required property var modelData
                    readonly property string side: modelData.key
                    Layout.fillWidth: true; spacing: 8
                    Label {
                        Layout.preferredWidth: 62; text: line.modelData.label; font.bold: true
                        font.pixelSize: Math.round(12 * root.uiZoom)
                    }
                    Repeater {
                        model: root.parts
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter
                            text: root.reading(line.side, modelData.key)
                            font.pixelSize: Math.round((modelData.key === "all" ? 14 : 12) * root.uiZoom)
                            font.bold: modelData.key === "all"
                            HoverHandler { id: cell }
                            ToolTip.visible: cell.hovered && root.moves(line.side, modelData.key) > 0
                            ToolTip.text: qsTr("%1 coup(s) mesuré(s)").arg(root.moves(line.side, modelData.key))
                        }
                    }
                }
            }
        }
    }

    // Le récit de la partie : la sortie d'ouverture, puis les coups qui l'ont fait
    // basculer. Un clic sur un moment y mène l'échiquier.
    readonly property var story: scores.story || ({})
    Label { text: qsTr("Récit de la partie"); font.bold: true; visible: storyBody.visible; Layout.topMargin: 6 }
    ColumnLayout {
        id: storyBody
        objectName: "gameStory"
        Layout.fillWidth: true; spacing: 4
        visible: root.story.openingExit !== undefined || (root.story.moments || []).length > 0
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            visible: root.story.openingExit !== undefined && root.story.openingExit !== null
            readonly property int white: root.story.openingExit || 50
            text: white >= 60 ? qsTr("Les Blancs sortent de l’ouverture avec l’avantage (%1 % de chances).").arg(white)
                : white <= 40 ? qsTr("Les Noirs sortent de l’ouverture avec l’avantage (%1 % de chances).").arg(100 - white)
                : qsTr("Ouverture équilibrée : %1 % de chances pour les Blancs à sa sortie.").arg(white)
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; opacity: .75
            visible: (root.story.moments || []).length === 0 && root.story.openingExit !== undefined
            text: qsTr("Aucun coup n’a fait basculer la partie : pas de perte de 15 % de chances ou plus.")
        }
        Repeater {
            model: root.story.moments || []
            delegate: ItemDelegate {
                required property var modelData
                Layout.fillWidth: true
                leftPadding: 6; rightPadding: 6; topPadding: 4; bottomPadding: 4
                onClicked: root.backend.navigate(modelData.node)
                contentItem: Label {
                    wrapMode: Text.WordWrap
                    text: (modelData.side === "white"
                           ? qsTr("<b>%1</b> : les chances des Blancs passent de %2 % à %3 %.")
                           : qsTr("<b>%1</b> : les chances des Noirs passent de %2 % à %3 %."))
                              .arg(modelData.move).arg(modelData.before).arg(modelData.after)
                          + (modelData.best ? " " + qsTr("Meilleur : %1.").arg(modelData.best) : "")
                }
            }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Précision par camp et par phase. Une note porte sur les coups réellement évalués :
// une phase que la partie n'a pas atteinte affiche un tiret, jamais un zéro, qui se
// lirait comme un mauvais résultat.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken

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
    readonly property real uiZoom: controller.preferences.textScale
    visible: !!(scores.white && scores.white.allMoves > 0)
    spacing: 4

    function reading(side, key) {
        const row = root.scores[side]
        const value = row ? row[key] : undefined
        return value === undefined || value === null ? "—" : value.toLocaleString(Qt.locale(), "f", 1) + " %"
    }
    function moves(side, key) {
        const row = root.scores[side]
        return (row ? row[key + "Moves"] : 0) || 0
    }

    // Le décompte des coups par verdict, pour chaque camp, à la manière de Chess.com.
    readonly property var kinds: [
        {key: "good", one: qsTr("bon coup"), many: qsTr("bons coups"), tint: controller.preferences.good},
        {key: "inaccuracy", one: qsTr("imprécision"), many: qsTr("imprécisions"), tint: "#e2bb3a"},
        {key: "mistake", one: qsTr("erreur"), many: qsTr("erreurs"), tint: "#e08b2e"},
        {key: "blunder", one: qsTr("gaffe"), many: qsTr("gaffes"), tint: controller.preferences.bad}
    ]
    readonly property var counts: {
        const out = {white: {}, black: {}}
        const review = backend.review || []
        const quality = backend.reviewQuality || {}
        for (let i = 0; i < review.length; ++i) {
            const q = quality[review[i].node]
            if (!q) continue
            const side = review[i].white ? out.white : out.black
            side[q] = (side[q] || 0) + 1
        }
        return out
    }

    // Deux cartes, claire pour les Blancs, sombre pour les Noirs : la précision se lit
    // d'abord, en grand, le détail ensuite.
    RowLayout {
        Layout.fillWidth: true; spacing: 10
        Rows {
            model: [{key: "white", name: controller.state.whiteName, fill: "#f4f1ea", ink: "#2b2925"},
                    {key: "black", name: controller.state.blackName, fill: "#2b2925", ink: "#f4f1ea"}]
            delegate: Rectangle {
                id: card
                required property var modelData
                objectName: "accuracyCard_" + modelData.key
                Layout.fillWidth: true
                implicitHeight: cardBody.implicitHeight + 20
                radius: 8; color: modelData.fill; border.color: root.backend.preferences.line
                ColumnLayout {
                    id: cardBody
                    anchors.fill: parent; anchors.margins: 10; spacing: 2
                    Label {
                        Layout.fillWidth: true; elide: Text.ElideRight
                        text: card.modelData.name || ""; color: card.modelData.ink; opacity: .8
                        font.pixelSize: Math.round(12 * root.uiZoom)
                    }
                    Label {
                        text: root.reading(card.modelData.key, "all"); color: card.modelData.ink
                        font.pixelSize: Math.round(30 * root.uiZoom); font.weight: Font.Bold
                    }
                    Flow {
                        Layout.fillWidth: true; spacing: 10
                        Repeater {
                            model: root.kinds
                            delegate: Row {
                                required property var modelData
                                spacing: 4
                                Rectangle {
                                    width: Math.round(8 * root.uiZoom); height: width; radius: width / 2
                                    color: modelData.tint; anchors.verticalCenter: parent.verticalCenter
                                }
                                Label {
                                    readonly property int n: root.counts[card.modelData.key][modelData.key] || 0
                                    text: n + " " + (n > 1 ? modelData.many : modelData.one)
                                    color: card.modelData.ink; font.pixelSize: Math.round(11 * root.uiZoom)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    Label { text: qsTr("Précision par phase"); font.bold: true; Layout.topMargin: 4 }
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: table.implicitHeight + 16
        color: root.backend.preferences.panel; radius:8
        ColumnLayout {
            id: table
            anchors.fill: parent; anchors.margins: 8; spacing: 4

            RowLayout {
                Layout.fillWidth: true; spacing: 8
                Item { Layout.preferredWidth: 62 }
                Rows {
                    model: root.parts
                    delegate: Label {
                        required property var modelData
                        Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter
                        text: modelData.label; opacity: .7; elide: Text.ElideRight
                        font.pixelSize: Math.round(11 * root.uiZoom)
                    }
                }
            }
            Rows {
                id: sides
                property var rows: [{key: "white", label: qsTr("Blancs")}, {key: "black", label: qsTr("Noirs")}]
                model: rows.length
                delegate: RowLayout {
                    id: line
                    required property int index; readonly property var modelData: sides.rows[index]
                    readonly property string side: modelData.key
                    Layout.fillWidth: true; spacing: 8
                    Label {
                        Layout.preferredWidth: 62; text: line.modelData.label; font.bold: true
                        font.pixelSize: Math.round(12 * root.uiZoom)
                    }
                    Rows {
                        model: root.parts
                        delegate: Label {
                            required property var modelData
                            Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter
                            text: root.reading(line.side, modelData.key)
                            font.pixelSize: Math.round((modelData.key === "all" ? 14 : 12) * root.uiZoom)
                            font.bold: modelData.key === "all"
                            HoverHandler { id: cell }
                            ToolTip.visible: cell.hovered && root.moves(line.side, modelData.key) > 0
                            ToolTip.text: controller.counted(qsTr("%1 coup(s) mesuré(s)").arg(root.moves(line.side, modelData.key)))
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
        Rows {
            model: root.story.moments || []
            delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                required property var modelData
                Layout.fillWidth: true
                leftPadding: 6; rightPadding: 6; topPadding: 4; bottomPadding: 4
                onClicked: root.backend.navigate(modelData.node)
                contentItem: Label {
                    wrapMode: Text.WordWrap; textFormat: Text.StyledText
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

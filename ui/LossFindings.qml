// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qui décide vos défaites, à la manière de BlunderFind : la part des défaites jouées
// sur une seule faute, la cause de chacune, les mats manqués et les abandons trop tôt.
// Chaque chiffre s'ouvre sur ses parties, chacune à la position de la faute.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    property var findings: ({})
    property real uiZoom: 1
    property var wasted: []
    property var saved: []
    property string open: "" // la ligne dont les parties sont dépliées
    spacing: 6
    visible: (findings.reviewed || 0) > 0

    readonly property int losses: findings.losses || 0
    readonly property int decided: findings.decided || 0
    function percent(part, whole) { return whole > 0 ? Math.round(100 * part / whole) : 0 }

    Label { text: qsTr("Ce qui décide vos défaites"); font.bold: true }
    Label {
        objectName: "lossHeadline"
        Layout.fillWidth: true; wrapMode: Text.WordWrap
        text: root.losses === 0 ? qsTr("Aucune défaite parmi les parties passées au moteur.")
            : qsTr("%1 de vos %2 défaites (%3 %) ont été décidées par une seule faute, dans une position encore égale ou meilleure.")
                  .arg(root.decided).arg(root.losses).arg(root.percent(root.decided, root.losses))
    }
    Rows {
        id: causes
        property var rows: [
            {key: "undefended", label: qsTr("Pièce laissée sans défense"),
             help: qsTr("L’adversaire a pris une pièce qu’aucune des vôtres ne protégeait.")},
            {key: "tactic", label: qsTr("Tactique permise"),
             help: qsTr("L’adversaire a gagné du matériel par une prise défendue : échange gagnant, surcharge, pièce clouée…")},
            {key: "mate", label: qsTr("Mat permis"),
             help: qsTr("Le coup laissait un mat à l’adversaire.")},
            {key: "positional", label: qsTr("Position dégradée"),
             help: qsTr("Aucun gain de matériel immédiat : la position s’est dégradée, souvent par une menace plus lente.")}]
        model: rows.length
        delegate: ColumnLayout {
            id: cause
            required property int index; readonly property var modelData: causes.rows[index]
            readonly property var row: (root.findings.causes || []).find(c => c.key === modelData.key) || ({count: 0, games: []})
            Layout.fillWidth: true; spacing: 2
            visible: root.decided > 0
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                Label { text: cause.modelData.label; Layout.preferredWidth: 190 * root.uiZoom; elide: Text.ElideRight
                        HoverHandler { id: causeHover }
                        ToolTip.visible: causeHover.hovered; ToolTip.text: cause.modelData.help }
                ProgressBar { from: 0; to: Math.max(1, root.decided); value: cause.row.count; Layout.fillWidth: true }
                Label { text: qsTr("%1 (%2 %)").arg(cause.row.count).arg(root.percent(cause.row.count, root.decided))
                        Layout.preferredWidth: 70 * root.uiZoom; horizontalAlignment: Text.AlignRight }
                TButton { text: root.open === cause.modelData.key ? "▾" : "›"; implicitWidth: 28; enabled: cause.row.count > 0
                          onClicked: root.open = root.open === cause.modelData.key ? "" : cause.modelData.key
                          ToolTip.visible: hovered; ToolTip.text: qsTr("Voir ces parties") }
            }
            GameLinks { visible: root.open === cause.modelData.key; games: cause.row.games }
        }
    }
    RowLayout {
        Layout.fillWidth: true; spacing: 8
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Mats manqués : %1. Un mat forcé en cinq coups au plus, que le coup joué a laissé passer.").arg(root.findings.missedMates || 0) }
        TButton { text: root.open === "mates" ? "▾" : "›"; implicitWidth: 28; enabled: (root.findings.missedMateGames || []).length > 0
                  onClicked: root.open = root.open === "mates" ? "" : "mates" }
    }
    GameLinks { visible: root.open === "mates"; games: root.findings.missedMateGames || [] }
    RowLayout {
        Layout.fillWidth: true; spacing: 8
        Label { Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Abandons prématurés : %1. Le moteur vous laissait encore au moins 30 % de chances.").arg(root.findings.resignedEarly || 0) }
        TButton { text: root.open === "resigned" ? "▾" : "›"; implicitWidth: 28; enabled: (root.findings.resignedGames || []).length > 0
                  onClicked: root.open = root.open === "resigned" ? "" : "resigned" }
    }
    GameLinks { visible: root.open === "resigned"; games: root.findings.resignedGames || [] }

    // Les positions gagnantes laissées filer : chacune se rejoue contre le moteur.
    Label { visible: root.wasted.length > 0; text: qsTr("Avantages gâchés"); font.bold: true; Layout.topMargin: 6 }
    Label {
        visible: root.wasted.length > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap
        text: controller.counted(qsTr("%1 partie(s) où vous aviez une position gagnante sans la gagner. Rejouez-la contre le moteur, à la dernière position encore gagnante.").arg(root.wasted.length))
    }
    Replays { objectName: "wastedWins"; games: root.wasted; hint: qsTr("%1 % de chances de gain") }
    // Et l'inverse : perdues un moment, sauvées quand même.
    Label { visible: root.saved.length > 0; text: qsTr("Parties sauvées"); font.bold: true; Layout.topMargin: 6 }
    Label {
        visible: root.saved.length > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap
        text: controller.counted(qsTr("%1 partie(s) que vous avez sauvées d’une position perdue, dont %2 gagnée(s). Rejouez la défense contre le moteur, au pire moment.")
              .arg(root.saved.length).arg(root.saved.filter(g => !g.drawn).length))
    }
    Replays { objectName: "savedGames"; games: root.saved; hint: qsTr("Il ne vous restait que %1 % de chances") }

    component Replays: Flow {
        id: replays
        property var games: []
        property string hint
        Layout.fillWidth: true; spacing: 6; visible: games.length > 0
        Repeater {
            model: replays.games
            TButton {
                required property var modelData
                text: qsTr("%1 · %2").arg(modelData.opponent || "?").arg((modelData.date || "").substring(0, 10))
                implicitHeight: 24; enabled: !root.backend.busy && !root.backend.state.training
                ToolTip.visible: hovered; ToolTip.text: replays.hint.arg(Math.round(modelData.chances))
                onClicked: root.backend.replayPosition(modelData.id, modelData.ply, modelData.white)
            }
        }
    }

    component GameLinks: Flow {
        property var games: []
        Layout.fillWidth: true; spacing: 6
        Repeater {
            model: parent.games
            TButton {
                required property var modelData
                text: qsTr("%1 · %2").arg(modelData.opponent || "?").arg((modelData.date || "").substring(0, 10))
                implicitHeight: 24
                onClicked: root.backend.loadGameAtPly(modelData.id, modelData.ply)
            }
        }
    }
}

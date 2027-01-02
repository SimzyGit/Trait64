// SPDX-License-Identifier: AGPL-3.0-or-later
// Après une partie : le résultat, la précision dès que le bilan l'a mesurée, le tournant, et la
// suite d'un geste — revanche, bilan détaillé, exercices tirés des fautes.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property bool humanWhite: true
    property string outcome: "*"
    readonly property var rows: backend.review || []
    readonly property var accuracy: backend.reviewAccuracy || ({})
    // Le pire de vos coups : le plus gros écart, à partir d'une vraie imprécision.
    readonly property var worst: rows.reduce((worst, row, i) => row.white === humanWhite && (row.loss || 0) > (worst ? worst.loss : 60) ? row : worst, null)
    readonly property string better: worst && worst.best ? backend.sanOf(worst.fen, worst.best) : ""
    readonly property bool won: outcome === (humanWhite ? "1-0" : "0-1")
    readonly property bool draw: outcome === "1/2-1/2"
    signal rematch()
    signal reviewRequested()
    title: ""
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.NoButton
    width: Math.min(420, parent.width - 32)
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    function show(white, score) { humanWhite = white; outcome = score; open() }
    ColumnLayout {
        width: root.availableWidth; spacing: 12
        Label {
            objectName: "summaryTitle"
            Layout.fillWidth: true; Layout.topMargin: 18; horizontalAlignment: Text.AlignHCenter
            text: root.draw ? qsTr("Partie nulle") : root.won ? qsTr("Victoire !") : qsTr("Défaite")
            font.pixelSize: Math.round(root.font.pixelSize * 1.8); font.weight: Font.DemiBold
            color: root.draw ? root.appearance.foreground : root.won ? "#2e9e5b" : "#c9594a"
        }
        Label {
            Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: root.appearance.muted
            text: root.worst ? qsTr("Le tournant : %1").arg(root.worst.move) + (root.better ? " · " + qsTr("%1 était meilleur").arg(root.better) : "")
                 : root.rows.length && !root.backend.reviewState.running ? qsTr("Aucune grosse faute : bien joué.") : root.backend.reviewState.running ? qsTr("Le bilan relit la partie en arrière-plan…") : ""
        }
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; Layout.preferredHeight: 28; Layout.preferredWidth: 28; running: visible; visible: root.visible && !root.rows.length && !!root.backend.reviewState.running }
        // Ce que les reprises ont évité, à mesure que le moteur le pèse.
        ColumnLayout {
            objectName: "savedMoves"; visible: saved.length > 0; Layout.fillWidth: true; spacing: 2
            readonly property var saved: root.backend.savedMoves || []
            Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; text: qsTr("Vos reprises"); font.weight: Font.DemiBold }
            Rows {
                model: parent.saved
                Label {
                    required property var modelData
                    Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: root.appearance.muted
                    text: modelData.loss >= .5 ? qsTr("%1 aurait coûté %2").arg(modelData.move).arg(modelData.loss >= 50 ? qsTr("la partie") : modelData.loss.toFixed(1)) : qsTr("%1 ne coûtait rien").arg(modelData.move)
                }
            }
        }
        TButton { objectName: "summaryRematch"; Layout.fillWidth: true; accent: true; text: qsTr("Revanche, couleurs inversées"); onClicked: { root.close(); root.rematch() } }
        TButton { Layout.fillWidth: true; text: qsTr("Voir le bilan"); onClicked: { root.close(); root.reviewRequested() } }
        TButton { Layout.fillWidth: true; visible: !!root.worst; text: qsTr("Rejouer ma faute"); onClicked: { root.close(); root.backend.replayFrom(root.worst.parent, root.humanWhite) } }
        TButton { Layout.fillWidth: true; Layout.bottomMargin: 14; flat: true; text: qsTr("Fermer"); onClicked: root.close() }
    }
}

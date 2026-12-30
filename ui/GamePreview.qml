// SPDX-License-Identifier: AGPL-3.0-or-later
// Un aperçu de partie, à poser dans la bibliothèque ou dans un recueil : on y fait
// défiler les coups sans changer d'onglet et, surtout, sans charger la partie — ouvrir
// pour simplement regarder ferait perdre l'étude en cours d'analyse.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    // La partie à montrer. 0 : rien de choisi.
    property double gameId: 0
    property var line: []
    property int step: 0
    property int boardSide: 260
    // Sa ligne de la liste, pour les noms : facultative.
    property var game: ({})

    spacing: 6

    // Le pas d'abord : relu avant la nouvelle ligne, il pointait au-delà d'une partie
    // plus courte que la précédente.
    onGameIdChanged: {
        step = 0
        line = gameId > 0 ? backend.gameLine(gameId) : []
    }

    function go(to) {
        if (line.length === 0)
            return
        step = Math.max(0, Math.min(line.length - 1, to))
    }

    Board {
        id: preview
        objectName: "previewBoard"
        Layout.alignment: Qt.AlignHCenter
        Layout.preferredWidth: root.boardSide
        Layout.preferredHeight: root.boardSide
        backend: root.backend
        interactive: false
        coordinates: false
        arrows: []
        // Toujours vue des Blancs : l'aperçu ne suit pas l'orientation de l'analyse, qui
        // appartient à l'étude ouverte.
        flipped: false
        squares: root.line.length > 0
                 ? root.backend.squaresForFen(root.line[root.step].fen, root.line[root.step].uci)
                 : []
        visible: root.line.length > 0
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 1
        visible: root.line.length > 0 && !!root.game.white
        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            font.weight: Font.DemiBold
            color: root.p.foreground
            text: (root.game.white || "") + " – " + (root.game.black || "")
        }
        Label {
            Layout.fillWidth: true
            elide: Text.ElideRight
            color: root.p.muted
            font.pixelSize: Math.round(11 * root.p.fontScale * root.p.uiScale)
            text: [(root.game.result || "*").replace("1/2-1/2", "½-½"), root.game.eco, root.game.event,
                   (root.game.date || "").replace(/[.?]+$/, "")].filter(t => t && t !== "?" && t !== "*").join(" · ")
        }
    }

    Label {
        Layout.fillWidth: true
        Layout.preferredHeight: root.boardSide
        visible: root.line.length === 0
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.WordWrap
        color: root.p.muted
        text: root.gameId > 0 ? qsTr("Partie illisible.")
                              : qsTr("Choisissez une partie pour la parcourir ici.")
    }

    RowLayout {
        Layout.fillWidth: true
        visible: root.line.length > 0
        spacing: 4
        TButton {
            glyph: "nav-first"; text: "|◀"; flat: true; enabled: root.step > 0
            onClicked: root.go(0)
            ToolTip.visible: hovered; ToolTip.text: qsTr("Position initiale")
        }
        TButton {
            objectName: "previewBack"
            glyph: "nav-back"; text: "◀"; flat: true; enabled: root.step > 0
            onClicked: root.go(root.step - 1)
            ToolTip.visible: hovered; ToolTip.text: qsTr("Coup précédent")
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            color: root.p.foreground
            // Le numéro du coup et sa notation : c'est ce qu'on lit en défilant.
            text: root.step === 0
                  ? qsTr("Début")
                  : Math.floor((root.step - 1) / 2 + 1) + (root.step % 2 === 1 ? ". " : "… ")
                    + (root.line[root.step].san || "")
        }
        TButton {
            objectName: "previewForward"
            glyph: "nav-forward"; text: "▶"; flat: true; enabled: root.step < root.line.length - 1
            onClicked: root.go(root.step + 1)
            ToolTip.visible: hovered; ToolTip.text: qsTr("Coup suivant")
        }
        TButton {
            glyph: "nav-last"; text: "▶|"; flat: true; enabled: root.step < root.line.length - 1
            onClicked: root.go(root.line.length - 1)
            ToolTip.visible: hovered; ToolTip.text: qsTr("Dernière position")
        }
    }

    TButton {
        Layout.fillWidth: true
        visible: root.line.length > 0
        text: qsTr("Ouvrir dans Analyse")
        onClicked: root.backend.loadGame(root.gameId)
    }

    // La molette fait défiler les coups : c'est le geste qu'on a déjà en main.
    WheelHandler {
        target: preview
        onWheel: event => root.go(root.step + (event.angleDelta.y < 0 ? 1 : -1))
    }
    // Et les flèches, quand l'aperçu a le focus.
    Keys.onLeftPressed: root.go(root.step - 1)
    Keys.onRightPressed: root.go(root.step + 1)
}

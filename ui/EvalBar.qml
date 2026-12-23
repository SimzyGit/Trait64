// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls

// Bande verticale collée à l'échiquier : la part claire est celle des Blancs.
Item {
    id: root
    required property var backend
    property bool flipped: false
    property color lightSide: "#f3f0e8"
    property color darkSide: "#2b2925"
    // Le trait du thème, pas une teinte fixe : sur fond clair la moitié blanche se
    // confondait avec la page, et la barre semblait flotter sans bas.
    property color line: backend.preferences.line
    implicitWidth: 22

    // Le moteur vide ses lignes dès qu'il change de position ; le contrôleur garde la
    // dernière évaluation reçue, et la barre glisse vers la suivante au lieu de
    // clignoter par l'équilibre à chaque coup joué.
    readonly property var best: backend.heldEvaluation && backend.heldEvaluation.eval !== undefined
                                ? backend.heldEvaluation : null
    readonly property bool known: !!best && !!backend.state.analysis
    // Le moteur compte toujours du point de vue des Blancs, en pions, ±100 sur un mat.
    readonly property real pawns: known ? Number(best.score) : 0
    // Même courbe que la précision : proportionner la barre aux centipions bruts
    // donnerait un balancier affolé sur des écarts qui ne décident de rien.
    readonly property real whiteShare:
        known ? 1 / (1 + Math.exp(-0.00368208 * Math.max(-1500, Math.min(1500, pawns * 100)))) : 0.5

    Rectangle {
        anchors.fill: parent
        // Arrondie comme les coins de l'échiquier qu'elle borde, sans aller jusqu'à la pilule.
        radius: 4
        color: root.darkSide
        border.color: root.line
        clip: true

        Rectangle {
            id: white
            width: parent.width
            color: root.lightSide
            height: parent.height * root.whiteShare
            y: root.flipped ? 0 : parent.height - height
            Behavior on height {
                enabled: !root.backend.preferences.reduceMotion
                NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
            }
        }
        // Le score, écrit au bout du camp qui mène, comme sur Lichess : « 0.4 », « M3 ».
        Text {
            readonly property bool whiteAhead: root.pawns >= 0
            visible: root.known && root.width > 18 // trop étroite au téléphone : la ligne du moteur le dit
            text: String(root.best ? root.best.eval : "").replace("+", "").replace("#", "M").replace("-", "")
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: Math.max(8, Math.min(10, parent.width * 0.42))
            font.weight: Font.DemiBold
            color: whiteAhead ? root.darkSide : root.lightSide
            // Côté Blancs : en bas, ou en haut si l'échiquier est retourné.
            y: (whiteAhead !== root.flipped) ? parent.height - height - 3 : 3
            z: 1
        }
        // Repère de l'équilibre : sans lui, l'œil ne sait pas où est le milieu.
        Rectangle {
            width: parent.width; height: 1; y: parent.height / 2
            color: "#00000055"; visible: Math.abs(root.whiteShare - 0.5) > 0.02
        }
    }


    HoverHandler { id: hover }
    ToolTip.visible: hover.hovered
    ToolTip.text: root.known
                  ? qsTr("Évaluation : %1 — %2 % pour les Blancs")
                      .arg(root.best.eval).arg(Math.round(root.whiteShare * 100))
                  : qsTr("Lancez l’analyse pour voir l’évaluation.")
    Accessible.role: Accessible.ProgressBar
    Accessible.name: qsTr("Barre d’évaluation")
}

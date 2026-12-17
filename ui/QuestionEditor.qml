// SPDX-License-Identifier: AGPL-3.0-or-later
// L'éditeur de question d'entraînement, pour l'entraîneur : sur le coup courant, l'énoncé,
// deux indices, les points et ce qu'on dit à l'élève qui trouve. Les autres coups de la
// position, écrits en variante, peuvent être acceptés à leur tour, ou expliqués quand ce
// sont des erreurs.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    parent: Overlay.overlay
    property var backend
    property var others: []
    title: qsTr("Question d’entraînement")
    width: Math.min(560, parent ? parent.width - 24 : 560)
    height: Math.min(640, parent ? parent.height - 24 : 640)
    anchors.centerIn: parent
    modal: true
    standardButtons: Dialog.Save | Dialog.Cancel
    property string move: ""
    function edit() {
        const q = backend.questionEditor()
        move = q.move || ""
        textField.text = q.text || ""
        hint1.text = q.hint1 || ""
        hint2.text = q.hint2 || ""
        points.value = q.points || 3
        feedback.text = q.feedback || ""
        others = (q.others || []).map(o => Object.assign({}, o))
        open()
    }
    function save(marked) {
        backend.setQuestion({marked: marked, text: textField.text, hint1: hint1.text, hint2: hint2.text,
                             points: points.value, feedback: feedback.text, others: others})
    }
    onAccepted: save(true)
    ScrollView {id: viewport; anchors.fill: parent; contentWidth: availableWidth; clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {width: viewport.availableWidth; spacing: 6
            Label {Layout.fillWidth: true; wrapMode: Text.WordWrap; opacity: .75
                text: qsTr("L’élève doit trouver %1. Il a trois essais ; chaque essai manqué et chaque indice coûtent un point.").arg(root.move)}
            Label {text: qsTr("Énoncé"); font.weight: Font.DemiBold}
            TTextField {id: textField; objectName: "questionText"; Layout.fillWidth: true
                placeholderText: qsTr("Ex. Les Blancs gagnent une pièce. Comment ?")}
            Label {text: qsTr("Indices"); font.weight: Font.DemiBold}
            TTextField {id: hint1; objectName: "questionHint1"; Layout.fillWidth: true; placeholderText: qsTr("Premier indice")}
            TTextField {id: hint2; Layout.fillWidth: true; placeholderText: qsTr("Second indice")}
            RowLayout {
                Label {text: qsTr("Points"); font.weight: Font.DemiBold}
                TSpinBox {id: points; from: 1; to: 9; value: 3}
            }
            Label {text: qsTr("À dire quand l’élève trouve"); font.weight: Font.DemiBold}
            TTextField {id: feedback; Layout.fillWidth: true; placeholderText: qsTr("Ex. Bravo : le fou est cloué.")}
            Label {text: qsTr("Autres coups de la position"); font.weight: Font.DemiBold; visible: root.others.length > 0}
            Label {Layout.fillWidth: true; wrapMode: Text.WordWrap; opacity: .75
                text: root.others.length > 0
                      ? qsTr("Les variantes écrites sur ce coup. Acceptez celles qui sont justes aussi ; pour une erreur, dites pourquoi : l’élève le lira, avec la réfutation de la variante.")
                      : qsTr("Pour accepter un autre coup ou expliquer une erreur, écrivez-le d’abord en variante sur ce coup.")}
            Repeater {
                model: root.others.length
                delegate: RowLayout {
                    id: line
                    required property int index
                    readonly property var row: root.others[line.index]
                    Layout.fillWidth: true
                    TCheckBox {id: accepted; text: line.row.san; checked: line.row.accepted
                        onToggled: root.others[line.index].accepted = accepted.checked
                        ToolTip.visible: accepted.hovered; ToolTip.text: qsTr("Accepté comme bonne réponse")}
                    TSpinBox {id: worth; from: 1; to: 9; value: line.row.points; enabled: accepted.checked
                        onValueModified: root.others[line.index].points = worth.value}
                    TTextField {id: said; Layout.fillWidth: true; text: line.row.feedback
                        placeholderText: qsTr("Ce qu’on dit à l’élève qui le joue")
                        onTextEdited: root.others[line.index].feedback = said.text}
                }
            }
            TButton {text: qsTr("Retirer la question"); Layout.topMargin: 6
                onClicked: {root.save(false); root.close()}}
        }
    }
}

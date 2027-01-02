// SPDX-License-Identifier: AGPL-3.0-or-later
// L'écran de la salle : ce que le club regarde pendant une course, un quiz ou un vote. Tout se
// lit de loin ; les commandes restent dans la fenêtre « Échiquier partagé ».
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Window

Window {
    id: root
    required property var backend
    readonly property var info: backend.nearby
    readonly property var quiz: info.quiz || ({})
    readonly property var p: backend.preferences
    readonly property var table: info.race || []
    readonly property bool asked: !!quiz.number
    readonly property real unit: Math.max(12, Math.min(width / 64, height / 36)) // un corps de texte
    property real now: Date.now()
    readonly property int left: Math.max(0, Math.ceil(((info.mode === "quiz" ? (quiz.open ? quiz.ends : 0) : info.ends || 0) - now) / 1000))
    title: qsTr("Écran pour la salle"); width: 1200; height: 720; color: p.background; visible: true
    Timer { interval: 250; repeat: true; running: root.visible && (!!root.info.racing || !!root.quiz.open); triggeredOnStart: true; onTriggered: root.now = Date.now() }
    Shortcut { sequences: ["F11"]; onActivated: root.visibility = root.visibility === Window.FullScreen ? Window.Windowed : Window.FullScreen }
    Shortcut { sequence: "Escape"; onActivated: root.visibility === Window.FullScreen ? root.visibility = Window.Windowed : root.close() }
    component Line: Label { color: root.p.foreground; font.pixelSize: Math.round(root.unit * 1.5); textFormat: Text.PlainText }
    RowLayout {
        anchors { fill: parent; margins: root.unit * 1.6 }
        spacing: root.unit * 2
        // À gauche : la question, ou le code pour entrer.
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1; spacing: root.unit
            Line {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold; font.pixelSize: Math.round(root.unit * 2)
                text: !root.asked ? qsTr("Entrez avec votre téléphone") : root.quiz.open ? (root.quiz.fen.split(" ")[1] === "w" ? qsTr("Question %1 : aux Blancs de jouer").arg(root.quiz.number) : qsTr("Question %1 : aux Noirs de jouer").arg(root.quiz.number))
                    : qsTr("La réponse : %1").arg(root.quiz.answer)
            }
            Item {
                Layout.fillWidth: true; Layout.fillHeight: true
                readonly property real side: Math.min(width, height)
                MiniBoard {
                    visible: root.asked; anchors { left: parent.left; top: parent.top } width: parent.side; height: width; prefs: root.p
                    fen: root.quiz.fen || ""; flipped: (root.quiz.fen || "").split(" ")[1] === "b"; arrow: root.quiz.open ? "" : root.quiz.last || ""
                }
                Image { visible: !root.asked; anchors { left: parent.left; top: parent.top } width: parent.side; height: width; source: root.info.image || ""; smooth: false; fillMode: Image.PreserveAspectFit }
            }
            Line { Layout.fillWidth: true; wrapMode: Text.WrapAnywhere; color: root.p.muted; text: root.info.url || qsTr("Le partage est arrêté.") }
        }
        // À droite : le temps, les réponses, le classement.
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 1; spacing: root.unit * .8
            RowLayout {
                Layout.fillWidth: true
                Line { Layout.fillWidth: true; elide: Text.ElideRight; text: root.quiz.open ? root.backend.counted(qsTr("%1 réponse(s) sur %2").arg(root.quiz.answered).arg(root.info.guests.length)) : root.backend.counted(qsTr("%1 personne(s) connectée(s)").arg((root.info.guests || []).length)) }
                Line { objectName: "clubScreenTime"; visible: root.left > 0; text: Math.floor(root.left / 60) + ":" + String(root.left % 60).padStart(2, "0"); font.pixelSize: Math.round(root.unit * 3.4); font.weight: Font.DemiBold; color: root.left <= 10 ? root.p.bad : root.p.foreground }
            }
            Rows {
                model: root.info.mode === "vote" ? root.info.votes || [] : (root.quiz.moves || []).slice(0, 5)
                RowLayout {
                    required property var modelData
                    Layout.fillWidth: true; spacing: root.unit
                    Line { Layout.preferredWidth: root.unit * 7; text: modelData.move; font.weight: Font.DemiBold; color: modelData.right ? root.p.good : root.p.foreground }
                    Rectangle {
                        Layout.fillWidth: true; implicitHeight: root.unit * 1.4; radius: 3; color: root.p.panel
                        Rectangle { height: parent.height; radius: 3; width: parent.width * modelData.count / Math.max(1, (root.info.guests || []).length); color: modelData.right ? root.p.good : root.p.accentColor; opacity: .75 }
                    }
                    Line { text: modelData.count }
                }
            }
            Rectangle { visible: root.table.length > 0 && !!(root.quiz.moves || []).length; Layout.fillWidth: true; implicitHeight: 1; color: root.p.muted; opacity: .4 }
            ListView {
                objectName: "clubScreenTable"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: root.table; spacing: root.unit * .3
                delegate: RowLayout {
                    required property var modelData
                    required property int index
                    width: ListView.view.width; spacing: root.unit
                    Line { Layout.preferredWidth: root.unit * 2.4; text: index + 1; color: index < 3 ? root.p.accentColor : root.p.muted; font.weight: Font.DemiBold }
                    Line { Layout.fillWidth: true; elide: Text.ElideRight; text: modelData.name }
                    Line { visible: !!modelData.errors; text: "✗".repeat(Math.min(3, modelData.errors || 0)); color: root.p.bad }
                    Line { text: modelData.score; font.weight: Font.DemiBold }
                }
            }
        }
    }
}

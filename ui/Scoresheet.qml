// SPDX-License-Identifier: AGPL-3.0-or-later
// La feuille de partie : la photo d'un côté, les coups recopiés de l'autre. On tape ce que l'on
// lit, « ? » pour un signe illisible ; Trait64 cherche la partie légale qui y ressemble le plus
// et montre les coups à vérifier.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    property var backend
    property url photo: ""
    property var sheet: ({moves: [], unread: 0})
    property int current: -1
    property real zoom: 1
    property int turned: 0
    readonly property real ui: backend.preferences.uiScale
    readonly property var move: sheet.moves[current] || ({})
    readonly property int doubts: sheet.moves.filter(m => m.doubtful).length
    title: qsTr("Feuille de partie")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(1120, parent.width - 32); height: Math.min(740, parent.height - 32)
    function showText(text) { open(); typed.text = text; decode() }
    function decode() { sheet = backend.decodeSheet(typed.text); if (current >= sheet.moves.length) current = -1 }
    // Un autre coup choisi pour une case : le texte est réécrit avec ce qui a été compris.
    function replace(index, san) {
        typed.text = sheet.moves.map((m, i) => (i % 2 ? "" : (i / 2 + 1) + ". ") + (i === index ? san : m.doubtful || m.guessed ? m.written : m.san) + (i % 2 ? "\n" : " ")).join("")
                     + typed.rest()
        decode()
    }
    Connections { target: root.backend; function onSheetRead(text) { reading.running = false; if (text) { typed.text = text; root.decode() } } }
    Timer { id: later; interval: 350; onTriggered: root.decode() }
    readonly property bool narrow: width < 620 // téléphone : la photo au-dessus de la saisie
    GridLayout {
        anchors.fill: parent; columnSpacing: 16; rowSpacing: 10; columns: root.narrow ? 1 : 2
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 5; spacing: 6
            Layout.maximumHeight: root.narrow ? (root.photo == "" ? 48 * root.ui : root.availableHeight * .36) : Infinity
            Flow {
                Layout.fillWidth: true; spacing: 6
                TButton { objectName: "sheetPhoto"; text: qsTr("Choisir la photo…"); accent: root.photo == ""; onClicked: file.open() }
                TButton { text: "−"; Accessible.name: qsTr("Réduire"); enabled: root.photo != ""; onClicked: root.zoom = Math.max(.25, root.zoom / 1.25) }
                TButton { text: "+"; Accessible.name: qsTr("Agrandir"); enabled: root.photo != ""; onClicked: root.zoom = Math.min(6, root.zoom * 1.25) }
                TButton { text: qsTr("Tourner"); enabled: root.photo != ""; onClicked: root.turned = (root.turned + 90) % 360 }
                TButton { visible: root.backend.canReadSheets(); text: qsTr("Lire automatiquement"); enabled: root.photo != "" && !reading.running; onClicked: { reading.running = true; root.backend.readSheet(root.photo.toString()) } }
                BusyIndicator { id: reading; running: false; visible: running; height: 24; width: 24 }
            }
            Rectangle {
                visible: !root.narrow || root.photo != ""
                Layout.fillWidth: true; Layout.fillHeight: true; color: palette.alternateBase; clip: true
                Flickable {
                    id: view
                    anchors.fill: parent; contentWidth: Math.max(width, holder.width); contentHeight: Math.max(height, holder.height); ScrollBar.vertical: ScrollBar {} ScrollBar.horizontal: ScrollBar {}
                    Item {
                        id: holder
                        readonly property bool sideways: root.turned % 180 !== 0
                        width: sideways ? picture.height : picture.width; height: sideways ? picture.width : picture.height
                        Image {
                            id: picture
                            anchors.centerIn: parent; source: root.photo; autoTransform: true; asynchronous: true; rotation: root.turned
                            // Au départ, la feuille tient dans la largeur.
                            width: sourceSize.width > 0 ? view.width * root.zoom : 0; height: sourceSize.width > 0 ? width * implicitHeight / Math.max(1, implicitWidth) : 0
                        }
                    }
                }
                Label { anchors.centerIn: parent; width: parent.width - 60; visible: root.photo == ""; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: qsTr("Photographiez la feuille à plat, ou recopiez-la directement : la photo n’est qu’une aide.") }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; Layout.preferredWidth: 6; spacing: 8
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: qsTr("Tapez les coups comme ils sont écrits, dans n’importe quelle langue : « Cf3 », « C?6 », « ?? » pour un coup illisible.") }
            ScrollView {
                Layout.fillWidth: true; Layout.preferredHeight: (root.narrow ? 84 : 130) * root.ui
                TTextArea { id: typed; objectName: "sheetText"; wrapMode: TextEdit.Wrap; placeholderText: "1. e4 c5 2. Cf3 ?c6 3. d4 cxd4"; onTextChanged: later.restart()
                    function rest() { return root.sheet.unread > 0 ? " " + text.trim().split(/\s+/).slice(-root.sheet.unread).join(" ") : "" } }
            }
            Label {
                objectName: "sheetVerdict"; Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold
                color: root.sheet.unread || root.doubts ? controller.preferences.caution : palette.text
                text: root.sheet.unread ? qsTr("Plus aucun coup légal ne convient après %1 : relisez cette case.").arg((root.sheet.moves[root.sheet.moves.length - 1] || {}).text || qsTr("le début"))
                    : root.sheet.moves.length === 0 ? "" : root.doubts ? controller.counted(qsTr("%1 coup(s) lu(s), %2 à vérifier.").arg(root.sheet.moves.length).arg(root.doubts)) : controller.counted(qsTr("%1 coup(s) lu(s).").arg(root.sheet.moves.length))
            }
            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; spacing: 12
                ScrollView {
                    id: scroll
                    Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
                    Flow {
                        width: scroll.availableWidth - 8; spacing: 3
                        Repeater {
                            model: root.sheet.moves
                            Button { Accessible.name:text
                                required property var modelData
                                required property int index
                                flat: true; padding: 4; leftPadding: 6; rightPadding: 6
                                text: (index % 2 ? "" : (index / 2 + 1) + ". ") + modelData.text
                                font.weight: root.current === index ? Font.Bold : Font.Normal
                                palette.buttonText: modelData.doubtful ? controller.preferences.bad : modelData.guessed ? controller.preferences.caution : root.palette.text
                                background: Rectangle { radius: 4; color: root.current === parent.index ? root.palette.alternateBase : "transparent"; border.width: parent.modelData.doubtful ? 1 : 0; border.color: controller.preferences.bad }
                                onClicked: root.current = index
                                ToolTip.visible: hovered && modelData.guessed; ToolTip.text: qsTr("Écrit : %1").arg(modelData.written)
                            }
                        }
                    }
                }
                ColumnLayout {
                    visible: root.sheet.moves.length > 0; Layout.fillWidth: false; Layout.alignment: Qt.AlignTop; spacing: 6
                    MiniBoard { objectName: "sheetBoard"; Layout.preferredWidth: (root.narrow ? 150 : 220) * root.ui; Layout.preferredHeight: Layout.preferredWidth
                        fen: root.move.fen || (root.sheet.moves[root.sheet.moves.length - 1] || {}).fen || "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
                        lastMove: root.move.uci || (root.sheet.moves[root.sheet.moves.length - 1] || {}).uci || "" }
                    Label { visible: root.current >= 0; text: qsTr("Plutôt :"); color: palette.placeholderText }
                    Flow {
                        Layout.preferredWidth: (root.narrow ? 150 : 220) * root.ui; spacing: 4
                        Repeater { model: root.move.others || []
                            TButton { required property var modelData; text: modelData.text; onClicked: root.replace(root.current, modelData.san) } }
                    }
                }
            }
            GridLayout {
                columns: root.width < 620 ? 2 : 4; columnSpacing: 8; rowSpacing: 6; Layout.fillWidth: true
                TTextField { id: white; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: qsTr("Blancs") }
                TTextField { id: black; Layout.fillWidth: true; Layout.preferredWidth: 1; placeholderText: qsTr("Noirs") }
                TComboBox { id: result; implicitWidth: 90 * root.ui; model: ["*", "1-0", "½-½", "0-1"] }
                TButton {
                    objectName: "sheetOpen"; text: qsTr("Ouvrir la partie"); accent: true; enabled: root.sheet.moves.length > 0
                    onClicked: { root.backend.openSheet(root.sheet.moves.map(m => m.san), {White: white.text, Black: black.text, Result: result.currentText === "½-½" ? "1/2-1/2" : result.currentText}); root.close() }
                }
            }
        }
    }
    Native.FileDialog { id: file; title: qsTr("La photo de la feuille"); nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp *.bmp)")]; onAccepted: { root.photo = selectedFile; root.zoom = 1; root.turned = 0 } }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// La photo d'un vrai échiquier : on pose les quatre coins, et Trait64 cherche la position dans la
// partie ouverte. Sinon il place les pièces claires et sombres, à nommer dans l'éditeur.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    property string photo: ""
    property var corners: [Qt.point(.12, .12), Qt.point(.88, .12), Qt.point(.88, .88), Qt.point(.12, .88)]
    signal editRequested(string fen)
    title: qsTr("Photo d’un échiquier")
    width: Math.min(640, parent.width - 24); height: Math.min(720 * backend.preferences.uiScale, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: root.photo ? qsTr("Glissez les quatre points sur les coins de l’échiquier, puis lisez la photo.")
                : qsTr("Prenez l’échiquier d’aussi haut que possible. Si la partie est ouverte dans Trait64, la position y est retrouvée ; sinon, les cases occupées sont repérées et vous nommez les pièces.")
        }
        Item {
            id: frame
            Layout.fillWidth: true; Layout.fillHeight: true
            Image { id: shown; anchors.fill: parent; fillMode: Image.PreserveAspectFit; source: root.photo; autoTransform: true; asynchronous: true; cache: false; sourceSize: Qt.size(1200, 1200) }
            EmptyState { anchors.centerIn: parent; visible: !root.photo; icon: "qrc:/assets/icons/image.svg"; title: qsTr("Aucune photo"); hint: qsTr("Choisissez-en une pour commencer.") }
            Canvas {
                id: outline
                anchors.fill: parent; visible: shown.status === Image.Ready
                Connections { target: root; function onCornersChanged() { outline.requestPaint() } }
                onWidthChanged: requestPaint(); onHeightChanged: requestPaint(); onVisibleChanged: requestPaint()
                onPaint: {
                    const pen = getContext("2d"); pen.reset(); pen.beginPath()
                    root.corners.forEach((c, i) => { const at = frame.place(c); i ? pen.lineTo(at.x, at.y) : pen.moveTo(at.x, at.y) })
                    pen.closePath(); pen.lineWidth = 2; pen.strokeStyle = String(root.palette.highlight); pen.stroke()
                }
            }
            readonly property real left0: (width - shown.paintedWidth) / 2
            readonly property real top0: (height - shown.paintedHeight) / 2
            function place(c) { return Qt.point(left0 + c.x * shown.paintedWidth, top0 + c.y * shown.paintedHeight) }
            Repeater {
                model: shown.status === Image.Ready ? 4 : 0
                Rectangle {
                    id: handle
                    required property int index
                    readonly property point at: { frame.width; frame.height; shown.paintedWidth; return frame.place(root.corners[index]) }
                    function put(x, y) {
                        const next = root.corners.slice()
                        next[index] = Qt.point(Math.max(0, Math.min(1, (x - frame.left0) / shown.paintedWidth)), Math.max(0, Math.min(1, (y - frame.top0) / shown.paintedHeight)))
                        root.corners = next
                    }
                    x: at.x - width / 2; y: at.y - height / 2; width: 32; height: 32; radius: 16
                    color: Qt.rgba(root.palette.highlight.r, root.palette.highlight.g, root.palette.highlight.b, .25); border.width: activeFocus ? 3 : 2; border.color: root.palette.highlight
                    activeFocusOnTab: true; Accessible.role: Accessible.Grip; Accessible.name: [qsTr("Coin en haut à gauche"), qsTr("Coin en haut à droite"), qsTr("Coin en bas à droite"), qsTr("Coin en bas à gauche")][index]
                    Keys.onPressed: event => {
                        const step = {[Qt.Key_Left]: [-4, 0], [Qt.Key_Right]: [4, 0], [Qt.Key_Up]: [0, -4], [Qt.Key_Down]: [0, 4]}[event.key]
                        if (step) { put(at.x + step[0], at.y + step[1]); event.accepted = true }
                    }
                    MouseArea {
                        anchors.fill: parent; anchors.margins: -8; preventStealing: true; cursorShape: Qt.SizeAllCursor
                        onPositionChanged: mouse => { const to = mapToItem(frame, mouse.x, mouse.y); handle.put(to.x, to.y) }
                    }
                }
            }
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TButton { objectName: "photoChoose"; accent: !root.photo; text: root.photo ? qsTr("Autre photo…") : qsTr("Choisir une photo…"); onClicked: file.open() }
            TComboBox { id: side; objectName: "photoSide"; visible: !!root.photo; width: 220 * root.backend.preferences.uiScale; model: [qsTr("Les Blancs sont en bas"), qsTr("Les Blancs sont à gauche"), qsTr("Les Blancs sont en haut"), qsTr("Les Blancs sont à droite")] }
            TButton {
                objectName: "photoRead"; visible: !!root.photo; accent: true; text: qsTr("Lire la photo")
                onClicked: {
                    const read = root.backend.readBoardPhoto(root.photo, root.corners, side.currentIndex)
                    if (read.node === undefined) return
                    root.close()
                    if (read.node >= 0) root.backend.navigate(read.node); else root.editRequested(read.fen)
                }
            }
        }
    }
    Native.FileDialog { id: file; title: qsTr("Photo de l’échiquier"); nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp *.bmp)")]; onAccepted: root.photo = selectedFile.toString() }
}

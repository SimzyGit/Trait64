// SPDX-License-Identifier: AGPL-3.0-or-later
// Les extensions écrites par les utilisateurs : les lancer sur la partie affichée.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    property var chart: ({})
    readonly property var rows: chart.rows || []
    title: qsTr("Extensions")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(640, parent.width - 32); height: Math.min(680, parent.height - 32)
    onOpened: {answer.text = ""; chart = ({}); backend.extensionsChanged()}
    Connections {target: root.backend; function onExtensionAnswered(id, text, drawn) {answer.text = text; root.chart = drawn}}
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
            text: qsTr("Une extension est un petit script qui lit la partie affichée, ou les parties de la bibliothèque, et rend un texte, des commentaires, des flèches ou un graphique. Il n’a accès ni à vos fichiers ni à Internet, et s’arrête après dix secondes.")
        }
        ListView {
            id: list; objectName: "extensionRows"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 6
            model: root.backend.extensions; ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: row
                required property var modelData
                width: list.width; spacing: 8
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 0
                    Label {Layout.fillWidth: true; elide: Text.ElideRight; font.bold: true; textFormat: Text.PlainText; text: row.modelData.name + (row.modelData.author ? " · " + row.modelData.author : "")}
                    Label {Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; textFormat: Text.PlainText; visible: text.length > 0
                           text: row.modelData.usable ? row.modelData.description : qsTr("Il manque extension.json ou main.js.")}
                }
                TButton {accent: true; enabled: row.modelData.usable && !root.backend.extensionRunning && !root.backend.state.training; text: qsTr("Lancer"); onClicked: {answer.text = ""; root.chart = ({}); root.backend.runExtension(row.modelData.id)}}
            }
            Label {anchors.centerIn: parent; visible: list.count === 0; color: root.p.muted; text: qsTr("Aucune extension.")}
        }
        Label {visible: root.rows.length > 0 && text.length > 0; Layout.fillWidth: true; elide: Text.ElideRight; font.bold: true; textFormat: Text.PlainText; text: root.chart.title || ""}
        ListView {
            objectName: "extensionBars"; visible: root.rows.length > 0 && !root.chart.line; clip: true; spacing: 3
            Layout.fillWidth: true; Layout.preferredHeight: Math.min(contentHeight, 220)
            model: visible ? root.rows : []; ScrollBar.vertical: ScrollBar {}
            delegate: RowLayout {
                id: bar
                required property var modelData
                width: ListView.view.width; spacing: 8
                Label {Layout.preferredWidth: 130 * root.p.uiScale; elide: Text.ElideRight; horizontalAlignment: Text.AlignRight; color: root.p.muted; textFormat: Text.PlainText; text: bar.modelData.label}
                Item {
                    id: track
                    readonly property real unit: width / Math.max(1e-9, root.chart.high - root.chart.low)
                    Layout.fillWidth: true; Layout.preferredHeight: 14 * root.p.uiScale
                    Rectangle {height: parent.height; radius: 4; color: bar.modelData.value < 0 ? root.p.bad : root.p.accentColor
                        x: track.unit * (Math.min(0, bar.modelData.value) - root.chart.low); width: Math.max(2, track.unit * Math.abs(bar.modelData.value))}
                }
                Label {Layout.preferredWidth: 64 * root.p.uiScale; color: root.p.muted; text: Number(bar.modelData.value.toFixed(2)).toLocaleString()}
            }
        }
        ColumnLayout {
            visible: root.rows.length > 0 && !!root.chart.line; spacing: 2
            Canvas {
                id: curve; objectName: "extensionCurve"; Layout.fillWidth: true; Layout.preferredHeight: 170
                property var shown: root.rows
                onShownChanged: requestPaint()
                onPaint: {
                    const c = getContext("2d"), span = Math.max(1e-9, root.chart.high - root.chart.low)
                    c.reset()
                    const at = v => 6 + (height - 12) * (root.chart.high - v) / span
                    if (root.chart.low <= 0 && root.chart.high >= 0) {c.strokeStyle = root.p.line; c.beginPath(); c.moveTo(0, at(0)); c.lineTo(width, at(0)); c.stroke()}
                    c.strokeStyle = root.p.accentColor; c.lineWidth = 2; c.beginPath()
                    shown.forEach((r, i) => { const x = shown.length > 1 ? 2 + (width - 4) * i / (shown.length - 1) : width / 2; i ? c.lineTo(x, at(r.value)) : c.moveTo(x, at(r.value)) })
                    c.stroke()
                }
            }
            RowLayout {
                Label {color: root.p.muted; textFormat: Text.PlainText; text: root.rows.length ? root.rows[0].label : ""}
                Label {Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; color: root.p.muted; text: root.rows.length ? Number(root.chart.low.toFixed(2)).toLocaleString() + " – " + Number(root.chart.high.toFixed(2)).toLocaleString() : ""}
                Label {color: root.p.muted; textFormat: Text.PlainText; text: root.rows.length ? root.rows[root.rows.length - 1].label : ""}
            }
        }
        ScrollView {
            visible: answer.text.length > 0; Layout.fillWidth: true; Layout.preferredHeight: 160
            TextArea {id: answer; objectName: "extensionAnswer"; readOnly: true; selectByMouse: true; wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText}
        }
        RowLayout {
            TTextField {id: name; objectName: "extensionName"; Layout.fillWidth: true; maximumLength: 60; placeholderText: qsTr("Nom d’une nouvelle extension"); onAccepted: create.clicked()}
            TButton {id: create; objectName: "extensionCreate"; text: qsTr("Créer un modèle"); enabled: name.text.trim().length > 0; onClicked: {root.backend.createExtension(name.text); name.clear()}}
            TButton {text: qsTr("Ouvrir le dossier"); onClicked: root.backend.openExtensionsFolder()}
        }
    }
}

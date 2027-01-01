// SPDX-License-Identifier: AGPL-3.0-or-later
// La vitesse d'un moteur avec plus ou moins de fils, et le réglage qui en découle.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    property var backend: controller
    property var engine: ({})
    readonly property var state_: backend.engineSpeed
    readonly property var rows: state_.rows || []
    readonly property real fastest: rows.reduce((most, r) => Math.max(most, r.nps), 1)
    function measure(which) { engine = which; backend.measureEngine(which.key) }
    function speed(nps) { return Number(nps).toLocaleString(Qt.locale(), "f", 0) }
    objectName: "engineSpeed"
    visible: state_.key !== undefined; spacing: 4
    Label { Layout.fillWidth: true; font.weight: Font.DemiBold; elide: Text.ElideRight; text: qsTr("Vitesse de %1").arg(root.engine.name || "") }
    Label { visible: !!root.state_.error; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.backend.preferences.bad; text: root.state_.error || "" }
    Rows {
        model: root.rows
        RowLayout {
            required property var modelData
            Layout.fillWidth: true; spacing: 10
            Label { Layout.preferredWidth: 70; text: root.backend.counted(qsTr("%1 fil(s)").arg(modelData.threads)) }
            Item {
                Layout.fillWidth: true; implicitHeight: 10
                Rectangle {
                    height: parent.height; radius: 3; width: Math.max(3, parent.width * modelData.nps / root.fastest)
                    color: modelData.threads === root.state_.best ? root.backend.preferences.accentColor : root.backend.preferences.muted
                }
            }
            Label { text: qsTr("%1 positions/s").arg(root.speed(modelData.nps)) }
        }
    }
    RowLayout {
        Layout.fillWidth: true; visible: !root.state_.error; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.backend.preferences.muted
            text: root.state_.running ? qsTr("Mesure en cours, quelques secondes…")
                : root.backend.preferences.threads === root.state_.best ? qsTr("Votre réglage est déjà le bon.")
                : root.backend.counted(qsTr("Au-delà de %1 fil(s), le gain ne vaut plus les cœurs occupés.").arg(root.state_.best || 1))
        }
        TButton {
            visible: !root.state_.running && root.state_.best > 0 && !root.engine.remote && root.backend.preferences.threads !== root.state_.best
            text: root.backend.counted(qsTr("Utiliser %1 fil(s)").arg(root.state_.best || 1))
            onClicked: root.backend.setPreference("threads", root.state_.best)
        }
    }
}

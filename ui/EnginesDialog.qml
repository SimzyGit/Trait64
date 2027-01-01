// SPDX-License-Identifier: AGPL-3.0-or-later
// Tous les moteurs au même endroit : à quoi chacun sert, son nom, sa vitesse.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    property var engines: []
    signal browse()
    signal download()
    signal remote()
    signal settings()
    readonly property var prefs: backend.preferences
    title: qsTr("Mes moteurs"); modal: true; anchors.centerIn: parent; standardButtons: Dialog.Close
    width: Math.min(720, parent ? parent.width - 24 : 720); height: Math.min(600, parent ? parent.height - 24 : 600)
    function refresh() { engines = backend.engineChoices() }
    // Un rôle sans choix propre revient au moteur de l'analyse.
    function holds(role, engine) {
        const key = prefs[role]
        return engines.some(e => e.key === key) ? key === engine.key : engine.current
    }
    onAboutToShow: refresh()
    onClosed: backend.stopMeasure()
    Connections { target: root.backend; enabled: root.visible; function onPreferencesChanged() { root.refresh() } }

    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.muted
            text: qsTr("Choisissez qui fait quoi. L’adversaire peut être un autre moteur que celui qui vous explique la partie ensuite.")
        }
        ListView {
            id: list
            objectName: "engineList"
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 8
            model: root.engines
            ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                width: ListView.view.width; height: lines.implicitHeight + 20; radius: 8
                color: root.prefs.panel; border.color: root.prefs.line
                ColumnLayout {
                    id: lines
                    anchors.left: parent.left; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; anchors.margins: 12
                    spacing: 6
                    RowLayout {
                        Layout.fillWidth: true; spacing: 8
                        Label { text: row.modelData.name; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.maximumWidth: row.width / 2 }
                        Label {
                            Layout.fillWidth: true; elide: Text.ElideMiddle; color: root.prefs.muted; font.pixelSize: Math.round(11 * root.prefs.textScale)
                            text: row.modelData.remote ? qsTr("sur un autre ordinateur") : row.modelData.path
                        }
                        TButton {
                            text: "⋯"; flat: true; Accessible.name: qsTr("Autres actions")
                            onClicked: more.popup()
                            Menu {
                                id: more
                                MenuItem { text: qsTr("Renommer…"); onTriggered: naming.ask(row.modelData) }
                                MenuItem { text: qsTr("Mesurer la vitesse"); onTriggered: speed.measure(row.modelData) }
                                MenuItem { text: qsTr("Retirer de la liste"); enabled: row.modelData.saved; onTriggered: root.backend.forgetEngine(row.modelData.key) }
                            }
                        }
                    }
                    Flow {
                        Layout.fillWidth: true; spacing: 6
                        Repeater {
                            model: [["enginePath", qsTr("Analyse"), qsTr("Le moteur du panneau d’analyse, et celui des rôles sans choix propre.")],
                                    ["reviewEngine", qsTr("Bilans"), qsTr("Celui qui juge vos parties.")],
                                    ["playEngine", qsTr("Adversaire"), qsTr("Celui contre qui vous jouez.")]]
                            TChip {
                                id: role
                                required property var modelData
                                text: modelData[1]
                                // Une pastille déjà pleine le reste : on change de moteur en en choisissant un autre.
                                checkable: false; checked: modelData[0] === "enginePath" ? row.modelData.current : root.holds(modelData[0], row.modelData)
                                ToolTip.visible: hovered; ToolTip.text: modelData[2]
                                onClicked: if (modelData[0] === "enginePath") { if (!checked) root.backend.useEngine(row.modelData.key) }
                                           else root.backend.setPreference(modelData[0], row.modelData.key)
                            }
                        }
                    }
                }
            }
            Label {
                anchors.centerIn: parent; width: parent.width - 40; visible: list.count === 0
                horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: root.prefs.muted
                text: qsTr("Aucun moteur pour l’instant. Téléchargez Stockfish, ou désignez un fichier.")
            }
        }
        EngineSpeed { id: speed; Layout.fillWidth: true; backend: root.backend }
        Flow {
            Layout.fillWidth: true; spacing: 8
            TButton { text: qsTr("Télécharger un moteur…"); accent: list.count === 0; onClicked: { root.close(); root.download() } }
            TButton { visible: !root.prefs.touch; text: qsTr("Ajouter un fichier…"); onClicked: root.browse() }
            TButton { visible: !root.prefs.touch; text: qsTr("Moteur d’un autre ordinateur…"); onClicked: root.remote() }
            TButton { text: qsTr("Réglages…"); onClicked: { root.close(); root.settings() } }
        }
    }
    TDialog {
        id: naming
        property var engine: ({})
        function ask(which) { engine = which; field.text = which.name; refusal.text = ""; open(); field.forceActiveFocus(); field.selectAll() }
        function apply() { refusal.text = root.backend.renameEngine(engine.key, field.text); if (!refusal.text) close() }
        objectName: "engineNaming"; parent: Overlay.overlay; anchors.centerIn: parent; modal: true; title: qsTr("Renommer le moteur")
        width: Math.min(400, parent ? parent.width - 32 : 400)
        ColumnLayout {
            anchors.left: parent.left; anchors.right: parent.right; spacing: 8
            TTextField { id: field; Layout.fillWidth: true; maximumLength: 80; onAccepted: naming.apply() }
            Label { id: refusal; visible: text; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.prefs.bad }
            RowLayout {
                Layout.alignment: Qt.AlignRight; spacing: 8
                TButton { text: qsTr("Annuler"); onClicked: naming.close() }
                TButton { text: qsTr("Enregistrer"); accent: true; onClicked: naming.apply() }
            }
        }
    }
}

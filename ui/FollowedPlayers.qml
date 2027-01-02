// SPDX-License-Identifier: AGPL-3.0-or-later
// Joueurs suivis : leurs nouvelles parties, dès qu'elles entrent dans la bibliothèque.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    readonly property var p: backend.preferences
    signal gamesRequested(var player)
    title: qsTr("Joueurs suivis")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(680, parent.width - 32); height: Math.min(560, parent.height - 32)
    function add() {
        if (!field.text.trim()) return
        backend.follow(field.text, ["", "lichess", "chesscom"][site.currentIndex])
        field.clear()
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        GridLayout {
            Layout.fillWidth: true; columnSpacing: 8; rowSpacing: 8
            columns: root.width < 480 * root.p.uiScale ? 2 : 3
            TComboBox {
                id: site; objectName: "followSite"; Layout.preferredWidth: 190 * root.p.uiScale
                Layout.columnSpan: parent.columns === 2 ? 2 : 1; Layout.fillWidth: parent.columns === 2
                model: [qsTr("Nom d’un joueur"), qsTr("Pseudo Lichess"), qsTr("Pseudo Chess.com")]
            }
            TTextField {
                id: field; objectName: "followName"; Layout.fillWidth: true; selectByMouse: true
                placeholderText: site.currentIndex === 0 ? "Carlsen, Magnus" : "DrNykterstein"; onAccepted: root.add()
            }
            TButton {objectName: "followAdd"; Layout.fillWidth: true; Layout.maximumWidth: implicitWidth; text: qsTr("Suivre"); accent: true; onClicked: root.add()}
        }
        Label {
            // Un téléphone couché garde sa hauteur pour la liste.
            visible: root.height > 360; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
            text: qsTr("Un nom est cherché dans tout ce qui entre dans la bibliothèque : bases, diffusions, imports. Un pseudo est aussi demandé à son site.")
        }
        ListView {
            id: list; objectName: "followedRows"; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 4
            model: root.backend.followed; ScrollBar.vertical: ScrollBar {}
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                width: list.width; height: 52 * root.p.uiScale; radius: 4; color: root.palette.alternateBase
                RowLayout {
                    anchors.fill: parent; anchors.margins: 8; spacing: 8
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 0
                        Label {Layout.fillWidth: true; elide: Text.ElideRight; font.bold: true; text: row.modelData.name}
                        Label {
                            Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.muted
                            font.pixelSize: Math.round(11 * root.p.textScale)
                            text: ({"lichess": "Lichess", "chesscom": "Chess.com"}[row.modelData.site] || qsTr("Bibliothèque"))
                                  + (row.modelData.checking ? qsTr(" · recherche…") : "")
                        }
                    }
                    TButton {
                        accent: true; visible: row.modelData.fresh > 0
                        text: controller.counted(qsTr("%1 nouvelle(s)").arg(row.modelData.fresh))
                        onClicked: {root.gamesRequested(row.modelData); root.backend.followedSeen(row.index); root.close()}
                    }
                    Label {visible: !(row.modelData.fresh > 0); color: root.p.muted; text: qsTr("Rien de nouveau")}
                    TButton {text: "✕"; flat: true; Accessible.name: qsTr("Ne plus suivre %1").arg(row.modelData.name); onClicked: root.backend.unfollow(row.index)}
                }
            }
            EmptyState {anchors.centerIn: parent; visible: list.count === 0; title: qsTr("Aucun joueur suivi."); icon: "qrc:/assets/icons/book.svg"}
        }
        RowLayout {
            Layout.fillWidth: true
            TCheckBox {
                Layout.fillWidth: true; text: qsTr("Vérifier au lancement"); checked: root.p.followAtStartup
                onToggled: root.backend.setPreference("followAtStartup", checked)
            }
            TButton {objectName: "followCheck"; Layout.fillWidth: true; Layout.maximumWidth: implicitWidth; text: qsTr("Vérifier maintenant"); enabled: list.count > 0 && !root.backend.busy; onClicked: root.backend.checkFollowed()}
        }
    }
}

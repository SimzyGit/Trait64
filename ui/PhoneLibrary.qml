// SPDX-License-Identifier: AGPL-3.0-or-later
// Les parties : une recherche, des filtres d'un toucher, un appui long pour agir.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken
ColumnLayout {
    id: root
    required property var backend
    required property var shell
    readonly property var prefs: backend.preferences
    readonly property real unit: prefs.fontScale * prefs.uiScale
    property string result: ""
    property bool favourites: false
    property bool here: false
    property bool bin: false
    spacing: 0
    function search() { root.backend.searchLibrary(field.text, result, favourites, here, bin, ({})) }
    RowLayout {
        Layout.fillWidth: true; Layout.margins: 12; Layout.bottomMargin: 6; spacing: 8
        TTextField { id: field; objectName: "phoneSearchField"; Layout.fillWidth: true; placeholderText: qsTr("Joueur, tournoi, ouverture…"); inputMethodHints: Qt.ImhNoPredictiveText; onTextEdited: delay.restart(); onAccepted: { delay.stop(); root.search() } }
        TButton { objectName: "phoneImport"; accent: true; text: qsTr("Importer"); onClicked: root.shell.openImport() }
    }
    Timer { id: delay; interval: 300; onTriggered: root.search() }
    ListView {
        Layout.fillWidth: true; Layout.leftMargin: 12; implicitHeight: 40 * root.unit; orientation: ListView.Horizontal; spacing: 6; clip: true
        model: [{k: "fav", t: qsTr("Favorites")}, {k: "here", t: qsTr("Cette position")}, {k: "1-0", t: "1-0"}, {k: "1/2-1/2", t: "½-½"}, {k: "0-1", t: "0-1"}, {k: "bin", t: qsTr("Corbeille")}]
        delegate: TButton {
            required property var modelData
            text: modelData.t
            accent: modelData.k === "fav" ? root.favourites : modelData.k === "here" ? root.here : modelData.k === "bin" ? root.bin : root.result === modelData.k
            onClicked: {
                if (modelData.k === "fav") root.favourites = !root.favourites
                else if (modelData.k === "here") root.here = !root.here
                else if (modelData.k === "bin") root.bin = !root.bin
                else root.result = root.result === modelData.k ? "" : modelData.k
                root.search()
            }
        }
    }
    ProgressBar { Layout.fillWidth: true; Layout.margins: 12; visible: root.backend.busy; indeterminate: root.backend.taskProgress <= 0; from: 0; to: 100; value: root.backend.taskProgress }
    ListView {
        id: list
        objectName: "mobileGames"
        Layout.fillWidth: true; Layout.fillHeight: true; Layout.topMargin: 6; clip: true; model: root.backend.games; reuseItems: true
        ScrollBar.vertical: ScrollBar { }
        delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
            id: row
            required property var modelData
            width: ListView.view.width; height: 66 * root.unit; leftPadding: 14; rightPadding: 14
            onClicked: { root.backend.loadGame(modelData.id); root.shell.page = 2 }
            onPressAndHold: { menu.game = modelData; menu.popup() }
            contentItem: RowLayout {
                spacing: 10
                ColumnLayout {
                    Layout.fillWidth: true; spacing: 2
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; font.weight: Font.DemiBold; font.pixelSize: Math.round(15 * root.unit); text: (row.modelData.favorite ? "★ " : "") + (row.modelData.white || "?") + " – " + (row.modelData.black || "?") }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; color: root.prefs.muted; font.pixelSize: Math.round(12 * root.unit); text: [row.modelData.event, String(row.modelData.date).indexOf("????") === 0 ? "" : row.modelData.date, row.modelData.eco].filter(Boolean).join(" · ") }
                }
                Label { color: root.prefs.muted; font.weight: Font.DemiBold; text: row.modelData.result === "1/2-1/2" ? "½-½" : row.modelData.result || "" }
            }
            Rectangle { anchors.bottom: parent.bottom; x: 14; width: parent.width - 28; height: 1; color: root.prefs.line; opacity: .6 }
        }
        EmptyState {
            anchors.centerIn: parent; visible: list.count === 0 && !root.backend.librarySearching
            icon: "qrc:/assets/icons/library.svg"; title: field.text || root.result || root.favourites || root.here || root.bin ? qsTr("Aucune partie ne correspond.") : qsTr("Votre bibliothèque est vide")
            hint: field.text || root.result || root.favourites || root.here || root.bin ? "" : qsTr("Importez un PGN, votre compte en ligne, ou téléchargez des parties de tournoi.")
        }
    }
    Menu {
        id: menu
        property var game: ({})
        MenuItem { text: qsTr("Ouvrir"); onTriggered: { root.backend.loadGame(menu.game.id); root.shell.page = 2 } }
        MenuItem { text: menu.game.favorite ? qsTr("Retirer des favorites") : qsTr("Ajouter aux favorites"); onTriggered: root.backend.favorite(menu.game.id, !menu.game.favorite) }
        MenuItem { text: qsTr("Fusionner dans l’étude ouverte"); onTriggered: root.backend.mergeGame(menu.game.id) }
        MenuItem { text: root.bin ? qsTr("Restaurer") : qsTr("Mettre à la corbeille"); onTriggered: root.backend.trash(menu.game.id, !root.bin) }
    }
    RowLayout {
        Layout.fillWidth: true; Layout.margins: 8; visible: root.backend.libraryPage > 0 || root.backend.libraryHasNext
        TButton { Layout.fillWidth: true; text: qsTr("Page précédente"); enabled: root.backend.libraryPage > 0; onClicked: root.backend.previousLibraryPage() }
        TButton { Layout.fillWidth: true; text: qsTr("Page suivante"); enabled: root.backend.libraryHasNext; onClicked: root.backend.nextLibraryPage() }
    }
    TButton { Layout.fillWidth: true; Layout.margins: 12; Layout.topMargin: 4; text: qsTr("Joueurs, tournois, comptes, bases…"); onClicked: root.shell.openTools(qsTr("Parties et préparation"), "games") }
}

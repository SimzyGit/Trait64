// SPDX-License-Identifier: AGPL-3.0-or-later
// L'interface téléphone : trois onglets au pouce (analyse, parties, bilans), les mêmes
// composants que sur l'ordinateur. Chargée sous Android, ou avec T64_MOBILE=1 pour
// l'essayer sur l'ordinateur.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: win
    objectName: "mobileWindow"
    visible: true
    width: 412
    height: 860
    title: "Trait64"
    readonly property color bg: "#17191c"
    readonly property color raised: "#22262b"
    readonly property color fg: "#e8eaed"
    readonly property color muted: "#9aa3ad"
    readonly property color accent: "#4f9dde"
    readonly property color line: "#30353b"
    readonly property real textScale: (controller.preferences.fontScale || 1) * (controller.preferences.uiScale || 1)
    property int page: 0
    color: bg
    palette.window: bg
    palette.windowText: fg
    palette.text: fg
    palette.base: raised
    palette.button: raised
    palette.buttonText: fg
    palette.highlight: accent

    // Le bouton retour d'Android ramène à l'analyse avant de quitter.
    onClosing: function(close) {
        if (page !== 0) {
            close.accepted = false
            page = 0
        }
    }

    component Pill: Button {
        id: pill
        flat: true
        font.pixelSize: 15
        Layout.fillWidth: true
        Layout.preferredHeight: 44
        background: Rectangle { radius: 10; color: pill.down ? win.line : win.raised }
    }

    Rectangle { anchors.fill: parent; color: win.bg }
    StackLayout {
        anchors.fill: parent
        currentIndex: win.page

        // Analyse : l'échiquier en haut, l'évaluation, les coups, les flèches au pouce.
        ColumnLayout {
            objectName: "mobileAnalysis"
            spacing: 6
            Label {
                Layout.fillWidth: true
                Layout.margins: 10
                elide: Text.ElideRight
                font.weight: Font.DemiBold
                text: (controller.state.flipped ? controller.state.whiteName : controller.state.blackName) || qsTr("Noirs")
            }
            Board {
                objectName: "mobileBoard"
                backend: controller
                coordinates: controller.preferences.coordinates
                Layout.preferredWidth: Math.min(win.width, win.height * .55)
                Layout.preferredHeight: Layout.preferredWidth
                Layout.alignment: Qt.AlignHCenter
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 10
                elide: Text.ElideRight
                font.weight: Font.DemiBold
                text: (controller.state.flipped ? controller.state.blackName : controller.state.whiteName) || qsTr("Blancs")
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.leftMargin: 8
                Layout.rightMargin: 8
                Layout.preferredHeight: 40
                radius: 8
                color: win.raised
                readonly property var best: controller.engineLines.length && controller.engineLines[0].fen === controller.engineFen ? controller.engineLines[0] : null
                Label {
                    anchors.fill: parent
                    anchors.margins: 10
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    color: parent.best ? win.fg : win.muted
                    text: !controller.state.analysis ? qsTr("Moteur arrêté")
                          : parent.best ? parent.best.eval + "  " + parent.best.san : qsTr("Le moteur réfléchit…")
                }
            }
            MoveNotebook {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 8
                backend: controller
                textScale: win.textScale
                foreground: win.fg
                muted: win.muted
                accent: win.accent
                raised: win.raised
                lineColor: win.line
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 8
                spacing: 6
                Pill { text: "⏮"; onClicked: controller.step(-2) }
                Pill { text: "◀"; objectName: "mobileBack"; onClicked: controller.step(-1) }
                Pill { text: "▶"; objectName: "mobileForward"; onClicked: controller.step(1) }
                Pill { text: "⇅"; onClicked: controller.flip() }
                Pill {
                    objectName: "mobileEngine"
                    text: controller.state.analysis ? qsTr("Stop") : qsTr("Moteur")
                    onClicked: controller.toggleAnalysis()
                }
            }
        }

        // Parties : la bibliothèque, une recherche, une partie s'ouvre d'un toucher.
        ColumnLayout {
            objectName: "mobileLibrary"
            spacing: 6
            TTextField {
                id: search
                Layout.fillWidth: true
                Layout.margins: 10
                placeholderText: qsTr("Joueur, tournoi, ouverture…")
                onAccepted: controller.searchLibrary(text, "", false, false, false, ({}))
            }
            ListView {
                objectName: "mobileGames"
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: controller.games
                delegate: ItemDelegate {
                    required property var modelData
                    width: ListView.view.width
                    height: 62
                    onClicked: { controller.loadGame(modelData.id); win.page = 0 }
                    contentItem: ColumnLayout {
                        spacing: 2
                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            font.weight: Font.DemiBold
                            text: (modelData.white || "?") + " – " + (modelData.black || "?") + "   " + (modelData.result || "")
                        }
                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            color: win.muted
                            text: [modelData.event, modelData.date].filter(Boolean).join(" · ")
                        }
                    }
                }
                Label {
                    anchors.centerIn: parent
                    visible: parent.count === 0
                    color: win.muted
                    text: qsTr("Aucune partie pour l’instant.")
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 8
                Pill { text: qsTr("Page précédente"); enabled: controller.libraryPage > 0; onClicked: controller.previousLibraryPage() }
                Pill { text: qsTr("Page suivante"); enabled: controller.libraryHasNext; onClicked: controller.nextLibraryPage() }
            }
        }

        // Bilans : la page du profil de l'ordinateur. Pensée pour un écran large, elle se
        // fait glisser de côté quand le téléphone est trop étroit.
        Flickable {
            objectName: "mobileProfile"
            clip: true
            contentWidth: Math.max(width, 560)
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            Loader {
                width: parent.width
                height: parent.height
                active: win.page === 2
                sourceComponent: ProfilePage { backend: controller }
            }
        }
    }

    footer: TabBar {
        currentIndex: win.page
        onCurrentIndexChanged: win.page = currentIndex
        background: Rectangle { color: win.raised }
        TabButton { text: qsTr("Analyse") }
        TabButton { text: qsTr("Parties") }
        TabButton { text: qsTr("Bilans") }
    }
}

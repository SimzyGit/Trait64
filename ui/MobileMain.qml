// SPDX-License-Identifier: AGPL-3.0-or-later
// L'interface téléphone : quatre onglets au pouce (analyse, parties, entraînement, bilans), les mêmes
// composants que sur l'ordinateur. Chargée sous Android, ou avec T64_MOBILE=1 pour
// l'essayer sur l'ordinateur.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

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
    property string widgetShown: "" // ce que le widget affiche déjà : ne le réécrire que s'il change
    property bool preloadDialogs: false // lu par LazyDialog : les fenêtres se créent à la demande
    color: bg
    palette.window: bg
    palette.windowText: fg
    palette.text: fg
    palette.base: raised
    palette.button: raised
    palette.buttonText: fg
    palette.highlight: accent
    palette.placeholderText: muted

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

        // Entraînement : puzzles et course, tournoi de club, variantes, diagramme photographié,
        // et le contenu à télécharger pour s'entraîner sans réseau.
        Flickable {
            objectName: "mobileTraining"
            clip: true
            contentHeight: trainingColumn.implicitHeight + 32
            ColumnLayout {
                id: trainingColumn
                x: 16; y: 16; width: parent.width - 32; spacing: 10
                Label { text: qsTr("Entraînement"); font.pixelSize: 22 * win.textScale; font.bold: true }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: win.muted
                    text: (controller.puzzles.daily || {}).done ? qsTr("Puzzle du jour fait · série de %n jour(s)", "", (controller.puzzles.daily || {}).streak || 0)
                                                               : qsTr("Le puzzle du jour vous attend.") }
                Pill { objectName: "mobileDaily"; text: qsTr("Puzzle du jour"); onClicked: { controller.startDailyPuzzle(); if (controller.puzzles.active) win.page = 0 } }
                Pill { objectName: "mobilePuzzles"; text: qsTr("Puzzles par thème, par ouverture, course…"); onClicked: puzzlesDialog.open() }
                Pill { text: qsTr("Tournoi de club"); onClicked: clubDialog.open() }
                Pill { text: qsTr("Variantes d’échecs"); onClicked: variantsDialog.open() }
                Pill { objectName: "mobileScan"; text: qsTr("Scanner un diagramme"); onClicked: scanDialog.open() }
                Pill { text: qsTr("Contenu hors ligne"); onClicked: downloadsDialog.open() }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: win.muted
                    text: qsTr("Tout se joue sans réseau une fois les puzzles et les moteurs téléchargés : la bibliothèque, l’analyse et l’entraînement restent sur le téléphone.") }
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
                active: win.page === 3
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
        TabButton { text: qsTr("Entraînement") }
        TabButton { text: qsTr("Bilans") }
    }

    LazyDialog { id: puzzlesDialog; objectName: "mobilePuzzlesDialog"; Puzzles { backend: controller } }
    LazyDialog { id: clubDialog; objectName: "mobileClubDialog"; ClubTournament { backend: controller } }
    LazyDialog { id: variantsDialog; objectName: "mobileVariantsDialog"; Variants { backend: controller } }
    LazyDialog { id: downloadsDialog; objectName: "mobileDownloadsDialog"; Downloads { backend: controller } }
    // Le sélecteur d'Android propose l'appareil photo à côté de la galerie.
    Native.FileDialog {
        id: scanDialog; title: qsTr("Scanner un diagramme"); nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp)")]
        onAccepted: { const fen = controller.readDiagramImage(selectedFile.toString()); if (fen) { controller.setFen(fen); win.page = 0 } }
    }
    // Une partie de puzzle lancée d'une fenêtre se joue sur l'échiquier de l'analyse.
    Connections {
        target: controller
        function onPuzzlesChanged() { 
            const puzzles = controller.puzzles, daily = puzzles.daily || {}
            if (puzzles.active && win.page === 2) win.page = 0
            const shown = [new Date().toDateString(), daily.done, daily.streak, puzzles.total].join()
            if (shown !== win.widgetShown) { win.widgetShown = shown; controller.updateWidget() }
        }
    }
    // Retour d'un toucher sur le widget « Puzzle du jour ».
    Connections {
        target: Qt.application
        function onStateChanged() { if (Qt.application.state === Qt.ApplicationActive) win.openFromWidget() }
    }
    function openFromWidget() {
        if (controller.takeWidgetRequest()) { controller.startDailyPuzzle(); win.page = 0 }
    }
    Component.onCompleted: { controller.updateWidget(); openFromWidget() }
}

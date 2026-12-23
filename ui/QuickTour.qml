// SPDX-License-Identifier: AGPL-3.0-or-later
// La visite : quelques cartes, une idée chacune, au premier lancement et depuis les paramètres.
// On peut la quitter à tout moment ; le guide complet prend la suite.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property bool phone: false
    property int step: 0
    signal guideRequested()
    readonly property var cards: phone ? [
        {icon: "home", title: qsTr("Bienvenue dans Trait64"), text: qsTr("Tout reste sur votre téléphone : pas de compte, pas de publicité. L’accueil rassemble ce qui vous attend aujourd’hui.")},
        {icon: "play", title: qsTr("Jouer"), text: qsTr("Choisissez un adversaire à votre niveau, du débutant au maître. Le coach peut vous prévenir quand un coup perd gros.")},
        {icon: "analysis", title: qsTr("Analyser"), text: qsTr("Touchez une pièce puis sa case. L’ampoule lance le moteur ; les onglets montrent les coups, l’ouverture et vos notes.")},
        {icon: "library", title: qsTr("Vos parties"), text: qsTr("Importez un fichier PGN, votre compte Lichess ou Chess.com, ou recopiez une partie de tournoi.")},
        {icon: "training", title: qsTr("S’entraîner"), text: qsTr("Puzzles, finales, visualisation, ouvertures : dix minutes par jour suffisent pour progresser.")},
        {icon: "search", title: qsTr("Rien à retenir"), text: qsTr("La loupe trouve n’importe quelle fonction par son nom. Cette visite et le guide complet restent dans les paramètres.")}
    ] : [
        {icon: "home", title: qsTr("Bienvenue dans Trait64"), text: qsTr("Vos parties, votre analyse et votre entraînement, sur votre machine. Une minute pour savoir où tout se trouve.")},
        {icon: "database", title: qsTr("Bases et parties"), text: qsTr("Ouvrez vos fichiers PGN, ChessBase ou SCID, ou téléchargez des tournois. Un double-clic ouvre une partie.")},
        {icon: "analysis", title: qsTr("Analyser"), text: qsTr("Jouez un coup sur l’échiquier ; « Analyser » lance le moteur. Revenez en arrière et jouez autre chose : la variante est gardée.")},
        {icon: "review", title: qsTr("Comprendre ses erreurs"), text: qsTr("Le bilan relit une partie entière, nomme les fautes et en tire des puzzles rien que pour vous.")},
        {icon: "openings", title: qsTr("Préparer"), text: qsTr("Vos répertoires, ce que joue votre prochain adversaire, et les plans typiques de chaque structure.")},
        {icon: "training", title: qsTr("S’entraîner"), text: qsTr("Une séance de vingt minutes prête chaque jour, ou l’exercice de votre choix.")},
        {icon: "keyboard", title: qsTr("Rien à retenir"), text: qsTr("Ctrl K trouve n’importe quelle commande par son nom. Cette visite et le guide complet restent dans le menu Aide et dans les paramètres.")}
    ]
    readonly property var card: cards[Math.min(step, cards.length - 1)]
    title: ""
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.NoButton
    width: Math.min(460, parent.width - 32)
    closePolicy: Popup.CloseOnEscape
    onAboutToShow: step = 0
    function go(by) { if (step + by >= cards.length) close(); else step = Math.max(0, step + by) }
    ColumnLayout {
        width: root.availableWidth; spacing: 14
        // On passe d'une carte à l'autre du doigt aussi.
        DragHandler {
            target: null; xAxis.enabled: true; yAxis.enabled: false
            onActiveChanged: if (!active && Math.abs(persistentTranslation.x) > 40) { root.go(persistentTranslation.x < 0 ? 1 : -1); persistentTranslation.x = 0 }
        }
        Rectangle {
            Layout.alignment: Qt.AlignHCenter; Layout.topMargin: 18
            Layout.preferredWidth: 84; Layout.preferredHeight: 84; radius: 24
            color: Qt.rgba(root.accent.r, root.accent.g, root.accent.b, .14)
            T64Icon { anchors.centerIn: parent; width: 42; height: 42; color: root.accent; source: "qrc:/assets/icons/" + root.card.icon + ".svg" }
        }
        Label {
            objectName: "tourTitle"
            Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
            text: root.card.title; font.pixelSize: Math.round(root.font.pixelSize * 1.55); font.weight: Font.DemiBold
        }
        Label {
            Layout.fillWidth: true; Layout.minimumHeight: root.font.pixelSize * 6.2
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignTop; wrapMode: Text.WordWrap
            text: root.card.text; lineHeight: 1.25; color: root.appearance.muted
        }
        Row {
            Layout.alignment: Qt.AlignHCenter; spacing: 7
            Repeater {
                model: root.cards.length
                Rectangle {
                    required property int index
                    width: index === root.step ? 20 : 7; height: 7; radius: 3.5
                    color: index === root.step ? root.accent : root.appearance.line
                    Behavior on width { enabled: !root.appearance.reduceMotion; NumberAnimation { duration: 120 } }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.bottomMargin: 14; spacing: 8
            TButton { objectName: "tourSkip"; flat: true; visible: root.step < root.cards.length - 1; text: qsTr("Passer"); onClicked: root.close() }
            TButton { flat: true; visible: root.step === root.cards.length - 1; text: qsTr("Ouvrir le guide"); onClicked: { root.close(); root.guideRequested() } }
            Item { Layout.fillWidth: true }
            TButton { visible: root.step > 0; text: qsTr("Retour"); onClicked: root.go(-1) }
            TButton { objectName: "tourNext"; accent: true; text: root.step === root.cards.length - 1 ? qsTr("C’est parti") : qsTr("Suivant"); onClicked: root.go(1) }
        }
    }
}

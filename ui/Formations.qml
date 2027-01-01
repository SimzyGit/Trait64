// SPDX-License-Identifier: AGPL-3.0-or-later
// S'entraîner par structure de pions : on en choisit une, on lit les plans des deux camps,
// ce qu'elle donne dans la bibliothèque et dans ses propres parties, puis on la travaille,
// en devinant les coups d'une partie ou contre le moteur.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken
TDialog {
    id: root
    property var backend
    property int profileIndex: 0
    property int current: 0
    property var report: ({})
    property bool searching: false
    readonly property real ui: backend.preferences.uiScale
    readonly property var formation: formations[current]
    readonly property var games: report.index === current ? report.games || [] : []
    title: qsTr("Structures de pions")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(900, parent.width - 32); height: Math.min(680, parent.height - 32)
    // Dans l'ordre de formations.h. `own` : les plans du camp qui porte la structure.
    readonly property var formations: [
        {name: qsTr("Pion isolé en d"), fen: "4k3/pp3ppp/4p3/8/3P4/8/PP3PPP/4K3 w - - 0 1", own: qsTr("Jouez actif : cavalier en e5, fou en d3, poussée d4-d5 ou attaque sur le roi. Gardez les pièces."), other: qsTr("Bloquez la case d5 avec un cavalier, échangez les pièces légères, puis assiégez le pion.")},
        {name: qsTr("Pions pendants"), fen: "4k3/p4ppp/1p2p3/8/2PP4/8/P4PPP/4K3 w - - 0 1", own: qsTr("Préparez d4-d5 et profitez des colonnes b et e ; les deux pions tiennent le centre."), other: qsTr("Forcez l’un des deux à avancer, puis occupez la case laissée devant l’autre.")},
        {name: qsTr("Carlsbad"), fen: "4k3/pp3ppp/2p5/3p4/3P4/4P3/PP3PPP/4K3 w - - 0 1", own: qsTr("L’attaque de minorité : b2-b4-b5 pour créer une faiblesse en c6, ou f2-f3 et e3-e4."), other: qsTr("Un cavalier en e4 ou en d6, une attaque à l’aile roi, et la case c4 si le pion b avance.")},
        {name: qsTr("Étau Maróczy"), fen: "4k3/pp2pppp/3p4/8/2P1P3/8/PP3PPP/4K3 w - - 0 1", own: qsTr("Gardez l’espace, évitez les échanges, installez un cavalier en d5."), other: qsTr("Échangez une ou deux pièces légères, puis cassez par b7-b5 ou f7-f5.")},
        {name: qsTr("Stonewall"), fen: "4k3/ppp2ppp/4p3/3p4/3P1P2/4P3/PPP3PP/4K3 w - - 0 1", own: qsTr("Un cavalier en e5 et une attaque à l’aile roi ; pensez à activer le fou bloqué par ses pions."), other: qsTr("Occupez la case e4, échangez les bons fous et ouvrez l’aile dame.")},
        {name: qsTr("Chaîne de la Française"), fen: "4k3/pp3ppp/4p3/2ppP3/3P4/8/PPP2PPP/4K3 w - - 0 1", own: qsTr("Jouez à l’aile roi, où pointe la chaîne : f2-f4-f5, dame en g4. Tenez d4."), other: qsTr("Attaquez la base de la chaîne par c7-c5, puis la tête par f7-f6 au bon moment.")},
        {name: qsTr("Est-indienne fermée"), fen: "4k3/ppp2ppp/3p4/3Pp3/2P1P3/8/PP3PPP/4K3 w - - 0 1", own: qsTr("Tout à l’aile dame : c4-c5, ouverture de la colonne c et entrée en c7."), other: qsTr("Tout à l’aile roi : f7-f5-f4, puis g5-g4 contre le roque. Le temps compte plus que le matériel.")},
        {name: qsTr("Benoni"), fen: "4k3/pp3ppp/3p4/2pP4/4P3/8/PP3PPP/4K3 w - - 0 1", own: qsTr("Préparez e4-e5 avec f2-f4 ; un cavalier en c4 vise d6."), other: qsTr("Avancez la majorité de l’aile dame par b7-b5 et pressez la colonne e.")},
        {name: qsTr("Hérisson"), fen: "4k3/5ppp/pp1pp3/8/2P1P3/8/PP3PPP/4K3 b - - 0 1", own: qsTr("Attendez, sans faiblesse, puis libérez-vous d’un coup par b6-b5 ou d6-d5."), other: qsTr("Gardez l’espace et surveillez les deux poussées ; a2-a4 ou f2-f4 gagnent du terrain.")},
        {name: qsTr("Scheveningen"), fen: "4k3/pp3ppp/3pp3/8/4P3/8/PPP2PPP/4K3 b - - 0 1", own: qsTr("Pression sur la colonne c, b7-b5 pour chasser le cavalier, et d6-d5 quand il passe."), other: qsTr("Attaquez : f2-f4 ou g2-g4-g5, avec e4-e5 ou f4-f5 pour ouvrir le roi.")},
        {name: qsTr("Sicilienne avec e5"), fen: "4k3/1p3ppp/p2p4/4p3/4P3/8/PPP2PPP/4K3 b - - 0 1", own: qsTr("Gardez d5 sous contrôle, jouez b7-b5 et la colonne c ; d6-d5 résout tout."), other: qsTr("La case d5 est à vous : échangez ses défenseurs et posez-y un cavalier.")},
        {name: qsTr("Dragon"), fen: "4k3/pp2pp1p/3p2p1/8/4P3/8/PPP2PPP/4K3 b - - 0 1", own: qsTr("Le fou de g7 et la colonne c : pensez au sacrifice de qualité en c3."), other: qsTr("Grand roque, h2-h4-h5 et échange du fou de g7 par Fh6.")},
        {name: qsTr("Caro-Kann et Slave"), fen: "4k3/pp3ppp/2p1p3/8/3P4/8/PPP2PPP/4K3 b - - 0 1", own: qsTr("Une position solide : libérez-vous par c6-c5 ou e6-e5, et échangez les pièces qui gênent."), other: qsTr("Profitez de l’espace : cavalier en e5, poussée d4-d5 ou jeu sur l’aile roi.")},
        {name: qsTr("Française d’échange"), fen: "4k3/ppp2ppp/8/3p4/3P4/8/PPP2PPP/4K3 w - - 0 1", own: qsTr("Tout est symétrique : prenez la colonne e le premier, ou créez le déséquilibre par c2-c4."), other: qsTr("Ne copiez pas trop longtemps ; développez vers l’autre aile pour garder du jeu.")},
        {name: qsTr("Pions doublés en c"), fen: "4k3/pp1p1ppp/4p3/2p5/2PP4/2P5/P4PPP/4K3 w - - 0 1", own: qsTr("Le centre et la paire de fous : poussez e3-e4, ouvrez la position."), other: qsTr("Fermez le jeu, puis attaquez le pion c4 avec un cavalier en a5 et un fou en a6.")},
        {name: qsTr("Centre ouvert"), fen: "4k3/ppp2ppp/8/8/8/8/PPP2PPP/4K3 w - - 0 1", own: qsTr("Le développement décide : mettez les tours au centre, cherchez les pièces mal défendues."), other: qsTr("Mêmes plans des deux côtés : ne perdez pas un temps et mettez le roi à l’abri.")}
    ]
    readonly property bool narrow: width < 620 // téléphone : tout sur une colonne
    property var prepared: []
    onAboutToShow: { prepared = backend.repertoireFormations(); search() }
    function search() { searching = true; backend.requestFormation(current, profileIndex) }
    function pick(index) { current = index; search() }
    function train(owner, guess) { backend.trainFormation(owner, guess); close() }
    function record(row) { return row && row.games ? controller.counted(qsTr("%1 partie(s), %2 %").arg(row.games).arg(row.score)) : qsTr("aucune partie") }
    Connections {
        target: root.backend
        // Une réponse peut arriver après un changement de choix : seule la dernière compte.
        function onFormationReady(report) { if (report.index !== root.current) return; root.report = report; root.searching = false }
    }
    GridLayout {
        anchors.fill: parent; columnSpacing: 18; rowSpacing: 8; columns: root.narrow ? 1 : 3
        ListView {
            id: list
            objectName: "formationList"
            Layout.fillWidth: root.narrow; Layout.preferredWidth: 190 * root.ui; Layout.fillHeight: !root.narrow; Layout.preferredHeight: 150 * root.ui; clip: true
            model: root.formations; currentIndex: root.current
            ScrollBar.vertical: ScrollBar {}
            delegate: ItemDelegate { Accessible.name:text
                required property var modelData
                required property int index
                width: list.width - 8; height: 30 * root.ui; text: modelData.name + ((root.prepared[index] || []).length ? "  •" : ""); highlighted: root.current === index; palette.highlightedText: root.palette.text
                font.weight: highlighted ? Font.DemiBold : Font.Normal
                onClicked: root.pick(index)
                background: Rectangle { color: parent.highlighted ? palette.alternateBase : "transparent"; Rectangle { width: 2; height: parent.height; color: palette.highlight; visible: root.current === index } }
            }
        }
        Rectangle { Layout.fillHeight: !root.narrow; Layout.fillWidth: root.narrow; implicitWidth: 1; implicitHeight: 1; color: palette.mid; opacity: .6 }
        ScrollView {
            id: details
            Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
            ColumnLayout {
                width: details.availableWidth - 10; spacing: 10
                GridLayout {
                    Layout.fillWidth: true; columnSpacing: 16; rowSpacing: 8; columns: root.narrow ? 1 : 2
                    MiniBoard { objectName: "formationBoard"; fen: root.formation.fen; Layout.preferredWidth: 210 * root.ui; Layout.preferredHeight: 210 * root.ui; Layout.alignment: Qt.AlignTop
                        flipped: root.formation.fen.split(" ")[1] === "b" }
                    ColumnLayout {
                        Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 4
                        Label { text: root.formation.name; font.pixelSize: Math.round(18 * root.ui * root.backend.preferences.fontScale); font.weight: Font.DemiBold }
                        Label { readonly property var names: root.prepared[root.current] || []; visible: names.length > 0; color: palette.highlight; Layout.fillWidth: true; wrapMode: Text.WordWrap
                            text: "• " + qsTr("Dans votre répertoire : %1").arg(names.join(", ")) }
                        Label { text: qsTr("Avec cette structure"); color: palette.placeholderText; Layout.topMargin: 4 }
                        Label { text: root.formation.own; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        Label { text: qsTr("Contre elle"); color: palette.placeholderText; Layout.topMargin: 4 }
                        Label { text: root.formation.other; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                    }
                }
                GridLayout {
                    columns: root.narrow ? 2 : 4; columnSpacing: 8; rowSpacing: 6
                    Label { text: qsTr("Jouer avec"); Layout.columnSpan: root.narrow ? 2 : 1 }
                    TButton { objectName: "formationGuess"; Layout.fillWidth: true; Layout.maximumWidth: implicitWidth; text: qsTr("Deviner les coups"); accent: true; enabled: root.games.length > 0 && !root.searching; onClicked: root.train(true, true) }
                    TButton { objectName: "formationPlay"; Layout.fillWidth: true; Layout.maximumWidth: implicitWidth; text: qsTr("Contre le moteur"); enabled: root.games.length > 0 && !root.searching && !!root.backend.preferences.enginePath; onClicked: root.train(true, false) }
                    Item { visible: !root.narrow; Layout.fillWidth: true }
                    Label { text: qsTr("Jouer contre"); Layout.columnSpan: root.narrow ? 2 : 1 }
                    TButton { Layout.fillWidth: true; Layout.maximumWidth: implicitWidth; text: qsTr("Deviner les coups"); enabled: root.games.length > 0 && !root.searching; onClicked: root.train(false, true) }
                    TButton { Layout.fillWidth: true; Layout.maximumWidth: implicitWidth; text: qsTr("Contre le moteur"); enabled: root.games.length > 0 && !root.searching && !!root.backend.preferences.enginePath; onClicked: root.train(false, false) }
                }
                Label {
                    objectName: "formationSummary"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: root.searching ? qsTr("Lecture des parties…") : root.report.error ? root.backend.uiText(root.report.error)
                        : root.games.length === 0 ? qsTr("Aucune partie de la bibliothèque n’a cette structure.")
                        : qsTr("Dans vos bases : %1 pour le camp qui l’a. Vous : %2 avec, %3 contre.").arg(root.record(root.report.library)).arg(root.record(root.report.mine)).arg(root.record(root.report.against))
                }
                Label { visible: root.games.length > 0; text: qsTr("Parties modèles"); font.weight: Font.DemiBold }
                Rows {
                    model: root.games.slice(0, 12)
                    ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                        id: row
                        required property var modelData
                        Layout.fillWidth: true; implicitHeight: 26 * root.ui; padding: 0
                        onClicked: { root.backend.loadGameAtPly(modelData.id, modelData.ply); root.close() }
                        contentItem: RowLayout {
                            spacing: 8
                            Label { text: row.modelData.white + " – " + row.modelData.black; Layout.fillWidth: true; elide: Text.ElideRight }
                            Label { text: row.modelData.elo > 0 ? qsTr("Elo moyen %1").arg(Math.round(row.modelData.elo / 2)) : ""; color: palette.placeholderText }
                            Label { text: row.modelData.result === "1/2-1/2" ? "½-½" : row.modelData.result; Layout.preferredWidth: 36 * root.ui; horizontalAlignment: Text.AlignRight }
                        }
                    }
                }
            }
        }
    }
}

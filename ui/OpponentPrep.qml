// SPDX-License-Identifier: AGPL-3.0-or-later
// Préparer n'importe quel joueur : ses parties (pseudo Lichess ou Chess.com, identifiant
// ou nom FIDE, ou nom de la bibliothèque) rassemblées dans « Préparation : <nom> », puis
// son arbre par couleur, ses choix au fil des ans, ses faiblesses et ses sorties de mon
// répertoire.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    readonly property var info: backend.opponent
    readonly property bool ready: info.status === "ready"
    // Un autre nom est tapé pendant qu'un dossier est ouvert : il peut le rejoindre.
    readonly property bool joinable: (ready || info.status === "empty") && query.text.trim().length > 0 && query.text.trim().toLowerCase() !== (info.name || "").toLowerCase()
    property bool white: true
    property var path: []
    property var sans: []
    property var tree: ({})
    objectName: "opponentPrep"
    title: qsTr("Préparer un joueur")
    width: Math.min(900, parent.width - 32); height: Math.min(760, parent.height - 32)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    function refreshTree() { tree = ready ? backend.opponentTree(white, path) : ({}) }
    function go(index) { path = path.slice(0, index); sans = sans.slice(0, index); refreshTree() }
    onReadyChanged: { path = []; sans = []; refreshTree() }
    onWhiteChanged: { path = []; sans = []; refreshTree() }
    function prepareName(name) {
        site.currentIndex = 3; query.text = name; open()
        backend.prepareOpponent("library", name)
    }
    function prepareFide(id) { site.currentIndex = 2; query.text = id; open(); backend.prepareOpponent("fide", id) }
    function scoreText(score) { return score < 0 ? "—" : score + " %" }

    Upcoming { id: upcomingDialog; objectName: "upcomingDialog"; parent: root.parent; backend: root.backend }
    Entrants {
        id: entrantsDialog; objectName: "entrantsDialog"; parent: root.parent; backend: root.backend
        onChosen: player => player.fideId ? root.prepareFide(player.fideId) : root.prepareName(player.name)
    }

    ColumnLayout {
        anchors.fill: parent; spacing: 10
        // Flow et largeur souhaitée minime : une rangée trop large élargirait la fenêtre.
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TComboBox {
                id: site; objectName: "opponentSite"; width: 230
                model: [qsTr("Pseudo Lichess"), qsTr("Pseudo Chess.com"), qsTr("Identifiant ou nom FIDE"), qsTr("Nom dans la bibliothèque")]
            }
            TTextField {
                id: query; objectName: "opponentQuery"; width: 260
                placeholderText: site.currentIndex === 2 ? qsTr("Ex. 1503014 ou Carlsen, Magnus") : qsTr("Pseudo ou nom")
                onAccepted: start.clicked()
            }
            TButton {
                id: start; objectName: "opponentStart"; accent: true
                text: qsTr("Préparer")
                enabled: !root.backend.busy && query.text.trim().length > 0
                onClicked: root.backend.prepareOpponent(["lichess", "chesscom", "fide", "library"][site.currentIndex], query.text)
            }
            TButton {
                objectName: "openUpcoming"; text: qsTr("Tournois à venir…"); onClicked: upcomingDialog.open()
            }
            TButton {
                objectName: "openEntrants"; text: qsTr("Inscrits d’un tournoi…")
                onClicked: entrantsDialog.open()
            }
        }
        Label {
            Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
            text: root.info.status === "downloading" ? qsTr("Téléchargement de ses parties, à la suite des précédentes…")
                : root.info.status === "searching" ? qsTr("Recherche du joueur…")
                : root.info.status === "error" ? (root.info.error || "")
                : root.info.status === "empty" ? qsTr("Aucune partie de %1 dans la bibliothèque.").arg(root.info.name)
                : root.ready ? controller.counted(qsTr("%1 · %2 partie(s) · Blancs : %3 (score %4) · Noirs : %5 (score %6)")
                                   .arg(root.info.name).arg(root.info.games).arg(root.info.whiteGames)
                                   .arg(root.scoreText(root.info.whiteScore)).arg(root.info.blackGames)
                                   .arg(root.scoreText(root.info.blackScore)))
                : site.currentIndex === 2
                  ? qsTr("La FIDE ne publie pas de parties : son nom officiel sert à retrouver ses parties dans votre bibliothèque, diffusions comprises (Base → Mettre à jour la base de référence).")
                  : qsTr("Ses parties arrivent dans la base « Préparation : <nom> » ; préparer de nouveau ne télécharge que les nouvelles.")
        }
        // Ses comptes : rien n'est deviné, on n'ajoute que ceux dont on est sûr.
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8; visible: (root.info.accounts || []).length > 0 || root.joinable
            Repeater {
                model: root.info.accounts || []
                TChip {
                    required property var modelData
                    required property int index
                    checkable: false; text: modelData.query + "  ✕"
                    Accessible.name: qsTr("Retirer le compte %1").arg(modelData.query)
                    onClicked: root.backend.dropOpponentAccount(index)
                }
            }
            TButton {
                id: join; objectName: "joinOpponent"; flat: true; text: qsTr("Lui rattacher ce compte")
                enabled: !root.backend.busy
                visible: root.joinable
                ToolTip.visible: hovered; ToolTip.text: qsTr("Le pseudo ou le nom écrit ci-dessus rejoint ce dossier : toutes ses parties sont alors lues ensemble.")
                onClicked: root.backend.joinOpponentAccount(["lichess", "chesscom", "fide", "library"][site.currentIndex], query.text)
            }
        }
        TTabBar {
            id: tabs; visible: root.ready; Layout.fillWidth: true
            TTabButton { objectName: "opponentPlanTab"; text: qsTr("Plan") }
            TTabButton { text: qsTr("Arbre") }
            TTabButton { text: qsTr("Évolution") }
            TTabButton { text: qsTr("Faiblesses") }
            TTabButton { objectName: "opponentTerrainsTab"; text: qsTr("Structures") }
            TTabButton { text: qsTr("Face à mon répertoire") }
            TTabButton { objectName: "opponentSparTab"; text: qsTr("S’entraîner") }
            TTabButton { objectName: "opponentRecordTab"; text: qsTr("Fiche FIDE") }
        }
        Item { visible: !root.ready; Layout.fillHeight: true }
        StackLayout {
            visible: root.ready; Layout.fillWidth: true; Layout.fillHeight: true
            currentIndex: tabs.currentIndex
            OpponentPlan { objectName: "opponentPlan"; backend: root.backend; shown: root.visible && root.ready && tabs.currentIndex === 0; onBoardOpened: root.close() }
            // L'arbre : ses coups à chaque position, avec la couleur qu'il a.
            ColumnLayout {
                spacing: 6
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
                    TChip { objectName: "opponentWhite"; text: qsTr("Avec les Blancs"); checked: root.white; onToggled: root.white = true }
                    TChip { text: qsTr("Avec les Noirs"); checked: !root.white; onToggled: root.white = false }
                    TButton { text: qsTr("Départ"); flat: true; onClicked: root.go(0) }
                    Repeater {
                        model: root.sans
                        TButton {
                            required property string modelData
                            required property int index
                            text: (index % 2 === 0 ? (Math.floor(index / 2) + 1) + "." : "") + modelData
                            flat: true; onClicked: root.go(index + 1)
                        }
                    }
                }
                Label {
                    Layout.fillWidth: true; color: palette.placeholderText
                    text: controller.counted(qsTr("%1 partie(s) ici · %2").arg(root.tree.games || 0)
                          .arg(root.tree.hisTurn ? qsTr("à lui de jouer") : qsTr("à son adversaire de jouer")))
                }
                ListView {
                    id: treeList; objectName: "opponentTree"
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 2
                    model: root.tree.moves || []
                    ScrollBar.vertical: ScrollBar {}
                    delegate: Rectangle {
                        required property var modelData
                        width: treeList.width; height: 30
                        color: moveHover.hovered ? Qt.rgba(palette.highlight.r, palette.highlight.g, palette.highlight.b, .15) : "transparent"
                        HoverHandler { id: moveHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: { root.path = root.path.concat([modelData.uci]); root.sans = root.sans.concat([modelData.san]); root.refreshTree() } }
                        RowLayout {
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 10
                            Label { text: modelData.san; font.weight: Font.DemiBold; Layout.preferredWidth: 70 }
                            Label { text: controller.counted(qsTr("%1 partie(s) · %2 %").arg(modelData.games).arg(modelData.share)); Layout.preferredWidth: 130; color: palette.placeholderText }
                            ProgressBar { from: 0; to: 100; value: Math.max(0, modelData.score); Layout.fillWidth: true }
                            Label { text: root.scoreText(modelData.score); Layout.preferredWidth: 50; horizontalAlignment: Text.AlignRight }
                            Label { text: modelData.last || ""; Layout.preferredWidth: 90; color: palette.placeholderText; horizontalAlignment: Text.AlignRight }
                        }
                    }
                }
                TButton {
                    objectName: "opponentOpenLine"; text: qsTr("Ouvrir cette position sur l’échiquier")
                    enabled: root.path.length > 0
                    onClicked: { root.backend.openLine(root.path); root.close() }
                }
            }
            // Son premier coup avec chaque couleur, année par année.
            ListView {
                id: years; clip: true; spacing: 4
                model: root.ready && tabs.currentIndex === 2 ? (root.backend.opponentEvolution().years || []) : []
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    required property var modelData
                    width: years.width; spacing: 12
                    Label { text: modelData.year; font.weight: Font.DemiBold; Layout.preferredWidth: 60 }
                    Label {
                        Layout.fillWidth: true; elide: Text.ElideRight
                        text: modelData.white && modelData.white.move
                              ? qsTr("Blancs : %1 (%2 sur %3)").arg(modelData.white.move).arg(modelData.white.games).arg(modelData.white.total) : ""
                    }
                    Label {
                        Layout.fillWidth: true; elide: Text.ElideRight
                        text: modelData.black && modelData.black.move
                              ? qsTr("Noirs : %1 (%2 sur %3)").arg(modelData.black.move).arg(modelData.black.games).arg(modelData.black.total) : ""
                    }
                }
            }
            // Ce qu'on observe : les ouvertures jouées souvent où il marque peu.
            ColumnLayout {
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: qsTr("Ouvertures (code ECO) jouées au moins cinq fois où il marque moins de 40 %. Ce sont des constats sur ses parties, pas des prédictions.")
                }
                ListView {
                    id: weak; objectName: "opponentWeaknesses"
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 4
                    model: root.ready && tabs.currentIndex === 3 ? root.backend.opponentWeaknesses() : []
                    property string openEco: ""
                    // Un clic déplie les lignes qu'il joue dans cette ouverture.
                    delegate: ColumnLayout {
                        required property var modelData
                        width: weak.width; spacing: 2
                        Label {
                            Layout.fillWidth: true
                            text: (weak.openEco === modelData.eco ? "▾ " : "▸ ") + controller.counted(qsTr("%1 avec les %2 : %3 partie(s), %4 %").arg(modelData.eco)
                                  .arg(modelData.white ? qsTr("Blancs") : qsTr("Noirs")).arg(modelData.games).arg(modelData.score))
                            HoverHandler { cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: weak.openEco = weak.openEco === modelData.eco ? "" : modelData.eco }
                        }
                        Loader {
                            Layout.fillWidth: true; active: weak.openEco === modelData.eco; visible: active
                            sourceComponent: OpeningLines { backend: root.backend; eco: modelData.eco; onOpened: root.close() }
                        }
                    }
                    Label { anchors.centerIn: parent; visible: weak.count === 0; text: qsTr("Aucune ouverture faible relevée.") }
                }
            }
            Terrains { objectName: "opponentTerrains"; backend: root.backend; profileIndex: -1; onGameOpened: root.close() }
            // Où il sort de ma préparation, à son trait.
            ColumnLayout {
                spacing: 6
                RowLayout {
                    Layout.fillWidth: true; spacing: 8
                    TComboBox {
                        id: repertoire; objectName: "opponentRepertoire"; Layout.fillWidth: true
                        textRole: "name"; valueRole: "id"; model: root.backend.repertoires
                    }
                    TButton {
                        objectName: "openBeforeGame"; accent: true; text: qsTr("Dix positions à revoir"); enabled: !!repertoire.currentValue
                        onClicked: { beforeGame.repertoireId = repertoire.currentValue; beforeGame.open() }
                    }
                }
                readonly property var gap: root.ready && tabs.currentIndex === 5 && repertoire.currentValue
                                           ? root.backend.opponentDeviations(repertoire.currentValue) : ({})
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: root.backend.repertoires.length === 0 ? qsTr("Créez d’abord un répertoire dans la page Études.")
                        : qsTr("%1 de ses parties passent par ce répertoire ; il en sort dans %2.")
                          .arg(parent.gap.touched || 0).arg(parent.gap.left || 0)
                }
                ListView {
                    id: gapList; objectName: "opponentDeviations"
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 2
                    model: parent.gap.rows || []
                    delegate: RowLayout {
                        required property var modelData
                        width: gapList.width; spacing: 10
                        Label {
                            Layout.fillWidth: true; elide: Text.ElideRight
                            text: qsTr("Coup %1 : %2 au lieu de %3").arg(modelData.move).arg(modelData.played)
                                  .arg((modelData.expected || []).join(", ") || qsTr("rien de préparé"))
                                  + " · " + modelData.white + " – " + modelData.black + " " + (modelData.date || "")
                        }
                        TButton { text: qsTr("Ouvrir"); onClicked: { root.backend.loadGameAtPly(modelData.id, modelData.ply); root.close() } }
                    }
                }
            }
            // Jouer contre lui : ses ouvertures à la fréquence où il les joue, puis un
            // adversaire de son niveau.
            ColumnLayout {
                id: spar
                spacing: 12
                readonly property var plan: root.ready && tabs.currentIndex === 6 ? root.backend.sparPlan() : ({})
                property bool white: true
                property int minutes: 10
                property int increment: 5
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap
                    text: qsTr("Tant que la partie suit les siennes, %1 joue ses ouvertures à la fréquence où il les joue. Ensuite, %2.")
                          .arg(spar.plan.name || "")
                          .arg(spar.plan.engineName ? qsTr("%1 joue comme un humain de ce niveau").arg(spar.plan.engineName)
                                                    : qsTr("le moteur joue comme un humain à %1 Elo").arg(spar.plan.elo > 0 ? spar.plan.elo : 1500))
                }
                Label {
                    Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                    text: spar.plan.elo > 0 ? qsTr("Classement récent dans ses parties : %1.").arg(spar.plan.elo)
                                             : qsTr("Aucun classement dans ses parties : niveau 1500 par défaut.")
                }
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
                    TChip { objectName: "sparWhite"; text: qsTr("Je prends les Blancs"); checked: spar.white; onToggled: spar.white = true }
                    TChip { text: qsTr("Je prends les Noirs"); checked: !spar.white; onToggled: spar.white = false }
                }
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 6
                    Repeater {
                        model: [{t: qsTr("Sans pendule"), m: 0, i: 0}, {t: "3 + 2", m: 3, i: 2}, {t: "10 + 5", m: 10, i: 5}, {t: "15 + 10", m: 15, i: 10}, {t: "30 + 20", m: 30, i: 20}]
                        TChip {
                            required property var modelData
                            text: modelData.t
                            checked: spar.minutes === modelData.m && spar.increment === modelData.i
                            onToggled: { spar.minutes = modelData.m; spar.increment = modelData.i }
                        }
                    }
                }
                TButton {
                    objectName: "sparStart"; accent: true; text: qsTr("Jouer contre %1").arg(spar.plan.name || "")
                    onClicked: { root.backend.sparOpponent(spar.white, spar.minutes, spar.increment); root.close() }
                }
                Item { Layout.fillHeight: true }
            }
            OpponentRecord { objectName: "opponentRecord"; backend: root.backend }
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8; visible: root.ready
            TButton {
                objectName: "opponentOtb"; text: qsTr("Ajouter des parties à la pendule…")
                onClicked: otbGames.ask(-1, root.info.name || "")
            }
            TButton {
                objectName: "opponentSheet"; accent: true; text: qsTr("Fiche d’avant-match…")
                onClicked: sheet.open()
            }
            TButton {
                objectName: "opponentPdf"; text: qsTr("Dossier PDF…")
                onClicked: pdfFile.open()
            }
        }
    }
    OtbGameDialog { id: otbGames; backend: root.backend }
    BeforeGame { id: beforeGame; objectName: "beforeGame"; parent: root.parent; backend: root.backend }
    MatchSheet { id: sheet; objectName: "matchSheet"; backend: root.backend }
    Native.FileDialog {
        id: pdfFile; title: qsTr("Enregistrer le dossier de préparation"); fileMode: Native.FileDialog.SaveFile
        defaultSuffix: "pdf"; nameFilters: ["PDF (*.pdf)"]
        onAccepted: root.backend.exportOpponentPdf(selectedFile.toString())
    }
}

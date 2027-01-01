// SPDX-License-Identifier: AGPL-3.0-or-later
// Une partie à la pendule recopiée de sa feuille : les joueurs, le résultat, le tournoi,
// puis les coups tapés tels qu'écrits (notation française ou anglaise) ou joués sur
// l'échiquier. Elle rejoint la base OTB d'un profil, ou la préparation d'un adversaire.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    property int profileIndex: -1 // < 0 : l'adversaire en préparation
    property string owner: ""     // le nom proposé d'office côté Blancs
    property string error: ""
    property int saved: 0
    property alias event: event
    property alias round: round
    title: qsTr("Ajouter des parties à la pendule")
    parent: Overlay.overlay
    width: parent ? Math.min(640, parent.width - 32) : 640; height: parent ? Math.min(720, parent.height - 32) : 720
    anchors.centerIn: parent; modal: true
    standardButtons: Dialog.Close
    readonly property var cadences: [{label: qsTr("Lente"), control: "5400+30"}, {label: qsTr("Rapide"), control: "900+10"},
                                     {label: qsTr("Blitz"), control: "180+2"}]
    function ask(index, name) {
        profileIndex = index; owner = name; error = ""; saved = 0; single = false
        white.text = name; black.text = ""; moves.text = ""; fromBoard.checked = false
        open()
    }
    // Les coups viennent d'être joués sur l'échiquier : il reste les joueurs.
    function askFromBoard(index, name) { ask(index, name); fromBoard.checked = true; single = true }
    // Une partie classée dont il ne manque que les coups : sa feuille est déjà remplie.
    property bool single: false
    function complete(index, name, event, round) {
        ask(index, name)
        const mine = round.white || !round.colored
        white.text = mine ? name : round.opponent; black.text = mine ? round.opponent : name
        whiteElo.text = (mine ? event.elo : round.opponentElo) || ""; blackElo.text = (mine ? round.opponentElo : event.elo) || ""
        root.event.text = event.event; root.round.text = round.round || ""; date.text = round.date || event.end
        result.currentIndex = round.points === .5 ? 1 : (round.points === 1) === mine ? 0 : 2
        cadence.currentIndex = event.speed
        single = true
    }
    function save() {
        error = root.backend.addOtbGame(profileIndex, {
            white: white.text, black: black.text, result: ["1-0", "1/2-1/2", "0-1", "*"][result.currentIndex],
            date: date.text, event: event.text, round: round.text, whiteElo: whiteElo.text, blackElo: blackElo.text,
            timeControl: cadences[cadence.currentIndex].control, moves: moves.text, fromBoard: fromBoard.checked })
        if (error === "" && single) close()
        else if (error === "") {
            // Le tournoi et la date restent : la partie suivante est souvent la ronde d'après.
            ++saved; moves.text = ""; black.text = ""; whiteElo.text = ""; blackElo.text = ""
            round.text = /^\d+$/.test(round.text) ? String(Number(round.text) + 1) : round.text
        }
    }
    ScrollView {
        id: view; anchors.fill: parent; contentWidth: availableWidth; clip: true
        ColumnLayout {
            width: view.availableWidth; spacing: 8
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: root.profileIndex >= 0
                      ? qsTr("Recopiez une feuille de partie : elle rejoint vos statistiques, votre bilan et vos lignes d’ouverture, avec vos parties en ligne.")
                      : qsTr("Recopiez une partie de cet adversaire : elle rejoint sa préparation (arbre, ouvertures, points faibles).")
            }
            GridLayout {
                Layout.fillWidth: true; columns: 4; columnSpacing: 8; rowSpacing: 6
                Label { text: qsTr("Blancs") }
                TTextField { id: white; objectName: "otbWhite"; Layout.fillWidth: true }
                Label { text: qsTr("Élo") }
                TTextField { id: whiteElo; Layout.preferredWidth: 70; inputMethodHints: Qt.ImhDigitsOnly; validator: IntValidator { bottom: 0; top: 3500 } }
                Label { text: qsTr("Noirs") }
                TTextField { id: black; objectName: "otbBlack"; Layout.fillWidth: true }
                Label { text: qsTr("Élo") }
                TTextField { id: blackElo; Layout.preferredWidth: 70; inputMethodHints: Qt.ImhDigitsOnly; validator: IntValidator { bottom: 0; top: 3500 } }
            }
            TButton {
                text: qsTr("⇄ Inverser les couleurs")
                onClicked: { const w = white.text, e = whiteElo.text; white.text = black.text; whiteElo.text = blackElo.text; black.text = w; blackElo.text = e }
            }
            GridLayout {
                Layout.fillWidth: true; columns: 4; columnSpacing: 8; rowSpacing: 6
                Label { text: qsTr("Résultat") }
                TComboBox { id: result; model: ["1-0", "½-½", "0-1", qsTr("inachevée")]; Layout.fillWidth: true }
                Label { text: qsTr("Cadence") }
                TComboBox { id: cadence; model: root.cadences.map(function(c) { return c.label }); Layout.fillWidth: true }
                Label { text: qsTr("Tournoi") }
                TTextField { id: event; Layout.fillWidth: true; placeholderText: qsTr("Open de Paris, interclubs…") }
                Label { text: qsTr("Ronde") }
                TTextField { id: round; Layout.fillWidth: true }
                Label { text: qsTr("Date") }
                TTextField { id: date; Layout.fillWidth: true; placeholderText: qsTr("JJ/MM/AAAA") }
            }
            TCheckBox {
                id: fromBoard; text: qsTr("Prendre les coups joués sur l’échiquier")
                ToolTip.visible: hovered; ToolTip.delay: 400
                ToolTip.text: qsTr("Rejouez la partie sur l’échiquier principal, puis enregistrez-la ici.")
            }
            Label { text: qsTr("Coups"); visible: !fromBoard.checked }
            TTextArea {
                id: moves; objectName: "otbMoves"; visible: !fromBoard.checked
                Layout.fillWidth: true; Layout.preferredHeight: 160; wrapMode: TextEdit.Wrap
                placeholderText: qsTr("1.e4 c5 2.Cf3 d6 3.d4 cxd4 4.Cxd4 Cf6… (notation française ou anglaise)")
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; visible: root.error !== ""
                color: controller.preferences.bad; text: root.error
            }
            Label {
                Layout.fillWidth: true; visible: root.saved > 0 && root.error === ""; color: palette.placeholderText
                text: controller.counted(qsTr("%n partie(s) enregistrée(s). Saisissez la suivante, ou fermez.", "", root.saved))
            }
            RowLayout {
                Layout.fillWidth: true; spacing: 8
                TButton { objectName: "otbSave"; text: qsTr("Enregistrer la partie"); accent: true; onClicked: root.save() }
                TButton { text: qsTr("Importer un fichier PGN…"); onClicked: file.open() }
                Item { Layout.fillWidth: true }
            }
        }
    }
    Native.FileDialog {
        id: file; title: qsTr("Importer des parties à la pendule")
        nameFilters: [qsTr("Parties et bases (*.pgn *.zip *.7z *.cbh *.2cbh *.cbv *.si3 *.si4 *.si5)"), qsTr("Tous les fichiers (*)")]
        onAccepted: { root.backend.importOtbFile(root.profileIndex, selectedFile.toString()); root.close() }
    }
}

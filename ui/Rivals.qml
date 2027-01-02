// SPDX-License-Identifier: AGPL-3.0-or-later
// Les adversaires : la galerie, l'échelle des moteurs, le rival du mois, un joueur imité, la
// partie d'équipe et la partie à la voix. En bas, la couleur et la cadence valent pour tous.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    readonly property real ui: p.uiScale
    readonly property var all: backend.rivals
    readonly property var month: all.month || ({})
    readonly property bool free: !backend.state.playing && !backend.state.training && !!p.enginePath
    readonly property var cadences: [{m: 0, i: 0}, {m: 3, i: 2}, {m: 5, i: 3}, {m: 10, i: 5}, {m: 15, i: 10}, {m: 30, i: 0}]
    property string chosen: ""
    readonly property var who: (all.people || []).find(one => one.key === chosen) || null
    signal started()
    title: qsTr("Adversaires")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(820, parent.width - 24); height: Math.min(760, parent.height - 24)
    function showLadder() { tabs.currentIndex = 1 }
    function showMonth() { tabs.currentIndex = 2 }
    function showTeam() { tabs.currentIndex = 4 }
    function showVoice() { tabs.currentIndex = 5 }
    function score(one) { return one.wins || one.draws || one.losses ? qsTr("%1 gagnée(s) · %2 nulle(s) · %3 perdue(s)").arg(one.wins).arg(one.draws).arg(one.losses) : qsTr("Jamais affronté") }
    function white() { return side.currentIndex === 2 ? Math.random() < .5 : side.currentIndex === 0 }
    function play(key) { const c = cadences[cadence.currentIndex]; root.close(); backend.playRival(key, white(), c.m, c.i); root.started() }

    // Une pièce sur un disque de couleur : le portrait de chacun.
    component Face: Rectangle {
        property int hue: 0
        property string piece: "P"
        radius: width / 2; color: Qt.hsla(hue / 360, .38, root.p.lightTheme ? .62 : .42, 1)
        Piece { anchors.fill: parent; anchors.margins: parent.width * .14; code: "w" + parent.piece; pieceStyle: root.p.pieceStyle === "unicode" ? "cburnett" : root.p.pieceStyle; customPath: root.p.customPiecePath }
    }

    contentItem: ColumnLayout {
        spacing: 12
        TTabBar {
            id: tabs
            objectName: "rivalTabs"; Layout.fillWidth: true
            TTabButton { text: qsTr("Galerie") }
            TTabButton { text: qsTr("Échelle") }
            TTabButton { text: qsTr("Le mois") }
            TTabButton { text: qsTr("Imiter") }
            TTabButton { text: qsTr("Équipe") }
            TTabButton { text: qsTr("À la voix") }
        }
        StackLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; currentIndex: tabs.currentIndex
            GridView {
                id: gallery
                objectName: "rivalGallery"; clip: true; model: root.all.people || []
                readonly property int columns: Math.max(1, Math.floor(width / (240 * root.ui)))
                cellWidth: Math.floor(width / columns); cellHeight: Math.round(136 * root.p.textScale)
                ScrollBar.vertical: ScrollBar {}
                delegate: Item {
                    id: seat
                    required property var modelData
                    required property int index
                    width: gallery.cellWidth; height: gallery.cellHeight
                    AbstractButton {
                        objectName: "rivalCard" + seat.index
                        anchors.fill: parent; anchors.margins: 5
                        Accessible.name: seat.modelData.name + ", " + seat.modelData.elo + ". " + seat.modelData.line
                        onClicked: root.chosen = root.chosen === seat.modelData.key ? "" : seat.modelData.key
                        onDoubleClicked: if (root.free) root.play(seat.modelData.key)
                        background: Rectangle { radius: 10; color: parent.hovered ? root.p.raised : root.p.panel; border.width: root.chosen === seat.modelData.key ? 2 : 1; border.color: root.chosen === seat.modelData.key ? root.p.accentColor : root.p.line }
                        padding: 9
                        contentItem: RowLayout {
                            spacing: 10
                            Face { Layout.alignment: Qt.AlignTop; implicitWidth: 46 * root.ui; implicitHeight: implicitWidth; hue: seat.modelData.hue; piece: seat.modelData.piece }
                            ColumnLayout {
                                Layout.fillWidth: true; Layout.fillHeight: true; spacing: 2
                                RowLayout {
                                    Label { text: seat.modelData.name; font.weight: Font.DemiBold; font.pixelSize: Math.round(15 * root.p.textScale) }
                                    Label { text: seat.modelData.elo; color: root.p.muted }
                                }
                                Label { Layout.fillWidth: true; Layout.fillHeight: true; wrapMode: Text.WordWrap; elide: Text.ElideRight; text: seat.modelData.line; font.pixelSize: Math.round(13 * root.p.textScale) }
                                Label { Layout.fillWidth: true; elide: Text.ElideRight; text: root.backend.counted(root.score(seat.modelData)); color: root.p.muted; font.pixelSize: Math.round(12 * root.p.textScale) }
                            }
                        }
                    }
                }
            }
            ScrollView {
                id: steps
                contentWidth: availableWidth; clip: true
                ColumnLayout {
                    width: steps.availableWidth - 8; spacing: 6
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Douze échelons, de 600 Elo à la force entière du moteur. Une victoire ouvre le suivant.") }
                    Rows {
                        model: root.all.ladder || []
                        RowLayout {
                            id: step
                            required property var modelData
                            required property int index
                            Layout.fillWidth: true; spacing: 12; opacity: modelData.open ? 1 : .45
                            Label { Layout.preferredWidth: 26 * root.ui; horizontalAlignment: Text.AlignRight; text: step.index + 1; color: root.p.muted }
                            Label { Layout.preferredWidth: 110 * root.ui; text: step.modelData.elo ? step.modelData.elo + " " + qsTr("Elo") : qsTr("Force entière"); font.weight: Font.DemiBold }
                            Label { Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.muted; text: step.modelData.open ? root.backend.counted(root.score(step.modelData)) : qsTr("Fermé") }
                            TButton { objectName: "ladder" + step.index; visible: step.modelData.open; enabled: root.free; accent: !step.modelData.wins; text: qsTr("Affronter"); onClicked: root.play(step.modelData.key) }
                        }
                    }
                }
            }
            ColumnLayout {
                spacing: 12
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Rival de %1. Le suivant arrive le premier du mois prochain, sans connexion.").arg(root.month.month || "") }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.month.name || ""; font.weight: Font.DemiBold; font.pixelSize: Math.round(24 * root.p.textScale) }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.month.line || ""; font.pixelSize: Math.round(16 * root.p.textScale) }
                Label { text: root.backend.counted(root.score(root.month)); color: root.p.muted }
                TButton { objectName: "rivalMonth"; accent: true; enabled: root.free; text: qsTr("Affronter"); onClicked: root.play(root.month.key) }
                Item { Layout.fillHeight: true }
            }
            ColumnLayout {
                spacing: 12
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Un joueur de votre bibliothèque : il joue ses propres coups tant que la partie suit les siennes, puis Maia continue à son niveau.") }
                NameField { id: player; backend: root.backend; objectName: "rivalPlayer"; Layout.fillWidth: true; placeholderText: qsTr("Nom du joueur") }
                TButton {
                    objectName: "rivalImitate"; accent: true; enabled: root.free && player.text.trim() !== ""; text: qsTr("Affronter")
                    onClicked: { const c = root.cadences[cadence.currentIndex]; root.close(); root.backend.imitatePlayer(player.text, root.white(), c.m, c.i); root.started() }
                }
                Item { Layout.fillHeight: true }
            }
            ColumnLayout {
                spacing: 12
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Deux contre deux, un coup chacun, sans se parler. Laissez un nom vide : Maia prend la place.") }
                GridLayout {
                    Layout.fillWidth: true; columns: 2; columnSpacing: 12; rowSpacing: 8
                    Label { text: qsTr("Blancs"); font.weight: Font.DemiBold }
                    Label { text: qsTr("Noirs"); font.weight: Font.DemiBold }
                    TTextField { id: white1; objectName: "teamWhite1"; Layout.fillWidth: true; maximumLength: 40; placeholderText: qsTr("Premier joueur") }
                    TTextField { id: black1; objectName: "teamBlack1"; Layout.fillWidth: true; maximumLength: 40; placeholderText: qsTr("Premier joueur") }
                    TTextField { id: white2; objectName: "teamWhite2"; Layout.fillWidth: true; maximumLength: 40; placeholderText: qsTr("Second joueur") }
                    TTextField { id: black2; objectName: "teamBlack2"; Layout.fillWidth: true; maximumLength: 40; placeholderText: qsTr("Second joueur") }
                }
                RowLayout { spacing: 10; Label { text: qsTr("Niveau de Maia") } TSpinBox { id: teamLevel; from: 600; to: 2600; stepSize: 100; editable: true; value: 1500 } }
                TButton {
                    objectName: "teamStart"; accent: true; text: qsTr("Commencer"); enabled: !root.backend.state.playing && !root.backend.state.training && (white1.text + black1.text + white2.text + black2.text).trim() !== ""
                    onClicked: { const c = root.cadences[Math.max(1, cadence.currentIndex)]; root.close(); root.backend.startTeamGame([white1.text, black1.text, white2.text, black2.text], teamLevel.value, c.m, c.i); root.started() }
                }
                Item { Layout.fillHeight: true }
            }
            ColumnLayout {
                spacing: 12
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("L’échiquier reste vide. Vous dites vos coups, « cavalier f3 », et Maia annonce les siens. Vos réglages reviennent à la fin.") }
                RowLayout { spacing: 10; Label { text: qsTr("Niveau de Maia") } TSpinBox { id: voiceLevel; objectName: "voiceLevel"; from: 600; to: 2600; stepSize: 100; editable: true; value: 1200 } }
                TButton {
                    objectName: "voiceStart"; accent: true; enabled: root.free; text: qsTr("Commencer")
                    onClicked: { const c = root.cadences[cadence.currentIndex]; root.close(); root.backend.startVoiceGame(voiceLevel.value, root.white(), c.m, c.i); root.started() }
                }
                Item { Layout.fillHeight: true }
            }
        }
        // Le personnage choisi : ses débuts, et le bouton.
        ColumnLayout {
            visible: tabs.currentIndex === 0 && !!root.who; Layout.fillWidth: true; spacing: 4
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.who ? qsTr("Avec les Blancs : %1").arg(root.who.white.join(" · ")) : ""; font.pixelSize: Math.round(13 * root.p.textScale) }
            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.who ? qsTr("Avec les Noirs : %1").arg(root.who.black.join(" · ")) : ""; font.pixelSize: Math.round(13 * root.p.textScale) }
        }
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TComboBox { id: side; objectName: "rivalSide"; visible: tabs.currentIndex !== 4; currentIndex: 2; model: [qsTr("Blancs"), qsTr("Noirs"), qsTr("Au hasard")] }
            TComboBox { id: cadence; objectName: "rivalClock"; currentIndex: 3; translateOptions: false; model: root.cadences.map(c => c.m ? c.m + " + " + c.i : qsTr("Sans pendule")) }
            TButton { objectName: "rivalPlay"; visible: tabs.currentIndex === 0; accent: true; enabled: root.free && !!root.who; text: root.who ? qsTr("Affronter %1").arg(root.who.name) : qsTr("Choisissez un adversaire"); onClicked: root.play(root.chosen) }
        }
        Label { visible: !root.p.enginePath; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Aucun moteur trouvé : installez-en un pour jouer contre l’ordinateur.") }
    }
}

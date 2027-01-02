// SPDX-License-Identifier: AGPL-3.0-or-later
// Jouer, au téléphone : on choisit un adversaire à son niveau, une couleur, une cadence, et la
// partie commence. Le reste des réglages attend sous « Plus de réglages ».
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
PhonePage {
    id: root
    required property var backend
    required property var shell
    readonly property var prefs: backend.preferences
    readonly property real unit: prefs.textScale
    // Un prénom retient mieux qu'un nombre ; l'Elo reste écrit dessous.
    readonly property var rivals: [
        {name: "Lina", elo: 800, line: qsTr("découvre le jeu")}, {name: "Marius", elo: 1100, line: qsTr("joue au café")},
        {name: "Aïcha", elo: 1400, line: qsTr("joueuse de club")}, {name: "Tomas", elo: 1700, line: qsTr("solide, patient")},
        {name: "Irène", elo: 2000, line: qsTr("prépare ses ouvertures")}, {name: "Viktor", elo: 2300, line: qsTr("maître")},
        {name: "Sora", elo: 2700, line: qsTr("grand maître")}, {name: "Stockfish", elo: 0, line: qsTr("force maximale")}]
    readonly property var cadences: [{m: 0, i: 0}, {m: 3, i: 2}, {m: 5, i: 3}, {m: 10, i: 5}, {m: 15, i: 10}, {m: 30, i: 0}, {m: 5, i: 0, black: 4}]
    property int colour: 2 // 0 Blancs, 1 Noirs, 2 au hasard
    property int cadence: 0
    readonly property bool busy: !!backend.state.training || !!backend.state.playing || !!backend.state.clockRunning
    function start(opponent) {
        const white = colour === 2 ? Math.random() < .5 : colour === 0, time = cadences[cadence]
        if (!fromHere.checked) root.backend.newGame()
        if (time.black) root.backend.startArmageddon(time.m, time.black, opponent, opponent ? white : true)
        else if (time.m) root.backend.startTimedGame(time.m, time.i, opponent, opponent ? white : true, "fischer", 0, 0)
        else root.backend.playComputer(white)
        root.shell.page = 2
    }
    Label { Layout.fillWidth: true; text: qsTr("Choisissez votre adversaire"); font.weight: Font.DemiBold; font.pixelSize: Math.round(20 * root.unit); wrapMode: Text.WordWrap }
    GridLayout {
        Layout.fillWidth: true; columns: Math.max(2, Math.floor(root.width / 190)); columnSpacing: 10; rowSpacing: 10
        Rows {
            model: root.rivals.length
            AbstractButton {
                id: rival
                required property int index
                readonly property var modelData: root.rivals[index]
                readonly property bool chosen: root.prefs.playElo === modelData.elo
                objectName: "rival" + modelData.elo
                Layout.fillWidth: true; Layout.preferredWidth: 1; implicitHeight: 62 * root.unit
                Accessible.name: modelData.name + " " + modelData.elo
                onClicked: { root.backend.setPreference("playElo", modelData.elo); root.backend.setPreference("playStyle", !modelData.elo ? "engine" : modelData.elo > 2600 ? "human" : "maia") }
                background: Rectangle { radius: 16; color: rival.down ? root.prefs.raised : root.prefs.panel; border.width: rival.chosen ? 2 : 1; border.color: rival.chosen ? root.prefs.accentColor : root.prefs.line }
                contentItem: Item {
                    Rectangle {
                        id: face
                        x: 10; anchors.verticalCenter: parent.verticalCenter; width: 40 * root.unit; height: width; radius: width / 2
                        color: Qt.hsla(.58 - rival.index * .07, .42, .46, 1)
                        Label { anchors.centerIn: parent; text: rival.modelData.name[0]; color: "white"; font.weight: Font.DemiBold; font.pixelSize: Math.round(18 * root.unit) }
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter; x: face.x + face.width + 10; width: parent.width - x - 8
                        Label { width: parent.width; elide: Text.ElideRight; text: rival.modelData.name + (rival.modelData.elo ? " · " + rival.modelData.elo : ""); font.weight: Font.DemiBold; font.pixelSize: Math.round(14 * root.unit) }
                        Label { width: parent.width; elide: Text.ElideRight; text: rival.modelData.line; color: root.prefs.muted; font.pixelSize: Math.round(12 * root.unit) }
                    }
                }
            }
        }
    }
    Label { text: qsTr("Couleur"); font.weight: Font.DemiBold }
    Flow {
        Layout.fillWidth: true; spacing: 8
        Repeater { model: 3
            TButton { required property int index; text: index === 0 ? qsTr("Blancs") : index === 1 ? qsTr("Noirs") : qsTr("Au hasard"); accent: root.colour === index; onClicked: root.colour = index } }
    }
    Label { text: qsTr("Cadence"); font.weight: Font.DemiBold }
    Flow {
        Layout.fillWidth: true; spacing: 8
        Repeater { model: root.cadences.length
            TButton { required property int index; readonly property var time: root.cadences[index]; objectName: "cadence" + index; text: time.black ? "Armageddon " + time.m + " / " + time.black : time.m ? time.m + " + " + time.i : qsTr("Sans pendule"); accent: root.cadence === index; onClicked: root.cadence = index } }
    }
    TComboBox {
        objectName: "phoneRule"; Layout.fillWidth: true
        readonly property var rules: ["", "tiring", "generous", "attacker", "trapper", "defender"]
        model: [qsTr("Sans règle spéciale"), qsTr("Il se fatigue : 50 Elo de moins à chaque coup"), qsTr("Beau joueur : vos bons coups l’affaiblissent"), qsTr("Attaquant : il vise votre roi, quitte à sacrifier"), qsTr("Piégeur : il tend des appâts"), qsTr("Défenseur : il échange et se met à l’abri")]
        currentIndex: Math.max(0, rules.indexOf(root.prefs.playRule))
        onActivated: root.backend.setPreference("playRule", rules[currentIndex])
    }
    TCheckBox { objectName: "phoneCoach"; Layout.fillWidth: true; Layout.preferredWidth: 0; text: qsTr("Le coach me prévient des gaffes"); checked: root.prefs.playCoach; onToggled: root.backend.setPreference("playCoach", checked) }
    TCheckBox { objectName: "phoneFeedback"; Layout.fillWidth: true; Layout.preferredWidth: 0; text: qsTr("Noter chaque coup : bon, moyen ou mauvais, sans la solution"); checked: root.prefs.playFeedback; onToggled: root.backend.setPreference("playFeedback", checked) }
    RowLayout {
        spacing: 8
        Label { text: qsTr("Reprises de coup") }
        TComboBox { objectName: "phoneTakeBacks"; model: [qsTr("Sans limite"), qsTr("Aucune"), "1", "2", "3", "4", "5"]; currentIndex: root.prefs.playTakeBacks + 1; onActivated: root.backend.setPreference("playTakeBacks", currentIndex - 1) }
    }
    TCheckBox { id: fromHere; Layout.fillWidth: true; Layout.preferredWidth: 0; text: qsTr("Partir de la position affichée") }
    TButton { objectName: "phoneStartGame"; Layout.fillWidth: true; accent: true; implicitHeight: 50; enabled: !root.busy && !!root.prefs.enginePath; text: qsTr("Jouer"); onClicked: root.start(1) }
    TButton { Layout.fillWidth: true; visible: root.busy; text: qsTr("Revenir à la partie en cours"); onClicked: root.shell.page = 2 }
    Label { Layout.fillWidth: true; visible: !root.prefs.enginePath; wrapMode: Text.WordWrap; color: root.prefs.muted; text: qsTr("Aucun moteur trouvé : installez-en un pour jouer contre l’ordinateur.") }
    TButton { Layout.fillWidth: true; enabled: !root.busy && root.cadence > 0; text: root.cadence ? qsTr("Deux joueurs sur ce téléphone") : qsTr("Deux joueurs : choisissez une cadence"); onClicked: root.start(0) }
    TButton { objectName: "phoneLichess"; Layout.fillWidth: true; enabled: !root.busy; text: qsTr("Jouer sur Lichess…"); onClicked: root.shell.open("lichess") }
    PhoneTools { Layout.fillWidth: true; heading: qsTr("Autrement"); tools: root.shell.group("play") }
}

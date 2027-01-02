// SPDX-License-Identifier: AGPL-3.0-or-later
// Jouer sur Lichess : trouver un adversaire, puis l'échiquier et la pendule, rien d'autre.
// Aucune analyse n'est affichée tant que la partie dure ; elle s'ouvre une fois finie.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    // Avec un ami, par invitation : le même échiquier, sans compte.
    property bool friendly: false
    readonly property var play: friendly ? backend.friendGame : backend.lichessPlay
    readonly property var game: play.state
    readonly property string phase: game.phase || "idle"
    readonly property bool inGame: phase === "playing"
    readonly property bool board: inGame || phase === "over"
    readonly property var p: backend.preferences
    readonly property real ui: p.textScale
    readonly property bool narrow: width < 640
    property bool ready: false
    property string from: ""
    property var goals: []
    property string promoting: ""
    property int rival: 0   // 0 au hasard, 1 un joueur, 2 l'ordinateur
    property int pace: 0
    property int colour: 2
    readonly property var paces: [{m: 10, i: 0}, {m: 10, i: 5}, {m: 15, i: 10}, {m: 30, i: 0}, {m: 30, i: 20}].concat(rival ? [{m: 5, i: 0}, {m: 3, i: 2}] : [])
    readonly property var time: paces[Math.min(pace, paces.length - 1)]
    readonly property string side: ["white", "black", "random"][colour]
    property bool slow: false // par correspondance
    readonly property int days: [1, 2, 3, 5, 7, 14][pace] || 3
    title: friendly ? qsTr("Jouer avec un ami") : qsTr("Jouer sur Lichess")
    width: Math.min(board ? 900 : 560, parent.width - 24); height: Math.min(720, parent.height - 24)
    anchors.centerIn: parent; modal: true
    closePolicy: inGame && !game.slow ? Popup.NoAutoClose : Popup.CloseOnEscape
    onOpened: ready = friendly || backend.openLichessPlay()
    onClosed: play.leave()

    function search() {
        if (friendly) { backend.setFriendName(myName.text); return joining.checked ? backend.joinFriend(invitation.text) : backend.inviteFriend(friendMinutes.value, friendIncrement.value, side) }
        if (slow && rival < 2) return rival ? play.challengeSlow(player.text, days, rated.checked, side) : play.seekSlow(days, rated.checked)
        if (rival === 0) play.seek(time.m, time.i, rated.checked)
        else if (rival === 1) play.challenge(player.text, time.m, time.i, rated.checked, side)
        else play.playComputer(level.value, time.m, time.i, side)
    }
    function pick(square) {
        if (from && goals.indexOf(square) >= 0) return send(from + square)
        goals = play.targets(square); from = goals.length ? square : ""
    }
    function send(uci) {
        const pawn = view.cells[(8 - Number(uci[1])) * 8 + "abcdefgh".indexOf(uci[0])]
        from = ""; goals = []
        if ((pawn === "wP" && uci[3] === "8") || (pawn === "bP" && uci[3] === "1")) promoting = uci
        else play.move(uci)
    }
    readonly property string verdict: {
        const s = game.status, won = game.winner === (game.myWhite ? "white" : "black")
        const how = ({mate: qsTr("échec et mat"), resign: qsTr("abandon"), outoftime: qsTr("temps écoulé"), timeout: qsTr("départ d’un joueur"), stalemate: qsTr("pat")})[s]
        if (s === "aborted" || s === "noStart") return qsTr("Partie annulée")
        const what = !game.winner ? qsTr("Partie nulle") : won ? qsTr("Vous avez gagné") : qsTr("Vous avez perdu")
        return how ? what + " · " + how : what
    }
    Connections {
        target: root.play
        function onStateChanged() { if (!root.game.myTurn) { root.from = ""; root.goals = []; root.promoting = "" } }
    }
    Connections { target: root.backend; function onAccountsChanged() { if (root.visible && !root.friendly && !root.ready) root.ready = root.backend.openLichessPlay() } }

    component Player: RowLayout {
        id: line
        property bool white
        readonly property var who: (white ? root.game.white : root.game.black) || ({})
        readonly property bool turn: root.inGame && ((root.game.fen || "").split(" ")[1] === "w") === white
        property real remaining: 0
        Layout.fillWidth: true; spacing: 8
        function read() { remaining = root.play.clockMs(white) }
        Timer { interval: line.remaining < 20000 ? 100 : 500; running: root.board && root.visible; repeat: true; triggeredOnStart: true; onTriggered: line.read() }
        Label { visible: !!line.who.title; text: line.who.title || ""; color: root.accent; font.weight: Font.DemiBold }
        Label { Layout.fillWidth: true; elide: Text.ElideRight; font.weight: Font.DemiBold
                text: (line.who.name || "") + (line.who.level ? " · " + qsTr("niveau %1").arg(line.who.level) : line.who.rating ? " · " + line.who.rating : "") }
        Rectangle {
            visible: !root.friendly || root.game.minutes > 0
            implicitWidth: digits.implicitWidth + 20; implicitHeight: digits.implicitHeight + 8; radius: 6
            color: line.turn ? (line.remaining < 20000 ? "#a63a2e" : root.accent) : root.p.panel
            border.color: root.p.line; border.width: line.turn ? 0 : 1
            Label {
                id: digits; anchors.centerIn: parent
                readonly property int seconds: Math.floor(line.remaining / 1000)
                text: seconds >= 86400 ? controller.counted(qsTr("%1 jour(s)").arg(Math.floor(seconds / 86400))) : seconds >= 36000 ? qsTr("%1 h").arg(Math.floor(seconds / 3600)) : Math.floor(seconds / 60) + ":" + String(seconds % 60).padStart(2, "0") + (line.remaining < 10000 ? "." + Math.floor(line.remaining % 1000 / 100) : "")
                font.pixelSize: Math.round(20 * root.ui); font.weight: Font.DemiBold
                color: line.turn ? (line.remaining < 20000 ? "#ffffff" : root.contrast(root.accent)) : root.p.foreground
                Accessible.name: (line.white ? qsTr("Blancs") : qsTr("Noirs")) + " " + text
            }
        }
    }

    contentItem: StackLayout {
        currentIndex: root.board ? 2 : root.friendly ? 3 : root.ready ? 1 : 0

        ColumnLayout {
            spacing: 12
            Item { Layout.fillHeight: true }
            Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
                    text: qsTr("Trait64 joue avec votre compte Lichess, par l’accès que le site prévoit pour cela."); font.pixelSize: Math.round(16 * root.ui) }
            Label { Layout.fillWidth: true; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap; color: root.p.muted
                    text: qsTr("Le navigateur s’ouvre une fois pour l’autoriser. Le moteur reste coupé pendant vos parties.") }
            TButton { objectName: "allowLichessPlay"; Layout.alignment: Qt.AlignHCenter; accent: true; text: qsTr("Autoriser mon compte"); onClicked: root.backend.connectLichess(true) }
            Item { Layout.fillHeight: true }
        }

        ScrollView {
            id: setup
            contentWidth: availableWidth; clip: true
            ColumnLayout {
                width: setup.availableWidth - 8; spacing: 12; enabled: root.phase === "idle"
                RowLayout {
                    Layout.fillWidth: true
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: qsTr("Compte : %1").arg(root.game.user || ""); color: root.p.muted }
                }
                Rows {
                    model: root.game.challenges || []
                    Rectangle {
                        id: offer
                        required property var modelData
                        Layout.fillWidth: true; implicitHeight: invitation.implicitHeight + 16; radius: 8; color: root.p.panel; border.color: root.p.line
                        RowLayout {
                            id: invitation
                            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 10 }
                            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap
                                    text: qsTr("%1 vous défie").arg(offer.modelData.name + (offer.modelData.rating ? " (" + offer.modelData.rating + ")" : ""))
                                          + (offer.modelData.clock ? " · " + offer.modelData.clock : "") + " · " + (offer.modelData.rated ? qsTr("classée") : qsTr("amicale")) }
                            TButton { accent: true; text: qsTr("Accepter"); onClicked: root.play.answer(offer.modelData.id, true) }
                            TButton { text: qsTr("Refuser"); onClicked: root.play.answer(offer.modelData.id, false) }
                        }
                    }
                }
                // Les parties par correspondance en cours, celles où l'on nous attend d'abord.
                Label { visible: slowGames.count > 0; text: qsTr("Par correspondance"); font.weight: Font.DemiBold }
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 10; visible: slowGames.count > 0
                    Repeater {
                        id: slowGames
                        model: root.game.slow || []
                        AbstractButton {
                            id: slowGame
                            required property var modelData
                            required property int index
                            objectName: "slowGame" + index
                            width: 132 * root.p.uiScale; implicitHeight: slowBody.implicitHeight
                            Accessible.name: modelData.name + (modelData.myTurn ? ", " + qsTr("à vous de jouer") : "")
                            onClicked: root.play.openSlow(modelData.id)
                            contentItem: ColumnLayout {
                                id: slowBody
                                spacing: 4
                                MiniBoard { Layout.fillWidth: true; Layout.preferredHeight: width; fen: slowGame.modelData.fen; lastMove: slowGame.modelData.lastMove; flipped: !slowGame.modelData.white }
                                Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText; text: slowGame.modelData.name; font.weight: Font.DemiBold }
                                Label { Layout.fillWidth: true; elide: Text.ElideRight; color: slowGame.modelData.myTurn ? root.accent : root.p.muted
                                        text: slowGame.modelData.myTurn ? qsTr("À vous") + (slowGame.modelData.hours >= 0 ? " · " + (slowGame.modelData.hours >= 48 ? controller.counted(qsTr("%1 jour(s)").arg(Math.floor(slowGame.modelData.hours / 24))) : qsTr("%1 h").arg(slowGame.modelData.hours)) : "") : qsTr("À l’adversaire") }
                            }
                        }
                    }
                }
                Label { visible: !!root.game.notice; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.game.notice || "" }
                Label { text: qsTr("Adversaire"); font.weight: Font.DemiBold }
                Flow {
                    Layout.fillWidth: true; spacing: 8
                    Repeater { model: [qsTr("Au hasard"), qsTr("Un joueur"), qsTr("L’ordinateur de Lichess")]
                        TButton { required property int index; required property string modelData; objectName: "onlineRival" + index; text: modelData; accent: root.rival === index; onClicked: root.rival = index } }
                }
                TTextField { id: player; objectName: "onlinePlayer"; visible: root.rival === 1; Layout.fillWidth: true; placeholderText: qsTr("Son nom sur Lichess") }
                RowLayout {
                    visible: root.rival === 2; spacing: 10
                    Label { text: qsTr("Niveau") }
                    TSpinBox { id: level; from: 1; to: 8; value: 3 }
                }
                Label { text: qsTr("Cadence"); font.weight: Font.DemiBold }
                TCheckBox { id: slowly; objectName: "onlineSlow"; visible: root.rival < 2; text: qsTr("Par correspondance, des jours par coup"); onToggled: { root.slow = checked; root.pace = checked ? 2 : 0 } }
                Flow {
                    visible: root.slow && root.rival < 2; Layout.fillWidth: true; spacing: 8
                    Repeater { model: [1, 2, 3, 5, 7, 14]
                        TButton { required property int index; required property int modelData; text: controller.counted(qsTr("%1 jour(s)").arg(modelData)); accent: root.pace === index; onClicked: root.pace = index } }
                }
                Flow {
                    visible: !root.slow || root.rival === 2
                    Layout.fillWidth: true; spacing: 8
                    Repeater { model: root.paces
                        TButton { required property int index; required property var modelData; objectName: "onlinePace" + index; text: modelData.m + " + " + modelData.i; accent: root.time === root.paces[index]; onClicked: root.pace = index } }
                }
                Label { visible: root.rival === 0 && !root.slow; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                        text: qsTr("Hors de son site, Lichess n’ouvre les recherches publiques qu’aux parties rapides et longues.") }
                Label { visible: root.rival > 0; text: qsTr("Couleur"); font.weight: Font.DemiBold }
                Flow {
                    visible: root.rival > 0; Layout.fillWidth: true; spacing: 8
                    Repeater { model: [qsTr("Blancs"), qsTr("Noirs"), qsTr("Au hasard")]
                        TButton { required property int index; required property string modelData; text: modelData; accent: root.colour === index; onClicked: root.colour = index } }
                }
                TCheckBox { id: rated; objectName: "onlineRated"; visible: root.rival < 2; text: qsTr("Partie classée"); checked: false }
            }
        }

        GridLayout {
            columns: root.narrow ? 1 : 2; columnSpacing: 16; rowSpacing: 8
            ColumnLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; spacing: 8
                Player { objectName: "onlineOpponent"; white: !root.game.myWhite }
                Item {
                    id: place
                    Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 200
                    MiniBoard {
                        id: view
                        objectName: "onlineBoard"
                        anchors.centerIn: parent
                        width: Math.floor(Math.min(place.width, place.height) / 8) * 8; height: width
                        fen: root.game.fen || "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
                        lastMove: root.game.sent || root.game.lastMove || ""
                        flipped: root.game.myWhite === false
                        marks: { const m = {}; if (root.from) m[root.from] = root.accent; for (const s of root.goals) m[s] = Qt.alpha(root.accent, .55); return m }
                        MouseArea {
                            id: hand
                            anchors.fill: parent; enabled: root.inGame; cursorShape: Qt.PointingHandCursor
                            property string piece: ""
                            property bool wasPicked: false
                            function at(x, y) {
                                const c = Math.max(0, Math.min(7, Math.floor(x / view.cell))), r = Math.max(0, Math.min(7, Math.floor(y / view.cell)))
                                return view.squareName(view.flipped ? 63 - r * 8 - c : r * 8 + c)
                            }
                            onPressed: mouse => {
                                const square = at(mouse.x, mouse.y)
                                wasPicked = root.from === square
                                if (!wasPicked) root.pick(square)
                                piece = root.from === square ? view.cells[(8 - Number(square[1])) * 8 + "abcdefgh".indexOf(square[0])] : ""
                            }
                            onReleased: mouse => {
                                const square = at(mouse.x, mouse.y)
                                piece = ""
                                if (root.from && square !== root.from) { if (root.goals.indexOf(square) >= 0) root.pick(square) }
                                else if (wasPicked) { root.from = ""; root.goals = [] }
                            }
                            onCanceled: piece = ""
                        }
                        Piece {
                            visible: hand.pressed && hand.piece !== "" && !!hand.at(hand.mouseX, hand.mouseY) && hand.at(hand.mouseX, hand.mouseY) !== root.from
                            width: view.cell; height: width; x: hand.mouseX - width / 2; y: hand.mouseY - height / 2; code: hand.piece
                            pieceStyle: root.p.pieceStyle === "unicode" ? "cburnett" : root.p.pieceStyle; customPath: root.p.customPiecePath
                        }
                        Row {
                            visible: root.promoting !== ""; anchors.centerIn: parent
                            Repeater { model: ["q", "r", "b", "n"]
                                Rectangle {
                                    id: choice
                                    required property string modelData
                                    width: Math.max(44, view.cell); height: width; color: root.p.panel; border.color: root.p.line
                                    Piece { anchors.fill: parent; anchors.margins: 4; code: (root.game.myWhite ? "w" : "b") + choice.modelData.toUpperCase()
                                            pieceStyle: root.p.pieceStyle === "unicode" ? "cburnett" : root.p.pieceStyle; customPath: root.p.customPiecePath }
                                    TapHandler { onTapped: { const uci = root.promoting; root.promoting = ""; root.play.move(uci + choice.modelData) } }
                                }
                            }
                        }
                    }
                }
                Player { objectName: "onlineMe"; white: !!root.game.myWhite }
            }
            ColumnLayout {
                Layout.preferredWidth: root.narrow ? -1 : 240 * root.p.uiScale; Layout.fillWidth: root.narrow; Layout.fillHeight: !root.narrow; spacing: 10
                Label { visible: root.phase === "over"; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.verdict; font.weight: Font.DemiBold; font.pixelSize: Math.round(18 * root.ui) }
                ScrollView {
                    visible: !root.narrow; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth
                    Label {
                        width: parent.width; wrapMode: Text.WordWrap; lineHeight: 1.3
                        text: (root.game.moves || []).map((san, i) => (i % 2 ? "" : (i / 2 + 1) + ". ") + controller.moveLabel(san)).join(" ")
                    }
                }
                Label { visible: root.inGame && !!root.game.drawOffer; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Votre adversaire propose la nulle.") }
                Label { visible: root.inGame && root.game.gone > 0; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Votre adversaire a quitté la partie.") }
                Flow {
                    Layout.fillWidth: true; spacing: 8
                    TButton { visible: root.inGame && !!root.game.drawOffer; accent: true; text: qsTr("Accepter la nulle"); onClicked: root.play.draw(true) }
                    TButton { visible: root.inGame && !!root.game.drawOffer; text: qsTr("Refuser"); onClicked: root.play.draw(false) }
                    TButton { visible: root.inGame && root.game.gone === 0; accent: true; text: qsTr("Réclamer le gain"); onClicked: root.play.claimVictory() }
                    TButton { objectName: "onlineDraw"; visible: root.inGame && !root.game.drawOffer; enabled: !root.game.drawAsked && (root.game.moves || []).length > 1
                              text: root.game.drawAsked ? qsTr("Nulle proposée") : qsTr("Proposer nulle"); onClicked: root.play.draw(true) }
                    TButton {
                        id: give
                        objectName: "onlineResign"; visible: root.inGame
                        property bool sure: false
                        readonly property bool early: (root.game.moves || []).length < 2
                        text: early ? qsTr("Annuler la partie") : sure ? qsTr("Confirmer l’abandon") : qsTr("Abandonner")
                        onClicked: { if (early || sure) { sure = false; root.play.resign() } else { sure = true; unsure.restart() } }
                        Timer { id: unsure; interval: 4000; onTriggered: give.sure = false }
                    }
                    TButton { objectName: "onlineAnalyse"; visible: root.phase === "over"; accent: true; text: qsTr("Analyser la partie"); onClicked: { root.backend.analyseOnlineGame(root.friendly); root.close() } }
                    TButton { objectName: "onlineBack"; visible: root.inGame && !!root.game.slow; text: qsTr("Mes autres parties"); onClicked: { root.play.leave(); root.play.loadSlow() } }
                    TButton { visible: root.phase === "over"; text: qsTr("Nouvelle partie"); onClicked: { root.play.leave(); root.ready = root.friendly || root.backend.openLichessPlay() } }
                }
            }
        }
        ScrollView {
            id: friendSetup
            contentWidth: availableWidth; clip: true
            ColumnLayout {
                width: Math.max(0, friendSetup.availableWidth - 8); spacing: 12
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                        text: qsTr("Ni compte ni installation de serveur : un relais public passe les coups, chiffrés avec l’invitation. Le moteur reste coupé pendant la partie.") }
                TTextField { id: myName; objectName: "friendName"; Layout.fillWidth: true; enabled: root.phase === "idle"; placeholderText: qsTr("Votre nom"); maximumLength: 40; text: root.friendly ? root.backend.togetherSettings().name : "" }
                TRadio { id: hosting; Layout.fillWidth: true; objectName: "friendHost"; enabled: root.phase === "idle"; text: qsTr("J’invite"); checked: true }
                TRadio { id: joining; Layout.fillWidth: true; objectName: "friendJoin"; enabled: root.phase === "idle"; text: qsTr("J’ai reçu une invitation") }
                TTextField { id: invitation; objectName: "friendCode"; visible: joining.checked; enabled: root.phase === "idle"; Layout.fillWidth: true; placeholderText: qsTr("L’invitation reçue") }
                GridLayout {
                    visible: hosting.checked && root.phase === "idle"; columns: 2; columnSpacing: 12
                    Label { text: qsTr("Minutes") }
                    TSpinBox { id: friendMinutes; objectName: "friendMinutes"; from: 0; to: 180; value: 10; editable: true; textFromValue: v => v ? String(v) : qsTr("Sans pendule"); valueFromText: t => parseInt(t) || 0 }
                    Label { text: qsTr("Incrément (s)"); visible: friendMinutes.value > 0 }
                    TSpinBox { id: friendIncrement; visible: friendMinutes.value > 0; from: 0; to: 120; value: 5; editable: true }
                }
                Side { visible: hosting.checked && root.phase === "idle" }
                // L'invitation, à envoyer comme on veut.
                ColumnLayout {
                    visible: root.phase === "waiting" && !!root.game.host; Layout.fillWidth: true; spacing: 8
                    Label { text: qsTr("Envoyez cette invitation à votre ami :"); font.weight: Font.DemiBold }
                    TTextField { id: made; objectName: "friendInvitation"; Layout.fillWidth: true; readOnly: true; selectByMouse: true; text: (root.game.code || "").replace(/(.{4})(?=.)/g, "$1-") }
                    TButton { text: qsTr("Copier"); onClicked: { made.selectAll(); made.copy(); made.deselect() } }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; text: qsTr("Il choisit « J’ai reçu une invitation » dans la même fenêtre. Gardez celle-ci ouverte.") }
                }
            }
        }
    }

    component Side: Flow {
        Layout.fillWidth: true; spacing: 8
        Repeater { model: [qsTr("Blancs"), qsTr("Noirs"), qsTr("Au hasard")]
            TButton { required property int index; required property string modelData; objectName: "friendSide" + index; text: modelData; accent: root.colour === index; onClicked: root.colour = index } }
    }

    // Sous les réglages : chercher, attendre, ou lire pourquoi cela n'a pas marché.
    footer: ColumnLayout {
        spacing: 0
        Label { Layout.fillWidth: true; Layout.margins: 12; Layout.bottomMargin: 0; visible: !!root.game.error; wrapMode: Text.WordWrap; color: !root.p.lightTheme ? "#d98a7c" : controller.preferences.bad; text: root.game.error || "" }
        RowLayout {
            Layout.fillWidth: true; Layout.margins: 12; spacing: 8; visible: !root.inGame
            BusyIndicator { running: root.phase === "waiting"; visible: running; implicitWidth: 28; implicitHeight: 28 }
            Label { Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.muted; text: root.phase === "waiting" ? (root.friendly ? (root.game.linked ? qsTr("En attente de votre ami…") : qsTr("Liaison avec le relais…")) : qsTr("En attente d’un adversaire…")) : "" }
            TButton { objectName: "onlineCancel"; visible: root.phase === "waiting"; text: qsTr("Annuler"); onClicked: root.play.cancel() }
            TButton { objectName: "onlineStart"; visible: root.phase === "idle" && root.ready; accent: true; enabled: root.friendly ? !joining.checked || invitation.text.trim().length > 20 : root.rival !== 1 || player.text.trim().length > 1
                      text: root.friendly ? (joining.checked ? qsTr("Rejoindre") : qsTr("Créer l’invitation")) : root.rival === 0 ? qsTr("Chercher un adversaire") : root.rival === 1 ? qsTr("Envoyer le défi") : qsTr("Commencer"); onClicked: root.search() }
            TButton { visible: root.phase !== "waiting"; text: qsTr("Fermer"); onClicked: root.close() }
        }
    }
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Le livre de Lichess dans l'analyse : ce qui se joue dans la position affichée, lu en
// direct dans les parties classées du site ou dans celles des maîtres. Il suit
// l'échiquier coup après coup, et un clic sur une ligne joue le coup.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken

ColumnLayout {
    id: root
    required property var backend
    // Le panneau n'interroge Lichess que lorsqu'on le regarde.
    property bool active: false
    readonly property var p: backend.preferences
    readonly property var report: backend.onlineReport || ({})
    readonly property real total: Number(report.total || 0)
    readonly property string source: ["lichess", "masters", "tablebase", "cloud", "chessdb"][base.currentIndex]
    readonly property bool tables: !!report.tablebase
    // L'analyse dans le nuage de Lichess : des lignes évaluées, ni parties ni verdicts.
    readonly property bool cloud: !!report.cloud
    // chessdb.cn : une note de moteur par coup, et ses chances de gain, de nulle et de perte.
    readonly property bool chessdb: !!report.chessdb
    // Le verdict des tables, dit du camp au trait.
    function verdict(category) {
        return category === "win" ? qsTr("gagne") : category === "loss" ? qsTr("perd")
             : category === "draw" ? qsTr("nulle")
             : category === "cursed-win" ? qsTr("gagne, mais nulle aux 50 coups")
             : category === "blessed-loss" ? qsTr("perd, mais nulle aux 50 coups")
             : category === "maybe-win" ? qsTr("gagne peut-être")
             : category === "maybe-loss" ? qsTr("perd peut-être") : qsTr("inconnu")
    }
    function tone(category) {
        return category.indexOf("win") >= 0 ? "#3fa66b" : category.indexOf("loss") >= 0 ? controller.preferences.bad : p.muted
    }
    spacing: 4

    function s(base) { return Math.round(base * p.textScale) }
    function ask() {
        if (!root.active)
            return
        root.backend.buildOnlineReport(root.source, {
            speeds: speed.currentIndex === 0 ? [] : speed.model[speed.currentIndex].values,
            ratings: floor.currentIndex === 0 ? [] : floor.model[floor.currentIndex].values
        })
    }
    onActiveChanged: ask()
    // On parcourt une partie vite : attendre un souffle évite une requête par coup
    // quand on ne fait que passer.
    Timer { id: settle; interval: 300; onTriggered: root.ask() }
    Connections {
        target: root.backend
        function onChanged() {
            if (root.active && root.report.fen !== root.backend.state.fen)
                settle.restart()
        }
    }

    // Un Flow, et une largeur souhaitée nulle : trois listes côte à côte imposaient leur
    // largeur à tout le panneau, qui poussait alors la notation hors d'une fenêtre de
    // 960 px avec un grand texte. Elles passent à la ligne quand la place manque.
    Flow {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: 6
        TComboBox {
            id: base
            objectName: "onlineBase"
            width: root.s(150)
            model: [qsTr("Lichess"), qsTr("Maîtres"), qsTr("Finales (7 pièces)"), qsTr("Analyse dans le nuage"), "chessdb.cn"]
            onActivated: root.ask()
        }
        TComboBox {
            id: speed
            objectName: "onlineSpeeds"
            visible: base.currentIndex === 0
            width: root.s(150)
            textRole: "label"
            translateOptions: false
            onActivated: root.ask()
            model: [{label: qsTr("Toutes cadences"), values: []},
                    {label: qsTr("Blitz et rapide"), values: ["blitz", "rapid"]},
                    {label: qsTr("Classique et correspondance"), values: ["classical", "correspondence"]},
                    {label: qsTr("Bullet"), values: ["ultraBullet", "bullet"]}]
        }
        TComboBox {
            id: floor
            objectName: "onlineRatings"
            visible: base.currentIndex === 0
            width: root.s(120)
            textRole: "label"
            translateOptions: false
            onActivated: root.ask()
            model: [{label: qsTr("Tous niveaux"), values: []},
                    {label: qsTr("1600 et plus"), values: ["1600", "1800", "2000", "2200", "2500"]},
                    {label: qsTr("2000 et plus"), values: ["2000", "2200", "2500"]},
                    {label: qsTr("2200 et plus"), values: ["2200", "2500"]}]
        }
    }

    Label {
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        visible: root.total > 0
        elide: Text.ElideRight
        color: root.p.muted
        font.pixelSize: root.s(11)
        text: root.chessdb ? qsTr("chessdb.cn · %1 coups notés par des moteurs").arg(root.total)
              : root.cloud
              ? qsTr("Nuage de Lichess · profondeur %1 · %2 millions de positions").arg(root.report.depth || 0)
                    .arg(Math.round(Number(root.report.knodes || 0) / 1000))
              : root.tables
              ? qsTr("Le camp au trait %1").arg(root.verdict(root.report.verdict || ""))
                + (root.report.dtm !== undefined && root.report.dtm !== null ? qsTr(" · mat en %1 demi-coups").arg(root.report.dtm) : "")
                + (root.report.local ? qsTr(" · tables de l’ordinateur") : "")
              : (root.report.name ? root.report.name + " · " : "") + controller.counted(qsTr("%1 partie(s)").arg(root.total))
    }

    ListView {
        id: list
        objectName: "onlineMoves"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.report.moves || []
        ScrollBar.vertical: ScrollBar {}
        header: RowLayout {
            width: list.width; spacing: 8
            visible: root.total > 0 && !root.tables && !root.cloud
            Label {text: qsTr("Coup"); Layout.preferredWidth: root.s(52); color: root.p.muted; font.pixelSize: root.s(11)}
            Label {text: root.chessdb ? qsTr("Note") : qsTr("Parties"); Layout.preferredWidth: root.s(70); horizontalAlignment: Text.AlignRight
                   color: root.p.muted; font.pixelSize: root.s(11)}
            Label {text: qsTr("Blancs · nulles · Noirs"); Layout.fillWidth: true; color: root.p.muted
                   font.pixelSize: root.s(11)}
            Label {visible: !root.chessdb; text: qsTr("Elo"); Layout.preferredWidth: root.s(40); horizontalAlignment: Text.AlignRight
                   color: root.p.muted; font.pixelSize: root.s(11)}
        }
        delegate: ItemDelegate {
            id: row
            required property var modelData
            readonly property real played: Math.max(1, Number(modelData.count || 0))
            width: list.width; padding: 3
            onClicked: root.backend.move(modelData.uci)
            Accessible.name: root.chessdb ? modelData.san + ", " + modelData.eval : root.cloud ? modelData.eval + ", " + modelData.line
                             : root.tables ? modelData.san + ", " + root.verdict(modelData.verdict || "")
                                         : modelData.san + ", " + controller.counted(modelData.count + qsTr(" partie(s)"))
            contentItem: RowLayout {
                spacing: 8
                Label {text: root.cloud ? row.modelData.eval : row.modelData.san; Layout.preferredWidth: root.s(52); font.weight: Font.DemiBold}
                Label {visible: root.cloud; Layout.fillWidth: true; elide: Text.ElideRight; text: root.cloud ? row.modelData.line : ""}
                // Les tables de finales : un verdict et une distance, pas des parties.
                Label {visible: root.tables; Layout.fillWidth: true; elide: Text.ElideRight
                       text: root.tables ? root.verdict(row.modelData.verdict || "") : ""
                       color: root.tables ? root.tone(row.modelData.verdict || "") : root.p.muted}
                Label {visible: root.tables; color: root.p.muted; font.pixelSize: root.s(11)
                       text: !root.tables ? ""
                             : row.modelData.dtm !== undefined && row.modelData.dtm !== null
                               ? qsTr("mat en %1").arg(row.modelData.dtm)
                             : row.modelData.dtz !== undefined && row.modelData.dtz !== null
                               ? qsTr("DTZ %1").arg(row.modelData.dtz) : ""}
                Label {visible: !root.tables && !root.cloud; text: root.chessdb ? row.modelData.eval : row.modelData.count || ""; Layout.preferredWidth: root.s(70); horizontalAlignment: Text.AlignRight}
                ResultBar {
                    visible: !root.tables && !root.cloud
                    Layout.fillWidth: true; Layout.preferredHeight: implicitHeight; Layout.alignment: Qt.AlignVCenter
                    white: row.modelData.white || 0; draw: row.modelData.draw || 0; black: row.modelData.black || 0
                    line: root.p.line; fontSize: root.s(10)
                }
                Label {visible: !root.tables && !root.cloud && !root.chessdb; text: Number(row.modelData.rating || 0) > 0 ? row.modelData.rating : "—"
                       Layout.preferredWidth: root.s(40); horizontalAlignment: Text.AlignRight; color: root.p.muted}
            }
        }
        // Les parties en vue sous les coups : un clic en rapatrie une dans la bibliothèque.
        footer: Column {
            width: list.width
            topPadding: 6
            visible: (root.report.games || []).length > 0
            Label {text: qsTr("Parties en vue"); color: root.p.muted; font.pixelSize: root.s(11)}
            Repeater {
                model: root.report.games || []
                ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                    required property var modelData
                    width: list.width; padding: 3
                    onClicked: root.backend.importOnlineGame(String(modelData.id))
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Rapatrier cette partie dans la bibliothèque")
                    contentItem: Label {
                        elide: Text.ElideRight
                        font.pixelSize: root.s(11)
                        text: (modelData.white || "?") + " (" + modelData.whiteElo + ") — "
                              + (modelData.black || "?") + " (" + modelData.blackElo + ")  "
                              + (modelData.result || "*") + "  " + (modelData.date || "")
                    }
                }
            }
        }
        Label {
            anchors.centerIn: parent
            width: parent.width - 24
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            visible: root.total === 0
            color: root.report.error ? controller.preferences.bad : root.p.muted
            font.pixelSize: root.s(11)
            text: root.report.running ? root.source === "chessdb" ? qsTr("Interrogation de chessdb.cn…") : qsTr("Interrogation de Lichess…")
                  : root.report.error ? root.backend.uiText(root.report.error)
                  : root.source === "tablebase" ? qsTr("Position terminée : rien à jouer.")
                  : root.source === "chessdb" ? qsTr("Position inconnue de chessdb.cn.")
                  : root.source === "cloud" ? qsTr("Position absente du nuage de Lichess : il ne garde que celles que ses joueurs ont déjà fait analyser.")
                  : qsTr("Aucune partie de cette base n’est passée par cette position.")
        }
    }
}

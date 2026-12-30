// SPDX-License-Identifier: AGPL-3.0-or-later
// Le dossier d'une position, lu dans l'une des trois bases : la vôtre, celle des parties
// classées de Lichess, celle des parties de maîtres sur l'échiquier. Les deux dernières
// sont interrogées en ligne, sans rien télécharger — quelques millions de parties sur
// l'échiquier, quelques milliards sur le site, pour la même question : qu'est-ce qui se
// joue ici, et qu'est-ce que ça donne.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    // 0 : la bibliothèque. 1 : Lichess. 2 : les maîtres.
    property int chosen: 0
    readonly property bool online: chosen > 0
    readonly property string source: chosen === 2 ? "masters" : "lichess"
    readonly property var report: online ? (backend.onlineReport || ({}))
                                         : (backend.openingReport || ({}))
    readonly property var moves: report.moves || []
    // Les pionniers suivent les parties modèles, sous leur propre titre.
    readonly property var pioneers: online ? [] : (report.pioneers || [])
    readonly property var games: online ? (report.games || [])
        : (report.models || []).concat(pioneers.map((g, i) => Object.assign({heading: i === 0}, g)))
    readonly property real total: Number(report.total || 0)

    title: qsTr("Dossier de la position")
    modal: true
    width: Math.min(880, parent ? parent.width - 48 : 880)
    height: Math.min(720, parent ? parent.height - 64 : 720)

    function load() {
        if (!root.online) {
            root.backend.buildOpeningReport(ownSpeed.values[ownSpeed.currentIndex])
            return
        }
        root.backend.buildOnlineReport(root.source, {
            speeds: speed.currentIndex === 0 ? [] : speed.model[speed.currentIndex].values,
            ratings: floor.currentIndex === 0 ? [] : floor.model[floor.currentIndex].values
        })
    }
    onOpened: load()
    onClosed: backend.cancelOnlineReport()
    onChosenChanged: load()

    // Les largeurs suivent la taille du texte choisie dans les préférences.
    function w(base) { return Math.round(base * p.textScale) }
    function percent(part) {
        return root.total > 0 ? Math.round(100 * Number(part || 0) / root.total) + " %" : "—"
    }
    // La part du coup chez les joueurs de cette force : 40 parties de maîtres ne se comparent
    // pas à 4 000 parties de club.
    function share(move, band) {
        const all = Number((root.report.bands || ({}))[band] || 0)
        return all > 0 ? Math.round(100 * Number((move.bands || ({}))[band] || 0) / all) + " %" : "—"
    }
    // Le score du point de vue des Blancs, comme partout ailleurs dans le logiciel.
    function score(move) {
        const played = Number(move.count || 0)
        if (!played)
            return "—"
        return Math.round(100 * (Number(move.white || 0) + Number(move.draw || 0) / 2) / played) + " %"
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Label {
                Layout.fillWidth: true
                text: root.report.name || qsTr("Position hors des ouvertures nommées")
                font.pixelSize: Math.round(15 * root.p.textScale)
                font.weight: Font.DemiBold
                color: root.p.foreground
                elide: Text.ElideRight
            }
            TComboBox {
                objectName: "reportSource"
                Layout.preferredWidth: root.w(220)
                currentIndex: root.chosen
                onActivated: root.chosen = currentIndex
                model: [qsTr("Ma bibliothèque"), qsTr("Lichess — toutes parties"),
                        qsTr("Lichess — maîtres (échiquier)")]
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: !root.online
            Label {text: qsTr("Cadence"); color: root.p.muted}
            TComboBox {
                id: ownSpeed
                objectName: "reportOwnSpeeds"
                Layout.preferredWidth: root.w(190)
                readonly property var values: [[], ["classical"], ["rapid"], ["blitz"], ["bullet"], ["blitz", "rapid"], ["correspondence"]]
                model: [qsTr("Toutes"), qsTr("Classique"), qsTr("Rapide"), qsTr("Blitz"), qsTr("Bullet"), qsTr("Blitz et rapide"), qsTr("Correspondance")]
                onActivated: root.load()
            }
            Item {Layout.fillWidth: true}
            TButton {
                objectName: "writeOpeningStudy"
                text: qsTr("Rédiger l’étude")
                enabled: root.total >= 10 && !root.report.running
                onClicked: {root.close(); root.backend.writeOpeningStudy()}
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Une étude commentée de cette position : les coups, leurs résultats, les plans et les parties à revoir.")
            }
        }

        // Les filtres de Lichess, et seulement les siens : les parties de maîtres ne sont
        // ni classées par cadence ni réparties par Elo du compte.
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            visible: root.chosen === 1
            Label {text: qsTr("Cadence"); color: root.p.muted}
            TComboBox {
                id: speed
                objectName: "reportSpeeds"
                Layout.preferredWidth: root.w(190)
                textRole: "label"
                translateOptions: false
                onActivated: root.load()
                model: [{label: qsTr("Toutes"), values: []},
                        {label: qsTr("Blitz et rapide"), values: ["blitz", "rapid"]},
                        {label: qsTr("Classique et correspondance"),
                         values: ["classical", "correspondence"]},
                        {label: qsTr("Bullet"), values: ["ultraBullet", "bullet"]}]
            }
            Label {text: qsTr("Niveau"); color: root.p.muted}
            TComboBox {
                id: floor
                objectName: "reportRatings"
                Layout.preferredWidth: root.w(150)
                textRole: "label"
                translateOptions: false
                onActivated: root.load()
                model: [{label: qsTr("Tous"), values: []},
                        {label: qsTr("1600 et plus"),
                         values: ["1600", "1800", "2000", "2200", "2500"]},
                        {label: qsTr("2000 et plus"), values: ["2000", "2200", "2500"]},
                        {label: qsTr("2200 et plus"), values: ["2200", "2500"]}]
            }
            Item {Layout.fillWidth: true}
        }

        Label {
            Layout.fillWidth: true
            visible: !!root.report.running
            text: root.online ? qsTr("Interrogation de Lichess…") : qsTr("Recherche dans la bibliothèque…")
            color: root.p.muted
        }
        Label {
            Layout.fillWidth: true
            visible: !!root.report.error
            text: root.backend.uiText(root.report.error || "")
            color: controller.preferences.bad
            wrapMode: Text.WordWrap
        }
        Label {
            Layout.fillWidth: true
            visible: !root.report.running && !root.report.error && root.total === 0
            // Zéro partie n'est pas une panne : c'est une nouveauté, dans cette base.
            text: root.online
                  ? qsTr("Aucune partie de cette base n’est passée par cette position.")
                  : qsTr("Aucune partie de votre bibliothèque n’est passée par cette position. "
                         + "C’est une nouveauté pour elle — pas nécessairement pour la théorie.")
            color: root.p.muted
            wrapMode: Text.WordWrap
        }

        Label {
            Layout.fillWidth: true
            visible: root.total > 0
            text: controller.counted(qsTr("%1 partie(s) · Blancs %2 · nulles %3 · Noirs %4")
                    .arg(root.total)
                    .arg(root.percent(root.report.whiteWins))
                    .arg(root.percent(root.report.draws))
                    .arg(root.percent(root.report.blackWins)))
            color: root.p.muted
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.total > 0
            clip: true
            ColumnLayout {
                width: parent.width
                spacing: 10

                // Une seule source pour les largeurs : l'en-tête et les lignes ne
                // peuvent pas diverger, et elles suivent la taille du texte — « Tournament »
                // est plus large que « Tournoi » et débordait sur la colonne suivante.
                RowLayout {
                    Layout.fillWidth: true; spacing: 8
                    Label {text: qsTr("Coup"); Layout.preferredWidth: root.w(72); color: root.p.muted}
                    Label {text: qsTr("Parties"); Layout.preferredWidth: root.w(86); color: root.p.muted}
                    Label {text: qsTr("Score blanc"); Layout.preferredWidth: root.w(100); color: root.p.muted}
                    Label {visible: root.online; text: qsTr("Classement moyen")
                           Layout.preferredWidth: root.w(150); color: root.p.muted}
                    Label {visible: !root.online; text: qsTr("Club"); Layout.preferredWidth: root.w(70)
                           color: root.p.muted}
                    Label {visible: !root.online; text: qsTr("Tournoi"); Layout.preferredWidth: root.w(110)
                           color: root.p.muted}
                    Label {visible: !root.online; text: qsTr("Maîtres"); Layout.preferredWidth: root.w(90)
                           color: root.p.muted}
                    Label {visible: !root.online; text: qsTr("Dernière"); Layout.preferredWidth: root.w(80)
                           color: root.p.muted}
                    Label {visible: !root.online; text: qsTr("Tendance"); Layout.fillWidth: true
                           color: root.p.muted; elide: Text.ElideRight}
                    Item {visible: root.online; Layout.fillWidth: true}
                }
                Repeater {
                    model: root.moves
                    RowLayout {
                        required property var modelData
                        Layout.fillWidth: true; spacing: 8
                        Label {text: modelData.san || ""; Layout.preferredWidth: root.w(72)
                               font.weight: Font.DemiBold; color: root.p.foreground; elide: Text.ElideRight}
                        Label {text: modelData.count || 0; Layout.preferredWidth: root.w(86); color: root.p.foreground}
                        Label {text: root.score(modelData); Layout.preferredWidth: root.w(100); color: root.p.foreground}
                        Label {visible: root.online
                               text: Number(modelData.rating || 0) > 0 ? modelData.rating : "—"
                               Layout.preferredWidth: root.w(150); color: root.p.muted}
                        Label {visible: !root.online; text: root.share(modelData, "club")
                               Layout.preferredWidth: root.w(70); color: root.p.muted}
                        Label {visible: !root.online; text: root.share(modelData, "tournoi")
                               Layout.preferredWidth: root.w(110); color: root.p.muted}
                        Label {visible: !root.online; text: root.share(modelData, "maitre")
                               Layout.preferredWidth: root.w(90); color: root.p.muted}
                        Label {visible: !root.online; text: modelData.last || "—"; Layout.preferredWidth: root.w(80)
                               color: root.p.muted; elide: Text.ElideRight}
                        // En points de pourcentage : les trois dernières années contre celles d'avant.
                        Label {
                            readonly property int trend: Number(modelData.trend || 0)
                            visible: !root.online; Layout.fillWidth: true; elide: Text.ElideRight
                            text: modelData.trend === undefined ? "—" : trend > 1 ? "▲ +" + trend : trend < -1 ? "▼ −" + -trend : "="
                            color: trend > 1 ? "#3f9a5a" : trend < -1 ? "#c0553f" : root.p.muted
                        }
                        Item {visible: root.online; Layout.fillWidth: true}
                    }
                }

                // Année par année : la hauteur dit combien de parties, la couleur qui gagne.
                Label {
                    Layout.topMargin: 8
                    visible: years.count > 1
                    text: qsTr("Année par année")
                    font.weight: Font.DemiBold
                    color: root.p.foreground
                }
                Row {
                    id: chart
                    objectName: "reportYears"
                    visible: years.count > 1
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.w(74)
                    spacing: years.count > 40 ? 1 : 3
                    // Les années sans partie laissent un creux : une mode qui revient se voit.
                    readonly property var seasons: {
                        const found = root.online ? [] : (root.report.years || [])
                        if (found.length < 2)
                            return []
                        const last = found[found.length - 1].year, by = ({}), out = []
                        found.forEach(y => by[y.year] = y)
                        for (let y = Math.max(found[0].year, last - 59); y <= last; ++y)
                            out.push(by[y] || {year: y, count: 0, white: 0, draw: 0, black: 0})
                        return out
                    }
                    readonly property real most: Math.max(1, ...seasons.map(y => y.count))
                    Repeater {
                        id: years
                        model: chart.seasons
                        Item {
                            required property var modelData
                            required property int index
                            width: Math.min(root.w(34), (chart.width - (years.count - 1) * chart.spacing) / years.count)
                            height: chart.height
                            readonly property real tall: (height - root.w(16)) * modelData.count / chart.most
                            HoverHandler {id: over}
                            ToolTip.visible: over.hovered && modelData.count > 0
                            ToolTip.text: root.backend.counted(qsTr("%1 : %2 partie(s), Blancs %3 %").arg(modelData.year).arg(modelData.count)
                                .arg(Math.round(100 * (modelData.white + modelData.draw / 2) / Math.max(1, modelData.count))))
                            Column {
                                anchors.bottom: tick.top; width: parent.width
                                Repeater {
                                    model: [{n: parent.parent.modelData.black, c: "#33302c"}, {n: parent.parent.modelData.draw, c: "#9d978a"},
                                            {n: parent.parent.modelData.white, c: "#f3efe4"}]
                                    Rectangle {
                                        required property var modelData
                                        width: parent.width; color: modelData.c
                                        height: Math.max(0, parent.parent.tall * modelData.n / Math.max(1, parent.parent.modelData.count))
                                    }
                                }
                            }
                            Rectangle {anchors.bottom: tick.top; width: parent.width; height: 1; color: root.p.line}
                            Label {
                                id: tick
                                anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
                                height: root.w(15)
                                font.pixelSize: Math.round(10 * root.p.textScale); color: root.p.muted
                                text: parent.index === 0 || parent.index === years.count - 1 || (parent.modelData.year % 10 === 0 && parent.index > 3 && parent.index < years.count - 4) ? parent.modelData.year : ""
                            }
                        }
                    }
                }

                Label {
                    Layout.fillWidth: true
                    Layout.topMargin: 8
                    visible: root.games.length > 0
                    text: root.online ? qsTr("Parties en vue · cliquez pour la rapatrier dans la bibliothèque")
                                      : qsTr("Parties modèles")
                    font.weight: Font.DemiBold
                    color: root.p.foreground
                }
                Repeater {
                    model: root.games
                    Label {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.topMargin: modelData.heading ? 30 * root.p.uiScale : 0
                        Label {
                            visible: !!parent.modelData.heading; anchors.bottom: parent.top; anchors.bottomMargin: 6
                            text: qsTr("Les premiers à l’avoir jouée"); font.weight: Font.DemiBold; color: root.p.foreground
                        }
                        // Le PGN note une date inconnue « ????.??.?? » ; un tiret se lit mieux.
                        readonly property string day: modelData.date && modelData.date.indexOf("?") < 0
                                                      ? modelData.date : "—"
                        // En ligne, le classement des deux joueurs dit à quel niveau la
                        // partie s'est jouée : c'est ce qui manque le plus à une liste de noms.
                        readonly property string elo: Number(modelData.whiteElo || 0) > 0
                                                      ? " (" + modelData.whiteElo + "/" + modelData.blackElo + ")"
                                                      : ""
                        text: (modelData.white || "?") + " — " + (modelData.black || "?") + elo + "   "
                              + (modelData.result || "*") + "   " + day
                              + (modelData.event ? "   " + modelData.event : "")
                        color: hover.hovered ? root.p.accent : root.p.foreground
                        elide: Text.ElideRight
                        HoverHandler {id: hover; cursorShape: Qt.PointingHandCursor}
                        GamePeek {gameId: root.online ? 0 : modelData.id; hovered: hover.hovered}
                        TapHandler {
                            onTapped: {
                                if (root.online)
                                    root.backend.importOnlineGame(String(modelData.id))
                                else
                                    root.backend.loadGame(modelData.id)
                                root.close()
                            }
                        }
                    }
                }
            }
        }

        Item {Layout.fillHeight: true; Layout.fillWidth: true; visible: root.total === 0}
        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                visible: root.online
                wrapMode: Text.WordWrap
                color: root.p.muted
                font.pixelSize: Math.round(11 * root.p.textScale)
                text: qsTr("Données de l’explorateur d’ouvertures de Lichess (CC0), interrogé en direct.")
            }
            Item {Layout.fillWidth: true; visible: !root.online}
            TButton {text: qsTr("Fermer"); onClicked: root.close()}
        }
    }
}

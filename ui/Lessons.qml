// SPDX-License-Identifier: AGPL-3.0-or-later
// Les leçons livrées avec le logiciel. À gauche la liste, à droite la leçon choisie ; sur un
// écran étroit, l'une puis l'autre.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken

TDialog {
    id: root
    required property var backend
    property var catalogue: ({games: [], endgames: []})
    property string chosen: ""
    readonly property var lesson: chosen && catalogue ? backend.lessonText(chosen) : ({})
    readonly property bool endgame: tabs.currentIndex === 1
    readonly property var rows: endgame ? catalogue.endgames : catalogue.games
    readonly property bool narrow: width < 640 * backend.preferences.uiScale
    readonly property int learned: rows.filter(l => done(l)).length
    title: qsTr("Leçons")
    width: Math.min(980, parent.width - 24); height: Math.min(720, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    function done(l) { return endgame ? l.wins > 0 : l.score >= 0 }
    function reload() { catalogue = backend.lessonCatalogue() }
    // La première leçon qui reste à faire, là où l'on s'était arrêté.
    function choose() {
        const next = rows.find(l => !done(l)) || rows[0]
        chosen = narrow || !next ? "" : next.id
        if (next) list.positionViewAtIndex(rows.indexOf(next), ListView.Center)
    }
    onOpened: { reload(); choose() }
    // Une leçon se lit ou s'écoute ; en mode enfant, elle se lit toute seule.
    readonly property bool child: backend.preferences.childMode
    function read() { backend.say([lesson.title, lesson.theme, lesson.intro].filter(t => !!t).join(". ")) }
    onChosenChanged: if (opened) { if (child && chosen) read(); else backend.say("") }
    onClosed: backend.say("")
    function stars(l) { const n = endgame ? Math.min(3, l.wins) : l.score >= 80 ? 3 : l.score >= 50 ? 2 : 1; return "★★★".slice(0, n) + "☆☆☆".slice(n) }
    Connections { target: root.backend; function onLessonsChanged() { root.reload() } }

    ColumnLayout {
        anchors.fill: parent; spacing: 10
        TabBar {
            id: tabs; objectName: "lessonTabs"; Layout.fillWidth: true
            visible: !(root.narrow && root.chosen)
            onCurrentIndexChanged: root.choose()
            TTabButton { text: qsTr("Parties commentées") }
            TTabButton { objectName: "endgameCourse"; text: qsTr("Parcours de finales") }
        }
        RowLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 18
            ColumnLayout {
                visible: !(root.narrow && root.chosen)
                Layout.fillWidth: root.narrow; Layout.preferredWidth: root.narrow ? -1 : root.availableWidth * .4
                Layout.maximumWidth: root.narrow ? Infinity : root.availableWidth * .4
                Layout.fillHeight: true; spacing: 6
                Label {
                    objectName: "lessonProgress"; Layout.fillWidth: true; color: palette.placeholderText; elide: Text.ElideRight
                    text: controller.counted(qsTr("%1 leçon(s) faite(s) sur %2").arg(root.learned).arg(root.rows.length))
                }
                ListView {
                    id: list; objectName: "lessonList"
                    Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                    model: root.rows
                    ScrollBar.vertical: ScrollBar {}
                    section.property: root.endgame ? "modelData.part" : ""
                    section.delegate: Label {
                        required property string section
                        width: ListView.view.width; topPadding: 12; bottomPadding: 4; text: section
                        font.weight: Font.DemiBold; color: palette.placeholderText; elide: Text.ElideRight
                    }
                    delegate: ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                        id: row
                        required property var modelData
                        required property int index
                        objectName: "lesson" + index
                        width: list.width - 10
                        highlighted: root.chosen === modelData.id
                        onClicked: root.chosen = modelData.id
                        background: Rectangle {
                            color: row.highlighted ? palette.alternateBase : row.hovered ? Qt.alpha(palette.alternateBase, .5) : "transparent"
                            Rectangle { width: 2; height: parent.height; color: palette.highlight; visible: row.highlighted }
                        }
                        contentItem: RowLayout {
                            spacing: 8
                            Label {
                                Layout.fillWidth: true; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
                                text: (row.index + 1) + ". " + row.modelData.title
                            }
                            Label {
                                visible: root.done(row.modelData); color: palette.placeholderText
                                text: root.child ? root.stars(row.modelData) : root.endgame ? "✓" : row.modelData.score + " %"
                            }
                        }
                    }
                }
            }
            ScrollView {
                id: page
                visible: !root.narrow || !!root.chosen
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth
                ColumnLayout {
                    width: page.availableWidth - 8; spacing: 10; visible: !!root.lesson.id
                    TButton { visible: root.narrow; text: qsTr("Toutes les leçons"); onClicked: root.chosen = "" }
                    Label {
                        objectName: "lessonTitle"; Layout.fillWidth: true; wrapMode: Text.WordWrap
                        text: root.lesson.title || ""; font.weight: Font.DemiBold
                        font.pixelSize: Math.round(19 * root.backend.preferences.fontScale * root.backend.preferences.uiScale)
                    }
                    Label {
                        Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                        text: root.lesson.players || ((root.lesson.white ? qsTr("Vous avez les Blancs") : qsTr("Vous avez les Noirs"))
                              + " · " + (root.lesson.goal === "win" ? qsTr("à gagner") : qsTr("à tenir nulle")))
                    }
                    Label { visible: !!root.lesson.theme; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.lesson.theme || ""; font.italic: true }
                    MiniBoard {
                        visible: !!root.lesson.fen
                        Layout.preferredWidth: Math.min(300 * root.backend.preferences.uiScale, page.availableWidth - 8); Layout.preferredHeight: width
                        fen: root.lesson.fen || "8/8/8/8/8/8/8/8 w - - 0 1"
                        flipped: root.lesson.white === false
                    }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.lesson.intro || ""; lineHeight: 1.15 }
                    Flow {
                        Layout.fillWidth: true; spacing: 8
                        TButton {
                            objectName: "lessonStart"; accent: true
                            readonly property bool canPlay: !root.endgame || !!root.backend.preferences.enginePath
                            enabled: canPlay && !root.backend.busy
                            text: root.endgame ? qsTr("Jouer contre le moteur") : qsTr("Chercher les coups")
                            onClicked: { const id = root.chosen; root.close(); root.endgame ? root.backend.playLesson(id) : root.backend.openLesson(id, true) }
                        }
                        TButton { objectName: "lessonListen"; glyph: "sound"; text: qsTr("Écouter"); onClicked: root.read() }
                        TButton {
                            objectName: "lessonRead"; enabled: !root.backend.busy
                            text: root.endgame ? qsTr("Voir la solution") : qsTr("Lire la partie")
                            onClicked: { const id = root.chosen; root.close(); root.backend.openLesson(id, false) }
                        }
                    }
                    Label {
                        visible: root.endgame && !root.backend.preferences.enginePath
                        Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                        text: qsTr("Ces exercices se jouent contre un moteur : installez-en un dans les réglages.")
                    }
                    Label {
                        visible: !root.endgame; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                        text: qsTr("%1 questions, aux moments critiques. Les commentaires des coups restent dans leur édition anglaise.").arg(root.lesson.questions || 0)
                    }
                    // Ce qu'il faut retenir dévoile la solution : à qui le demande.
                    TButton { id: reveal; objectName: "lessonSummary"; checkable: true; text: checked ? qsTr("Masquer le bilan") : qsTr("Ce qu’il faut retenir")
                        Connections { target: root; function onChosenChanged() { reveal.checked = false; page.ScrollBar.vertical.position = 0 } } }
                    Label { visible: reveal.checked; Layout.fillWidth: true; wrapMode: Text.WordWrap; text: root.lesson.summary || ""; lineHeight: 1.15 }
                    Label {
                        Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; textFormat: Text.StyledText
                        linkColor: palette.link; onLinkActivated: link => Qt.openUrlExternally(link)
                        text: root.lesson.url ? '<a href="' + root.lesson.url + '">' + root.lesson.source + '</a>' : (root.lesson.source || "")
                    }
                }
            }
        }
    }
}

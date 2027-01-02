// SPDX-License-Identifier: AGPL-3.0-or-later
// « Mon parcours » : ce qu'on doit savoir à son niveau, avec la date où c'est acquis ; une
// semaine type ; ses propres cours ; et la pause des révisions.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    signal tool(string name) // « endgames », « lessons », « puzzles », « mates », « mind »…
    readonly property var p: backend.preferences
    readonly property var path: backend.path
    property var results: ({})
    property int learned: 0
    property var guessed: ({})
    property int spent: 0
    readonly property int level: path.level >= 0 ? path.level : !guessed.elo ? 0 : guessed.elo < 1100 ? 0 : guessed.elo < 1450 ? 1 : guessed.elo < 1850 ? 2 : 3
    readonly property var levels: [qsTr("Débutant"), qsTr("Vers 1200"), qsTr("Vers 1600"), qsTr("Vers 2000")]
    readonly property var endgameNames: ({
        kq: qsTr("Roi et dame contre roi"), kr: qsTr("Roi et tour contre roi"), square: qsTr("Pion : la règle du carré"), p6: qsTr("Pion : le roi devant, en sixième"),
        opp: qsTr("Pion : tenir l’opposition"), wrongb: qsTr("Fou de la mauvaise couleur"), qpb: qsTr("Dame contre pion b en septième"), lucena: qsTr("Tour : la position de Lucena"),
        philidor: qsTr("Tour : la défense Philidor"), kbb: qsTr("Deux fous contre roi"), reti: qsTr("La manœuvre de Réti"), rb: qsTr("Tour contre fou : le bon coin"),
        kbn: qsTr("Fou et cavalier contre roi"), qr: qsTr("Dame contre tour"), saavedra: qsTr("L’étude de Saavedra")})
    // Par niveau : finales à gagner une fois, leçons à lire, compétences à cocher, semaine type.
    readonly property var steps: [
        {endgames: ["kq", "kr", "square", "p6", "opp"], lessons: 5, skills: [
            ["hang", qsTr("Regarder, avant chaque coup, si une pièce est en prise"), "puzzles"], ["mate1", qsTr("Voir les mats en un coup"), "mates"],
            ["develop", qsTr("Sortir ses pièces et roquer avant d’attaquer"), "lessons"], ["notation", qsTr("Lire et noter une partie"), "coordinates"]],
         week: [["puzzles", 40, qsTr("Puzzles faciles, sans chronomètre")], ["endgames", 20, qsTr("Une finale de base, jusqu’à la réussir")], ["play", 60, qsTr("Deux parties lentes")], ["review", 20, qsTr("Leur bilan, en cherchant la première faute")]]},
        {endgames: ["qpb", "wrongb", "lucena", "philidor"], lessons: 12, skills: [
            ["fork", qsTr("Reconnaître fourchettes, clouages et enfilades"), "puzzles"], ["three", qsTr("Calculer trois demi-coups sans bouger les pièces"), "mind"],
            ["repertoire", qsTr("Avoir une réponse prête à 1.e4 et à 1.d4"), "repertoires"], ["clock", qsTr("Garder du temps pour la fin de la partie"), "mind"], ["matePatterns", qsTr("Connaître les mats types"), "mates"]],
         week: [["puzzles", 60, qsTr("Puzzles du thème qui vous échappe")], ["repertoires", 30, qsTr("Apprendre une ligne, réviser les autres")], ["endgames", 20, qsTr("Lucena et Philidor contre le moteur")], ["play", 90, qsTr("Une partie lente et deux rapides")], ["review", 30, qsTr("Le bilan de chacune")]]},
        {endgames: ["kbb", "reti", "rb"], lessons: 25, skills: [
            ["isolani", qsTr("Jouer avec et contre le pion isolé"), "formations"], ["convert", qsTr("Gagner avec un pion de plus"), "endgames"], ["plan", qsTr("Trouver un plan en position calme"), "mind"],
            ["five", qsTr("Calculer cinq demi-coups et comparer deux coups candidats"), "stoyko"], ["prepare", qsTr("Préparer une partie contre un adversaire connu"), "opponentPrep"]],
         week: [["stoyko", 60, qsTr("Calcul : écrire ses variantes, puis les vérifier")], ["repertoires", 40, qsTr("Un répertoire complet, révisé chaque jour")], ["lessons", 40, qsTr("Une partie commentée, en devinant les coups")], ["endgames", 30, qsTr("Positions à gagner, palier 3")], ["play", 90, qsTr("Une partie lente")], ["review", 40, qsTr("Son analyse sans moteur, puis avec")]]},
        {endgames: ["kbn", "qr", "saavedra"], lessons: 40, skills: [
            ["formations", qsTr("Connaître les plans des structures de ses ouvertures"), "formations"], ["hold", qsTr("Tenir une position inférieure"), "endgames"], ["exchange", qsTr("Juger un sacrifice de qualité"), "endgames"],
            ["novelty", qsTr("Chercher ses propres idées dans l’ouverture"), "repertoires"], ["blind", qsTr("Suivre une partie entière de tête"), "mind"]],
         week: [["stoyko", 90, qsTr("Calcul difficile, sans limite de temps")], ["formations", 40, qsTr("Une structure de vos ouvertures, parties de maîtres à l’appui")], ["endgames", 60, qsTr("Scénarios et positions à gagner, paliers 4 et 5")], ["repertoires", 60, qsTr("Examiner et compléter le répertoire")], ["play", 120, qsTr("Une vraie partie lente")], ["review", 60, qsTr("Son analyse complète")]]}]
    readonly property var now: steps[level]
    readonly property int reached: now.endgames.filter(k => (results[k] || {}).wins).length + now.skills.filter(s => path.marks[s[0]]).length + (learned >= now.lessons ? 1 : 0)
    readonly property int total: now.endgames.length + now.skills.length + 1
    PuzzleThemes { id: themes }
    readonly property var courses: backend.courses
    readonly property var course: courses[picked.currentIndex] || null
    title: qsTr("Mon parcours")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(760, parent.width - 24); height: Math.min(700, parent.height - 24)
    onAboutToShow: {
        results = backend.endgameResults()
        learned = backend.lessonCatalogue().games.filter(l => l.score >= 0).length
        if (path.level < 0) guessed = backend.reviewedLevel(0)
        const week = backend.workWeeks(1)
        spent = week.length ? Math.round(week[week.length - 1].seconds / 60) : 0
    }
    function day(iso) { return iso ? new Date(iso + "T12:00").toLocaleDateString(Qt.locale(), Locale.ShortFormat) : "" }
    function go(name) { close(); tool(name) }

    // Une ligne à acquérir : la coche, le texte, la date, et ce qui y mène.
    // Sans mise en page : elle gardait la hauteur d'un texte mesuré avant d'avoir sa largeur, et
    // les lignes se recouvraient.
    component Goal: Item {
        id: goal
        property string name
        property string when: ""
        property bool reached: false
        property bool free: false // se coche à la main
        property string place: ""
        signal ticked()
        width: parent ? parent.width : 0
        height: Math.max(what.implicitHeight, work.implicitHeight)
        TCheckBox { id: tick; anchors.verticalCenter: parent.verticalCenter; enabled: goal.free; checked: goal.reached; Accessible.name: goal.name; onClicked: goal.ticked() }
        Label { id: what; x: tick.width + 6; width: parent.width - x - (day.visible ? day.width + 12 : 0) - (work.visible ? work.width + 12 : 0); anchors.verticalCenter: parent.verticalCenter; text: goal.name; wrapMode: Text.WordWrap; color: goal.reached ? root.p.muted : palette.windowText }
        Label { id: day; anchors.verticalCenter: parent.verticalCenter; anchors.right: work.visible ? work.left : parent.right; anchors.rightMargin: work.visible ? 12 : 0; text: goal.when; visible: text !== ""; color: root.p.muted }
        TButton { id: work; anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; visible: goal.place !== "" && !goal.reached; text: qsTr("Travailler"); Accessible.name: text + " : " + goal.name; onClicked: root.go(goal.place) }
    }

    ColumnLayout {
        anchors.fill: parent; spacing: 12
        TTabBar {
            id: tabs; objectName: "pathTabs"; Layout.fillWidth: true
            TTabButton { text: qsTr("Mon niveau") }
            TTabButton { text: qsTr("Semaine type") }
            TTabButton { objectName: "coursesTab"; text: qsTr("Mes cours") }
            TTabButton { objectName: "pauseTab"; text: qsTr("Pause") }
        }
        RowLayout {
            Layout.fillWidth: true; visible: tabs.currentIndex < 2; spacing: 10
            TComboBox { objectName: "pathLevel"; Layout.preferredWidth: 180 * root.p.uiScale; model: root.levels; currentIndex: root.level; onActivated: i => root.backend.setPathLevel(i); Accessible.name: qsTr("Niveau") }
            Label {
                objectName: "pathProgress"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                text: tabs.currentIndex ? (root.p.workGoal ? qsTr("%1 min faites cette semaine, sur %2 visées").arg(root.spent).arg(root.p.workGoal) : qsTr("%1 min faites cette semaine").arg(root.spent))
                    : qsTr("%1 acquis sur %2").arg(root.reached).arg(root.total)
            }
        }
        ScrollView {
            id: levelPage; visible: tabs.currentIndex === 0
            Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
            Column {
                width: levelPage.availableWidth - 8; spacing: 8
                Label { text: qsTr("Finales à gagner au moins une fois"); font.weight: Font.DemiBold }
                Repeater {
                    model: root.now.endgames.length
                    Goal {
                        required property int index
                        readonly property string key: root.now.endgames[index] || ""
                        readonly property var result: root.results[key] || ({})
                        name: root.endgameNames[key] || ""; reached: (result.wins || 0) > 0; when: root.day(result.first); place: "endgames"
                    }
                }
                Label { text: qsTr("Leçons"); font.weight: Font.DemiBold; topPadding: 8 }
                Goal { name: controller.counted(qsTr("%1 partie(s) commentée(s) lue(s) sur %2").arg(root.learned).arg(root.now.lessons)); reached: root.learned >= root.now.lessons; place: "lessons" }
                Label { text: qsTr("Ce que vous savez faire"); font.weight: Font.DemiBold; topPadding: 8 }
                Repeater {
                    model: root.now.skills.length
                    Goal {
                        required property int index
                        readonly property var skill: root.now.skills[index] || ["", "", ""]
                        objectName: "skill" + index
                        name: skill[1]; free: true; reached: !!root.path.marks[skill[0]]; when: root.day(root.path.marks[skill[0]]); place: skill[2]
                        onTicked: root.backend.tickPath(skill[0])
                    }
                }
            }
        }
        ScrollView {
            id: weekPage; visible: tabs.currentIndex === 1
            Layout.fillWidth: true; Layout.fillHeight: true; contentWidth: availableWidth; clip: true
            ColumnLayout {
                width: weekPage.availableWidth - 8; spacing: 8
                Rows {
                    model: root.now.week.length
                    RowLayout {
                        id: work
                        required property int index
                        readonly property var row: root.now.week[index] || ["", 0, ""]
                        Layout.fillWidth: true; spacing: 12
                        Label { text: qsTr("%1 min").arg(work.row[1]); font.weight: Font.DemiBold; Layout.preferredWidth: 64 * root.p.textScale }
                        Label { text: work.row[2]; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        TButton { text: qsTr("Ouvrir"); Accessible.name: text + " : " + work.row[2]; onClicked: root.go(work.row[0]) }
                    }
                }
                Label {
                    Layout.fillWidth: true; Layout.topMargin: 8; wrapMode: Text.WordWrap; color: root.p.muted
                    text: qsTr("Une base à adapter : le plan de la semaine répartit le travail selon vos jours libres et vos parties.")
                }
                Flow {
                    Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                    TButton { text: qsTr("Plan de la semaine…"); onClicked: root.go("week") }
                    TButton { text: qsTr("En faire mon objectif"); onClicked: root.backend.setPreference("workGoal", root.now.week.reduce((sum, w) => sum + w[1], 0)) }
                }
            }
        }
        ColumnLayout {
            visible: tabs.currentIndex === 2; spacing: 10
            Layout.fillWidth: true; Layout.fillHeight: true
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                TComboBox { id: picked; objectName: "coursePicker"; visible: root.courses.length > 0; width: 220 * root.p.uiScale; model: root.courses.map(c => c.name); Accessible.name: qsTr("Cours") }
                TTextField { id: courseName; objectName: "courseName"; width: 200 * root.p.uiScale; placeholderText: qsTr("Nom d’un nouveau cours"); onAccepted: create.clicked() }
                TButton {
                    id: create; objectName: "createCourse"; text: qsTr("Créer"); enabled: courseName.text.trim() !== ""
                    onClicked: { root.backend.saveCourse(-1, courseName.text); courseName.clear(); picked.currentIndex = root.courses.length - 1 }
                }
                TButton {
                    objectName: "courseFromMistakes"; text: qsTr("Créer depuis mes fautes")
                    ToolTip.visible: hovered; ToolTip.text: qsTr("Une étape par thème que vous manquez le plus, avec les positions de vos propres parties.")
                    onClicked: {
                        const weak = (root.backend.puzzles.mistakes || []).filter(m => m.left > 0).sort((a, b) => b.left - a.left).slice(0, 12)
                        root.backend.courseFromMistakes(qsTr("Mes fautes"), weak.map(m => ({tag: m.tag, title: controller.counted(qsTr("%1 : %2 position(s)").arg(themes.label(m.tag)).arg(m.left))})))
                        picked.currentIndex = root.courses.length - 1
                    }
                }
                TButton { visible: !!root.course; text: qsTr("Supprimer ce cours"); onClicked: removeCourse.open() }
            }
            Flow {
                visible: !!root.course
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
                TButton { objectName: "addGameStep"; accent: true; text: qsTr("Ajouter la partie affichée"); onClicked: root.backend.addCourseStep(picked.currentIndex, root.backend.courseCandidate(false)) }
                TButton { text: qsTr("Ajouter la page du livre ouvert"); onClicked: root.backend.addCourseStep(picked.currentIndex, root.backend.courseCandidate(true)) }
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                text: root.course && root.course.steps.length ? controller.counted(qsTr("%1 étape(s) faite(s) sur %2").arg(root.course.steps.filter(s => s.done).length).arg(root.course.steps.length))
                    : qsTr("Un cours enchaîne vos chapitres d’étude, vos parties et vos livres, dans l’ordre que vous choisissez.")
            }
            ListView {
                id: stepList; objectName: "courseSteps"
                Layout.fillWidth: true; Layout.fillHeight: true; clip: true; spacing: 4
                model: root.course ? root.course.steps : []
                ScrollBar.vertical: ScrollBar {}
                delegate: RowLayout {
                    id: stepRow
                    required property var modelData
                    required property int index
                    width: stepList.width - 10; spacing: 8
                    TCheckBox { checked: stepRow.modelData.done; Accessible.name: qsTr("Étape faite"); onClicked: root.backend.changeCourseStep(picked.currentIndex, stepRow.index, "done") }
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: stepRow.modelData.kind === "book" ? qsTr("%1, page %2").arg(stepRow.modelData.title).arg(stepRow.modelData.page + 1) : stepRow.modelData.title }
                    TButton { text: qsTr("Ouvrir"); Accessible.name: text + " : " + stepRow.modelData.title; onClicked: { const where = root.backend.openCourseStep(picked.currentIndex, stepRow.index); if (where) root.close(); if (where === "book") root.tool("book") } }
                    TButton { text: "↑"; enabled: stepRow.index > 0; Accessible.name: qsTr("Monter"); onClicked: root.backend.changeCourseStep(picked.currentIndex, stepRow.index, "up") }
                    TButton { text: "×"; Accessible.name: qsTr("Retirer"); onClicked: root.backend.changeCourseStep(picked.currentIndex, stepRow.index, "remove") }
                }
            }
        }
        ColumnLayout {
            visible: tabs.currentIndex === 3; spacing: 12
            Layout.fillWidth: true; Layout.fillHeight: true
            readonly property var pause: root.backend.reviewPause
            Label {
                objectName: "pauseState"
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: parent.pause.active ? controller.counted(qsTr("Les révisions reprennent dans %1 jour(s), le %2.").arg(parent.pause.left).arg(root.day(parent.pause.until)))
                    : qsTr("Vacances, examens, tournoi : cartes et répertoires attendent votre retour. Le retard s’étale alors sur plusieurs jours, vingt révisions par jour, au lieu de tomber d’un coup.")
            }
            RowLayout {
                visible: !parent.pause.active; spacing: 10
                Label { text: qsTr("Jours de pause") }
                TSpinBox { id: pauseDays; from: 1; to: 120; value: 7; editable: true; Accessible.name: qsTr("Jours de pause") }
                TButton { objectName: "startPause"; accent: true; text: qsTr("Mettre en pause"); onClicked: root.backend.pauseReviews(pauseDays.value) }
            }
            TButton { objectName: "endPause"; visible: parent.pause.active; text: qsTr("Reprendre dès aujourd’hui"); onClicked: root.backend.pauseReviews(0) }
            Item { Layout.fillHeight: true }
        }
    }
    TDialog {
        id: removeCourse
        title: qsTr("Supprimer ce cours ?"); anchors.centerIn: parent; modal: true; standardButtons: Dialog.Yes | Dialog.No
        width: Math.min(360, parent.width - 32)
        ColumnLayout { anchors.fill: parent; Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: qsTr("Les parties et les livres restent à leur place.") } }
        onAccepted: { root.backend.saveCourse(picked.currentIndex, ""); picked.currentIndex = 0 }
    }
}

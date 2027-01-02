// SPDX-License-Identifier: AGPL-3.0-or-later
// L'entraîneur et ses élèves : on compose un devoir, on envoie le fichier, on relit les réponses.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    required property var backend
    PuzzleThemes { id: puzzleThemes }
    readonly property var themes: puzzleThemes.list.filter(t => t.tag)
    readonly property var p: backend.preferences
    readonly property var students: backend.students
    property real chosen: 0
    readonly property var student: students.find(s => s.id === chosen) || null
    readonly property var given: chosen && students ? backend.studentHomework(chosen) : []
    property var items: []
    property string problem: ""
    readonly property bool narrow: width < 620
    title: qsTr("Mes élèves")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(860, parent.width - 32); height: Math.min(680, parent.height - 32)
    onOpened: if (!student && students.length) chosen = students[0].id
    function show(id) { open(); chosen = id }
    function score(work) { const a = work.answers.answers || []; return a.filter(x => x.ok).length + "/" + (work.content.items || []).length }

    GridLayout {
        anchors.fill: parent; columns: root.narrow ? 1 : 2; columnSpacing: 18; rowSpacing: 10
        ColumnLayout {
            Layout.preferredWidth: 220 * root.p.textScale; Layout.fillWidth: root.narrow; Layout.maximumWidth: root.narrow ? -1 : 240 * root.p.textScale
            Layout.fillHeight: !root.narrow; Layout.alignment: Qt.AlignTop; spacing: 6
            ListView {
                objectName: "studentList"; Layout.fillWidth: true; Layout.fillHeight: !root.narrow
                Layout.preferredHeight: root.narrow ? Math.min(contentHeight, 130) : 0
                clip: true; model: root.students; ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    required property var modelData
                    width: ListView.view.width; highlighted: modelData.id === root.chosen
                    text: modelData.name + (modelData.elo ? " · " + modelData.elo : ""); onClicked: root.chosen = modelData.id
                }
            }
            RowLayout {
                TTextField { id: name; objectName: "studentName"; Layout.fillWidth: true; placeholderText: qsTr("Nouvel élève"); onAccepted: add.clicked() }
                TSpinBox { id: elo; Accessible.name: qsTr("Elo"); from: 0; to: 3500; stepSize: 50; value: 1200; editable: true }
            }
            TButton {
                id: add; objectName: "addStudent"; text: qsTr("Ajouter"); Layout.fillWidth: true; enabled: name.text.trim() !== ""
                onClicked: {
                    root.problem = root.backend.saveStudent({name: name.text, elo: elo.value})
                    if (!root.problem) { root.chosen = Math.max(...root.students.map(s => s.id)); name.text = "" }
                }
            }
        }
        ScrollView {
            id: side; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ColumnLayout {
                width: side.availableWidth - 10; spacing: 10
                Label { visible: !root.student; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                        text: qsTr("Ajoutez un élève, composez un devoir, puis envoyez-lui le fichier comme vous voulez. Il le fait dans Trait64 et vous renvoie ses réponses : ouvrez ce fichier ici.") }
                RowLayout {
                    visible: !!root.student; Layout.fillWidth: true
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; font.weight: Font.DemiBold; font.pixelSize: Math.round(17 * root.p.textScale); text: root.student ? root.student.name : "" }
                    TButton { text: qsTr("Retirer l’élève"); flat: true; onClicked: confirm.open() }
                }
                Label { visible: !!root.student; text: qsTr("Nouveau devoir"); font.weight: Font.DemiBold }
                Flow {
                    visible: !!root.student; Layout.fillWidth: true; spacing: 8
                    TTextField { id: heading; objectName: "homeworkTitle"; width: Math.min(260, parent.width); placeholderText: qsTr("Titre du devoir") }
                    TTextField { id: due; width: 150; placeholderText: qsTr("Pour le (AAAA-MM-JJ)"); inputMethodHints: Qt.ImhDate }
                }
                Flow {
                    visible: !!root.student; Layout.fillWidth: true; spacing: 8
                    TComboBox { id: theme; width: 200 * root.p.uiScale; model: [qsTr("Tous les thèmes")].concat(root.themes.map(t => t.label)) }
                    TSpinBox { id: count; Accessible.name: qsTr("Nombre de puzzles"); from: 1; to: 30; value: 6 }
                    TButton {
                        objectName: "homeworkPuzzles"; text: qsTr("Ajouter des puzzles")
                        onClicked: {
                            const more = root.backend.homeworkPuzzles(theme.currentIndex ? root.themes[theme.currentIndex - 1].tag : "", count.value, root.student.elo)
                            root.problem = more.length ? "" : qsTr("Aucun puzzle de ce thème à ce niveau.")
                            root.items = root.items.concat(more)
                        }
                    }
                    TButton { objectName: "homeworkPosition"; text: qsTr("Ajouter la position de l’échiquier"); onClicked: root.items = root.items.concat([root.backend.homeworkPosition()])
                              ToolTip.visible: hovered; ToolTip.text: qsTr("La suite principale de l’étude sert de solution. Sans suite, l’élève répond librement.") }
                }
                Flow {
                    visible: root.items.length > 0; Layout.fillWidth: true; spacing: 10
                    Repeater {
                        model: root.items
                        Column {
                            id: card
                            required property var modelData
                            required property int index
                            spacing: 4
                            MiniBoard { width: 120; fen: card.modelData.fen; flipped: fen.split(" ")[1] === "b" }
                            TTextField { width: 120; placeholderText: qsTr("Consigne"); text: card.modelData.text
                                         onEditingFinished: { const next = root.items.slice(); next[card.index] = Object.assign({}, card.modelData, {text: text}); root.items = next } }
                            TButton { text: qsTr("Retirer"); flat: true; width: 120; onClicked: root.items = root.items.filter((x, i) => i !== card.index) }
                        }
                    }
                }
                TButton { objectName: "giveHomework"; visible: root.items.length > 0; accent: true; text: qsTr("Enregistrer le devoir…"); enabled: heading.text.trim() !== ""; onClicked: saving.open() }
                TButton { objectName: "printLesson"; visible: root.items.length > 0; text: qsTr("Fiche de séance à imprimer…"); onClicked: lesson.open() }
                Label { visible: root.problem !== ""; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.bad; text: root.problem }
                RowLayout {
                    visible: !!root.student; Layout.fillWidth: true; Layout.topMargin: 8
                    Label { Layout.fillWidth: true; text: qsTr("Devoirs donnés"); font.weight: Font.DemiBold }
                    TButton { text: qsTr("Ouvrir des réponses…"); onClicked: answers.open() }
                }
                Label { visible: !!root.student && !root.given.length; color: palette.placeholderText; text: qsTr("Aucun pour l’instant.") }
                Rows {
                    model: root.given
                    ColumnLayout {
                        id: work
                        required property var modelData
                        property bool open: false
                        Layout.fillWidth: true; spacing: 4
                        RowLayout {
                            Layout.fillWidth: true; spacing: 8
                            Label { Layout.fillWidth: true; elide: Text.ElideRight; text: work.modelData.title }
                            Label { color: work.modelData.returned ? root.p.good : palette.placeholderText
                                    text: work.modelData.returned ? qsTr("rendu · %1").arg(root.score(work.modelData)) : work.modelData.due ? qsTr("pour le %1").arg(work.modelData.due) : qsTr("en attente") }
                            TButton { visible: !!work.modelData.returned; text: work.open ? qsTr("Replier") : qsTr("Lire"); onClicked: work.open = !work.open }
                            TButton { text: "×"; flat: true; Accessible.name: qsTr("Supprimer le devoir"); onClicked: root.backend.removeHomework(work.modelData.id) }
                        }
                        Flow {
                            visible: work.open; Layout.fillWidth: true; spacing: 10
                            Repeater {
                                model: work.open ? work.modelData.content.items : []
                                Column {
                                    id: answer
                                    required property var modelData
                                    required property int index
                                    readonly property var given: (work.modelData.answers.answers || [])[index] || ({})
                                    width: 130; spacing: 2
                                    MiniBoard { width: 120; fen: answer.modelData.fen; flipped: fen.split(" ")[1] === "b"; arrow: (answer.given.moves || "").split(" ")[0] }
                                    Label { width: 120; elide: Text.ElideRight; color: answer.given.ok ? root.p.good : root.p.bad
                                            text: (answer.given.ok ? "✓ " : "✗ ") + (answer.given.moves || "–") + (answer.given.seconds ? " · " + qsTr("%1 s").arg(answer.given.seconds) : "") }
                                    Label { width: 120; visible: text !== ""; wrapMode: Text.WordWrap; textFormat: Text.PlainText; text: answer.given.text || "" }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    TDialog {
        id: lesson; objectName: "lessonDialog"; parent: Overlay.overlay; anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
        title: qsTr("Fiche de séance"); width: Math.min(420, parent.width - 24)
        ColumnLayout {
            width: parent.width; spacing: 10
            TTextField { id: lessonTitle; Layout.fillWidth: true; placeholderText: qsTr("Titre de la séance"); text: heading.text }
            TTextArea { id: lessonGoal; Layout.fillWidth: true; Layout.minimumHeight: 70; wrapMode: TextArea.Wrap; placeholderText: qsTr("Ce que les élèves doivent retenir") }
            RowLayout { Label { text: qsTr("Durée (minutes)") } TSpinBox { id: lessonMinutes; from: 5; to: 600; stepSize: 5; value: 60; Accessible.name: qsTr("Durée (minutes)") } }
            TCheckBox { id: lessonSolutions; text: qsTr("Ajouter les solutions sur une page à part"); checked: true }
            TButton { accent: true; text: qsTr("Créer le PDF…"); onClicked: lessonFile.open() }
        }
    }
    Native.FileDialog {
        id: lessonFile; title: qsTr("Enregistrer la fiche"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "pdf"; nameFilters: ["PDF (*.pdf)"]
        onAccepted: { root.backend.exportLesson(selectedFile.toString(), {title: lessonTitle.text, goal: lessonGoal.text, minutes: lessonMinutes.value, solutions: lessonSolutions.checked, items: root.items}); lesson.close() }
    }
    Native.FileDialog { id: saving; title: qsTr("Enregistrer le devoir"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "t64d"; nameFilters: [qsTr("Devoir Trait64 (*.t64d)")]
        onAccepted: { root.problem = root.backend.giveHomework(root.chosen, heading.text, due.text.trim(), root.items, selectedFile.toString()); if (!root.problem) { root.items = []; heading.text = "" } } }
    Native.FileDialog { id: answers; title: qsTr("Ouvrir des réponses"); nameFilters: [qsTr("Devoir Trait64 (*.t64d)")]; onAccepted: root.backend.openHomework(selectedFile.toString()) }
    TDialog { id: confirm; anchors.centerIn: parent; modal: true; width: Math.min(420, parent.width - 32); title: qsTr("Retirer l’élève"); standardButtons: Dialog.Cancel | Dialog.Ok
        contentItem: Label { wrapMode: Text.WordWrap; text: root.student ? qsTr("%1 et ses devoirs seront effacés de cet ordinateur.").arg(root.student.name) : "" }
        onAccepted: { root.backend.removeStudent(root.chosen); root.chosen = root.students.length ? root.students[0].id : 0 } }
}

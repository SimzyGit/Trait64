// SPDX-License-Identifier: AGPL-3.0-or-later
// Le devoir reçu d'un entraîneur : une position après l'autre, puis le fichier à lui renvoyer.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native
TDialog {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    readonly property var works: backend.homeworkTodo
    property int current: 0
    readonly property var work: works[current] || null
    readonly property var items: work ? work.items : []
    readonly property var answers: work ? work.answers : []
    property int item: 0
    readonly property var task: items[item] || null
    readonly property var answer: (answers[item] || {}).done ? answers[item] : null
    property string fen: ""
    property string last: ""
    property string from: ""
    property var played: []
    property var targets: []
    property real began: 0
    readonly property bool narrow: width < 620
    readonly property int finished: answers.filter(a => a && a.done).length
    title: qsTr("Mes devoirs")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(820, parent.width - 32); height: Math.min(640, parent.height - 32)
    function show(index) { open(); current = index; go(Math.max(0, items.findIndex((x, i) => !(answers[i] || {}).done))) }
    function go(index) { item = Math.max(0, Math.min(items.length - 1, index)); from = ""; last = ""; played = []; targets = []; note.text = ""; fen = task ? task.fen : ""; began = Date.now() }
    onOpened: if (!fen && work) go(0)
    onCurrentChanged: go(0)
    function pick(square) {
        if (answer || !task) return
        const found = targets.filter(m => m.slice(0, 4) === from + square)
        if (from && found.length) return send(found.find(m => m[4] === "q") || found[0])
        targets = backend.homeworkTargets(fen, square); from = targets.length ? square : ""
    }
    function send(uci) {
        const step = played.length * 2, result = backend.homeworkMove(fen, task.solution, step, uci)
        from = ""; targets = []
        if (!result.fen) return
        played = played.concat([uci]); fen = result.fen; last = result.last
        // Sans solution, l'élève joue ce qu'il veut et rend quand il est prêt.
        if (result.done && task.solution) finish(result.ok)
    }
    function finish(ok) { backend.answerHomework(work.uuid, item, {done: true, ok: ok, moves: played.join(" "), text: note.text.trim(), seconds: Math.round((Date.now() - began) / 1000)}) }

    Label { visible: !root.works.length; anchors.centerIn: parent; width: Math.min(parent.width, 420); wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter; color: palette.placeholderText
            text: qsTr("Aucun devoir. Ouvrez le fichier que votre entraîneur vous a envoyé.") }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        RowLayout {
            Layout.fillWidth: true; spacing: 8
            TComboBox { objectName: "homeworkChoice"; visible: root.works.length > 0; Layout.fillWidth: true; model: root.works.map(w => w.title); currentIndex: root.current; onActivated: root.current = currentIndex }
            Item { visible: !root.works.length; Layout.fillWidth: true }
            TButton { Layout.minimumWidth: implicitWidth; text: qsTr("Ouvrir un devoir…"); onClicked: opening.open() }
            TButton { visible: !!root.work; text: qsTr("Retirer"); flat: true; onClicked: { root.backend.dropHomework(root.work.uuid); root.current = 0; root.go(0) } }
        }
        GridLayout {
            visible: !!root.task; Layout.fillWidth: true; Layout.fillHeight: true; columns: root.narrow ? 1 : 2; columnSpacing: 18; rowSpacing: 10
            MiniBoard {
                objectName: "homeworkBoard"; Layout.preferredWidth: root.narrow ? Math.min(root.availableWidth, root.availableHeight * .5) : Math.min(400, root.availableHeight - 60); Layout.preferredHeight: Layout.preferredWidth; Layout.alignment: Qt.AlignTop
                interactive: !root.answer; fen: root.answer ? root.task.fen : root.fen; lastMove: root.answer ? "" : root.last; flipped: !!root.task && root.task.fen.split(" ")[1] === "b"
                marks: { const m = {}; if (root.from) m[root.from] = "#4289cc"; for (const t of root.targets) m[t.slice(2, 4)] = "#7aa05a"; return m }
                arrow: root.answer ? root.task.solution.split(" ")[0] || "" : ""
                onSquareClicked: square => root.pick(square)
            }
            ColumnLayout {
                Layout.fillWidth: true; Layout.alignment: Qt.AlignTop; spacing: 10
                Label { font.weight: Font.DemiBold; text: qsTr("Position %1 sur %2").arg(root.item + 1).arg(root.items.length) }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; textFormat: Text.PlainText
                        text: root.task && root.task.text ? root.task.text : root.task && root.task.fen.split(" ")[1] === "b" ? qsTr("Trait aux Noirs : trouvez le meilleur coup.") : qsTr("Trait aux Blancs : trouvez le meilleur coup.") }
                TTextArea { id: note; visible: !root.answer; Layout.fillWidth: true; Layout.preferredHeight: 80; wrapMode: TextEdit.Wrap; placeholderText: qsTr("Votre explication (facultatif)") }
                TButton { visible: !root.answer && !!root.task && !root.task.solution; accent: true; text: qsTr("Valider ma réponse"); enabled: root.played.length > 0 || note.text.trim() !== ""; onClicked: root.finish(true) }
                TButton { visible: !root.answer && !!root.task && !!root.task.solution; flat: true; text: qsTr("Je ne trouve pas"); onClicked: root.finish(false) }
                Label { visible: !!root.answer; objectName: "homeworkVerdict"; font.weight: Font.DemiBold; color: root.answer && root.answer.ok ? root.p.good : root.p.bad
                        text: !root.answer ? "" : !root.task.solution ? qsTr("Réponse gardée.") : root.answer.ok ? qsTr("Juste !") : qsTr("Ce n’était pas le coup attendu.") }
                RowLayout {
                    spacing: 8
                    TButton { text: qsTr("Précédente"); enabled: root.item > 0; onClicked: root.go(root.item - 1) }
                    TButton { objectName: "homeworkNext"; text: qsTr("Suivante"); accent: !!root.answer && root.item + 1 < root.items.length; enabled: root.item + 1 < root.items.length; onClicked: root.go(root.item + 1) }
                }
                Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText; text: root.backend.counted(qsTr("%1 réponse(s) sur %2").arg(root.finished).arg(root.items.length)) }
                TButton { objectName: "sendHomework"; accent: root.finished === root.items.length; enabled: root.finished > 0; text: qsTr("Enregistrer mes réponses…"); onClicked: saving.open() }
            }
        }
        Item { visible: !root.task; Layout.fillHeight: true }
    }
    Native.FileDialog { id: opening; title: qsTr("Ouvrir un devoir"); nameFilters: [qsTr("Devoir Trait64 (*.t64d)")]; onAccepted: root.backend.openHomework(selectedFile.toString()) }
    Native.FileDialog { id: saving; title: qsTr("Enregistrer mes réponses"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "t64d"; nameFilters: [qsTr("Devoir Trait64 (*.t64d)")]; onAccepted: root.backend.saveHomeworkAnswers(root.work.uuid, selectedFile.toString()) }
}

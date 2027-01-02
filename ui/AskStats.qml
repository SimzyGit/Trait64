// SPDX-License-Identifier: AGPL-3.0-or-later
// Une question libre à ses parties : deux critères croisés, la réponse dans un tableau.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id: root
    property var backend
    property int profileIndex: 0
    readonly property var p: backend.preferences
    readonly property var answer: backend.statsAnswer || ({})
    readonly property var keys: ["colour", "speed", "opening", "strength", "year", "month", "weekday", "hour", "length", "ending"]
    readonly property var names: [qsTr("la couleur"), qsTr("la cadence"), qsTr("l’ouverture"), qsTr("la force de l’adversaire"), qsTr("l’année"), qsTr("le mois"), qsTr("le jour de la semaine"),
                                  qsTr("l’heure"), qsTr("la longueur de la partie"), qsTr("la fin de la partie")]
    readonly property var words: ({white: qsTr("Blancs"), black: qsTr("Noirs"), bullet: qsTr("Bullet"), blitz: qsTr("Blitz"), rapid: qsTr("Rapide"), classical: qsTr("Classique"), correspondence: qsTr("Correspondance"),
        weaker: qsTr("moins fort"), equal: qsTr("Elo proche"), stronger: qsTr("plus fort"), "020": qsTr("jusqu’à 20 coups"), "040": qsTr("21 à 40 coups"), "060": qsTr("41 à 60 coups"), "061": qsTr("plus de 60 coups"),
        mate: qsTr("mat"), time: qsTr("au temps"), resign: qsTr("abandon"), left: qsTr("partie quittée"), unknown: qsTr("inconnue"), repetition: qsTr("répétition"), stalemate: qsTr("pat"),
        material: qsTr("matériel insuffisant"), agreement: qsTr("nulle d’accord"), draw: qsTr("nulle"), all: qsTr("Toutes")})
    readonly property int shown: measure.currentIndex
    title: qsTr("Interroger mes parties")
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    width: Math.min(920, parent.width - 24); height: Math.min(660, parent.height - 24)
    onOpened: ask()
    function ask() { backend.askStats(profileIndex, keys[one.currentIndex], two.currentIndex ? keys[two.currentIndex - 1] : "", {cadence: ["", "bullet", "blitz", "rapid", "classical"][speed.currentIndex], days: [0, 365, 90][period.currentIndex]}) }
    function word(kind, key) {
        const locale = Qt.locale(p.language || "")
        return kind === "month" ? locale.standaloneMonthName(Number(key) - 1) : kind === "weekday" ? locale.standaloneDayName(Number(key) % 7)
            : kind === "hour" ? qsTr("%1 h – %2 h").arg(Number(key)).arg(Number(key) + 3) : kind === "opening" ? key + " " + ((answer.names || {})[key] || "") : kind === "year" ? key : words[key] || key
    }
    function value(cell) {
        if (!cell || !cell.games) return "–"
        return shown === 0 ? Math.round(cell.score) + " %" : shown === 1 ? (cell.performance || "–") : shown === 2 ? (cell.accuracy >= 0 ? Math.round(cell.accuracy) + " %" : "–") : cell.games
    }
    // Peu de parties ne prouvent rien : la couleur attend dix parties.
    function tint(cell) { return !cell || cell.games < 10 || shown !== 0 ? "transparent" : cell.score >= 55 ? p.good : cell.score <= 45 ? p.bad : "transparent" }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        Flow {
            Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
            TComboBox { id: measure; objectName: "askMeasure"; model: [qsTr("Mon score"), qsTr("Ma performance"), qsTr("Ma précision"), qsTr("Le nombre de parties")] }
            Label { text: qsTr("selon"); height: one.height; verticalAlignment: Text.AlignVCenter }
            TComboBox { id: one; objectName: "askRows"; model: root.names; currentIndex: 2; onActivated: root.ask() }
            Label { text: qsTr("et"); height: one.height; verticalAlignment: Text.AlignVCenter }
            TComboBox { id: two; objectName: "askColumns"; model: [qsTr("rien d’autre")].concat(root.names); currentIndex: 1; onActivated: root.ask() }
            TComboBox { id: speed; model: [qsTr("Toutes les cadences"), qsTr("Bullet"), qsTr("Blitz"), qsTr("Rapide"), qsTr("Classique")]; onActivated: root.ask() }
            TComboBox { id: period; model: [qsTr("Depuis toujours"), qsTr("Depuis un an"), qsTr("Depuis trois mois")]; onActivated: root.ask() }
        }
        BusyIndicator { Layout.alignment: Qt.AlignHCenter; visible: !!root.answer.running; running: visible }
        ScrollView {
            id: view; visible: (root.answer.rows || []).length > 0; Layout.fillWidth: true; Layout.fillHeight: true; clip: true
            contentWidth: Math.max(availableWidth, table.width); contentHeight: table.height
            Column {
                id: table; objectName: "askTable"; spacing: 2
                readonly property real lead: 190 * root.p.uiScale
                readonly property real wide: Math.max(84 * root.p.uiScale, (view.availableWidth - lead - 8) / Math.max(1, (root.answer.columns || []).length))
                Row {
                    visible: (root.answer.columns || []).length > 0
                    Item { width: table.lead; height: 1 }
                    Repeater { model: root.answer.columns || []; Label { required property string modelData; width: table.wide; horizontalAlignment: Text.AlignRight; elide: Text.ElideRight; rightPadding: 6; color: palette.placeholderText; text: root.word(root.answer.columnKind, modelData) } }
                }
                Repeater {
                    model: root.answer.rows || []
                    Row {
                        id: line
                        required property string modelData
                        required property int index
                        Label { width: table.lead; height: 28 * root.p.uiScale; verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; text: root.word(root.answer.rowKind, line.modelData) }
                        Repeater {
                            model: (root.answer.cells || [])[line.index] || []
                            Rectangle {
                                id: cell
                                required property var modelData
                                width: table.wide; height: 28 * root.p.uiScale; color: "transparent"
                                Rectangle { anchors.fill: parent; anchors.margins: 1; radius: 4; color: root.tint(cell.modelData); opacity: .22 }
                                Label { anchors.fill: parent; rightPadding: 6; horizontalAlignment: Text.AlignRight; verticalAlignment: Text.AlignVCenter; text: root.value(cell.modelData); opacity: cell.modelData.games < 10 ? .6 : 1 }
                                HoverHandler { id: over }
                                ToolTip.visible: over.hovered && cell.modelData.games > 0; ToolTip.text: root.backend.counted(qsTr("%1 partie(s)").arg(cell.modelData.games))
                            }
                        }
                    }
                }
            }
        }
        Label { readonly property bool empty: !root.answer.running && !(root.answer.rows || []).length
                Layout.fillWidth: true; Layout.fillHeight: empty; wrapMode: Text.WordWrap; color: palette.placeholderText
                horizontalAlignment: empty ? Text.AlignHCenter : Text.AlignLeft; verticalAlignment: Text.AlignVCenter
                text: !empty ? qsTr("Pâle : moins de dix parties, à prendre avec prudence.") : qsTr("Aucune de vos parties ne répond à cette question.") }
    }
}

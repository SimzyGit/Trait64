// SPDX-License-Identifier: AGPL-3.0-or-later
// La fiche FIDE de l'adversaire qu'on prépare : sa forme, ses résultats par couleur et ses
// derniers tournois, même sans partie retransmise. Elle ne se lit que sur demande.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    readonly property var state_: backend.opponentRecord || ({})
    readonly property bool ready: state_.status === "ready" && state_.name === backend.opponent.name
    readonly property bool reading: state_.status === "searching" || state_.status === "reading"
    property int speed: 0
    readonly property var report: ready ? backend.opponentPerformances(speed) : ({})
    readonly property var names: ({"12m": qsTr("12 derniers mois"), "3m": qsTr("3 derniers mois"), last10: qsTr("10 dernières parties"), white: "○ " + qsTr("Avec les Blancs"), black: "● " + qsTr("Avec les Noirs")})
    readonly property var rows: ready && report.periods ? report.periods.filter(p => names[p.key]).concat([Object.assign({key: "white"}, report.white), Object.assign({key: "black"}, report.black)]) : []
    readonly property real ui: backend.preferences.uiScale
    spacing: 8
    component Cell: Label { property real span: 70; Layout.preferredWidth: span * root.ui; horizontalAlignment: Text.AlignRight; elide: Text.ElideRight }
    Flow {
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 8
        TButton {
            objectName: "readOpponentRecord"; enabled: !root.reading
            text: root.ready ? qsTr("Relire sa fiche FIDE") : qsTr("Lire sa fiche FIDE"); accent: !root.ready
            onClicked: root.backend.fetchOpponentRecord()
        }
        Repeater {
            model: root.ready && root.report.speeds ? root.report.speeds : []
            TButton {
                required property int index
                required property var modelData
                visible: modelData > 0; accent: root.report.speed === index
                text: [qsTr("Standard"), qsTr("Rapide"), qsTr("Blitz")][index] + " · " + modelData
                onClicked: root.speed = index
            }
        }
    }
    Label {
        objectName: "opponentRecordStatus"
        Layout.fillWidth: true; wrapMode: Text.WordWrap; visible: !root.ready || !root.rows.length
        color: root.state_.status === "error" ? controller.preferences.bad : palette.placeholderText
        text: root.state_.status === "searching" ? qsTr("Recherche du joueur…")
            : root.state_.status === "reading" ? (root.state_.count ? qsTr("Lecture des fiches FIDE : %1 sur %2").arg(Math.min(root.state_.done + 1, root.state_.count)).arg(root.state_.count) : qsTr("Lecture des fiches FIDE…"))
            : root.state_.status === "error" ? root.state_.error || qsTr("Lecture interrompue.")
            : root.ready ? qsTr("La FIDE ne donne aucune partie classée pour ce joueur.")
            : qsTr("Sa forme, ses résultats avec chaque couleur et ses derniers tournois, d’après le site de la FIDE. Son nom ou son identifiant FIDE est envoyé quand vous cliquez.")
    }
    RowLayout {
        visible: root.rows.length > 0; Layout.fillWidth: true; spacing: 8
        Label { text: qsTr("Période"); color: palette.placeholderText; Layout.fillWidth: true }
        Cell { text: qsTr("Parties"); color: palette.placeholderText; span: 50 }
        Cell { text: qsTr("G–N–P"); color: palette.placeholderText; span: 90 }
        Cell { text: qsTr("Performance"); color: palette.placeholderText; span: 86 }
    }
    Rows {
        objectName: "opponentRecordRows"
        model: root.rows
        RowLayout {
            id: line
            required property var modelData
            Layout.fillWidth: true; spacing: 8; opacity: modelData.games ? 1 : .5
            Label { text: root.names[line.modelData.key]; Layout.fillWidth: true; elide: Text.ElideRight }
            Cell { text: line.modelData.games || "—"; span: 50 }
            Cell { text: line.modelData.games ? line.modelData.wins + "–" + line.modelData.draws + "–" + line.modelData.losses : ""; span: 90 }
            Cell { text: line.modelData.performance || "—"; span: 86; font.weight: Font.DemiBold }
        }
    }
    TournamentLog {
        objectName: "opponentTournaments"
        Layout.fillWidth: true; Layout.fillHeight: true; visible: root.ready
        backend: root.backend; profileIndex: -1; answered: true
        events: root.ready ? (root.state_.events || []).filter(e => e.speed === root.report.speed) : []
    }
    Item { visible: !root.ready; Layout.fillHeight: true }
}

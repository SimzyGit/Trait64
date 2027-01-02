// SPDX-License-Identifier: AGPL-3.0-or-later
// Les finales du joueur, type par type : ce qu'il gagne de ses avantages, ce qu'il sauve de ses
// positions difficiles. Une ligne se déplie sur les avantages laissés filer.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "Spoken.js" as Spoken

Item {
    id: root
    required property var backend
    property int profileIndex: 0
    readonly property var p: backend.preferences
    readonly property real ui: p.textScale
    readonly property bool narrow: width < 560
    property var report: ({})
    property bool reading: false
    property string open: ""
    readonly property var rows: report.rows || []
    readonly property var openings: report.openings || []
    readonly property var tints: p.lightTheme ? {pawns: "#b8901a", rooks: "#3a6ea5", rookMinor: "#6b8f3f", minors: "#8a5a9e", oppositeBishops: "#b8604a", queens: "#3d8c86"}
                                              : {pawns: "#d9bd63", rooks: "#8fb0d6", rookMinor: "#a5c27b", minors: "#bf9bd0", oppositeBishops: "#dd9684", queens: "#7fc4be"}

    function refresh() { if (visible && backend) { reading = true; backend.requestEndings(profileIndex) } }
    onVisibleChanged: refresh()
    onProfileIndexChanged: { report = {}; refresh() }
    Component.onCompleted: refresh()
    Connections {
        target: root.backend
        function onEndingsReady(profile, report) { if (profile === root.profileIndex) { root.report = report; root.reading = false } }
        function onLibraryChanged() { later.restart() }
    }
    Timer { id: later; interval: 1500; onTriggered: root.refresh() }

    function label(type) {
        return ({pawns: qsTr("Finales de pions"), rooks: qsTr("Finales de tours"), rookMinor: qsTr("Tour et pièce légère"),
                 minors: qsTr("Cavaliers et fous"), oppositeBishops: qsTr("Fous de couleurs opposées"), queens: qsTr("Finales de dames")})[type] || type
    }
    function percent(value) { return value === undefined || value === null ? "—" : value + " %" }

    EmptyState {
        anchors.centerIn: parent; width: Math.min(420, parent.width - 24)
        visible: !root.reading && root.rows.length === 0
        icon: "qrc:/assets/icons/board.svg"
        title: root.report.error ? root.backend.uiText(root.report.error) : qsTr("Aucune finale dans vos parties.")
        hint: qsTr("Rattachez un compte Lichess ou Chess.com à ce profil, ou importez vos parties.")
    }
    BusyIndicator { anchors.centerIn: parent; running: root.reading && root.rows.length === 0; visible: running }

    // Une part, en barre : la couleur dit de quoi l'on parle, le chiffre reste en toutes lettres.
    component Share: ColumnLayout {
        id: share
        property string title
        property var value
        property int count
        property color tint
        Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 3
        RowLayout {
            Layout.fillWidth: true; spacing: 6
            Label { Layout.fillWidth: true; elide: Text.ElideRight; text: share.title; color: root.p.muted; font.pixelSize: Math.round(12 * root.ui) }
            Label { text: root.percent(share.value) + (share.count ? "  ·  " + share.count : ""); font.pixelSize: Math.round(12 * root.ui) }
        }
        Rectangle {
            Layout.fillWidth: true; implicitHeight: 5; radius: 2.5; color: root.p.line
            Rectangle { width: parent.width * (share.value || 0) / 100; height: parent.height; radius: parent.radius; color: share.tint }
        }
    }

    ScrollView {
        id: view
        anchors.fill: parent; visible: root.rows.length > 0; clip: true; contentWidth: availableWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: view.availableWidth - 8; spacing: 10
            Label {
                objectName: "endingHeadline"; Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted
                text: controller.counted(qsTr("%1 partie(s) sur %2 arrivent en finale.").arg(root.report.reached || 0).arg(root.report.games || 0)) + " "
                      + qsTr("Gagnante ou difficile : deux pions d’écart en y entrant, d’après l’évaluation de la partie ou, à défaut, le matériel.")
            }
            Rows {
                objectName: "endingRows"; model: root.rows.length
                Rectangle {
                    id: card
                    required property int index
                    readonly property var row: root.rows[index] || ({})
                    readonly property bool unfolded: root.open === row.type
                    Layout.fillWidth: true; implicitHeight: body.implicitHeight + 24; radius: 8
                    color: root.p.panel; border.color: root.p.line
                    ColumnLayout {
                        id: body
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
                        spacing: 10
                        RowLayout {
                            Layout.fillWidth: true; spacing: 10
                            ColumnLayout {
                                Layout.fillWidth: true; spacing: 1
                                Label { Layout.fillWidth: true; elide: Text.ElideRight; text: root.label(card.row.type); font.weight: Font.DemiBold; font.pixelSize: Math.round(15 * root.ui) }
                                Label { Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.muted; text: controller.counted(qsTr("%1 partie(s) · score %2 %").arg(card.row.games).arg(card.row.score)) }
                            }
                            ColumnLayout {
                                visible: !!card.row.elo; spacing: 1
                                Label { Layout.alignment: Qt.AlignRight; text: card.row.elo || ""; font.weight: Font.DemiBold; font.pixelSize: Math.round(20 * root.ui) }
                                Label { Layout.alignment: Qt.AlignRight; color: root.p.muted; font.pixelSize: Math.round(11 * root.ui)
                                        text: card.row.low && card.row.high ? qsTr("Elo, de %1 à %2").arg(card.row.low).arg(card.row.high) : qsTr("Elo en finale") }
                            }
                        }
                        GridLayout {
                            Layout.fillWidth: true; columns: root.narrow ? 1 : 2; columnSpacing: 18; rowSpacing: 8
                            Share { title: qsTr("Avantages gagnés"); value: card.row.conversion; count: card.row.better || 0; tint: !root.p.lightTheme ? "#7fb685" : controller.preferences.good }
                            Share { title: qsTr("Positions difficiles sauvées"); value: card.row.saves; count: card.row.worse || 0; tint: !root.p.lightTheme ? "#8fb0d6" : "#3a6ea5" }
                        }
                        TButton {
                            objectName: "endingGames" + card.index; flat: true
                            text: card.unfolded ? qsTr("Masquer les parties") : (card.row.lost || []).length ? qsTr("Avantages laissés filer") : qsTr("Dernières parties")
                            onClicked: root.open = card.unfolded ? "" : card.row.type
                        }
                        Rows {
                            model: card.unfolded ? ((card.row.lost || []).length ? card.row.lost : card.row.samples || []) : []
                            ItemDelegate { Accessible.name:Spoken.inside(contentItem)
                                id: sample
                                required property var modelData
                                Layout.fillWidth: true; padding: 4
                                contentItem: Label { textFormat: Text.PlainText; elide: Text.ElideRight; text: sample.modelData.date + " · " + sample.modelData.white + " – " + sample.modelData.black + " · " + sample.modelData.result }
                                onClicked: root.backend.loadGameAtPly(sample.modelData.id, sample.modelData.ply)
                            }
                        }
                    }
                }
            }
            // D'où elles viennent : chaque ouverture et les finales où elle mène.
            Label { Layout.fillWidth: true; Layout.topMargin: 8; visible: root.openings.length > 0; text: qsTr("Où mènent vos ouvertures"); font.weight: Font.DemiBold; font.pixelSize: Math.round(15 * root.ui); wrapMode: Text.WordWrap }
            Flow {
                Layout.fillWidth: true; Layout.preferredWidth: 1; spacing: 12; visible: root.openings.length > 0
                Repeater {
                    model: Object.keys(root.tints)
                    Row {
                        required property string modelData
                        spacing: 5
                        Rectangle { width: 10; height: 10; radius: 2; color: root.tints[parent.modelData]; anchors.verticalCenter: parent.verticalCenter }
                        Label { text: root.label(parent.modelData); color: root.p.muted; font.pixelSize: Math.round(12 * root.ui) }
                    }
                }
            }
            Rows {
                objectName: "endingOpenings"; model: root.openings
                ColumnLayout {
                    id: origin
                    required property var modelData
                    Layout.fillWidth: true; spacing: 3
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; textFormat: Text.PlainText
                            text: [origin.modelData.eco, origin.modelData.name].filter(t => t).join(" ") + " · " + (origin.modelData.white ? qsTr("avec les Blancs") : qsTr("avec les Noirs")) }
                    Row {
                        id: bar
                        Layout.fillWidth: true; Layout.preferredHeight: 12; spacing: 1
                        Repeater {
                            model: origin.modelData.types
                            Rectangle {
                                required property var modelData
                                width: Math.max(2, (bar.width - bar.spacing * (origin.modelData.types.length - 1)) * modelData.games / origin.modelData.reached); height: bar.height; radius: 2
                                color: root.tints[modelData.type] || root.p.line
                                HoverHandler { id: over }
                                ToolTip.visible: over.hovered; ToolTip.text: root.label(modelData.type) + " · " + root.backend.counted(qsTr("%1 partie(s) · score %2 %").arg(modelData.games).arg(modelData.score))
                            }
                        }
                    }
                    Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; color: root.p.muted; font.pixelSize: Math.round(12 * root.ui)
                            text: root.backend.counted(qsTr("%1 finale(s) sur %2 parties").arg(origin.modelData.reached).arg(origin.modelData.games)) + " · "
                                  + origin.modelData.types.slice(0, 2).map(t => root.label(t.type) + " " + t.score + " %").join(" · ") }
                }
            }
        }
    }
}

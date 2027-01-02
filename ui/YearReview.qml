// SPDX-License-Identifier: AGPL-3.0-or-later
// L'année d'un joueur sur une carte, à garder ou à montrer.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    property int profileIndex: 0
    property string playerName: ""
    property int year: new Date().getFullYear()
    property var info: ({})
    property bool answered: false
    readonly property real ui: backend.preferences.uiScale
    readonly property int busiest: info.months ? Math.max(1, ...info.months) : 1
    title: qsTr("Bilan de l’année")
    width: Math.min(560, parent.width - 24); height: Math.min(700, parent.height - 24)
    anchors.centerIn: parent; modal: true; standardButtons: Dialog.Close
    // En janvier, c'est l'année passée qu'on regarde.
    onOpened: { const now = new Date(); year = now.getMonth() === 0 ? now.getFullYear() - 1 : now.getFullYear(); refresh() }
    function refresh() { info = {}; answered = false; backend.requestYearReview(profileIndex, year) }
    Connections {
        target: root.backend
        function onYearReviewReady(profile, year, review) { if (profile === root.profileIndex && year === root.year) { root.info = review; root.answered = true } }
    }
    function opening(o) { return o && o.games ? o.eco + " " + o.name + " · " + controller.counted(qsTr("%1 % sur %2 partie(s)").arg(o.score).arg(o.games)) : "—" }
    readonly property var facts: info.games ? [
        [qsTr("Jours d’échecs"), String(info.days)],
        [qsTr("Plus longue série de gains"), String(info.streak)],
        [qsTr("Elo le plus haut"), info.peak ? String(info.peak) : "—"],
        [qsTr("Plus belle victoire"), info.bestWin.opponent ? info.bestWin.opponent + " (" + info.bestWin.elo + ")" : "—"],
        [qsTr("Adversaire le plus rencontré"), info.rival ? info.rival + " (" + info.rivalGames + ")" : "—"],
        [qsTr("Avec les Blancs"), opening(info.whiteOpening)],
        [qsTr("Avec les Noirs"), opening(info.blackOpening)]] : []
    Native.FileDialog {
        id: target; title: qsTr("Enregistrer la carte"); fileMode: Native.FileDialog.SaveFile; defaultSuffix: "png"; nameFilters: ["PNG (*.png)"]
        onAccepted: card.grabToImage(shot => shot.saveToFile(selectedFile), Qt.size(card.width * 2, card.height * 2))
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 10
        RowLayout {
            Layout.fillWidth: true
            TSpinBox { objectName: "reviewYear"; Accessible.name: root.title; from: 1900; to: 2100; value: root.year; editable: true; textFromValue: v => String(v); valueFromText: t => parseInt(t) || root.year; onValueModified: { root.year = value; root.refresh() } }
            Item { Layout.fillWidth: true }
            TButton { visible: Qt.platform.os !== "android"; text: qsTr("Enregistrer la carte…"); enabled: !!root.info.games; onClicked: target.open() }
        }
        ScrollView {
            id: page
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true; contentWidth: availableWidth
            Rectangle {
                id: card; objectName: "yearCard"
                width: page.availableWidth; implicitHeight: content.implicitHeight + 40; height: implicitHeight; color: root.backend.preferences.panel
                border.color: root.backend.preferences.line
                ColumnLayout {
                    id: content
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 20 }
                    spacing: 10
                    Label { Layout.fillWidth: true; elide: Text.ElideRight; text: root.playerName; color: palette.placeholderText }
                    Label {
                        Layout.fillWidth: true; wrapMode: Text.WordWrap; font.weight: Font.DemiBold
                        font.pixelSize: Math.round(24 * root.backend.preferences.fontScale * root.ui)
                        text: root.info.games ? controller.counted(qsTr("%1 : %2 partie(s), %3 %").arg(root.year).arg(root.info.games).arg(root.info.score)) : root.answered ? qsTr("Aucune partie en %1").arg(root.year) : String(root.year)
                    }
                    BusyIndicator { Layout.alignment: Qt.AlignHCenter; Layout.topMargin: 40; running: root.visible && !root.answered; visible: running }
                    ResultBar {
                        visible: !!root.info.games; Layout.fillWidth: true
                        fontSize: 12 * root.ui
                        white: root.info.wins || 0; draw: root.info.draws || 0; black: root.info.losses || 0
                    }
                    Row {
                        id: months
                        visible: !!root.info.games; Layout.fillWidth: true; Layout.preferredHeight: 90 * root.ui
                        Repeater {
                            model: 12
                            Item {
                                required property int index
                                readonly property int games: root.info.months ? root.info.months[index] : 0
                                width: months.width / 12; height: months.height
                                Rectangle { anchors { bottom: initial.top; horizontalCenter: parent.horizontalCenter; bottomMargin: 4 } width: parent.width * .62; height: (parent.height - initial.height - 4) * parent.games / root.busiest; color: root.backend.preferences.accentColor }
                                Label { id: initial; anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter } text: Qt.locale().standaloneMonthName(index, Locale.NarrowFormat); color: palette.placeholderText }
                            }
                        }
                    }
                    Rows {
                        model: root.facts.length
                        ColumnLayout {
                            required property int index
                            readonly property var fact: root.facts[index] || ["", ""]
                            Layout.fillWidth: true; spacing: 0
                            Label { text: fact[0]; color: palette.placeholderText }
                            Label { Layout.fillWidth: true; wrapMode: Text.WordWrap; text: fact[1]; font.weight: Font.Medium }
                        }
                    }
                }
            }
        }
    }
}

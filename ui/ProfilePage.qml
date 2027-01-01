// SPDX-License-Identifier: AGPL-3.0-or-later
// La page des profils : rassembler ses comptes sous un seul nom, lancer le bilan des
// parties qui n'en ont pas encore, et lire le résultat sans changer d'écran. C'est
// l'analyse qui alimente le tableau de bord : sans elle il n'a rien à mesurer.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: root
    required property var backend
    property int profileIndex: 0
    readonly property var preferences: backend.preferences
    spacing: 10
    signal calculatorRequested(int index)
    signal accountsRequested()
    readonly property bool empty: backend.profiles.length === 0

    GridLayout {
        Layout.fillWidth: true
        columns: root.width < 620 ? 2 : 8; columnSpacing: 8; rowSpacing: 6

        Label { text: qsTr("Profil"); color: root.preferences.muted }
        TComboBox {
            objectName: "profilePageSelector"
            Layout.fillWidth: true; Layout.preferredWidth: 220; Layout.maximumWidth: 220
            enabled: root.backend.profiles.length > 0
            model: root.backend.profiles.map(function (p) { return p.name })
            currentIndex: root.profileIndex
            onActivated: function (chosen) { root.profileIndex = chosen }
        }

        Item { visible: root.width >= 620; Layout.fillWidth: true }

        Label { text: qsTr("Moteur"); color: root.preferences.muted; visible: reviewEngine.useful }
        EnginePicker { id: reviewEngine; backend: root.backend; Layout.fillWidth: true; Layout.preferredWidth: 190; Layout.maximumWidth: 190 }

        Label { text: qsTr("Profondeur"); color: root.preferences.muted }
        TComboBox {
            id: depth
            objectName: "profileReviewDepth"
            Layout.fillWidth: true; Layout.preferredWidth: 170; Layout.maximumWidth: 170
            model: [qsTr("Court · 12"), qsTr("Moyen · 18"), qsTr("Comme Lichess · 22"), qsTr("Approfondi · 24")]
            currentIndex: 1
        }
        TCheckBox {
            id: again
            objectName: "reviewAgain"
            visible: reviewEngine.useful
            text: qsTr("Rejuger")
            ToolTip.visible: hovered
            ToolTip.text: qsTr("Reprend aussi les parties déjà jugées par un autre moteur. Le nouveau bilan remplace l’ancien.")
        }
        TButton {
            objectName: "reviewProfileButton"
            Layout.fillWidth: true; Layout.maximumWidth: implicitWidth
            text: qsTr("Analyser le profil")
            accent: true
            enabled: root.backend.profiles.length > 0 && !root.backend.state.training
            onClicked: root.backend.reviewProfile(root.profileIndex, [12, 18, 22, 24][depth.currentIndex], again.visible && again.checked)
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Passe en revue les parties synchronisées de ce profil qui n’ont pas encore de bilan à cette profondeur. Celles déjà vues aussi loin sont laissées telles quelles.")
        }
    }

    SplitView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        // Au téléphone, la liste au-dessus et le détail dessous.
        orientation: root.width < 620 ? Qt.Vertical : Qt.Horizontal
        handle: Rectangle {
            implicitWidth: 5; implicitHeight: 5
            color: SplitHandle.hovered || SplitHandle.pressed ? root.preferences.line : "transparent"
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 1; height: parent.height; color: root.preferences.line
            }
        }

        ScrollView {
            id: editorView
            SplitView.preferredWidth: 420
            SplitView.minimumWidth: 300; SplitView.preferredHeight: 260; SplitView.minimumHeight: 120
            contentWidth: availableWidth
            clip: true
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            Profiles { width: editorView.availableWidth; backend: root.backend }
        }

        // Sans profil, rien à mesurer : dire ce qu'on trouvera ici, et par où commencer.
        Item {
            objectName: "profilesEmpty"
            visible: root.empty
            SplitView.fillWidth: true; SplitView.minimumWidth: 320
            EmptyState {
                anchors.centerIn: parent
                icon: "qrc:/assets/icons/chart.svg"
                muted: root.preferences.muted
                title: qsTr("Vos parties, lues comme un bilan.")
                hint: qsTr("Reliez vos comptes : progression mois par mois, ouvertures qui marchent ou non, finales, gestion du temps, et l’exercice qui répond à votre point faible.")
                TButton { objectName: "profilesConnect"; accent: true; text: qsTr("Relier Lichess ou Chess.com"); onClicked: root.accountsRequested() }
            }
        }
        // Deux lectures du profil : ses statistiques (toutes ses parties) et le bilan du
        // moteur (les parties passées en revue).
        ColumnLayout {
            visible: !root.empty
            SplitView.fillWidth: true; SplitView.fillHeight: true
            SplitView.minimumWidth: 320
            spacing: 6
            TButton { objectName: "openYearReview"; Layout.fillWidth: true; Layout.maximumWidth: implicitWidth; Layout.alignment: Qt.AlignRight; text: qsTr("Bilan de l’année…"); onClicked: yearReview.open() }
            OtbGameDialog { id: sheetDialog; objectName: "missingMoves"; backend: root.backend }
            YearReview {
                id: yearReview; objectName: "yearReview"; parent: Overlay.overlay
                backend: root.backend; profileIndex: root.profileIndex
                playerName: (root.backend.profiles[root.profileIndex] || {}).name || ""
            }
            TTabBar {
                id: profileTabs; Layout.fillWidth: true
                TTabButton { objectName: "profileStatsTab"; text: qsTr("Statistiques") }
                TTabButton { text: qsTr("Bilan du moteur") }
                TTabButton { objectName: "profileCompareTab"; text: qsTr("Comparer") }
                TTabButton { objectName: "profileTerrainsTab"; text: qsTr("Structures") }
                TTabButton { objectName: "profileEndingsTab"; text: qsTr("Finales") }
                TTabButton { objectName: "profileTournamentsTab"; text: qsTr("Tournois") }
                TTabButton { objectName: "profilePerformancesTab"; text: qsTr("Performances FIDE") }
            }
            StackLayout {
                Layout.fillWidth: true; Layout.fillHeight: true
                currentIndex: profileTabs.currentIndex
                PersonalStats {
                    objectName: "personalStats"
                    backend: root.backend
                    profileIndex: root.profileIndex
                }
                SkillReport {
                    objectName: "profilePageReport"
                    backend: root.backend
                    profileIndex: root.profileIndex
                }
                SliceCompare { objectName: "sliceCompare"; backend: root.backend; profileIndex: root.profileIndex }
                Terrains { objectName: "profileTerrains"; backend: root.backend; profileIndex: root.profileIndex }
                EndingReport { objectName: "profileEndings"; backend: root.backend; profileIndex: root.profileIndex }
                TournamentLog {
                    objectName: "tournamentLog"
                    backend: root.backend
                    profileIndex: root.profileIndex
                    onMovesWanted: (event, round) => sheetDialog.complete(root.profileIndex, root.backend.profileOtbName(root.profileIndex), event, round)
                }
                Performances {
                    objectName: "performances"
                    backend: root.backend
                    profileIndex: root.profileIndex
                    onCalculatorRequested: root.calculatorRequested(root.profileIndex)
                }
            }
        }
    }
}

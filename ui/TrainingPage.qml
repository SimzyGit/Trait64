// SPDX-License-Identifier: AGPL-3.0-or-later
// L'entraînement : ce qu'il y a à faire aujourd'hui d'abord, puis les exercices rangés par
// famille, et enfin ses propres cartes.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: root
    required property var backend
    required property var plan
    required property var session
    required property var look // la fenêtre : ses couleurs et ses échelles
    signal open(string name)
    signal boardRequested()
    signal removeCard(var id)
    readonly property var p: backend.preferences
    readonly property var stats: backend.stats
    readonly property bool idle: !backend.busy && !backend.state.training
    readonly property bool wide: availableWidth > 820 * look.textScale
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

    component Heading: Label { font.pixelSize: Math.round(15 * root.look.textScale); font.weight: Font.DemiBold }
    component Panel: Rectangle { radius: 8; color: root.look.panel; border.color: root.look.edge }

    ColumnLayout {
        width: root.availableWidth
        spacing: 18

        GridLayout {
            Layout.fillWidth: true
            columns: root.wide ? 2 : 1
            columnSpacing: 14; rowSpacing: 14

            // Le programme du jour, tiré de vos données : cartes dues, erreurs, thème le plus faible.
            Panel {
                objectName: "trainingPlan"
                readonly property var items: root.plan.items
                Layout.fillWidth: true; Layout.fillHeight: true
                Layout.preferredWidth: 3
                implicitHeight: today.implicitHeight + 32
                ColumnLayout {
                    id: today
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
                    spacing: 2
                    RowLayout {
                        Layout.fillWidth: true; Layout.bottomMargin: 6
                        Heading { text: qsTr("Programme du jour"); Layout.fillWidth: true }
                        TButton { objectName: "openWeek"; flat: true; text: qsTr("La semaine…"); onClicked: root.plan.tool("week") }
                        TButton {
                            objectName: "startSession"
                            text: qsTr("Séance de 20 minutes"); accent: true
                            enabled: !root.session.running && root.idle
                            onClicked: root.session.begin(root.plan.session())
                        }
                    }
                    Rows {
                        model: root.plan.items.length
                        ItemDelegate {
                            id: step
                            required property int index
                            readonly property var item: root.plan.items[index] || ({})
                            Layout.fillWidth: true
                            implicitHeight: Math.max(36, 36 * root.look.textScale)
                            enabled: root.idle
                            Accessible.name: (item.title || "") + ", " + (item.detail || "")
                            onClicked: item.run()
                            background: Rectangle { radius: 4; color: step.hovered ? root.look.raised : "transparent"; border.width: step.visualFocus ? 2 : 0; border.color: root.look.accent }
                            contentItem: RowLayout {
                                spacing: 10
                                Label { text: step.item.title || ""; font.weight: Font.DemiBold }
                                Label { text: step.item.detail || ""; color: root.look.muted; elide: Text.ElideRight; Layout.fillWidth: true; Layout.minimumWidth: 0 }
                                Label { text: "›"; color: root.look.muted; font.pixelSize: Math.round(16 * root.look.textScale) }
                            }
                        }
                    }
                }
            }
            Panel {
                Layout.fillWidth: true; Layout.fillHeight: true
                Layout.preferredWidth: 2
                implicitHeight: goal.implicitHeight + 32
                ColumnLayout {
                    id: goal
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }
                    spacing: 10
                    Heading { text: qsTr("Révisions") }
                    RowLayout {
                        spacing: 8
                        Label { text: root.stats.todayReviews || 0; font.pixelSize: Math.round(30 * root.look.textScale) }
                        Label { Layout.fillWidth: true; color: root.look.muted; wrapMode: Text.WordWrap
                                text: qsTr("sur %1 aujourd’hui · %2 cette semaine").arg(root.p.dailyGoal).arg(root.stats.weekReviews || 0) }
                    }
                    ProgressBar { Layout.fillWidth: true; from: 0; to: root.p.dailyGoal; value: root.stats.todayReviews || 0; Accessible.name: qsTr("Objectif") }
                    Label { Layout.fillWidth: true; color: root.look.muted; wrapMode: Text.WordWrap
                            text: root.backend.counted(qsTr("%1 carte(s) à revoir · %2 révision(s) en tout, %3 réussie(s)").arg(root.stats.due || 0).arg(root.stats.reviews || 0).arg(root.stats.successes || 0)) }
                    TButton { text: qsTr("Réviser la prochaine carte"); enabled: (root.stats.due || 0) > 0; onClicked: root.backend.nextDueCard() }
                    Flow {
                        Layout.fillWidth: true; spacing: 8
                        Label { text: qsTr("Objectif"); color: root.look.muted; height: 28 * root.look.uiScale; verticalAlignment: Text.AlignVCenter }
                        TSpinBox { Accessible.name: qsTr("Objectif"); from: 1; to: 1000; value: root.p.dailyGoal; onValueModified: root.backend.setPreference("dailyGoal", value) }
                        Label { text: qsTr("Rappel visé"); color: root.look.muted; height: 28 * root.look.uiScale; verticalAlignment: Text.AlignVCenter }
                        TSpinBox {
                            objectName: "recallTarget"
                            Accessible.name: qsTr("Rappel visé")
                            from: 70; to: 97; value: root.p.recallTarget
                            onValueModified: root.backend.setPreference("recallTarget", value)
                            textFromValue: v => v + " %"; valueFromText: t => parseInt(t)
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("La chance de vous souvenir d’une carte au moment où elle revient. Plus haut : des révisions plus rapprochées.")
                        }
                    }
                }
            }
        }

        GridLayout {
            Layout.fillWidth: true
            columns: root.availableWidth > 1180 * root.look.textScale ? 4 : root.availableWidth > 620 * root.look.textScale ? 2 : 1
            columnSpacing: 14; rowSpacing: 14;
            Rows {
                id: families
                readonly property var rows: [
                    {title: qsTr("Tactique et calcul"), icon: "puzzle", text: qsTr("Trouver le coup, et le voir venir de loin."), items: [
                        {name: "openPuzzles", text: qsTr("Puzzles"), open: "puzzles"}, {name: "openMates", text: qsTr("Mats types"), open: "mates"},
                        {name: "openSeries", text: qsTr("Séries et examen"), open: "series"}, {name: "openMind", text: qsTr("Calcul de tête"), open: "mind"}, {name: "openStoyko", text: qsTr("Exercice de Stoyko"), open: "stoyko"}]},
                    {title: qsTr("Ouvertures"), icon: "openings", text: qsTr("Retenir ses lignes et les reconnaître."), items: [
                        {name: "openRepertoires", text: qsTr("Réviser un répertoire"), open: "repertoires"}, {name: "openHardMoves", text: qsTr("Coups difficiles"), open: "hard"}, {name: "openOpeningQuiz", text: qsTr("Quelle ouverture ?"), open: "openingQuiz"},
                        {name: "openCard", text: qsTr("Créer une carte"), open: "card"}]},
                    {title: qsTr("Stratégie et finales"), icon: "endgame", text: qsTr("Comprendre les plans, puis conclure."), items: [
                        {name: "openPath", text: qsTr("Mon parcours"), open: "path"}, {name: "openLessons", text: qsTr("Leçons"), open: "lessons"}, {name: "openModelGame", text: qsTr("Une partie modèle de vos ouvertures"), open: "model"}, {name: "openFormations", text: qsTr("Structures de pions"), open: "formations"},
                        {name: "openEndgames", text: qsTr("Positions à jouer"), open: "endgames"}]},
                    {title: qsTr("Jeux et suivi"), icon: "trophy", text: qsTr("Cinq minutes pour garder la main."), items: [
                        {name: "openCoordinates", text: qsTr("Coordonnées"), open: "coordinates"}, {name: "openGuessElo", text: qsTr("Devinez l’Elo"), open: "guessElo"},
                        {name: "openTuring", text: qsTr("Humain ou machine ?"), open: "turing"},
                        {name: "openChallenges", text: qsTr("Défis de l’échiquier"), open: "challenges"}, {name: "openRecords", text: qsTr("Records et temps de travail"), open: "records"}, {name: "openActivity", text: qsTr("Mon activité"), open: "activity"}]}]
                model: rows.length
                Panel {
                    id: family
                    required property int index
                    readonly property var info: families.rows[index]
                    Layout.fillWidth: true; Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    implicitHeight: content.implicitHeight + 28
                    ColumnLayout {
                        id: content
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
                        spacing: 2
                        RowLayout {
                            spacing: 8
                            T64Icon { source: "qrc:/assets/icons/" + family.info.icon + ".svg"; color: root.look.accent; Layout.preferredWidth: Math.round(20 * root.look.textScale); Layout.preferredHeight: Layout.preferredWidth }
                            Heading { text: family.info.title; Layout.fillWidth: true; wrapMode: Text.WordWrap }
                        }
                        Label { text: family.info.text; color: root.look.muted; wrapMode: Text.WordWrap; Layout.fillWidth: true; Layout.bottomMargin: 6 }
                        Rows {
                            // Par nombre : refaire la liste au changement de langue plantait la mise en page.
                            model: family.info.items.length
                            ItemDelegate {
                                id: exercise
                                required property int index
                                readonly property var info: family.info.items[index]
                                objectName: info.name
                                Layout.fillWidth: true
                                implicitHeight: Math.max(30, 30 * root.look.textScale)
                                leftPadding: 8; rightPadding: 8
                                text: info.text
                                Accessible.name: text
                                onClicked: root.open(info.open)
                                background: Rectangle { radius: 4; color: exercise.hovered ? root.look.raised : "transparent"; border.width: exercise.visualFocus ? 2 : 0; border.color: root.look.accent }
                                contentItem: Label { text: exercise.text; elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter; color: root.look.fg }
                            }
                        }
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Heading { text: qsTr("Mes cartes"); Layout.fillWidth: true }
            TButton { objectName: "createCard"; text: qsTr("Créer une carte"); onClicked: root.open("card") }
        }
        ListView {
            id: trainingList
            objectName: "trainingList"
            Layout.fillWidth: true
            Layout.preferredHeight: root.backend.cards.length ? Math.min(contentHeight, 480) : emptyCards.implicitHeight + 48
            clip: true; spacing: 6
            model: root.backend.cards
            ScrollBar.vertical: ScrollBar {}
            delegate: Panel {
                required property var modelData
                width: trainingList.width; height: 56 * root.look.textScale
                RowLayout {
                    anchors { fill: parent; leftMargin: 14; rightMargin: 10 }
                    spacing: 12
                    ColumnLayout {
                        Layout.fillWidth: true; spacing: 3
                        Label { text: modelData.title; font.weight: Font.DemiBold; elide: Text.ElideRight; Layout.fillWidth: true }
                        Label { text: qsTr("Révision : ") + modelData.due + " · " + root.backend.counted(modelData.reviews + qsTr(" passage(s) · intervalle ")) + modelData.interval + qsTr(" j")
                                color: root.look.muted; font.pixelSize: Math.round(11 * root.look.textScale) }
                    }
                    TButton { text: qsTr("Réviser"); accent: true; onClicked: root.backend.startCard(modelData.id) }
                    TButton { text: "×"; flat: true; Accessible.name: qsTr("Supprimer la carte"); onClicked: root.removeCard(modelData.id) }
                }
            }
            EmptyState {
                id: emptyCards
                anchors.centerIn: parent
                visible: root.backend.cards.length === 0
                icon: "qrc:/assets/icons/cards.svg"
                muted: root.look.muted
                title: qsTr("Vos variantes deviennent votre entraînement.")
                hint: qsTr("Dans une étude, placez-vous avant les coups à apprendre,\npuis cliquez sur « Créer une carte ».")
                TButton { text: qsTr("Ouvrir l’analyse"); onClicked: root.boardRequested() }
            }
        }
        Item { implicitHeight: 12 }
    }
}

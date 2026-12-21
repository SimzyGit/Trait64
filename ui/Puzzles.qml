// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

TDialog {
    id: root
    required property var backend
    readonly property var state: backend.puzzles
    // Lichess theme tags, with French labels.
    readonly property var themes: [
        {tag: "", label: qsTr("Tous les thèmes")}, {tag: "mateIn1", label: qsTr("Mat en 1")},
        {tag: "mateIn2", label: qsTr("Mat en 2")}, {tag: "mateIn3", label: qsTr("Mat en 3")},
        {tag: "fork", label: qsTr("Fourchette")}, {tag: "pin", label: qsTr("Clouage")},
        {tag: "skewer", label: qsTr("Enfilade")}, {tag: "discoveredAttack", label: qsTr("Attaque à la découverte")},
        {tag: "sacrifice", label: qsTr("Sacrifice")}, {tag: "deflection", label: qsTr("Déviation")},
        {tag: "hangingPiece", label: qsTr("Pièce en prise")}, {tag: "backRankMate", label: qsTr("Mat du couloir")},
        {tag: "promotion", label: qsTr("Promotion")}, {tag: "endgame", label: qsTr("Finale")},
        {tag: "opening", label: qsTr("Ouverture")}, {tag: "short", label: qsTr("Court")}, {tag: "long", label: qsTr("Long")}]
    // Les thèmes travaillés au moins cinq fois, du moins réussi au mieux réussi : c'est
    // l'ordre dans lequel il vaut la peine de les reprendre.
    readonly property var worked: (state.themes || []).filter(t => t.attempts >= 5 && root.themes.some(k => k.tag === t.tag))
        .sort((a, b) => a.success - b.success || b.attempts - a.attempts)
    function themeLabel(tag) { for (const t of themes) if (t.tag === tag) return t.label; return tag }
    title: qsTr("Puzzles tactiques")
    width: Math.min(820, parent.width - 32)
    height: Math.min(680, parent.height - 32)
    anchors.centerIn: parent
    modal: true
    standardButtons: Dialog.Close
    ScrollView {
        id: viewport; anchors.fill: parent; contentWidth: availableWidth; clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: viewport.availableWidth; spacing: 14
            Flow {
                Layout.fillWidth: true; spacing: 24
                Repeater {
                    model: [{label: qsTr("Classement"), value: root.state.rating},
                            {label: qsTr("Puzzles disponibles"), value: root.state.total || 0},
                            {label: qsTr("Résolus"), value: root.state.solved || 0},
                            {label: qsTr("Aujourd’hui"), value: root.state.today || 0},
                            {label: qsTr("À revoir"), value: root.state.due || 0},
                            {label: qsTr("Réussite récente"), value: (root.state.recentSuccess || 0) + " %"}]
                    ColumnLayout {
                        required property var modelData
                        spacing: 2
                        Label { text: modelData.label; color: palette.placeholderText }
                        Label { text: String(modelData.value); font.pixelSize: 22; font.bold: true }
                    }
                }
            }
            GridLayout {
                columns: 2; columnSpacing: 12; rowSpacing: 8; Layout.fillWidth: true
                Label { text: qsTr("Thème") }
                TComboBox { id: theme; objectName: "puzzleTheme"; Layout.fillWidth: true; model: root.themes.map(t => t.label) }
                Label { text: qsTr("Origine") }
                TComboBox {
                    id: source; objectName: "puzzleSource"; Layout.fillWidth: true
                    model: [qsTr("Toutes"), qsTr("Base Lichess"), qsTr("Mes erreurs (%1)").arg(root.state.mine || 0),
                            qsTr("Mats de la bibliothèque (%1)").arg(root.state.library || 0)]
                }
            }
            TButton {
                objectName: "startPuzzle"; text: qsTr("Commencer"); accent: true; enabled: !root.backend.busy
                onClicked: {
                    root.backend.startPuzzle(root.themes[theme.currentIndex].tag, ["", "lichess", "mine", "library"][source.currentIndex])
                    if (root.backend.puzzles.active) root.close()
                }
            }
            // La méthode Woodpecker : la même série refaite en cycles, chacun plus vite que le
            // précédent, jusqu'à ce que les motifs viennent d'eux-mêmes.
            // La course : des puzzles de plus en plus durs, contre la montre, trois erreurs au plus.
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid }
            Label { text: qsTr("Course aux puzzles"); font.bold: true }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                readonly property var best: (root.state.rush || {}).best || {}
                text: qsTr("Des puzzles de plus en plus difficiles ; une erreur passe au suivant, la troisième arrête la course. Le classement n’en tient pas compte.")
                      + "\n" + qsTr("Records : 3 min %1 · 5 min %2 · survie %3").arg(best["180"] || 0).arg(best["300"] || 0).arg(best.survival || 0)
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                Repeater {
                    model: [{seconds: 180, label: qsTr("3 minutes")}, {seconds: 300, label: qsTr("5 minutes")}, {seconds: 0, label: qsTr("Survie")}]
                    TButton {
                        required property var modelData
                        objectName: "rush" + modelData.seconds
                        text: modelData.label; accent: modelData.seconds === 180; enabled: !root.backend.busy
                        onClicked: {
                            root.backend.startRush(modelData.seconds)
                            if ((root.backend.puzzles.rush || {}).active) root.close()
                        }
                    }
                }
            }
            Label {
                visible: ((root.state.rush || {}).history || []).length > 0
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Dernières courses : ") + ((root.state.rush || {}).history || []).slice(0, 8)
                      .map(h => (h.mode === "survival" ? qsTr("survie") : (h.mode / 60) + " min") + " " + h.score).join(" · ")
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid }
            Label { text: qsTr("Méthode Woodpecker"); font.bold: true }
            readonly property var series: root.state.woodpecker || null
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: parent.series
                      ? qsTr("Cycle %1 · %2/%3 puzzles").arg(parent.series.cycle).arg(parent.series.index).arg(parent.series.count)
                        + (parent.series.cycles || []).map((c, i) => "\n" + qsTr("Cycle %1 : %2/%3 en %4 min").arg(i + 1).arg(c.solved).arg(parent.series.count).arg(Math.round(c.seconds / 60))).join("")
                      : qsTr("Une série fixe, tirée du thème et de l’origine choisis, à refaire en cycles de plus en plus rapides. Le classement n’en tient pas compte.")
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                readonly property var series: parent.series
                TSpinBox { id: seriesSize; objectName: "woodpeckerSize"; from: 10; to: 1000; stepSize: 10; value: 100; editable: true }
                TButton {
                    objectName: "startWoodpecker"; text: parent.series ? qsTr("Nouvelle série") : qsTr("Créer la série"); enabled: !root.backend.busy
                    onClicked: {
                        root.backend.startWoodpecker(seriesSize.value, root.themes[theme.currentIndex].tag, ["", "lichess", "mine", "library"][source.currentIndex])
                        if (root.backend.puzzles.active) root.close()
                    }
                }
                TButton {
                    objectName: "continueWoodpecker"; text: qsTr("Continuer la série"); accent: true; visible: !!parent.series; enabled: !root.backend.busy
                    onClicked: { root.backend.continueWoodpecker(); if (root.backend.puzzles.active) root.close() }
                }
                TButton { text: qsTr("Abandonner la série"); visible: !!parent.series; onClicked: root.backend.stopWoodpecker() }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid }
            TButton {
                objectName: "harvestMates"; text: qsTr("Tirer des mats de la bibliothèque"); enabled: !root.backend.busy
                ToolTip.visible: hovered
                ToolTip.text: qsTr("Les mats en un, deux ou trois coups qui terminent vos parties, quand chaque coup du vainqueur était le seul à forcer le mat.")
                onClicked: root.backend.harvestLibraryMates()
            }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap; color: palette.placeholderText
                text: qsTr("Chaque puzzle est choisi près de votre classement, qui évolue comme un Elo. Au dernier coup, tout mat est accepté. Un indice ou la solution comptent comme un échec. Un puzzle manqué revient le lendemain, puis trois et sept jours après chaque réussite.")
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid; visible: root.worked.length > 0 }
            Label { text: qsTr("Vos résultats par thème"); font.bold: true; visible: root.worked.length > 0 }
            Repeater {
                model: root.worked
                RowLayout {
                    required property var modelData
                    required property int index
                    Layout.fillWidth: true; spacing: 10
                    Label { text: root.themeLabel(modelData.tag); Layout.preferredWidth: 190; elide: Text.ElideRight }
                    ProgressBar { from: 0; to: 100; value: modelData.success; Layout.fillWidth: true }
                    Label { text: qsTr("%1 % sur %2").arg(modelData.success).arg(modelData.attempts); Layout.preferredWidth: 110; color: palette.placeholderText }
                    TButton {
                        objectName: "trainTheme" + index; text: qsTr("Travailler"); accent: index === 0; enabled: !root.backend.busy
                        onClicked: { root.backend.startPuzzle(modelData.tag, ""); if (root.backend.puzzles.active) root.close() }
                    }
                }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; opacity: .4; color: palette.mid }
            Label { text: qsTr("Importer la base Lichess"); font.bold: true }
            Label {
                Layout.fillWidth: true; wrapMode: Text.WordWrap
                text: qsTr("Environ 5 millions de puzzles notés, sous licence CC0. Téléchargez « lichess_db_puzzle.csv.zst » (≈ 280 Mo) depuis le site, puis importez-le ici : le fichier compressé est lu directement.")
            }
            Flow {
                Layout.fillWidth: true; spacing: 8
                TButton { text: qsTr("Ouvrir la page de téléchargement"); onClicked: Qt.openUrlExternally("https://database.lichess.org/#puzzles") }
                RowLayout {
                    Label { text: qsTr("Nombre max.") }
                    TSpinBox { id: maxPuzzles; from: 1000; to: 6000000; stepSize: 50000; value: 300000; editable: true }
                }
                RowLayout {
                    Label { text: qsTr("Classement") }
                    TSpinBox { id: minRating; from: 400; to: 3000; stepSize: 100; value: 600; editable: true }
                    Label { text: "–" }
                    TSpinBox { id: maxRating; from: 600; to: 3500; stepSize: 100; value: 3000; editable: true }
                }
                TButton { objectName: "importPuzzles"; text: qsTr("Importer le fichier…"); enabled: !root.backend.busy; onClicked: puzzleFile.open() }
                TButton { text: qsTr("Annuler"); visible: root.backend.busy; onClicked: root.backend.cancelTask() }
            }
            Label { visible: root.backend.busy; text: root.backend.taskStatus; Layout.fillWidth: true; wrapMode: Text.WordWrap }
        }
    }
    Native.FileDialog {
        id: puzzleFile; title: qsTr("Base de puzzles Lichess")
        nameFilters: [qsTr("Puzzles Lichess (*.csv *.csv.zst *.zst)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.importPuzzles(selectedFile, maxPuzzles.value, minRating.value, maxRating.value)
    }
}

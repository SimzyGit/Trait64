// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que le moteur et Maia font de vos parties, le jour et la nuit.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
SettingsPage {
    id: page
    SettingsPage.Heading { text: qsTr("Bilan de partie") }
    RowLayout {
        visible: judge.useful; Layout.fillWidth: true; spacing: 12
        SettingsPage.Name { Layout.minimumWidth: Math.min(implicitWidth, 110 * page.p.textScale); text: qsTr("Moteur des bilans"); color: page.p.foreground }
        EnginePicker { id: judge; Layout.fillWidth: true }
    }
    SettingsPage.Toggle { key: "smartReview"; text: qsTr("Insister où ça bouge"); hint: qsTr("Le second passage cherche plus loin aux moments où l’évaluation change, et moins longtemps quand rien ne se passe ou que la partie est décidée.") }
    SettingsPage.Toggle { key: "reviewAfterGame"; text: qsTr("Bilan de la partie à la fin") }
    SettingsPage.Heading { text: qsTr("Pendant l’analyse") }
    SettingsPage.Toggle { key: "cloudEval"; text: qsTr("Analyses de Lichess (nuage)"); hint: qsTr("Montre aussitôt l’analyse que Lichess garde pour la position, souvent plus profonde. La position est envoyée à Lichess.") }
    SettingsPage.Toggle { key: "treeEval"; text: qsTr("Évaluer les coups de l’arbre"); hint: qsTr("L’évaluation du moteur pour chaque coup de l’arbre, à côté de son score.") }
    SettingsPage.Number { key: "humanElo"; label: qsTr("Niveau simulé par Maia"); from: 0; to: 2600; stepSize: 100; hint: qsTr("D’après vos dernières parties classées ; 1500 si vous n’en avez pas.")
             textFromValue: v => v ? String(v) : qsTr("le mien"); valueFromText: t => parseInt(t) || 0 }
    SettingsPage.Heading { text: qsTr("Analyse de nuit") }
    SettingsPage.Toggle { key: "nightAnalysis"; text: qsTr("Analyser mes nouvelles parties chaque nuit") }
    SettingsPage.Toggle { key: "nightRepertoires"; text: qsTr("Vérifier aussi mes répertoires"); hint: qsTr("Le moteur relit vos lignes et signale au matin les coups qu’il met en doute.") }
    ColumnLayout {
        visible: !!page.p.nightAnalysis || !!page.p.nightRepertoires; Layout.fillWidth: true; spacing: 12
        SettingsPage.Number { key: "nightHour"; label: qsTr("Commencer à"); from: 0; to: 23; textFromValue: v => String(v).padStart(2, "0") + ":00"; valueFromText: t => parseInt(t) || 0 }
        SettingsPage.Number { key: "nightEnd"; label: qsTr("S’arrêter à"); from: 0; to: 23; textFromValue: v => String(v).padStart(2, "0") + ":00"; valueFromText: t => parseInt(t) || 0 }
        SettingsPage.Number { key: "nightGames"; label: qsTr("Parties par nuit, au plus"); from: 1; to: 500 }
        SettingsPage.Toggle { key: "nightPower"; text: qsTr("Attendre que l’ordinateur soit branché") }
    }
    TButton { visible: !page.panel.phone; text: qsTr("Analyses en arrière-plan…"); onClicked: page.panel.ask("queue") }
}

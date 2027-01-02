// SPDX-License-Identifier: AGPL-3.0-or-later
// Jouer contre l’ordinateur, s’entraîner, réviser.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
SettingsPage {
    id: page
    SettingsPage.Heading { text: qsTr("Jouer contre l’ordinateur") }
    SettingsPage.Toggle { key: "playCoach"; text: qsTr("Le coach me prévient des gaffes") }
    SettingsPage.Toggle { key: "playFeedback"; text: qsTr("Noter chaque coup : bon, moyen ou mauvais, sans la solution") }
    SettingsPage.Toggle { key: "premove"; text: qsTr("Coup anticipé contre l’ordinateur")
             hint: qsTr("Jouez pendant que l’ordinateur réfléchit : votre coup part dès sa réponse, s’il est encore légal. Un clic ailleurs l’annule.") }
    SettingsPage.Number { key: "playTakeBacks"; label: qsTr("Reprises de coup"); from: -1; to: 5; textFromValue: v => v < 0 ? qsTr("sans limite") : String(v); valueFromText: t => { const n = parseInt(t); return isNaN(n) ? -1 : n } }
    SettingsPage.Toggle { key: "endgameTables"; text: qsTr("Jouer les finales contre les tables"); hint: qsTr("Jusqu’à sept pièces, les tables répondent sans une erreur, donnent la distance au mat et signalent le coup qui change le résultat. Sans vos propres tables, elles sont lues sur Lichess.") }
    SettingsPage.Heading { text: qsTr("Entraînement") }
    SettingsPage.Number { key: "workGoal"; label: qsTr("Minutes de travail par semaine"); from: 0; to: 3000; stepSize: 30; textFromValue: v => v ? String(v) : qsTr("aucun"); valueFromText: t => parseInt(t) || 0 }
    SettingsPage.Number { key: "dailyGoal"; label: qsTr("Objectif de révisions par jour"); from: 1; to: 1000 }
    SettingsPage.Number { key: "recallTarget"; label: qsTr("Rappel visé, en %"); from: 70; to: 97 }
    SettingsPage.Toggle { key: "puzzleFade"; text: qsTr("Les pièces s’effacent peu à peu : gardez la position en tête") }
    SettingsPage.Toggle { key: "reviewNewGames"; text: qsTr("Relire les nouvelles parties après chaque synchronisation") }
    SettingsPage.Toggle { key: "childMode"; text: qsTr("Mode enfant")
             hint: qsTr("Les leçons sont lues à voix haute, un indice vient tout seul quand une position dure, et chaque exercice rapporte des étoiles.") }
}

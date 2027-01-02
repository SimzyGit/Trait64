// SPDX-License-Identifier: AGPL-3.0-or-later
// Où en est l'exercice en cours, en une ligne : partagé par l'ordinateur et le téléphone.
import QtQuick
QtObject {
    id: root
    property var backend
    readonly property var state: backend.state
    readonly property var puzzles: backend.puzzles
    readonly property var rush: puzzles.rush || ({})
    readonly property var series: puzzles.series || ({})
    readonly property string text: line + (line && backend.preferences.childMode ? "  ·  ★ " + backend.preferences.childStars : "")
    readonly property var sprint: backend.repertoireSprint
    readonly property string line: rush.active ? rushLine(rush)
        : sprint.active ? rushLine(sprint)
        : series.active ? (series.name ? series.name + " · " : "") + qsTr("%1 sur %2").arg(Math.min(series.index + 1, series.count)).arg(series.count) + " · ✓ " + series.solved
            + (series.minutes ? " · " + Math.floor((series.remaining || 0) / 60) + ":" + String((series.remaining || 0) % 60).padStart(2, "0") : "")
        : puzzles.active ? (puzzles.current.review ? qsTr("Révision d’un puzzle manqué · ") : "") + qsTr("Puzzle %1 · votre classement %2").arg(puzzles.current.rating).arg(puzzles.rating) + originLine(puzzles.current.origin)
        : state.questions ? controller.counted(qsTr("Questions · %1 point(s) sur %2").arg(state.guessFound).arg(state.guessAsked))
        : state.lessonCount > 0 ? controller.counted(qsTr("Leçon · chapitre %1 sur %2 · %3 coup(s) trouvé(s) sur %4").arg(state.lessonIndex).arg(state.lessonCount).arg(state.lessonFound).arg(state.lessonAsked))
        : state.guessing ? controller.counted(qsTr("Deviner le coup · %1 trouvé(s) sur %2").arg(state.guessFound).arg(state.guessAsked))
        : state.training ? (state.repertoireTraining > 0 ? qsTr("Retrouver le coup") : qsTr("Retrouver la ligne")) + " · " + state.trainingProgress : ""
    // D'où vient la position : la partie, et le coup qu'on y avait joué.
    function originLine(origin) {
        if (!origin || !origin.game) return ""
        return " · " + qsTr("%1 – %2, %3 : vous aviez joué %4").arg(origin.white).arg(origin.black).arg(String(origin.date).slice(0, 4)).arg(origin.played)
            + (origin.times > 1 ? " · " + qsTr("%1 fois").arg(origin.times) : "")
    }
    function rushLine(rush) {
        const lives = "♥♥♥".slice(0, Math.max(0, 3 - rush.errors)) + "♡♡♡".slice(0, Math.min(3, rush.errors))
        const time = rush.seconds > 0 ? " · " + Math.floor(rush.remaining / 60) + ":" + String(rush.remaining % 60).padStart(2, "0") : ""
        const who = rush.duel ? rush.duel.names[rush.duel.turn] + " · " : ""
        return who + controller.counted(qsTr("Course · %1 résolu(s)").arg(rush.score)) + " · " + lives + time
    }
}

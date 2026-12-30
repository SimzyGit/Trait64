// SPDX-License-Identifier: AGPL-3.0-or-later
// Le programme du jour et la séance de vingt minutes, tirés de vos données : cartes dues,
// erreurs, thème le plus faible. L'ordinateur et le téléphone affichent le même.
import QtQuick
QtObject {
    id: root
    property var backend
    property var themeLabel: tag => tag
    signal tool(string name) // « stoyko », « mind », « judge », « formations », « endgames »
    readonly property var p: backend.puzzles || ({})
    readonly property int due: backend.stats.due || 0
    readonly property var weak: (p.themes || []).filter(t => t.attempts >= 5 && t.success < 70).sort((x, y) => x.success - y.success)[0]
    readonly property var items: {
        const list = [], daily = p.daily || {}, stocked = (p.total || 0) > 0
        if (stocked) list.push({title: qsTr("Puzzle du jour"), detail: daily.done ? controller.counted(qsTr("fait · série de %1 jour(s)").arg(daily.streak || 0)) : controller.counted(qsTr("série en cours : %1 jour(s)").arg(daily.streak || 0)), run: () => backend.startDailyPuzzle()})
        if (due > 0) list.push({title: qsTr("Réviser vos cartes"), detail: controller.counted(qsTr("%1 carte(s) à revoir aujourd’hui").arg(due)), run: () => backend.nextDueCard()})
        if ((p.mine || 0) > 0) list.push({title: qsTr("Vos erreurs"), detail: controller.counted(qsTr("%1 puzzle(s) tiré(s) de vos parties").arg(p.mine)), run: () => backend.startPuzzle("", "mine")})
        if (weak) list.push({title: qsTr("Votre point faible"), detail: qsTr("%1 : %2 % de réussite").arg(themeLabel(weak.tag)).arg(weak.success), run: () => backend.startPuzzle(weak.tag, "")})
        else if (stocked) list.push({title: qsTr("Puzzles variés"), detail: qsTr("pour situer vos points faibles"), run: () => backend.startPuzzle("", "")})
        list.push({title: qsTr("Calcul"), detail: qsTr("vérifier une variante sans bouger les pièces (exercice de Stoyko)"), run: () => tool("stoyko")})
        if (stocked) list.push({title: qsTr("Visualisation"), detail: qsTr("suivre une suite de coups de tête"), run: () => tool("mind")})
        return list
    }
    // Vingt minutes partagées entre ce qui presse (cartes dues, erreurs, thème faible) et ce
    // qui fait progresser (jugement, structures, finales).
    function session() {
        const steps = [], engine = !!backend.preferences.enginePath
        if (due > 0) steps.push({title: qsTr("Réviser vos cartes"), weight: 4, run: () => backend.nextDueCard()})
        if ((p.mine || 0) > 0) steps.push({title: qsTr("Vos erreurs"), weight: 4, run: () => backend.startPuzzle("", "mine")})
        if ((p.total || 0) > 0) steps.push(weak ? {title: qsTr("Votre point faible : %1").arg(themeLabel(weak.tag)), weight: 5, run: () => backend.startPuzzle(weak.tag, "")}
                                                : {title: qsTr("Puzzles variés"), weight: 5, run: () => backend.startPuzzle("", "")})
        if (engine) steps.push({title: qsTr("Juger la position"), weight: 3, run: () => tool("judge")})
        steps.push({title: qsTr("Structures de pions"), weight: 4, run: () => tool("formations")})
        if (engine) steps.push({title: qsTr("Positions à jouer"), weight: 4, run: () => tool("endgames")})
        const total = steps.reduce((sum, s) => sum + s.weight, 0)
        return steps.map(s => ({title: s.title, minutes: 20 * s.weight / total, run: s.run}))
    }
}

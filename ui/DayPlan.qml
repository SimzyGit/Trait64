// SPDX-License-Identifier: AGPL-3.0-or-later
// Le programme du jour et la séance de vingt minutes, tirés de vos données : cartes dues,
// erreurs, thème le plus faible. L'ordinateur et le téléphone affichent le même.
import QtQuick
QtObject {
    id: root
    property var backend
    property var themeLabel: tag => tag
    signal tool(string name) // « stoyko », « mind », « judge », « formations », « endgames », « programme »…
    readonly property var p: backend.puzzles || ({})
    readonly property int due: backend.stats.due || 0
    readonly property var weak: (p.themes || []).filter(t => t.attempts >= 5 && t.success < 70).sort((x, y) => x.success - y.success)[0]
    readonly property var items: {
        const list = [], daily = p.daily || {}, stocked = (p.total || 0) > 0
        const goal = backend.preferences.programme || {}
        if (goal.date && new Date(goal.date + "T23:59") > Date.now()) {
            const left = Math.round((new Date(goal.date + "T12:00") - new Date().setHours(12, 0, 0, 0)) / 864e5)
            list.push({title: goal.event || qsTr("Votre tournoi"), detail: controller.counted(qsTr("dans %1 jour(s) : le programme du jour").arg(left)), run: () => tool("programme")})
        }
        if (backend.preferences.nightDoubts > 0) list.push({title: qsTr("Répertoire vérifié cette nuit"), detail: controller.counted(qsTr("%1 coup(s) mis en doute par le moteur").arg(backend.preferences.nightDoubts)), run: () => { backend.setPreference("nightDoubts", 0); tool("repertoires") }})
        if (stocked) list.push({title: qsTr("Puzzle du jour"), detail: daily.done ? controller.counted(qsTr("fait · série de %1 jour(s)").arg(daily.streak || 0)) : controller.counted(qsTr("série en cours : %1 jour(s)").arg(daily.streak || 0)), run: () => backend.startDailyPuzzle()})
        if (due > 0) list.push({title: qsTr("Réviser vos cartes"), detail: controller.counted(qsTr("%1 carte(s) à revoir aujourd’hui").arg(due)), run: () => backend.nextDueCard()})
        if ((p.mine || 0) > 0) list.push({title: qsTr("Vos erreurs"), detail: controller.counted(qsTr("%1 puzzle(s) tiré(s) de vos parties").arg(p.mine)), run: () => backend.startPuzzle("", "mine")})
        if (weak) list.push({title: qsTr("Votre point faible"), detail: qsTr("%1 : %2 % de réussite").arg(themeLabel(weak.tag)).arg(weak.success), run: () => backend.startPuzzle(weak.tag, "")})
        else if (stocked) list.push({title: qsTr("Puzzles variés"), detail: qsTr("pour situer vos points faibles"), run: () => backend.startPuzzle("", "")})
        list.push({title: qsTr("Calcul"), detail: qsTr("vérifier une variante sans bouger les pièces (exercice de Stoyko)"), run: () => tool("stoyko")})
        if (stocked) list.push({title: qsTr("Visualisation"), detail: qsTr("suivre une suite de coups de tête"), run: () => tool("mind")})
        return list
    }
    // Dix minutes avant une ronde : des tactiques faciles pour se mettre en route, rien d'épuisant.
    function warmup(surprise) {
        const steps = []
        if ((p.total || 0) > 0) steps.push({title: qsTr("Mats en deux"), minutes: 4, run: () => backend.startPuzzle("mateIn2", "")})
        if (backend.repertoires.length) steps.push({title: qsTr("Une position de votre répertoire"), minutes: 3, run: surprise})
        if ((p.total || 0) > 0) steps.push({title: qsTr("Pièces sans défense"), minutes: 3, run: () => backend.startPuzzle("hangingPiece", "")})
        return steps.length ? steps : [{title: qsTr("Calcul de tête"), minutes: 10, run: () => tool("mind")}]
    }
    // Les séances qu'un programme peut demander, chacune avec ce qui l'ouvre.
    readonly property var works: ({
        weak: {name: qsTr("Point faible"), run: () => backend.startPuzzle(weak ? weak.tag : "", "")},
        puzzles: {name: qsTr("Puzzles variés"), run: () => backend.startPuzzle("", "")},
        mistakes: {name: qsTr("Vos erreurs"), run: () => backend.startPuzzle("", "mine")},
        cards: {name: qsTr("Réviser vos cartes"), run: () => backend.nextDueCard()},
        endgames: {name: qsTr("Finales"), run: () => tool("endgames")},
        openings: {name: qsTr("Répertoire"), run: () => tool("repertoires")},
        sprint: {name: qsTr("Répertoire contre la montre"), run: () => tool("repertoires")},
        mind: {name: qsTr("Calcul de tête"), run: () => tool("mind")},
        play: {name: qsTr("Une partie à votre cadence"), run: () => tool("play")},
        review: {name: qsTr("Bilan d’une partie"), run: () => tool("review")},
        rest: {name: qsTr("Repos"), run: null}})
    // La semaine selon le temps de chaque jour (minutes, du lundi au dimanche) et ce que disent
    // vos parties. Chaque travail a un poids ; le plus en retard sur sa part passe d'abord, et
    // jamais deux fois le même jour. Rend, par jour, [{key, minutes, name, why, run}].
    function week(minutes, leak) {
        const engine = !!backend.preferences.enginePath, stocked = (p.total || 0) > 0
        const first = remedy(backend.weakestSkill(), engine), pool = []
        const add = (key, weight, why, more) => pool.push(Object.assign({key: key, weight: weight, why: why, given: 0}, works[key] || {}, more || {}))
        if (first) add("skill", 6, qsTr("votre domaine le plus faible face à vos adversaires"), {name: first.title, run: first.run})
        if (leak) add("opening", 4, qsTr("%1 points perdus en %2 parties").arg(Number(leak.lost).toLocaleString(Qt.locale(), "f", 1)).arg(leak.games), {name: leak.eco + " " + leak.name, run: () => tool("repertoires")})
        else add("openings", 3, qsTr("garder vos lignes en mémoire"))
        if ((p.mine || 0) > 0) add("mistakes", 5, controller.counted(qsTr("%1 faute(s) de vos parties à revoir").arg(p.mine)))
        if (due > 0) add("cards", 3, controller.counted(qsTr("%1 carte(s) à revoir").arg(due)))
        if (stocked) weak ? add("weak", 3, qsTr("%1 : %2 % de réussite").arg(themeLabel(weak.tag)).arg(weak.success)) : add("puzzles", 3, qsTr("pour situer vos points faibles"))
        if (stocked) add("mind", 2, qsTr("calculer sans bouger les pièces"))
        if (engine) add("endgames", 2, qsTr("gagner ce qui est gagné"))
        const longest = minutes.indexOf(Math.max(...minutes))
        return minutes.map((time, day) => {
            if (!time) return []
            const out = []
            let rest = time
            // Le jour le plus libre : une vraie partie, puis son bilan.
            if (day === longest && time >= 60) {
                out.push(Object.assign({key: "play", why: qsTr("le jour où vous avez le plus de temps"), minutes: time - 20}, works.play), Object.assign({key: "review", why: qsTr("tant qu’elle est fraîche"), minutes: 20}, works.review))
                rest = 0
            }
            for (let blocks = rest >= 45 ? 3 : rest >= 20 ? 2 : 1; rest > 0 && blocks > 0; --blocks) {
                const next = pool.filter(w => !out.some(o => o.key === w.key)).sort((a, b) => a.given / a.weight - b.given / b.weight || b.weight - a.weight)[0]
                if (!next) break
                const part = Math.round(rest / blocks)
                next.given += part; rest -= part
                out.push({key: next.key, name: next.name, why: next.why, run: next.run, minutes: part})
            }
            return out
        })
    }
    // L'exercice qui répond au domaine où l'on cède le plus à ses adversaires.
    function remedy(skill, engine) {
        const stocked = (p.total || 0) > 0
        if (skill === "defense" && stocked) return {title: qsTr("Votre défense : trouver le seul coup"), run: () => backend.startPuzzle("defensiveMove", "")}
        if (skill === "conversion" && stocked) return {title: qsTr("Vos gains : conclure une position gagnante"), run: () => backend.startPuzzle("crushing", "")}
        if (skill === "endgame") return engine ? {title: qsTr("Vos finales : à jouer contre le moteur"), run: () => tool("endgames")}
                                       : stocked ? {title: qsTr("Vos finales"), run: () => backend.startPuzzle("endgame", "")} : null
        if (skill === "openingExit") return {title: qsTr("Vos sorties d’ouverture : les structures"), run: () => tool("formations")}
        if (skill === "strategy" && engine) return {title: qsTr("Votre jugement stratégique"), run: () => tool("judge")}
        if (skill === "tactics" && stocked) return {title: qsTr("Votre tactique : %1").arg(weak ? themeLabel(weak.tag) : qsTr("puzzles variés")), run: () => backend.startPuzzle(weak ? weak.tag : "", "")}
        return null
    }
    // Vingt minutes partagées entre ce qui presse (cartes dues, erreurs), le domaine le plus
    // faible, qui prend la plus grosse part, et un peu de tout le reste.
    function session() {
        const steps = [], engine = !!backend.preferences.enginePath, skill = backend.weakestSkill()
        const first = remedy(skill, engine)
        if (due > 0) steps.push({title: qsTr("Réviser vos cartes"), weight: 4, run: () => backend.nextDueCard()})
        if (first) steps.push({title: first.title, weight: 7, run: first.run})
        if ((p.mine || 0) > 0) steps.push({title: qsTr("Vos erreurs"), weight: 4, run: () => backend.startPuzzle("", "mine")})
        if ((p.total || 0) > 0 && skill !== "tactics")
            steps.push(weak ? {title: qsTr("Votre point faible : %1").arg(themeLabel(weak.tag)), weight: 5, run: () => backend.startPuzzle(weak.tag, "")}
                            : {title: qsTr("Puzzles variés"), weight: 5, run: () => backend.startPuzzle("", "")})
        if (engine && skill !== "strategy") steps.push({title: qsTr("Juger la position"), weight: 3, run: () => tool("judge")})
        if (skill !== "openingExit") steps.push({title: qsTr("Structures de pions"), weight: 3, run: () => tool("formations")})
        if (engine && skill !== "endgame") steps.push({title: qsTr("Positions à jouer"), weight: 3, run: () => tool("endgames")})
        // Des étapes de moins de trois minutes n'apprennent rien : on garde les plus utiles.
        while (steps.length > 5) steps.splice(steps.map(s => s.weight).lastIndexOf(Math.min(...steps.map(s => s.weight))), 1)
        const total = steps.reduce((sum, s) => sum + s.weight, 0)
        return steps.map(s => ({title: s.title, minutes: 20 * s.weight / total, run: s.run}))
    }
}

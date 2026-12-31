// SPDX-License-Identifier: AGPL-3.0-or-later
.pragma library
// Les chances de gain du camp au trait, de 0 à 100, d'après une ligne du moteur.
function mover(line, white) {
    const chances = line.scoreType === "mate" ? (line.winner > 0 ? 100 : 0) : 50 + 50 * (2 / (1 + Math.exp(-0.00368208 * line.cp)) - 1)
    return white ? chances : 100 - chances
}
// Les lignes qui valent la meilleure ; aucune s'il n'y a pas de quoi comparer.
function good(lines, white) {
    if (!lines || lines.length < 2 || lines[0].depth < 10) return []
    const best = mover(lines[0], white)
    return lines.filter(l => mover(l, white) >= best - Math.max(5, best * .1))
}
function first(line) { return String(line.uci || "").split(" ")[0] }

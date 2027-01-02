// SPDX-License-Identifier: AGPL-3.0-or-later
.pragma library
// Ce que le logiciel a compris d'une phrase, sous la forme d'une recherche de la liste.
function asSearch(read) {
    return {text: read.query, result: Math.max(0, ["", "1-0", "0-1", "1/2-1/2", "*"].indexOf(read.result)),
            favorite: read.favorite, position: false, pawns: false, trash: false, filters: read.filters}
}

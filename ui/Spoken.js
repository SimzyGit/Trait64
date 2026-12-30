// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce qu'un lecteur d'écran dit d'une commande qui n'a pas de texte à elle.
.pragma library

// L'étiquette ou la case à cocher placée juste avant ce champ, ou avant la rangée qui le contient.
function before(field) {
    for (let item = field, level = 0; item && item.parent && level < 3; item = item.parent, ++level) {
        let name = ""
        const all = item.parent.children // une liste de Qt : elle se lit par indice
        for (let i = 0; i < all.length; ++i) {
            const other = all[i]
            if (other === item)
                break
            if (typeof other.text === "string" && other.text.length > 1 && (other.elide !== undefined || other.checkable))
                name = other.text
        }
        if (name)
            return name
    }
    return ""
}

// Les textes d'une ligne de liste, dans l'ordre où ils se lisent.
function inside(item, level) {
    if (!item || !item.visible || level > 4)
        return ""
    if (typeof item.text === "string" && item.text)
        return item.text
    const parts = []
    for (let i = 0; i < item.children.length; ++i) {
        const text = inside(item.children[i], (level || 0) + 1)
        if (text)
            parts.push(text)
    }
    return parts.join(", ")
}

// SPDX-License-Identifier: AGPL-3.0-or-later
// Les couleurs choisies, pour les fenêtres de dialogue et l'application du téléphone. Elles se
// posent d'un bloc (`changed` puis `palette = …`) : une par une, chacune reparcourt toute la
// fenêtre, et changer de thème se voyait.
import QtQuick

Palette {
    readonly property var chosen: controller.preferences
    readonly property color accent: chosen.accentColor
    window: chosen.background; windowText: chosen.foreground
    base: chosen.panel; text: chosen.foreground
    button: chosen.panel; buttonText: chosen.foreground
    mid: chosen.line; midlight: chosen.line; shadow: chosen.line; alternateBase: chosen.raised
    highlight: accent; highlightedText: contrast(accent)
    placeholderText: chosen.muted
    dark: chosen.muted; light: chosen.foreground; brightText: chosen.foreground
    // Le groupe « désactivé » ne suit pas les lignes ci-dessus : sans elles, un bouton grisé
    // se peint en blanc dans un thème sombre.
    disabled.window: chosen.background; disabled.windowText: chosen.muted; disabled.base: chosen.panel; disabled.text: chosen.muted
    disabled.button: chosen.panel; disabled.buttonText: chosen.foreground; disabled.mid: chosen.line; disabled.alternateBase: chosen.raised
    function contrast(c) {
        const linear = v => v <= .04045 ? v / 12.92 : Math.pow((v + .055) / 1.055, 2.4)
        return .2126 * linear(c.r) + .7152 * linear(c.g) + .0722 * linear(c.b) > .179 ? "#171b21" : "#ffffff"
    }
}

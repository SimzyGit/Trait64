// SPDX-License-Identifier: AGPL-3.0-or-later
// Une fenêtre secondaire créée à sa première ouverture, et gardée ensuite : la trentaine
// de dialogues construits d'emblée prenait plus d'un tiers du démarrage, pour des fenêtres
// que la plupart des séances n'ouvrent jamais.
//   LazyDialog { id: reviewDialog; Review { backend: controller } }
// open(), close() et shown servent comme sur le dialogue ; load() le crée et le rend,
// pour ses autres fonctions.
import QtQuick
import QtQuick.Controls

Loader {
    id: lazy
    default property Component body
    readonly property bool shown: !!item && item.visible
    sourceComponent: body
    active: typeof win !== "undefined" && win.preloadDialogs // la fenêtre principale ; vrai pendant les tests
    // Toute la fenêtre, pour que le dialogue s'y centre comme avant ; un Loader ne prend
    // pas les clics, ils passent au travers.
    anchors.fill: parent
    // La langue a changé fenêtre fermée : ses rangées garderaient la largeur des anciens
    // textes. Elle est refaite à l'ouverture suivante.
    readonly property string language: controller.preferences.language
    property bool stale: false
    onLanguageChanged: stale = !!item && !item.visible && !(typeof win !== "undefined" && win.preloadDialogs)
    function load() {
        if (stale && !shown) active = false
        stale = false
        active = true
        return item
    }
    function open() { load().open() }
    function close() { if (item) item.close() }
}

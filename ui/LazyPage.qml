// SPDX-License-Identifier: AGPL-3.0-or-later
// Une page bâtie à sa première visite, puis gardée : celles qu'une séance n'ouvre pas ne
// coûtent rien au démarrage.
//   LazyPage { index: 6; Players { backend: controller } }
import QtQuick

Loader {
    id: lazy
    property int index
    default property Component body
    sourceComponent: body
    active: win.preloadDialogs || win.page === index
    // Une fois bâtie, la page reste : la liaison cède la place à une valeur fixe.
    property Connections watcher: Connections {
        target: win
        function onPageChanged() { if (win.page === lazy.index) lazy.active = true }
    }
    onLoaded: active = true
}

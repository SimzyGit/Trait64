// SPDX-License-Identifier: AGPL-3.0-or-later
// La fenêtre des bases, à la manière de ChessBase : les bases en icônes, rangées par
// catégorie à gauche ; un double-clic ouvre la liste de leurs parties.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    required property var backend
    readonly property var prefs: backend.preferences
    readonly property real scale: prefs.uiScale
    readonly property real textScale: prefs.textScale
    property string category: "all"
    property double selectedId: 0
    property bool details: false
    // Les bases choisies ensemble : Ctrl-clic, Maj-clic, Ctrl+A ou les cases à cocher.
    // `selectedId` est la dernière touchée.
    property var picked: []
    readonly property bool several: picked.length > 1
    signal openBase(double id)
    signal openBases(var ids)
    signal mergeBases(var ids)
    signal reportBase(var base)
    signal importGames()
    signal openLibrary()
    signal editTags(var base)
    signal editFolder(var ids, string folder)
    signal removeBase(double id)
    signal removePlayer(double id)
    // Le catalogue s'ouvre à la place des bases : ce qu'on a et ce qu'on peut avoir tiennent
    // dans la même colonne de gauche.
    readonly property bool fetching: category.indexOf("get:") === 0
    function download(what) { category = "get:" + (what || "Grandes bases") }

    // La catégorie se lit dans l'identifiant de la base : « lichess:… » et « chesscom:… »
    // pour les comptes, « prep: » pour les préparations, « reference: » pour la référence.
    function kindOf(b) {
        var slug = String(b.slug || "")
        if (slug.indexOf("prep:") === 0) return "prep"
        if (slug.indexOf("reference:") === 0) return "reference"
        if (/^(lichess|chesscom|chess\.com):/.test(slug)) return "account"
        if (b.purpose === "study") return "study"
        return "mine"
    }
    readonly property var categories: {
        var list = [{key: "all", text: qsTr("Toutes les bases"), icon: "database"},
                    {key: "mine", text: qsTr("Mes bases"), icon: "folder"},
                    {key: "account", text: qsTr("Comptes en ligne"), icon: "accounts"},
                    {key: "prep", text: qsTr("Préparations"), icon: "preparation"},
                    {key: "reference", text: qsTr("Référence"), icon: "reference"},
                    {key: "study", text: qsTr("Études"), icon: "studies"}]
        // Les dossiers, en arbre : « Tournois/2026 » se range sous « Tournois ».
        folders.forEach(function(path) {
            var levels = path.split("/")
            list.push({key: "/" + path, text: levels[levels.length - 1], icon: "folder", depth: levels.length - 1})
        })
        var tags = {}
        backend.sources.forEach(function(b) { (b.tags || []).forEach(function(t) { tags[t] = true }) })
        Object.keys(tags).sort().forEach(function(t) { list.push({key: "#" + t, text: "#" + t, icon: "tag"}) })
        list.push({key: "", text: qsTr("À télécharger"), heading: true})
        return list.concat(shelves.list.map(function(s) { return {key: "get:" + s.key, text: s.text, icon: s.icon} }))
    }
    CatalogShelves { id: shelves }
    readonly property var folders: {
        var all = {}
        backend.sources.forEach(function(b) {
            var levels = (b.folder || "").split("/")
            for (var i = 1; levels[0] && i <= levels.length; ++i) all[levels.slice(0, i).join("/")] = true
        })
        return Object.keys(all).sort(function(a, b) { return a.localeCompare(b) })
    }
    function count(key) { return backend.sources.filter(function(b) { return matches(b, key, "") }).length }
    function matches(b, key, text) {
        if (text && String(b.title).toLocaleLowerCase().indexOf(text) < 0) return false
        if (key === "all") return true
        if (key.charAt(0) === "/") return ((b.folder || "") + "/").indexOf(key.slice(1) + "/") === 0
        if (key.charAt(0) === "#") return (b.tags || []).indexOf(key.slice(1)) >= 0
        return kindOf(b) === key
    }
    readonly property var shown: {
        var text = filter.text.toLocaleLowerCase()
        return backend.sources.filter(function(b) { return root.matches(b, root.category, text) })
    }
    readonly property var selected: backend.sources.find(function(b) { return Number(b.id) === Number(root.selectedId) }) || null
    function tint(kind) {
        return kind === "account" ? "#2f7d4f" : kind === "prep" ? "#b5642a" : kind === "reference" ? "#7a4fa3"
             : kind === "study" ? "#3c7f99" : root.prefs.accentColor
    }
    function gamesText(n) { return n === 1 ? qsTr("1 partie") : qsTr("%L1 parties").arg(n || 0) }

    function isPicked(id) { return picked.indexOf(Number(id)) >= 0 }
    function toggle(id) {
        id = Number(id)
        picked = isPicked(id) ? picked.filter(function(other) { return other !== id }) : picked.concat([id])
        selectedId = isPicked(id) ? id : picked.length ? picked[picked.length - 1] : 0
    }
    function pick(id, index, modifiers) {
        if (modifiers & Qt.ControlModifier) { toggle(id); return }
        var from = shown.findIndex(function(b) { return Number(b.id) === Number(root.selectedId) })
        if ((modifiers & Qt.ShiftModifier) && from >= 0)
            picked = shown.slice(Math.min(from, index), Math.max(from, index) + 1).map(function(b) { return Number(b.id) })
        else { picked = [Number(id)]; selectedId = id }
    }
    function pickAll() { picked = shown.map(function(b) { return Number(b.id) }); if (picked.length) selectedId = picked[0] }
    // Le menu d'une base choisie avec d'autres vaut pour toutes.
    function showMenu(id) { if (!isPicked(id)) pick(id, 0, 0); selectedId = id; baseMenu.popup() }
    // Une base supprimée quitte le choix.
    Connections { target: root.backend; function onSourcesChanged() {
        var known = root.backend.sources.map(function(b) { return Number(b.id) })
        var left = root.picked.filter(function(id) { return known.indexOf(id) >= 0 })
        if (left.length !== root.picked.length) root.picked = left
    } }
    Shortcut { sequences: [StandardKey.SelectAll]; enabled: root.visible && !filter.activeFocus; onActivated: root.pickAll() }

    RowLayout {
        anchors.fill: parent
        spacing: 0
        // Les catégories, comme l'arbre de gauche de la fenêtre des bases.
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: Math.round(204 * root.textScale)
            color: root.prefs.panel
            border.color: root.prefs.edge
            ListView {
                id: categoryList
                objectName: "baseCategories"
                anchors.fill: parent
                anchors.margins: 6
                clip: true
                spacing: 1
                // Les lignes changent de hauteur après la première mise en page.
                onContentHeightChanged: returnToBounds()
                model: root.categories
                ScrollBar.vertical: ScrollBar {}
                delegate: ItemDelegate {
                    id: entry
                    required property var modelData
                    readonly property bool heading: !!modelData.heading
                    readonly property bool active: !heading && root.category === modelData.key
                    width: categoryList.width
                    height: Math.round((heading ? 36 : 28) * root.textScale)
                    enabled: !heading
                    highlighted: active
                    topPadding: 0; bottomPadding: 0
                    Accessible.name: modelData.text
                    contentItem: RowLayout {
                        spacing: 8
                        T64Icon { visible: !entry.heading; Layout.leftMargin: (entry.modelData.depth || 0) * 12 * root.scale
                                  Layout.preferredWidth: 16 * root.scale; Layout.preferredHeight: 16 * root.scale
                                  source: entry.heading ? "" : "qrc:/assets/icons/" + entry.modelData.icon + ".svg"; color: root.prefs.accentColor }
                        Label { text: entry.modelData.text; Layout.fillWidth: true; elide: Text.ElideRight
                                Layout.alignment: entry.heading ? Qt.AlignBottom : Qt.AlignVCenter
                                color: entry.heading ? root.prefs.muted : root.prefs.foreground; font.weight: entry.active || entry.heading ? Font.DemiBold : Font.Normal }
                        Label { visible: !entry.heading && entry.modelData.key.indexOf("get:") !== 0; text: visible ? root.count(entry.modelData.key) : ""; color: root.prefs.muted }
                    }
                    background: Rectangle {
                        radius: 4
                        readonly property color accent: root.prefs.accentColor
                        color: entry.active ? Qt.rgba(accent.r, accent.g, accent.b, .16)
                             : entry.hovered ? Qt.rgba(accent.r, accent.g, accent.b, .07) : "transparent"
                    }
                    onClicked: root.category = modelData.key
                }
            }
        }
        Loader {
            objectName: "baseCatalog"
            visible: root.fetching; active: root.fetching
            Layout.fillWidth: true; Layout.fillHeight: true
            Layout.leftMargin: 12 * root.scale; Layout.topMargin: 6
            sourceComponent: Catalog { backend: root.backend; picker: false; category: root.category.slice(4) }
        }
        ColumnLayout {
            visible: !root.fetching
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 8 * root.scale
            spacing: 6
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                TTextField { id: filter; objectName: "baseFilter"; placeholderText: qsTr("Filtrer les bases…"); Layout.fillWidth: true; Layout.minimumWidth: 0 }
                TButton { text: qsTr("Importer…"); accent: true; onClicked: root.importGames() }
                TButton { objectName: "getBase"; text: qsTr("Télécharger…"); onClicked: root.download() }
                TButton { text: qsTr("Ouvrir une bibliothèque…"); onClicked: root.openLibrary() }
                TButton { objectName: "basesDetails"; text: root.details ? qsTr("Icônes") : qsTr("Détails"); onClicked: root.details = !root.details }
            }
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                color: root.prefs.panel
                border.color: root.prefs.edge
                GridView {
                    id: grid
                    objectName: "basesGrid"
                    visible: !root.details
                    anchors.fill: parent
                    anchors.margins: 8
                    clip: true
                    model: root.shown
                    cellWidth: Math.round(128 * root.textScale)
                    cellHeight: Math.round(112 * root.textScale)
                    keyNavigationEnabled: true
                    ScrollBar.vertical: ScrollBar {}
                    delegate: AbstractButton {
                        id: tile
                        required property var modelData
                        required property int index
                        readonly property bool active: root.isPicked(modelData.id)
                        width: grid.cellWidth - 6
                        height: grid.cellHeight - 6
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.name: modelData.title + ", " + root.gamesText(modelData.games)
                        // Une icône recréée sous la souris est survolée avant d'avoir une fenêtre.
                        ToolTip.visible: hovered && Window.window !== null
                        ToolTip.delay: 600
                        ToolTip.text: modelData.title + "\n" + root.gamesText(modelData.games)
                        background: Rectangle {
                            radius: 4
                            readonly property color accent: root.prefs.accentColor
                            color: tile.active ? Qt.rgba(accent.r, accent.g, accent.b, .18)
                                 : tile.hovered ? Qt.rgba(accent.r, accent.g, accent.b, .08) : "transparent"
                            border.width: tile.active || tile.visualFocus ? 1 : 0
                            border.color: Qt.rgba(accent.r, accent.g, accent.b, .6)
                        }
                        contentItem: Column {
                            spacing: 2
                            topPadding: 6
                            T64Icon {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: Math.round(40 * root.scale); height: width
                                source: "qrc:/assets/icons/database.svg"
                                color: root.tint(root.kindOf(tile.modelData))
                            }
                            Label {
                                width: parent.width
                                text: tile.modelData.title
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.Wrap
                                maximumLineCount: 2
                                elide: Text.ElideRight
                                color: root.prefs.foreground
                                font.pixelSize: Math.round(11.5 * root.textScale)
                            }
                            Label {
                                width: parent.width
                                text: root.gamesText(tile.modelData.games)
                                horizontalAlignment: Text.AlignHCenter
                                color: root.prefs.muted
                                font.pixelSize: Math.round(10 * root.textScale)
                            }
                        }
                        onClicked: { root.pick(modelData.id, index, 0); grid.currentIndex = index }
                        Keys.onReturnPressed: root.several ? root.openBases(root.picked) : root.openBase(modelData.id)
                        // Le bouton ne dit pas quelles touches étaient enfoncées ; la zone, si.
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: function(mouse) {
                                tile.forceActiveFocus()
                                grid.currentIndex = tile.index
                                if (mouse.button === Qt.RightButton) root.showMenu(tile.modelData.id)
                                else root.pick(tile.modelData.id, tile.index, mouse.modifiers)
                            }
                            onDoubleClicked: function(mouse) { if (mouse.button === Qt.LeftButton) root.openBase(tile.modelData.id) }
                        }
                        TCheckBox {
                            objectName: "pickBase"
                            anchors.left: parent.left; anchors.top: parent.top
                            visible: tile.hovered || root.several
                            checked: tile.active
                            Accessible.name: qsTr("Choisir %1").arg(tile.modelData.title)
                            onClicked: { root.toggle(tile.modelData.id); checked = Qt.binding(function() { return tile.active }) }
                        }
                    }
                    EmptyState {
                        anchors.centerIn: parent
                        visible: grid.count === 0
                        icon: "qrc:/assets/icons/database.svg"
                        accent: root.prefs.accentColor
                        muted: root.prefs.muted
                        title: backend.sources.length || backend.stats.games > 0 ? qsTr("Aucune base dans cette catégorie.") : qsTr("Votre bibliothèque est vide")
                        hint: backend.sources.length ? "" : qsTr("Téléchargez une base prête à l’emploi, importez un fichier PGN ou synchronisez un compte en ligne.")
                        TButton { visible: !backend.sources.length; text: qsTr("Télécharger une base"); accent: true; onClicked: root.download() }
                        TButton { objectName: "emptyImport"; visible: !backend.sources.length; text: qsTr("Importer…"); onClicked: root.importGames() }
                        TButton { visible: !backend.sources.length; text: qsTr("Ouvrir une bibliothèque…"); onClicked: root.openLibrary() }
                    }
                }
                // La vue détaillée : une ligne par base, comme la liste de l'explorateur.
                ListView {
                    id: table
                    objectName: "basesTable"
                    visible: root.details
                    anchors.fill: parent
                    anchors.margins: 4
                    clip: true
                    model: root.shown
                    ScrollBar.vertical: ScrollBar {}
                    header: Rectangle {
                        width: table.width; height: Math.round(24 * root.textScale); color: root.prefs.raised
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; spacing: 8
                            Label { text: qsTr("Base"); Layout.fillWidth: true; color: root.prefs.muted }
                            Label { text: qsTr("Catégorie"); Layout.preferredWidth: 130 * root.textScale; color: root.prefs.muted }
                            Label { text: qsTr("Parties"); Layout.preferredWidth: 80 * root.textScale; horizontalAlignment: Text.AlignRight; color: root.prefs.muted }
                            Label { text: qsTr("Étiquettes"); Layout.preferredWidth: 160 * root.textScale; color: root.prefs.muted }
                        }
                    }
                    delegate: Rectangle {
                        id: line
                        required property var modelData
                        required property int index
                        readonly property bool active: root.isPicked(modelData.id)
                        readonly property color accent: root.prefs.accentColor
                        width: table.width; height: Math.round(24 * root.textScale)
                        color: active ? Qt.rgba(accent.r, accent.g, accent.b, .18) : index % 2 ? root.prefs.background : root.prefs.panel
                        RowLayout { anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6; spacing: 8
                            T64Icon { Layout.preferredWidth: 16 * root.scale; Layout.preferredHeight: 16 * root.scale
                                      source: "qrc:/assets/icons/database.svg"; color: root.tint(root.kindOf(line.modelData)) }
                            Label { text: line.modelData.title; Layout.fillWidth: true; elide: Text.ElideRight; color: root.prefs.foreground }
                            Label { text: root.categories.find(function(c) { return c.key === root.kindOf(line.modelData) }).text
                                    Layout.preferredWidth: 130 * root.textScale; elide: Text.ElideRight; color: root.prefs.muted }
                            Label { text: Number(line.modelData.games || 0).toLocaleString(Qt.locale(), "f", 0)
                                    Layout.preferredWidth: 80 * root.textScale; horizontalAlignment: Text.AlignRight; color: root.prefs.foreground }
                            Label { text: (line.modelData.tags || []).map(function(t) { return "#" + t }).join(" ")
                                    Layout.preferredWidth: 160 * root.textScale; elide: Text.ElideRight; color: root.prefs.muted }
                        }
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onClicked: function(mouse) {
                                if (mouse.button === Qt.RightButton) root.showMenu(line.modelData.id)
                                else root.pick(line.modelData.id, line.index, mouse.modifiers)
                            }
                            onDoubleClicked: function(mouse) { if (mouse.button === Qt.LeftButton) root.openBase(line.modelData.id) }
                        }
                    }
                }
            }
            // Ce que l'on sait de la base choisie, comme la barre d'état de ChessBase.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: info.implicitHeight + 12
                color: root.prefs.panel
                border.color: root.prefs.edge
                RowLayout {
                    id: info
                    anchors.fill: parent
                    anchors.margins: 6
                    spacing: 10
                    Label {
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                        color: root.selected ? root.prefs.foreground : root.prefs.muted
                        text: root.several ? qsTr("%1 bases choisies, %L2 parties").arg(root.picked.length)
                                              .arg(backend.sources.reduce(function(n, b) { return n + (root.isPicked(b.id) ? Number(b.games || 0) : 0) }, 0))
                            : root.selected ? root.selected.title + "  ·  " + root.gamesText(root.selected.games)
                                              + ((root.selected.tags || []).length ? "  ·  #" + root.selected.tags.join("  #") : "")
                                              + (root.selected.license ? "  ·  " + root.selected.license : "")
                                            : controller.counted(qsTr("%1 base(s), %L2 parties").arg(backend.sources.length)
                                              .arg(backend.sources.reduce(function(n, b) { return n + Number(b.games || 0) }, 0)))
                    }
                    TButton { objectName: "openSelectedBase"; text: root.several ? qsTr("Ouvrir ensemble") : qsTr("Ouvrir"); accent: true; enabled: !!root.selected
                              onClicked: root.several ? root.openBases(root.picked) : root.openBase(root.selectedId) }
                    TButton { objectName: "mergeBases"; text: qsTr("Fusionner…"); enabled: backend.sources.length > 1 && !backend.busy; onClicked: root.mergeBases(root.picked)
                              ToolTip.visible: hovered; ToolTip.delay: 400; ToolTip.text: qsTr("Réunir plusieurs bases en une nouvelle, sans toucher aux originales. Ctrl-clic pour en choisir plusieurs.") }
                    TButton { objectName: "baseFolder"; text: qsTr("Dossier…"); enabled: root.picked.length > 0 && !backend.busy; onClicked: root.editFolder(root.picked, root.selected ? root.selected.folder || "" : "") }
                    TButton { objectName: "baseReport"; text: qsTr("Portrait…"); enabled: !!root.selected && !root.several; onClicked: root.reportBase(root.selected) }
                    TButton { objectName: "undoLastImport"; visible: backend.undoableImport > 0; enabled: !backend.busy; text: backend.counted(qsTr("Annuler l’import de %1 partie(s)").arg(backend.undoableImport)); onClicked: backend.undoImport() }
                    TButton { text: qsTr("Étiquettes…"); enabled: !!root.selected && !root.several; onClicked: root.editTags(root.selected) }
                }
            }
        }
    }
    Menu {
        id: baseMenu
        MenuItem { text: root.several ? qsTr("Ouvrir ensemble") : qsTr("Ouvrir"); onTriggered: root.several ? root.openBases(root.picked) : root.openBase(root.selectedId) }
        MenuItem { text: qsTr("Fusionner…"); enabled: backend.sources.length > 1 && !backend.busy; onTriggered: root.mergeBases(root.picked) }
        MenuItem { objectName: "baseFolderItem"; text: qsTr("Ranger dans un dossier…"); enabled: !backend.busy; onTriggered: root.editFolder(root.picked, root.selected ? root.selected.folder || "" : "") }
        MenuItem { objectName: "baseReportItem"; text: qsTr("Portrait de la base…"); enabled: !root.several; onTriggered: root.reportBase(root.selected) }
        MenuItem { text: qsTr("Étiquettes…"); enabled: !root.several; onTriggered: root.editTags(root.selected) }
        MenuSeparator {}
        MenuItem { text: qsTr("Retirer les parties d’un joueur…"); enabled: !root.several; onTriggered: root.removePlayer(root.selectedId) }
        MenuItem { text: qsTr("Supprimer…"); enabled: !root.several; onTriggered: root.removeBase(root.selectedId) }
    }
}

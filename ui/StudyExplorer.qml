// SPDX-License-Identifier: AGPL-3.0-or-later
// L'explorateur d'études, à la manière d'En Croissant : vos PGN restent des fichiers sur
// le disque, et c'est leur arborescence qu'on parcourt — dossiers qu'on déplie, fichiers
// qu'on crée, renomme, déplace ou met à la corbeille, sans quitter le logiciel. La base
// n'est que l'index des fichiers, et le dossier reste lisible par les autres logiciels.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

ColumnLayout {
    id: root
    required property var backend
    readonly property var p: backend.preferences
    // La racine de l'arbre, vide tant qu'aucun dossier n'est choisi.
    // Le même arbre sert aux livres du lecteur : seuls changent les fichiers montrés, ce que
    // fait un clic et les mots.
    property bool books: false
    property string folder: books ? p.bookFolder : p.studyFolder
    property var expanded: backend.studyExpanded(books)
    property var rows: []
    // L'entrée choisie : un fichier ou un dossier, ou rien.
    property var selected: null
    // Plusieurs à la fois : Ctrl ou Maj + clic, ou le bouton « Plusieurs » au doigt.
    property var picked: []
    property bool picking: false
    function pick(path) { picked = picked.includes(path) ? picked.filter(one => one !== path) : picked.concat(path) }
    // Où créer : le dossier choisi, celui du fichier choisi, ou la racine.
    readonly property string target: !selected ? folder
                                     : selected.folder ? selected.path
                                     : selected.path.substring(0, selected.path.lastIndexOf("/"))
    // Le recueil qu'un clic vient d'ouvrir : la page des études le montre à droite.
    signal collectionOpened(double id)
    signal bookOpened()

    spacing: 6

    function s(base) { return Math.round(base * p.textScale) }
    function reload() {
        root.rows = root.folder === "" ? [] : root.books ? root.backend.bookTree(root.folder, root.expanded, search.text)
                  : root.backend.studyTree(root.folder, root.expanded, search.text)
        root.picked = root.picked.filter(path => root.rows.some(row => row.path === path))
        // L'entrée choisie a pu changer de nom ou disparaître : on la retrouve par son
        // chemin, ou on l'oublie.
        if (root.selected) {
            var kept = null
            for (var i = 0; i < root.rows.length; ++i)
                if (root.rows[i].path === root.selected.path)
                    kept = root.rows[i]
            root.selected = kept
        }
    }
    function toggle(path) {
        var next = root.expanded.filter(one => one !== path)
        if (next.length === root.expanded.length)
            next.push(path)
        root.expanded = next
        root.backend.rememberStudyExpanded(next, root.books)
        reload()
    }
    function unfold(path) {
        if (root.expanded.indexOf(path) < 0) {
            root.expanded = root.expanded.concat([path])
            root.backend.rememberStudyExpanded(root.expanded, root.books)
        }
    }
    // Le fichier dont on attend la lecture : son recueil s'ouvrira de lui-même à la fin
    // de l'import. Sans cela, « Lire ce fichier » importait, puis laissait la page vide
    // — il fallait deviner qu'un second clic montrerait les parties.
    property string awaiting: ""
    function open(entry) {
        if (root.books) {
            root.backend.readBook(entry.path)
            root.bookOpened()
            return
        }
        // Le premier clic lit le fichier, les suivants rouvrent son recueil : relire
        // doublerait les parties.
        var id = root.backend.openStudyFile(entry.path)
        if (id > 0)
            root.collectionOpened(id)
        else if (root.backend.busy)
            root.awaiting = entry.path
    }
    function showAwaited() {
        if (root.awaiting === "" || root.backend.busy)
            return
        root.reload()
        for (var i = 0; i < root.rows.length; ++i)
            if (root.rows[i].path === root.awaiting && Number(root.rows[i].sourceId) > 0) {
                root.selected = root.rows[i]
                root.collectionOpened(root.rows[i].sourceId)
            }
        root.awaiting = ""
    }
    function size(bytes) {
        return bytes >= 1048576 ? qsTr("%1 Mo").arg((bytes / 1048576).toLocaleString(Qt.locale(), "f", 1))
                                : qsTr("%1 Ko").arg(Math.max(1, Math.round(bytes / 1024)))
    }
    // Relit l'arbre et choisit l'entrée de ce chemin — jamais un objet à moitié rempli,
    // que la fiche lirait avant que l'arbre ne soit relu.
    function choose(path) {
        root.selected = null
        root.reload()
        for (var i = 0; i < root.rows.length; ++i)
            if (root.rows[i].path === path)
                root.selected = root.rows[i]
    }
    function parentOf(path) { return path.substring(0, path.lastIndexOf("/")) }

    onFolderChanged: { selected = null; picked = []; reload() }
    Component.onCompleted: reload()
    // Un import ajoute un recueil : la marque des fichiers lus doit suivre. On écoute
    // les sources et non la bibliothèque, qui change à chaque recherche et ferait relire
    // le dossier pour rien.
    Connections {
        target: root.backend
        function onSourcesChanged() { root.reload(); root.showAwaited() }
        function onBusyChanged() { root.showAwaited() }
    }
    Connections {
        target: root.books ? root.backend.reader : null
        function onRecentChanged() { if (root.visible) root.reload() }
    }
    onVisibleChanged: if (visible && books) reload()

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8; Layout.rightMargin: 8; Layout.topMargin: 8
        spacing: 6
        T64Icon {
            source: "qrc:/assets/icons/folder-open.svg"; color: root.p.accentColor
            Layout.preferredWidth: root.s(16); Layout.preferredHeight: root.s(16)
        }
        Label {
            Layout.fillWidth: true
            elide: Text.ElideLeft
            color: root.folder === "" ? root.p.muted : root.p.foreground
            text: root.folder !== "" ? root.folder : root.books ? qsTr("Aucun dossier de livres choisi") : qsTr("Aucun dossier d’études choisi")
            HoverHandler { id: pathHover }
            ToolTip.visible: pathHover.hovered && root.folder !== ""
            ToolTip.text: root.folder
        }
        TButton {
            objectName: "explorerChoose"
            visible: !(root.books && Qt.platform.os === "android")
            text: root.folder === "" ? qsTr("Choisir…") : qsTr("Changer…")
            onClicked: pickFolder.open()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: root.books ? qsTr("Choisir le dossier où vivent vos livres. Il sera rouvert ici la prochaine fois.")
                                     : qsTr("Choisir le dossier où vivent vos fichiers d’études. Il sera rouvert ici la prochaine fois.")
        }
    }

    RowLayout {
        Layout.fillWidth: true
        Layout.leftMargin: 8; Layout.rightMargin: 8
        spacing: 6
        visible: root.folder !== ""
        TTextField {
            id: search
            objectName: "explorerSearch"
            Layout.fillWidth: true
            placeholderText: root.books ? qsTr("Chercher un livre ou un dossier…") : qsTr("Chercher un fichier ou un dossier…")
            onTextChanged: root.reload()
        }
        TButton {
            objectName: "explorerNewFile"
            visible: !root.books
            text: qsTr("+ Fichier")
            onClicked: { fileName.clear(); filePgn.clear(); newFile.open(); fileName.forceActiveFocus() }
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Créer un fichier PGN dans %1").arg(root.target)
        }
        TButton {
            objectName: "explorerPick"
            text: qsTr("Plusieurs"); accent: root.picking
            onClicked: { root.picking = !root.picking; root.picked = [] }
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Choisir plusieurs fichiers ou dossiers, puis les déplacer ensemble. Ctrl + clic fait de même.")
        }
        TButton {
            objectName: "explorerNewFolder"
            text: qsTr("+ Dossier")
            onClicked: { nameDialog.ask("folder") }
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Créer un dossier dans %1").arg(root.target)
        }
    }

    Label {
        Layout.fillWidth: true
        Layout.margins: 16
        visible: root.folder === "" || root.rows.length === 0
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
        color: root.p.muted
        text: root.books && root.folder === "" ? qsTr("Choisissez le dossier où vous gardez vos livres d’échecs (PDF, EPUB, texte) : ils seront tous là, avec la page où vous en êtes.")
              : root.books && search.text === "" ? qsTr("Ce dossier ne contient ni sous-dossier ni livre.")
              : root.folder === ""
              ? qsTr("Choisissez le dossier où vous gardez vos fichiers d’études : Trait64 le "
                     + "parcourra ici, sans rien y déplacer.")
              : search.text !== "" ? qsTr("Rien ne correspond à cette recherche.")
              : qsTr("Ce dossier ne contient ni sous-dossier ni fichier de parties.")
    }

    Flow {
        Layout.fillWidth: true; Layout.leftMargin: 16; Layout.rightMargin: 16
        visible: root.books && root.folder === ""; spacing: 6
        Repeater {
            model: root.books && root.folder === "" ? root.backend.bookPlaces() : []
            TButton {
                required property var modelData
                text: modelData.name; glyph: "folder"
                onClicked: root.adopt(modelData.path)
            }
        }
    }

    ListView {
        id: tree
        objectName: "explorerEntries"
        Layout.fillWidth: true
        Layout.fillHeight: true
        clip: true
        model: root.rows
        reuseItems: true
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            id: entry
            required property var modelData
            readonly property bool imported: !modelData.folder && Number(modelData.sourceId) > 0
            readonly property bool chosen: !!root.selected && root.selected.path === modelData.path
            width: tree.width
            height: root.s(30)
            readonly property bool held: root.picked.includes(modelData.path)
            color: chosen || held ? Qt.rgba(root.p.accentColor.r, root.p.accentColor.g, root.p.accentColor.b, .2)
                 : entryHover.hovered ? Qt.rgba(root.p.accentColor.r, root.p.accentColor.g,
                                                root.p.accentColor.b, .08)
                 : "transparent"
            HoverHandler { id: entryHover; cursorShape: Qt.PointingHandCursor }
            TapHandler {
                acceptedModifiers: Qt.ControlModifier
                onTapped: root.pick(entry.modelData.path)
            }
            TapHandler {
                acceptedModifiers: Qt.ShiftModifier
                onTapped: {
                    const paths = root.rows.map(row => row.path), from = paths.indexOf(root.picked[root.picked.length - 1]), to = paths.indexOf(entry.modelData.path)
                    root.picked = from < 0 ? root.picked.concat(paths[to]) : Array.from(new Set(root.picked.concat(paths.slice(Math.min(from, to), Math.max(from, to) + 1))))
                }
            }
            TapHandler {
                acceptedModifiers: Qt.NoModifier
                onSingleTapped: {
                    if (root.picking) { root.pick(entry.modelData.path); return }
                    root.selected = entry.modelData
                    if (entry.modelData.folder)
                        root.toggle(entry.modelData.path)
                    else if (root.books && root.p.touch)
                        root.open(entry.modelData)
                }
                onDoubleTapped: {
                    if (!entry.modelData.folder && entry.modelData.readable)
                        root.open(entry.modelData)
                }
            }
            // Le trait de l'arborescence : une ligne fine par niveau, comme dans tout
            // explorateur, pour suivre de l'œil à quel dossier une ligne appartient.
            Repeater {
                model: entry.modelData.depth
                Rectangle {
                    required property int index
                    x: root.s(16) + index * root.s(16)
                    width: 1; height: entry.height
                    color: root.p.line; opacity: .5
                }
            }
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: root.s(8) + entry.modelData.depth * root.s(16)
                anchors.rightMargin: root.s(8)
                spacing: root.s(6)
                TCheckBox { visible: root.picking; checked: entry.held; Accessible.name: entry.modelData.name; onClicked: root.pick(entry.modelData.path) }
                Label {
                    Layout.preferredWidth: root.s(10)
                    text: !entry.modelData.folder ? "" : entry.modelData.expanded ? "▾" : "▸"
                    color: root.p.muted
                }
                T64Icon {
                    Layout.preferredWidth: root.s(16); Layout.preferredHeight: root.s(16)
                    source: "qrc:/assets/icons/"
                            + (entry.modelData.folder ? (entry.modelData.expanded ? "folder-open" : "folder")
                               : /\.(db3|si[345]|cbh|2cbh|cbv)$/.test(entry.modelData.name.toLowerCase())
                                 || !entry.modelData.readable ? "base" : root.books ? "book" : "file") + ".svg"
                    // La couleur dit l'état : accent pour ce qui est dans la base, estompé
                    // pour ce que Trait64 ne lit pas.
                    color: entry.modelData.folder ? root.p.foreground
                         : entry.imported || entry.modelData.pages ? root.p.accentColor : root.p.muted
                    opacity: entry.modelData.folder || entry.modelData.readable ? 1 : .55
                }
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    text: entry.modelData.title || entry.modelData.name
                    textFormat: Text.PlainText
                    color: entry.modelData.folder || entry.modelData.readable ? root.p.foreground
                                                                              : root.p.muted
                    font.weight: entry.modelData.folder ? Font.DemiBold : Font.Normal
                }
                Label {
                    visible: !entry.modelData.folder && !rowActions.visible
                    color: entry.imported ? root.p.accentColor : root.p.muted
                    font.pixelSize: root.s(11)
                    text: entry.modelData.pages ? qsTr("page %1 sur %2").arg(entry.modelData.page).arg(entry.modelData.pages)
                          : !entry.modelData.readable ? qsTr("non lu")
                          : entry.imported ? controller.counted(qsTr("%1 partie(s)").arg(entry.modelData.games || 0))
                          : root.size(entry.modelData.size)
                }
                Row {
                    id: rowActions
                    visible: entryHover.hovered
                    spacing: 2
                    Repeater {
                        model: [{icon: "pencil", tip: qsTr("Renommer"), what: "rename"},
                                {icon: "move", tip: qsTr("Déplacer vers…"), what: "move"},
                                {icon: "trash", tip: qsTr("Mettre à la corbeille"), what: "trash"}]
                        TButton {
                            required property var modelData
                            objectName: "explorerRow-" + modelData.what
                            flat: true
                            implicitWidth: root.s(24); implicitHeight: root.s(24)
                            Accessible.name: modelData.tip
                            ToolTip.visible: hovered; ToolTip.text: modelData.tip
                            onClicked: { root.selected = entry.modelData; root.act(modelData.what) }
                            T64Icon {
                                anchors.centerIn: parent
                                width: root.s(14); height: root.s(14)
                                source: "qrc:/assets/icons/" + parent.modelData.icon + ".svg"
                                color: parent.modelData.what === "trash" && parent.hovered ? controller.preferences.bad
                                                                                           : root.p.foreground
                            }
                        }
                    }
                }
            }
        }
    }

    function act(what) {
        if (!root.selected)
            return
        if (what === "rename")
            nameDialog.ask("rename")
        else if (what === "move")
            { moveDialog.many = false; moveDialog.open() }
        else if (what === "trash")
            trashDialog.open()
    }

    RowLayout {
        visible: root.picked.length > 0
        Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8; spacing: 6
        Label { Layout.fillWidth: true; elide: Text.ElideRight; color: root.p.foreground; text: controller.counted(qsTr("%1 élément(s) choisi(s)").arg(root.picked.length)) }
        TButton { objectName: "explorerMovePicked"; accent: true; text: qsTr("Déplacer vers…"); onClicked: { moveDialog.many = true; moveDialog.open() } }
        TButton { text: qsTr("Annuler"); flat: true; onClicked: { root.picked = []; root.picking = false } }
    }

    // La fiche de l'entrée choisie : ce qu'elle est, et ce qu'on peut en faire.
    Rectangle {
        Layout.fillWidth: true
        Layout.margins: 6
        visible: !!root.selected
        implicitHeight: card.implicitHeight + root.s(16)
        radius: 8
        color: root.p.raised
        border.color: root.p.line
        ColumnLayout {
            id: card
            anchors.fill: parent
            anchors.margins: root.s(8)
            spacing: root.s(4)
            Label {
                Layout.fillWidth: true
                elide: Text.ElideMiddle
                font.weight: Font.DemiBold
                color: root.p.foreground
                text: root.selected ? root.selected.name : ""
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: root.p.muted
                font.pixelSize: root.s(11)
                text: !root.selected ? ""
                      : root.selected.folder ? qsTr("Dossier · modifié le %1").arg(root.selected.modified)
                      : !root.selected.readable
                        ? qsTr("Format non lu — exportez-le en PGN depuis le logiciel qui l’a produit.")
                      : root.books ? qsTr("%1 · modifié le %2").arg(root.size(root.selected.size)).arg(root.selected.modified)
                      : Number(root.selected.sourceId) > 0
                        ? controller.counted(qsTr("%1 partie(s) dans la base · %2 · modifié le %3")
                              .arg(root.selected.games || 0).arg(root.size(root.selected.size))
                              .arg(root.selected.modified))
                        : qsTr("Pas encore lu · %1 · modifié le %2").arg(root.size(root.selected.size))
                              .arg(root.selected.modified)
            }
            Flow {
                Layout.fillWidth: true
                spacing: root.s(6)
                TButton {
                    objectName: "explorerOpen"
                    accent: true
                    visible: !!root.selected && !root.selected.folder && !!root.selected.readable
                    enabled: root.books || !root.backend.busy
                    text: root.books ? (root.selected && root.selected.pages ? qsTr("Reprendre la lecture") : qsTr("Lire ce livre"))
                          : root.selected && Number(root.selected.sourceId) > 0 ? qsTr("Ouvrir le recueil")
                                                                              : qsTr("Lire ce fichier")
                    onClicked: root.open(root.selected)
                }
                TButton {
                    objectName: "explorerImportAll"
                    visible: !root.books && !!root.selected && !!root.selected.folder
                    enabled: !root.backend.busy
                    text: qsTr("Tout importer")
                    onClicked: root.backend.importStudyFolder(root.selected.path)
                    ToolTip.visible: hovered || visualFocus
                    ToolTip.text: qsTr("Lit tous les fichiers de ce dossier et de ses sous-dossiers, un recueil par fichier.")
                }
                TButton {
                    objectName: "explorerSaveHere"
                    visible: !root.books && !!root.selected && !!root.selected.folder
                    enabled: !root.backend.busy
                    text: qsTr("Y enregistrer l’étude ouverte")
                    onClicked: nameDialog.ask("save")
                    ToolTip.visible: hovered || visualFocus
                    ToolTip.text: qsTr("Écrit l’étude de l’onglet Analyse dans ce dossier, en PGN, lisible par n’importe quel logiciel.")
                }
                TButton { text: qsTr("Renommer"); onClicked: root.act("rename") }
                TButton { text: qsTr("Déplacer vers…"); onClicked: root.act("move") }
                TButton { objectName: "explorerTrash"; text: qsTr("Corbeille"); onClicked: root.act("trash") }
            }
        }
    }

    // Le dossier choisi devient celui qu'on rouvre : c'est toujours le même.
    function adopt(path) {
        var key = root.books ? "bookFolder" : "studyFolder"
        root.backend.setPreference(key, path)
        root.folder = root.backend.preferences[key]
        root.reload()
    }
    Native.FolderDialog {
        id: pickFolder
        title: root.books ? qsTr("Dossier de livres") : qsTr("Dossier d’études")
        onAccepted: root.adopt(selectedFolder.toString())
    }

    // Un seul dialogue pour tout ce qui ne demande qu'un nom : nouveau dossier,
    // renommage, enregistrement de l'étude ouverte.
    TDialog {
        id: nameDialog
        objectName: "explorerNameDialog"
        property string purpose: "folder"
        parent: Overlay.overlay
        anchors.centerIn: parent
        // Une largeur propre : sans elle, le dialogue prenait celle, implicite, du champ
        // (200 px), et le nom à saisir n'y tenait pas.
        width: Math.min(root.s(440), parent.width - 32)
        modal: true
        title: purpose === "folder" ? qsTr("Nouveau dossier")
             : purpose === "rename" ? qsTr("Renommer")
             : qsTr("Enregistrer l’étude ouverte ici")
        standardButtons: Dialog.Ok | Dialog.Cancel
        function ask(what) {
            purpose = what
            // Le nom par défaut vient de l'entrée ou des joueurs de la partie ouverte ;
            // une barre oblique y ferait un chemin, pas un nom de fichier.
            nameField.text = what === "rename" ? root.selected.name
                           : what === "save" ? (root.backend.state.title || qsTr("Étude")).replace(/[\/\\]/g, "-")
                           : ""
            open()
            nameField.forceActiveFocus()
            nameField.selectAll()
        }
        onAccepted: {
            var name = nameField.text.trim()
            if (name === "")
                return
            if (purpose === "folder") {
                root.backend.createStudyFolder(root.target, name)
                root.unfold(root.target)
            } else if (purpose === "rename") {
                var moved = root.backend.renameStudyEntry(root.selected.path, name)
                if (moved !== "") {
                    root.choose(moved)
                    return
                }
            } else {
                if (!name.toLowerCase().endsWith(".pgn"))
                    name += ".pgn"
                root.backend.exportFile(root.target + "/" + name)
                root.unfold(root.target)
            }
            root.reload()
        }
        TTextField {
            id: nameField
            objectName: "explorerName"
            width: nameDialog.availableWidth
            placeholderText: qsTr("Nom")
            onAccepted: nameDialog.accept()
        }
    }

    TDialog {
        id: newFile
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("Nouveau fichier d’études")
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: {
            var made = root.backend.createStudyFile(root.target, fileName.text, filePgn.text)
            if (made === "")
                return
            root.unfold(root.target)
            root.reload()
            for (var i = 0; i < root.rows.length; ++i)
                if (root.rows[i].path === made)
                    root.selected = root.rows[i]
        }
        ColumnLayout {
            spacing: 8
            TTextField {
                id: fileName
                objectName: "explorerFileName"
                Layout.preferredWidth: root.s(420)
                placeholderText: qsTr("Nom du fichier")
                onAccepted: newFile.accept()
            }
            Label {
                Layout.preferredWidth: root.s(420)
                wrapMode: Text.WordWrap
                color: root.p.muted
                text: qsTr("Collez un PGN pour partir de parties existantes, ou laissez vide : le fichier "
                           + "contiendra une partie vierge, prête à être étudiée.")
            }
            ScrollView {
                Layout.preferredWidth: root.s(420)
                Layout.preferredHeight: root.s(160)
                TTextArea {
                    id: filePgn
                    objectName: "explorerFilePgn"
                    placeholderText: qsTr("PGN (facultatif)")
                    wrapMode: TextArea.Wrap
                    font.family: "monospace"
                }
            }
        }
    }

    TDialog {
        id: moveDialog
        objectName: "explorerMoveDialog"
        property bool many: false
        readonly property var moving: many ? root.picked : root.selected ? [root.selected.path] : []
        // Les dossiers où l'entrée peut aller : la racine et ceux de l'arbre, moins le
        // sien et ses descendants.
        readonly property var folders: {
            var list = [{name: root.books ? qsTr("(racine du dossier de livres)") : qsTr("(racine du dossier d’études)"), path: root.folder, depth: 0}]
            for (var i = 0; i < root.rows.length; ++i) {
                var row = root.rows[i]
                if (row.folder && !moving.some(path => row.path === path || row.path.startsWith(path + "/")))
                    list.push({name: row.name, path: row.path, depth: row.depth + 1})
            }
            return list
        }
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: many ? controller.counted(qsTr("Déplacer %1 élément(s) vers…").arg(moving.length)) : root.selected ? qsTr("Déplacer « %1 » vers…").arg(root.selected.name) : ""
        standardButtons: Dialog.Cancel
        ListView {
            objectName: "explorerMoveTargets"
            implicitWidth: root.s(380)
            implicitHeight: Math.min(root.s(320), contentHeight)
            clip: true
            model: moveDialog.folders
            delegate: ItemDelegate { Accessible.name:text
                required property var modelData
                width: ListView.view.width
                leftPadding: root.s(10) + modelData.depth * root.s(14)
                text: modelData.name
                // Le dossier où l'entrée se trouve déjà n'est pas une destination.
                enabled: moveDialog.moving.some(path => root.parentOf(path) !== modelData.path)
                onClicked: {
                    if (moveDialog.many) {
                        moveDialog.close()
                        // Ce qui s'y trouve déjà, ou suit un dossier déplacé avec lui, n'a pas à bouger.
                        const paths = root.picked.filter(path => root.parentOf(path) !== modelData.path && !root.picked.some(other => path.startsWith(other + "/")))
                        root.backend.moveStudyEntries(paths, modelData.path)
                        root.picked = []; root.picking = false; root.selected = null
                        root.unfold(modelData.path); root.reload()
                        return
                    }
                    var moved = root.backend.moveStudyEntry(root.selected.path, modelData.path)
                    moveDialog.close()
                    if (moved !== "") {
                        root.unfold(modelData.path)
                        root.choose(moved)
                    }
                }
            }
        }
    }

    TDialog {
        id: trashDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("Mettre à la corbeille ?")
        standardButtons: Dialog.Yes | Dialog.Cancel
        onAccepted: {
            if (root.backend.trashStudyEntry(root.selected.path))
                root.selected = null
            root.reload()
        }
        ColumnLayout {
            Label {
                Layout.preferredWidth: root.s(400)
                wrapMode: Text.WordWrap
                color: root.p.foreground
                text: !root.selected ? ""
                      : (root.selected.folder
                         ? qsTr("Le dossier « %1 » et tout ce qu’il contient iront dans la corbeille du système, d’où vous pourrez encore les reprendre.")
                         : qsTr("Le fichier « %1 » ira dans la corbeille du système, d’où vous pourrez encore le reprendre."))
                            .arg(root.selected.name)
                        + (Number(root.selected.sourceId) > 0
                           ? "\n\n" + qsTr("Ses parties déjà lues restent dans la bibliothèque.") : "")
            }
        }
    }
}

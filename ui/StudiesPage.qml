// SPDX-License-Identifier: AGPL-3.0-or-later
// La page des études, sur le modèle d'En Croissant et de Pawn Appétit : la liste de vos
// répertoires d'un côté, ce qu'on peut en faire de l'autre, et la marque de ce qui est
// à réviser en regard des noms. Chez eux comme ici, une étude est un PGN ordinaire dont
// les variantes s'emboîtent — d'où l'import d'un dossier entier, qui est la façon dont
// on migre réellement depuis ces logiciels.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

ColumnLayout {
    id: root
    required property var backend
    readonly property var preferences: backend.preferences
    readonly property var detail: backend.repertoireState
    readonly property double selectedId: detail.id || 0
    readonly property bool editable: !backend.busy && !backend.state.training
    // L'éditeur fin reste dans sa boîte de dialogue, déclarée par la fenêtre : la page
    // demande son ouverture plutôt que d'aller chercher un identifiant qui ne lui
    // appartient pas.
    signal openDetails()
    signal learnAsked(real repertoire)
    signal readBook()
    // Un livre agrandi prend toute la page.
    readonly property bool fullBook: !!bookPane.item && bookPane.wanted && bookPane.item.expanded && bookPane.item.opened
    // Un recueil choisi : ses parties remplacent la fiche du répertoire à droite. Une
    // étude n'est pas forcément un répertoire — un PGN tient souvent des parties
    // commentées, qu'on veut lire l'une après l'autre.
    property var collection: null
    readonly property var images: backend.studyImages
    // La clé d'image de l'étude choisie : « c<id> » un recueil, « r<id> » un répertoire.
    readonly property string coverKey: collection ? "c" + Number(collection.id)
                                     : selectedId > 0 ? "r" + Number(selectedId) : ""
    // Le chapitre choisi dans le recueil, pour le renommer, le déplacer ou le retirer.
    property double chapterId: 0
    // Le fichier de l'étude dans l'explorateur, s'il y est déjà rangée.
    readonly property string collectionFile: {
        if (!collection) return ""
        var rows = backend.studyCollections
        for (var i = 0; i < rows.length; ++i)
            if (Number(rows[i].id) === Number(collection.id))
                return rows[i].kind === "study" ? (rows[i].source || "") : ""
        return ""
    }
    onCollectionChanged: chapterId = 0
    function openCollection(id) {
        var rows = backend.studyCollections
        for (var i = 0; i < rows.length; ++i)
            if (Number(rows[i].id) === Number(id)) {
                collection = {kind: "collection", id: rows[i].id, name: rows[i].title, games: rows[i].games}
                return
            }
    }
    readonly property var studies: {
        var rows = []
        for (var i = 0; i < backend.repertoires.length; ++i) {
            var r = backend.repertoires[i]
            rows.push({kind: "repertoire", id: r.id, name: r.name, white: r.white, tags: r.tags || [],
                       positions: r.positions, reviews: r.reviews, success: r.success, due: r.due})
        }
        var collections = backend.studyCollections
        for (var j = 0; j < collections.length; ++j) {
            var c = collections[j]
            rows.push({kind: "collection", id: c.id, name: c.title, games: c.games, purpose: c.purpose,
                       tags: c.tags || []})
        }
        return rows
    }
    // Les étiquettes : toutes celles des études, et celle qui filtre la liste (vide : aucune).
    property string tagFilter: ""
    readonly property var studyTags: {
        var tags = []
        for (var i = 0; i < studies.length; ++i)
            for (var t of studies[i].tags)
                if (!tags.some(k => k.toLowerCase() === t.toLowerCase())) tags.push(t)
        return tags.sort((a, b) => a.localeCompare(b))
    }
    readonly property var shownStudies: tagFilter === "" ? studies
        : studies.filter(r => r.tags.some(t => t.toLowerCase() === tagFilter.toLowerCase()))
    // L'étude choisie à gauche, recueil ou répertoire, pour lui poser des étiquettes.
    readonly property var chosen: {
        for (var i = 0; i < studies.length; ++i) {
            var r = studies[i]
            if (collection ? r.kind === "collection" && Number(r.id) === Number(collection.id)
                           : r.kind === "repertoire" && Number(r.id) === Number(selectedId))
                return r
        }
        return null
    }
    spacing: 10

    // Un Flow, et une largeur souhaitée nulle : en rangée, ces six boutons imposaient leur
    // largeur à toute la fenêtre au plus gros texte. Ils passent à la ligne s'il le faut.
    Flow {
        visible: !root.fullBook
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        spacing: 8
        TButton {
            objectName: "studiesNew"
            text: qsTr("Nouvelle étude")
            accent: true
            enabled: root.editable
            onClicked: { newStudyName.clear(); newStudyDialog.open() }
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Une étude vide, à remplir chapitre par chapitre.")
        }
        TButton {
            objectName: "studiesBook"
            text: qsTr("Convertir un livre en étude…")
            enabled: root.editable && !root.backend.busy
            onClicked: importBook.open()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Transformer un livre d’échecs (EPUB, PDF, HTML ou texte) en étude : un chapitre par chapitre, les suites de coups en variantes, le texte en commentaires.")
        }
        TButton {
            objectName: "studiesCreate"
            text: qsTr("Créer depuis l’étude ouverte")
            enabled: root.editable
            onClicked: { createName.clear(); createDialog.open() }
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Prend l’étude ouverte dans l’onglet Analyse, avec toutes ses variantes.")
        }
        TButton {
            objectName: "studiesImportFile"
            text: qsTr("Importer un PGN")
            enabled: root.editable
            onClicked: importPgn.open()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: root.selectedId > 0
                ? qsTr("Ajoute les lignes du fichier à l’étude choisie, variantes et transpositions comprises.")
                : qsTr("Crée une étude nommée d’après le fichier, avec toutes ses lignes. Les PGN compressés sont acceptés.")
        }
        TButton {
            objectName: "studiesImportFolder"
            text: qsTr("Importer un dossier")
            enabled: root.editable
            onClicked: importFolder.open()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Reprend un dossier d’études tel qu’En Croissant ou Pawn Appétit le laisse : une étude par fichier PGN, sous-dossiers compris.")
        }
        // Supprimer l'étude choisie : un répertoire avec ses révisions, ou un recueil, dont
        // les parties passent à la corbeille de la bibliothèque.
        TButton {
            objectName: "studiesDelete"
            text: qsTr("Supprimer…")
            enabled: root.editable && (!!root.collection || root.selectedId > 0)
            onClicked: deleteDialog.open()
        }
        TButton {
            objectName: "studiesTags"
            text: qsTr("Étiquettes…")
            enabled: root.editable && !!root.chosen
            onClicked: tagsDialog.ask(root.chosen.kind === "collection" ? "base" : "repertoire",
                                      root.chosen.id, root.chosen.name, root.chosen.tags)
        }
        TButton {
            objectName: "studiesImage"
            text: qsTr("Image…")
            enabled: root.editable && root.coverKey !== ""
            onClicked: coverMenu.popup()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Choisir l’image de l’étude, ou revenir à la vignette par défaut.")
        }
        TButton {
            objectName: "studiesPlace"
            text: qsTr("Ranger…")
            enabled: root.editable && !!root.collection && !root.collectionFile
            onClicked: placeDialog.open()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Mettre l’étude dans un dossier de l’explorateur, sans créer de fichier à la main.")
        }
        TButton {
            text: qsTr("Détails…")
            enabled: root.selectedId > 0
            onClicked: root.openDetails()
            ToolTip.visible: hovered || visualFocus
            ToolTip.text: qsTr("Éditer les coups préparés, la couverture et les réponses à préparer.")
        }
    }

    SplitView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        // Au téléphone, la liste au-dessus et le détail dessous.
        orientation: root.width < 620 ? Qt.Vertical : Qt.Horizontal
        handle: Rectangle {
            implicitWidth: 5; implicitHeight: 5
            color: SplitHandle.hovered || SplitHandle.pressed ? root.preferences.line : "transparent"
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 1; height: parent.height; color: root.preferences.line
            }
        }

        Rectangle {
            visible: !root.fullBook
            SplitView.preferredWidth: 420
            SplitView.minimumWidth: 280; SplitView.preferredHeight: root.height * .42; SplitView.minimumHeight: 120
            color: root.preferences.panel
            border.color: root.preferences.line

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 1
                spacing: 0
                // Deux façons de retrouver une étude : la liste de ce qui est dans la base,
                // et le dossier du disque où vivent les fichiers. La seconde est celle
                // d'En Croissant, et c'est celle qu'on a quand on arrive d'ailleurs.
                TTabBar {
                    id: leftTabs
                    background: Rectangle {color: "transparent"; Rectangle {anchors.bottom: parent.bottom; width: parent.width; height: 1; color: palette.mid}}
                    Layout.fillWidth: true
                    // Sans étude dans la base, il n'y a rien à montrer dans la liste :
                    // on ouvre sur l'explorateur, qui est là où l'on commence.
                    Component.onCompleted: currentIndex = root.studies.length === 0 ? 1 : 0
                    TTabButton { objectName: "studiesTabList"; text: qsTr("Mes études") }
                    TTabButton { objectName: "studiesTabFiles"; text: qsTr("Explorateur") }
                    TTabButton { objectName: "studiesTabBooks"; text: qsTr("Livres") }
                    TTabButton { objectName: "studiesTabSearch"; text: qsTr("Rechercher") }
                }
                StackLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    currentIndex: leftTabs.currentIndex

                    Item {

            EmptyState {
                anchors.centerIn: parent
                visible: root.studies.length === 0
                icon: "qrc:/assets/icons/studies.svg"
                muted: root.preferences.muted
                title: qsTr("Aucune étude pour l’instant")
                hint: qsTr("Créez-en une, transformez un livre en étude, ou importez un dossier venu d’un autre logiciel.")
                TButton { text: qsTr("Nouvelle étude"); accent: true; onClicked: { newStudyName.clear(); newStudyDialog.open() } }
                TButton { text: qsTr("Convertir un livre en étude…"); onClicked: importBook.open() }
            }

            ListView {
                id: list
                objectName: "studiesList"
                anchors.fill: parent
                clip: true
                model: root.shownStudies
                ScrollBar.vertical: ScrollBar {}
                // Le filtre par étiquette, au-dessus de la liste quand il y a des étiquettes.
                header: Flow {
                    width: list.width; padding: root.studyTags.length ? 8 : 0; spacing: 6
                    height: root.studyTags.length ? implicitHeight : 0
                    visible: root.studyTags.length > 0
                    Repeater {
                        model: root.studyTags
                        TChip {
                            required property string modelData
                            objectName: "studyTag_" + modelData
                            text: "#" + modelData
                            checked: root.tagFilter.toLowerCase() === modelData.toLowerCase()
                            onToggled: root.tagFilter = checked ? modelData : ""
                        }
                    }
                }
                delegate: Rectangle {
                    id: studyRow
                    required property var modelData
                    required property int index
                    readonly property bool isCollection: modelData.kind === "collection"
                    readonly property bool current: isCollection
                        ? (root.collection && Number(root.collection.id) === Number(modelData.id))
                        : (!root.collection && Number(modelData.id) === Number(root.selectedId))
                    width: list.width
                    height: 46 * controller.preferences.textScale
                    color: current ? Qt.rgba(root.preferences.accentColor.r, root.preferences.accentColor.g,
                                             root.preferences.accentColor.b, .18)
                         : rowHover.hovered ? Qt.rgba(root.preferences.accentColor.r,
                                                      root.preferences.accentColor.g,
                                                      root.preferences.accentColor.b, .09)
                         : "transparent"
                    HoverHandler { id: rowHover }
                    TapHandler {
                        onTapped: {
                            if (studyRow.isCollection)
                                root.collection = modelData
                            else {
                                root.collection = null
                                root.backend.selectRepertoire(modelData.id)
                            }
                        }
                    }
                    Rectangle {
                        anchors.bottom: parent.bottom; width: parent.width; height: 1
                        color: root.preferences.line; opacity: .4
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 10; anchors.rightMargin: 10
                        spacing: 10
                        // L'image de l'étude, ou son initiale : un recueil sur la couleur
                        // d'accent, un répertoire sur celle du camp préparé.
                        StudyCover {
                            Layout.preferredWidth: studyRow.height - 10
                            Layout.preferredHeight: studyRow.height - 10
                            Layout.alignment: Qt.AlignVCenter
                            name: modelData.name || ""
                            source: root.images[(studyRow.isCollection ? "c" : "r") + Number(modelData.id)] || ""
                            tint: studyRow.isCollection ? root.preferences.accentColor
                                  : modelData.white ? "#f2f4f7" : "#1d2125"
                            border.color: root.preferences.line
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Label {
                                Layout.fillWidth: true
                                text: modelData.name
                                elide: Text.ElideRight
                                font.weight: studyRow.current ? Font.DemiBold : Font.Normal
                            }
                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                color: root.preferences.muted
                                font.pixelSize: Math.round(11 * controller.preferences.textScale)
                                // Un recueil se compte en parties, un répertoire en positions :
                                // ce ne sont pas les mêmes objets.
                                text: (studyRow.isCollection
                                      ? controller.counted(qsTr("Recueil · %1 partie(s)").arg(modelData.games || 0))
                                      : controller.counted(qsTr("%1 position(s)").arg(modelData.positions || 0))
                                        + ((modelData.reviews || 0) > 0
                                           ? qsTr(" · %1 % de réussite")
                                             .arg(Math.round(100 * (modelData.successes || 0) / modelData.reviews))
                                           : ""))
                                      + (modelData.tags.length ? "   #" + modelData.tags.join("  #") : "")
                            }
                        }
                        // La marque de ce qui est dû : c'est elle qu'on cherche en arrivant.
                        Rectangle {
                            visible: (modelData.due || 0) > 0
                            Layout.alignment: Qt.AlignVCenter
                            implicitWidth: dueCount.implicitWidth + 14
                            implicitHeight: dueCount.implicitHeight + 6
                            radius: height / 2
                            color: root.preferences.accentColor
                            Label {
                                id: dueCount
                                anchors.centerIn: parent
                                text: modelData.due || 0
                                color: "#ffffff"
                                font.pixelSize: Math.round(11 * controller.preferences.textScale)
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }
                    }

                    StudyExplorer {
                        objectName: "studyExplorer"
                        backend: root.backend
                        // Un fichier ouvert montre son recueil à droite, comme un clic
                        // dans la liste : l'explorateur n'est qu'une autre porte.
                        onCollectionOpened: id => root.openCollection(id)
                    }
                    // Un livre s'ouvre ici même, à droite ; de là, il passe à côté de l'échiquier.
                    StudyExplorer {
                        objectName: "studyBooks"; books: true
                        backend: root.backend
                    }
                    // Le texte des commentaires de tous les recueils : un double-clic ouvre le
                    // chapitre dans Analyse.
                    ColumnLayout {
                        spacing: 6
                        TTextField {
                            id: commentQuery
                            objectName: "studyCommentSearch"
                            Layout.fillWidth: true; Layout.margins: 8
                            placeholderText: qsTr("Chercher dans les commentaires des études")
                            onTextChanged: commentTimer.restart()
                        }
                        Timer { id: commentTimer; interval: 300
                                onTriggered: commentHits.model = root.backend.searchStudyComments(commentQuery.text) }
                        Label {
                            Layout.fillWidth: true; Layout.leftMargin: 8; Layout.rightMargin: 8
                            visible: commentQuery.text.trim().length >= 2 && commentHits.count === 0
                            wrapMode: Text.WordWrap; color: root.preferences.muted
                            text: qsTr("Aucun commentaire ne contient ce texte.")
                        }
                        ListView {
                            id: commentHits
                            objectName: "studyCommentHits"
                            Layout.fillWidth: true; Layout.fillHeight: true
                            clip: true; spacing: 2
                            ScrollBar.vertical: ScrollBar {}
                            delegate: Rectangle {
                                required property var modelData
                                width: ListView.view.width
                                height: hitText.implicitHeight + 12
                                color: hitHover.hovered ? Qt.rgba(root.preferences.accentColor.r, root.preferences.accentColor.g,
                                                                  root.preferences.accentColor.b, .12) : "transparent"
                                HoverHandler { id: hitHover; cursorShape: Qt.PointingHandCursor }
                                TapHandler { onDoubleTapped: root.backend.openStudyChapter(0, modelData.id) }
                                Column {
                                    id: hitText
                                    x: 8; y: 6; width: parent.width - 16; spacing: 2
                                    Label { width: parent.width; elide: Text.ElideRight; font.weight: Font.DemiBold
                                            text: modelData.event || ((modelData.white || "?") + " — " + (modelData.black || "?")) }
                                    Label { width: parent.width; wrapMode: Text.WordWrap; color: root.preferences.muted
                                            text: modelData.excerpt || "" }
                                }
                            }
                        }
                    }
                }
            }
        }

        ColumnLayout {
            SplitView.fillWidth: true
            SplitView.minimumWidth: 300
            spacing: 10

            // Rien de choisi : l'invite occupe le panneau, au centre, comme les autres pages
            // vides, plutôt qu'une ligne perdue dans un coin.
            Loader {
                id: bookPane
                readonly property bool wanted: leftTabs.currentIndex === 2
                Layout.fillWidth: true; Layout.fillHeight: true
                visible: wanted
                // Gardé une fois ouvert : revenir à l'onglet retrouve la page et l'outil.
                active: false
                onWantedChanged: if (wanted) active = true
                sourceComponent: BookReader { objectName: "studyReader"; alone: true; backend: root.backend; onBeside: root.readBook() }
            }
            Item {
                objectName: "studiesEmpty"
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !bookPane.wanted && !root.collection && root.selectedId <= 0
                EmptyState {
                    id: emptyStudies
                    anchors.centerIn: parent
                    icon: "qrc:/assets/icons/studies.svg"
                    muted: root.preferences.muted
                    readonly property bool none: root.studies.length === 0
                    title: none ? qsTr("Vos études et vos répertoires, chapitre par chapitre.") : ""
                    hint: none ? qsTr("Un répertoire à retenir, un cours, des parties commentées : une étude garde les coups, les variantes et vos notes, et se révise.")
                               : qsTr("Choisissez une étude dans la liste.")
                    TButton { objectName: "studiesEmptyNew"; visible: emptyStudies.none; accent: true; text: qsTr("Nouvelle étude"); enabled: root.editable; onClicked: { newStudyName.clear(); newStudyDialog.open() } }
                    TButton { objectName: "studiesExample"; visible: emptyStudies.none; text: qsTr("Ouvrir un exemple"); enabled: root.editable; onClicked: root.backend.openExampleStudy() }
                }
            }

            // Un recueil : ses parties, l'une après l'autre. Un clic en ouvre une dans
            // Analyse, avec ses variantes et ses commentaires.
            ColumnLayout {
                id: collectionPane
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !bookPane.wanted && !!root.collection
                spacing: 8
                // Relue quand la base change : un recueil ouvert pendant un import
                // restait figé sur les parties du moment où on l'avait ouvert.
                property int revision: 0
                readonly property var games: root.collection && revision >= 0
                                             ? root.backend.studyGames(root.collection.id) : []
                // Les sous-chapitres : un titre « Section / Chapitre » range le chapitre
                // sous sa section, à la première place où elle paraît.
                readonly property var chapters: {
                    var sections = {}, out = []
                    for (var i = 0; i < games.length; ++i) {
                        var g = games[i], parts = String(g.event || "").split(/\s*\/\s*/)
                        g = Object.assign({}, g, {title: titleOf(g)})
                        if (parts.length < 2 || !parts[parts.length - 1]) { out.push(g); continue }
                        var section = parts.slice(0, -1).join(" / ")
                        if (!sections[section]) {
                            sections[section] = []
                            out.push({header: true, section: section, items: sections[section]})
                        }
                        sections[section].push(Object.assign({}, g, {chapter: parts[parts.length - 1]}))
                    }
                    var rows = []
                    for (var j = 0; j < out.length; ++j) {
                        rows.push(out[j])
                        if (out[j].header) rows = rows.concat(out[j].items)
                    }
                    return rows
                }
                // La place du chapitre choisi dans l'ordre des chapitres (-1 : aucun).
                readonly property int chapterIndex: {
                    for (var i = 0; i < games.length; ++i)
                        if (Number(games[i].id) === root.chapterId) return i
                    return -1
                }
                // Le titre d'une ligne : les joueurs d'une partie jouée, suivis de son
                // tournoi ; le seul en-tête Event d'un chapitre, qui n'a pas de joueurs.
                function titleOf(g) {
                    var known = n => !!n && n !== "?"
                    var event = known(g.event) ? g.event : ""
                    if (known(g.white) || known(g.black))
                        return (g.white || "?") + " — " + (g.black || "?") + (event ? "   " + event : "")
                    return event || qsTr("Sans titre")
                }
                Connections {
                    target: root.backend
                    function onSourcesChanged() { collectionPane.revision++ }
                    function onLibraryChanged() { collectionPane.revision++ }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    StudyCover {
                        objectName: "collectionCover"
                        Layout.preferredWidth: Math.round(56 * controller.preferences.uiScale)
                        Layout.preferredHeight: Layout.preferredWidth
                        name: root.collection ? root.collection.name : ""
                        source: root.images[root.coverKey] || ""
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        TapHandler { enabled: root.editable; onTapped: coverMenu.popup() }
                        ToolTip.visible: coverHover.hovered
                        ToolTip.text: qsTr("Changer l’image de l’étude")
                        HoverHandler { id: coverHover }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: root.collection ? root.collection.name : ""
                        font.pixelSize: Math.round(18 * controller.preferences.textScale)
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                }
                // Études ou parties jouées : les premières n'entrent pas dans l'onglet Joueurs.
                TCheckBox {
                    objectName: "collectionStudy"
                    readonly property var current: {
                        var rows = root.backend.studyCollections
                        for (var i = 0; root.collection && i < rows.length; ++i)
                            if (Number(rows[i].id) === Number(root.collection.id))
                                return rows[i]
                        return null
                    }
                    text: qsTr("Études ou cours : leurs noms restent hors de l’onglet Joueurs")
                    checked: !!current && current.purpose === "study"
                    enabled: root.editable && !!current
                    onToggled: root.backend.setStudyPurpose(current.id, checked)
                }
                Label {
                    Layout.fillWidth: true
                    color: root.preferences.muted
                    wrapMode: Text.WordWrap
                    text: controller.counted(qsTr("%1 chapitre(s) · cliquez-en un pour le parcourir à côté, "
                               + "double-cliquez pour l’ouvrir dans Analyse. "
                               + "Un titre « Partie / Chapitre » range le chapitre dans une partie.")
                            .arg(collectionPane.games.length))
                }
                // Les chapitres se gèrent ici : ajout, titre, ordre et retrait.
                Flow {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 6
                    TButton {
                        objectName: "chapterAdd"
                        text: qsTr("Ajouter un chapitre…")
                        accent: true
                        enabled: root.editable
                        onClicked: chapterDialog.ask()
                    }
                    TButton {
                        objectName: "chapterRename"
                        text: qsTr("Renommer…")
                        enabled: root.editable && root.chapterId > 0
                        onClicked: renameChapter.ask()
                    }
                    TButton {
                        objectName: "chapterUp"
                        text: "↑"
                        enabled: root.editable && root.chapterId > 0 && collectionPane.chapterIndex > 0
                        onClicked: root.backend.moveStudyChapter(root.collection.id, root.chapterId, -1)
                        ToolTip.visible: hovered; ToolTip.text: qsTr("Monter le chapitre")
                    }
                    TButton {
                        objectName: "chapterDown"
                        text: "↓"
                        enabled: root.editable && root.chapterId > 0
                                 && collectionPane.chapterIndex >= 0
                                 && collectionPane.chapterIndex < collectionPane.games.length - 1
                        onClicked: root.backend.moveStudyChapter(root.collection.id, root.chapterId, 1)
                        ToolTip.visible: hovered; ToolTip.text: qsTr("Descendre le chapitre")
                    }
                    TButton {
                        objectName: "chapterOpen"
                        text: qsTr("Ouvrir dans Analyse")
                        enabled: root.chapterId > 0
                        onClicked: root.backend.openStudyChapter(root.collection.id, root.chapterId)
                    }
                    TButton {
                        objectName: "studyLesson"
                        text: qsTr("Leçon")
                        enabled: root.editable && collectionPane.games.length > 0
                        onClicked: root.backend.startStudyLesson(root.collection.id)
                        ToolTip.visible: hovered || visualFocus
                        ToolTip.text: qsTr("Rejouer les chapitres l’un après l’autre en devinant les coups, "
                                           + "du côté de leur orientation ; les commentaires répondent.")
                    }
                    TButton {
                        objectName: "chapterRemove"
                        text: qsTr("Retirer…")
                        enabled: root.editable && root.chapterId > 0
                        onClicked: removeChapter.open()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 10
                    ListView {
                        objectName: "studyGames"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        model: collectionPane.chapters
                        reuseItems: true
                        ScrollBar.vertical: ScrollBar {}
                        delegate: Rectangle {
                            required property var modelData
                            width: ListView.view.width
                            height: 34 * controller.preferences.textScale
                            color: !modelData.header && Number(modelData.id) === root.chapterId
                                   ? Qt.rgba(root.preferences.accentColor.r, root.preferences.accentColor.g,
                                             root.preferences.accentColor.b, .22)
                                   : gameHover.hovered
                                   ? Qt.rgba(root.preferences.accentColor.r, root.preferences.accentColor.g,
                                             root.preferences.accentColor.b, .12)
                                   : "transparent"
                            HoverHandler { id: gameHover; enabled: !modelData.header; cursorShape: Qt.PointingHandCursor }
                            // Un clic montre la partie à côté, un double-clic l'ouvre dans
                            // Analyse : parcourir un recueil ne doit pas coûter l'étude ouverte.
                            TapHandler { enabled: !modelData.header
                                         onSingleTapped: { root.chapterId = Number(modelData.id); studyPreview.gameId = modelData.id }
                                         onDoubleTapped: root.backend.openStudyChapter(root.collection.id, modelData.id) }
                            Label {
                                visible: !!modelData.header
                                anchors.fill: parent; anchors.leftMargin: 8
                                verticalAlignment: Text.AlignBottom; bottomPadding: 4
                                elide: Text.ElideRight; font.weight: Font.DemiBold
                                text: modelData.section || ""
                            }
                            RowLayout {
                                visible: !modelData.header
                                anchors.fill: parent
                                anchors.leftMargin: modelData.chapter ? 24 : 8; anchors.rightMargin: 8
                                spacing: 10
                                Label {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    text: modelData.chapter ? modelData.chapter : (modelData.title || "")
                                }
                                Label {
                                    text: modelData.result || "*"
                                    color: root.preferences.muted
                                }
                                Label {
                                    // Le PGN note une date inconnue « ????.??.?? » : un tiret se lit mieux.
                                    text: modelData.date && modelData.date.indexOf("?") < 0
                                          ? modelData.date : "—"
                                    color: root.preferences.muted
                                }
                            }
                        }
                    }
                    // La place se règle par la largeur, comme dans la bibliothèque.
                    Item {
                        readonly property bool shown: collectionPane.width > Math.round(780 * controller.preferences.uiScale)
                        readonly property real room: shown ? Math.round(280 * controller.preferences.uiScale) : 0
                        Layout.preferredWidth: room
                        Layout.minimumWidth: room
                        Layout.maximumWidth: room
                        Layout.leftMargin: shown ? 0 : -parent.spacing
                        Layout.fillHeight: true
                        GamePreview {
                            id: studyPreview
                            objectName: "studyPreview"
                            width: parent.width
                            visible: parent.shown
                            backend: root.backend
                            boardSide: Math.round(240 * controller.preferences.uiScale)
                        }
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                visible: !bookPane.wanted && !root.collection && root.selectedId > 0
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    StudyCover {
                        Layout.preferredWidth: Math.round(56 * controller.preferences.uiScale)
                        Layout.preferredHeight: Layout.preferredWidth
                        name: root.detail.name || ""
                        source: root.images[root.coverKey] || ""
                        tint: root.detail.white ? "#f2f4f7" : "#1d2125"
                        border.color: root.preferences.line
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        TapHandler { enabled: root.editable; onTapped: coverMenu.popup() }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: root.detail.name || ""
                        elide: Text.ElideRight
                        font.pixelSize: Math.round(18 * controller.preferences.textScale)
                        font.weight: Font.DemiBold
                    }
                }
                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    color: root.preferences.muted
                    text: (root.detail.white ? qsTr("Préparé pour les Blancs") : qsTr("Préparé pour les Noirs"))
                          + controller.counted(qsTr(" · %1 position(s)").arg(root.detail.positions || 0))
                          + ((root.detail.due || 0) > 0
                             ? qsTr(" · %1 à réviser aujourd’hui").arg(root.detail.due) : "")
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    TButton {
                        text: qsTr("Réviser les positions dues")
                        accent: (root.detail.due || 0) > 0
                        enabled: root.editable && (root.detail.due || 0) > 0
                        onClicked: root.backend.startRepertoireTraining(root.selectedId)
                    }
                    TButton {
                        objectName: "learnFromStudies"
                        text: qsTr("Apprendre une ligne…")
                        enabled: root.editable && (root.detail.positions || 0) > 0
                        onClicked: root.learnAsked(root.selectedId)
                    }
                    TButton {
                        text: qsTr("Révision libre")
                        enabled: root.editable && (root.detail.positions || 0) > 0
                        onClicked: root.backend.startRepertoireTraining(root.selectedId, true)
                    }
                    TButton {
                        text: qsTr("Positions au hasard")
                        enabled: root.editable && (root.detail.positions || 0) > 0
                        onClicked: root.backend.startRepertoireTraining(root.selectedId, true, true)
                    }
                    TButton {
                        text: qsTr("Ajouter l’étude ouverte")
                        enabled: root.editable
                        onClicked: root.backend.addStudyToRepertoire(root.selectedId)
                        ToolTip.visible: hovered || visualFocus
                        ToolTip.text: qsTr("Fusionne l’étude de l’onglet Analyse dans celle-ci, avec ses variantes.")
                    }
                    TButton {
                        text: qsTr("Exporter en PGN")
                        enabled: root.editable
                        onClicked: exportPgn.open()
                    }
                    TButton {
                        objectName: "repertoireGap"
                        text: qsTr("Comparer à mes parties")
                        enabled: root.editable && root.selectedId > 0
                        onClicked: { gap.load(); gap.open() }
                        ToolTip.visible: hovered || visualFocus
                        ToolTip.text: qsTr("Où vous quittez votre propre préparation, dans vos parties déjà importées.")
                    }
                }

                Label {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    opacity: .7
                    font.pixelSize: Math.round(10 * controller.preferences.textScale)
                    text: qsTr("Une étude est un PGN : ce que vous exportez ici se relit dans En Croissant, Pawn Appétit ou n’importe quel logiciel d’échecs.")
                }
            }
            // Pousse le détail vers le haut ; sans étude choisie, il partageait la hauteur
            // avec l'invite, qui se retrouvait au-dessus du centre.
            Item { Layout.fillHeight: true; visible: !bookPane.wanted && !root.collection && root.selectedId > 0 }
        }
    }

    TDialog {
        id: createDialog
        objectName: "studiesCreateDialog"
        parent: Overlay.overlay
        title: qsTr("Nouvelle étude")
        anchors.centerIn: parent
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        width: Math.min(460, root.width - 16)
        onAccepted: root.backend.createRepertoire(createName.text, createWhite.checked)
        ColumnLayout {
            anchors.fill: parent
            spacing: 10
            TTextField {
                id: createName
                objectName: "studiesCreateName"
                Layout.fillWidth: true
                placeholderText: qsTr("Nom de l’étude, par exemple « Italienne »")
            }
            TCheckBox {
                id: createWhite
                text: qsTr("Préparée pour les Blancs")
                checked: true
            }
        }
    }

    TDialog {
        id: gap
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("Mon répertoire face à mes parties")
        width: Math.min(760, parent ? parent.width - 48 : 760)
        height: Math.min(620, parent ? parent.height - 64 : 620)
        property var found: ({})
        // Le premier profil : c'est celui dont les comptes et le nom désignent le joueur.
        function load() { found = root.backend.repertoireGap(root.selectedId, 0) }

        ColumnLayout {
            anchors.fill: parent
            spacing: 12
            Label {
                Layout.fillWidth: true
                visible: !gap.found.ready
                wrapMode: Text.WordWrap
                color: root.preferences.muted
                text: gap.found.reason === "noProfile"
                      ? qsTr("Créez un profil pour comparer : c’est lui qui dit quelles parties sont les vôtres.")
                      : gap.found.reason === "noAccount"
                        ? qsTr("Rattachez un compte à votre profil, ou donnez-lui le nom sous lequel vous jouez.")
                        : root.backend.uiText(gap.found.reason || "")
            }
            Label {
                Layout.fillWidth: true
                visible: !!gap.found.ready
                wrapMode: Text.WordWrap
                color: root.preferences.muted
                text: qsTr("%1 de vos parties avec cette couleur · %2 sont entrées dans ce répertoire · "
                           + "vous l’avez quitté dans %3")
                        .arg(gap.found.games || 0).arg(gap.found.touched || 0).arg(gap.found.left || 0)
            }
            Label {
                Layout.fillWidth: true
                visible: !!gap.found.ready && (gap.found.touched || 0) === 0
                wrapMode: Text.WordWrap
                color: root.preferences.muted
                text: qsTr("Aucune de vos parties n’a joué un coup de ce répertoire. Importez vos parties, "
                           + "ou vérifiez que le nom du profil est bien celui sous lequel vous jouez.")
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: (gap.found.rows || []).length > 0
                clip: true
                ColumnLayout {
                    width: parent.width
                    spacing: 6
                    Rows {
                        model: gap.found.rows || []
                        Label {
                            required property var modelData
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: hovered.hovered ? root.preferences.accent : root.preferences.foreground
                            text: qsTr("Coup %1 : vous avez joué %2, le répertoire prévoyait %3")
                                    .arg(modelData.move)
                                    .arg(modelData.played)
                                    .arg((modelData.expected || []).join(", ") || qsTr("rien ici"))
                                  + "   —   " + (modelData.white || "?") + " / " + (modelData.black || "?")
                                  + "   " + (modelData.result || "*")
                            HoverHandler {id: hovered; cursorShape: Qt.PointingHandCursor}
                            TapHandler {onTapped: {root.backend.loadGame(modelData.id); gap.close()}}
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item {Layout.fillWidth: true}
                TButton {text: qsTr("Fermer"); onClicked: gap.close()}
            }
        }
    }

    Native.FileDialog {
        id: importPgn
        title: root.selectedId > 0 ? qsTr("Ajouter un PGN à cette étude")
                                   : qsTr("PGN à importer comme nouvelle étude")
        nameFilters: [qsTr("Études (*.pgn *.PGN *.pgn.gz *.pgn.zst *.pgn.bz2 *.pgn.xz)"),
                      qsTr("Tous les fichiers (*)")]
        // Un PGN n'est pas forcément un répertoire : on demande ce qu'il est plutôt que
        // de fondre ses parties dans un arbre de positions sans prévenir.
        onAccepted: { kind.file = selectedFile.toString(); kind.folder = false; kind.open() }
    }
    Native.FileDialog {
        id: importBook
        title: qsTr("Livre à transformer en étude")
        nameFilters: [qsTr("Livres (*.epub *.pdf *.html *.htm *.xhtml *.txt)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.importBook(selectedFile.toString())
    }
    Native.FolderDialog {
        id: importFolder
        title: qsTr("Dossier d’études à importer")
        onAccepted: { kind.file = selectedFolder.toString(); kind.folder = true; kind.open() }
    }
    TDialog {
        id: kind
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("Qu’est-ce que ce fichier ?")
        property string file: ""
        property bool folder: false
        width: Math.min(560, parent ? parent.width - 48 : 560)

        ColumnLayout {
            anchors.fill: parent
            spacing: 14
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: root.preferences.muted
                text: qsTr("Les deux se gardent dans cet onglet. Un recueil laisse chaque partie "
                           + "entière et se lit comme un livre ; un répertoire fond toutes les "
                           + "lignes en un seul arbre, pour les réviser.")
            }
            TButton {
                objectName: "importAsCollection"
                Layout.fillWidth: true
                accent: true
                text: qsTr("Recueil de parties — à parcourir")
                onClicked: {
                    if (kind.folder)
                        root.backend.importStudyFolder(kind.file)
                    else
                        root.backend.importStudyCollection(kind.file)
                    kind.close()
                }
            }
            TButton {
                objectName: "importAsRepertoire"
                Layout.fillWidth: true
                text: root.selectedId > 0 && !kind.folder
                      ? qsTr("Ajouter à l’étude choisie — à réviser")
                      : qsTr("Répertoire d’entraînement — à réviser")
                onClicked: {
                    if (kind.folder)
                        root.backend.importRepertoireFolder(kind.file)
                    else
                        root.backend.importRepertoire(root.selectedId, kind.file)
                    kind.close()
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                TButton { text: qsTr("Annuler"); onClicked: kind.close() }
            }
        }
    }
    Native.FileDialog {
        id: exportPgn
        title: qsTr("Exporter cette étude")
        fileMode: Native.FileDialog.SaveFile
        defaultSuffix: selectedNameFilter.index === 1 ? "txt" : "pgn"
        nameFilters: ["PGN (*.pgn)", qsTr("Cartes Anki") + " (*.txt)"]
        onAccepted: root.backend.exportRepertoire(root.selectedId, selectedFile.toString())
    }

    TDialog {
        id: deleteDialog
        objectName: "studiesDeleteDialog"
        title: qsTr("Supprimer l’étude")
        anchors.centerIn: parent
        modal: true
        width: 460
        standardButtons: Dialog.Ok | Dialog.Cancel
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: root.collection
                  ? qsTr("Retirer le recueil « %1 » ? Ses parties vont à la corbeille de la bibliothèque, d’où elles se restaurent ; le fichier reste sur le disque.").arg(root.collection.name)
                  : qsTr("Supprimer ce répertoire ? Ses coups préparés et leurs révisions seront supprimés ; les parties de la bibliothèque sont conservées.")
        }
        onAccepted: {
            if (root.collection) {
                root.backend.removeStudyCollection(root.collection.id)
                root.collection = null
            } else if (root.selectedId > 0)
                root.backend.deleteRepertoire(root.selectedId)
        }
    }
    TagsDialog { id: tagsDialog; backend: root.backend }

    // L'image de l'étude choisie : un fichier du disque, ou retour à la vignette.
    Menu {
        id: coverMenu
        MenuItem { text: qsTr("Choisir une image…"); onTriggered: coverFile.open() }
        MenuItem {
            text: qsTr("Revenir à la vignette par défaut")
            enabled: !!root.images[root.coverKey]
            onTriggered: root.backend.setStudyImage(root.coverKey, "")
        }
    }
    Native.FileDialog {
        id: coverFile
        title: qsTr("Image de l’étude")
        nameFilters: [qsTr("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif)"), qsTr("Tous les fichiers (*)")]
        onAccepted: root.backend.setStudyImage(root.coverKey, selectedFile.toString())
    }

    TDialog {
        id: newStudyDialog
        objectName: "studiesNewDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("Nouvelle étude")
        width: Math.min(460, root.width - 16)
        standardButtons: Dialog.Ok | Dialog.Cancel
        property var folders: []
        onOpened: {
            folders = root.backend.studyFolders()
            newStudyFolder.currentIndex = folders.length ? 0 : -1
            newStudyName.forceActiveFocus()
        }
        onAccepted: {
            var place = newStudyPlace.checked && newStudyFolder.currentIndex >= 0
                        ? folders[newStudyFolder.currentIndex].path : ""
            var id = root.backend.createStudyCollection(newStudyName.text, place)
            if (id > 0) { leftTabs.currentIndex = 0; root.openCollection(id) }
        }
        ColumnLayout {
            width: newStudyDialog.availableWidth
            spacing: 10
            TTextField {
                id: newStudyName
                Layout.fillWidth: true
                placeholderText: qsTr("Nom de l’étude, par exemple « Finales de tours »")
                onAccepted: newStudyDialog.accept()
            }
            // Le fichier PGN est écrit et tenu à jour par Trait64 : rien à créer à la main.
            TCheckBox {
                id: newStudyPlace
                objectName: "newStudyPlace"
                text: qsTr("Ranger dans l’explorateur")
                checked: newStudyDialog.folders.length > 0
                enabled: newStudyDialog.folders.length > 0
            }
            TComboBox {
                id: newStudyFolder
                objectName: "newStudyFolder"
                Layout.fillWidth: true
                visible: newStudyPlace.checked
                model: newStudyDialog.folders.map(f => f.label)
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: root.preferences.muted
                text: newStudyDialog.folders.length
                      ? qsTr("Le fichier PGN de l’étude y est créé et suit chaque changement de chapitre.")
                      : qsTr("Choisissez d’abord un dossier dans l’onglet Explorateur pour y ranger vos études.")
            }
        }
    }

    // Ranger une étude existante dans l'explorateur : son fichier y est écrit et suivi.
    TDialog {
        id: placeDialog
        objectName: "studiesPlaceDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("Ranger dans l’explorateur")
        width: 460
        standardButtons: Dialog.Ok | Dialog.Cancel
        property var folders: []
        onOpened: { folders = root.backend.studyFolders(); placeFolder.currentIndex = folders.length ? 0 : -1 }
        onAccepted: if (placeFolder.currentIndex >= 0 && root.collection)
                        root.backend.placeStudyInFolder(root.collection.id, folders[placeFolder.currentIndex].path)
        ColumnLayout {
            width: placeDialog.availableWidth
            spacing: 10
            TComboBox {
                id: placeFolder
                objectName: "placeFolder"
                Layout.fillWidth: true
                model: placeDialog.folders.map(f => f.label)
            }
            Label {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: root.preferences.muted
                text: qsTr("Un fichier PGN est créé à partir de l’étude, puis tenu à jour à chaque changement de chapitre.")
            }
        }
    }

    // Un chapitre : vierge, la partie ouverte, une position ou un PGN (texte ou fichier).
    TDialog {
        id: chapterDialog
        objectName: "chapterDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("Ajouter un chapitre")
        width: Math.min(560, root.width - 16)
        standardButtons: Dialog.Ok | Dialog.Cancel
        property string from: "blank"
        function ask() {
            chapterTitle.text = qsTr("Chapitre %1").arg(collectionPane.games.length + 1)
            chapterData.text = ""
            chapterFen.text = ""
            from = "blank"
            open()
        }
        onOpened: { chapterTitle.forceActiveFocus(); chapterTitle.selectAll() }
        onAccepted: {
            var id = root.backend.addStudyChapter(root.collection.id, chapterTitle.text, from,
                                                  from === "fen" ? chapterFen.text : chapterData.text)
            if (id > 0) {
                root.chapterId = id
                studyPreview.gameId = id
                if (chapterOpen.checked) root.backend.openStudyChapter(root.collection.id, id)
            }
        }
        ColumnLayout {
            width: chapterDialog.availableWidth
            spacing: 10
            TTextField {
                id: chapterTitle
                objectName: "chapterTitle"
                Layout.fillWidth: true
                placeholderText: qsTr("Titre, ou « Partie / Titre » pour le ranger dans une partie")
            }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [{key: "blank", label: qsTr("Vierge")},
                            {key: "current", label: qsTr("La partie ouverte")},
                            {key: "fen", label: qsTr("Une position (FEN)")},
                            {key: "pgn", label: qsTr("Un PGN")}]
                    TChip {
                        required property var modelData
                        objectName: "chapterFrom_" + modelData.key
                        text: modelData.label
                        checked: chapterDialog.from === modelData.key
                        onToggled: chapterDialog.from = modelData.key
                    }
                }
            }
            TTextField {
                id: chapterFen
                visible: chapterDialog.from === "fen"
                Layout.fillWidth: true
                placeholderText: "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
            }
            ScrollView {
                visible: chapterDialog.from === "pgn"
                Layout.fillWidth: true
                Layout.preferredHeight: 140
                TTextArea {
                    id: chapterData
                    wrapMode: TextArea.Wrap
                    placeholderText: qsTr("Collez un PGN : chaque partie devient un chapitre.")
                }
            }
            TButton {
                visible: chapterDialog.from === "pgn"
                text: qsTr("Choisir un fichier…")
                onClicked: chapterFile.open()
            }
            Label {
                Layout.fillWidth: true
                visible: chapterDialog.from === "current"
                wrapMode: Text.WordWrap
                color: root.preferences.muted
                text: qsTr("Une copie de la partie ouverte dans Analyse, avec ses variantes et ses commentaires.")
            }
            TCheckBox {
                id: chapterOpen
                objectName: "chapterOpenAfter"
                text: qsTr("L’ouvrir dans Analyse pour l’écrire")
                checked: true
            }
        }
    }
    Native.FileDialog {
        id: chapterFile
        title: qsTr("PGN à ajouter comme chapitres")
        nameFilters: [qsTr("PGN (*.pgn *.PGN)"), qsTr("Tous les fichiers (*)")]
        onAccepted: chapterData.text = selectedFile.toString()
    }

    TDialog {
        id: renameChapter
        objectName: "chapterRenameDialog"
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("Titre du chapitre")
        width: Math.min(460, root.width - 16)
        standardButtons: Dialog.Ok | Dialog.Cancel
        function ask() {
            var g = collectionPane.games[collectionPane.chapterIndex]
            renameField.text = g ? (g.event && g.event !== "?" ? g.event : "") : ""
            open()
        }
        onOpened: { renameField.forceActiveFocus(); renameField.selectAll() }
        onAccepted: root.backend.renameStudyChapter(root.chapterId, renameField.text)
        TTextField {
            id: renameField
            objectName: "chapterRenameField"
            width: renameChapter.availableWidth
            placeholderText: qsTr("Titre, ou « Partie / Titre » pour le ranger dans une partie")
            onAccepted: renameChapter.accept()
        }
    }

    TDialog {
        id: removeChapter
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        title: qsTr("Retirer le chapitre")
        width: 460
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAccepted: { root.backend.removeStudyChapter(root.collection.id, root.chapterId); root.chapterId = 0 }
        Label {
            width: parent.width
            wrapMode: Text.WordWrap
            text: qsTr("Retirer ce chapitre de l’étude ? S’il n’appartient à aucune autre étude, il va à la corbeille de la bibliothèque, d’où il se restaure.")
        }
    }
}

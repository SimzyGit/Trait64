// SPDX-License-Identifier: AGPL-3.0-or-later
// Les outils qui n'ont pas de page à eux, rangés par usage.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: root
    required property var backend
    required property var look
    signal open(string name)
    signal downloadBase()
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    readonly property bool idle: !backend.busy
    readonly property var groups: [
        {title: qsTr("Ouvrir et importer"), icon: "import", rows: [
            {text: qsTr("Coller un PGN"), detail: qsTr("Une partie et ses variantes, depuis le presse-papiers."), run: () => open("pgn")},
            {text: qsTr("Charger une FEN"), detail: qsTr("Une position précise."), run: () => open("fen")},
            {text: qsTr("Imports PGN reprenables…"), detail: qsTr("Les gros fichiers, avec pause et reprise."), run: () => open("imports")},
            {text: qsTr("Télécharger une base…"), detail: qsTr("Tournois, champions, ouvertures, tables de finales."), run: () => downloadBase()},
            {text: qsTr("Télécharger un moteur…"), detail: qsTr("Stockfish, Lc0, Maia et d’autres, vérifiés."), run: () => open("engines")},
            {text: qsTr("Exemples"), detail: qsTr("Quelques études pour découvrir Trait64."), run: () => backend.loadExamples()}]},
        {title: qsTr("Sauvegarder"), icon: "backup", rows: [
            {text: qsTr("Sauvegarder"), detail: qsTr("Parties, favoris, collections et cartes dans un fichier SQLite."), run: () => open("backup")},
            {name: "openBackups", text: qsTr("Restaurer…"), detail: qsTr("Revenir à une sauvegarde, automatique ou non."), run: () => open("backups")},
            {text: qsTr("Synchroniser entre appareils…"), detail: qsTr("Par un dossier, WebDAV ou FTP, le tout chiffré."), run: () => open("sync")},
            {text: qsTr("Ouvrir une base"), detail: qsTr("Une autre bibliothèque, sans toucher à la vôtre."), run: () => open("database")},
            {text: qsTr("Dossier local"), detail: qsTr("Là où Trait64 range vos données."), run: () => backend.openDataFolder()}]},
        {title: qsTr("Jouer et comparer"), icon: "trophy", rows: [
            {text: qsTr("Organiser un tournoi…"), detail: qsTr("Appariements, classement et site web du club."), run: () => open("club")},
            {text: qsTr("Tournoi de moteurs…"), detail: qsTr("De deux à huit profils, avec l’écart d’Elo."), run: () => open("tournament")},
            {text: qsTr("Comparer plusieurs moteurs…"), detail: qsTr("La même position vue par chacun."), run: () => open("compare")},
            {text: qsTr("Calculateur Elo et normes…"), detail: qsTr("Votre prochain classement, et ce qu’il manque pour une norme."), run: () => open("elo")},
            {text: qsTr("Pendule d’échecs"), detail: qsTr("Pour un vrai échiquier."), run: () => open("clock")}]},
        {title: qsTr("Entretien"), icon: "tools", rows: [
            {text: qsTr("Vérifier la base"), detail: qsTr("Contrôle complet, sans rien modifier."), idle: true, run: () => backend.verifyDatabase()},
            {name: "cleanup", text: qsTr("Faire le ménage…"), detail: qsTr("Dates impossibles, résultats manquants, noms et doublons."), run: () => open("cleanup")},
            {text: qsTr("Réindexer"), detail: qsTr("Refait les index de recherche."), idle: true, run: () => backend.rebuildIndexes()},
            {name: "repairDatabase", text: qsTr("Réparer la base"), detail: qsTr("Recopie ce qui se lit encore dans une base neuve. L’original est gardé dans les sauvegardes."), idle: true, run: () => backend.repairDatabase()},
            {name: "exportDiagnostic", text: qsTr("Signaler un problème…"), detail: qsTr("Un rapport à relire, sans aucune donnée personnelle."), run: () => open("diagnostic")},
            {text: qsTr("Mises à jour…"), detail: qsTr("Version installée : ") + backend.updater.state.current, run: () => open("updates")}]}]

    ColumnLayout {
        width: root.availableWidth
        spacing: 14
        GridLayout {
            Layout.fillWidth: true
            columns: root.availableWidth > 900 * root.look.textScale ? 2 : 1
            columnSpacing: 14; rowSpacing: 14
            Rows {
                model: root.groups.length
                Rectangle {
                    id: card
                    required property int index
                    readonly property var info: root.groups[index]
                    Layout.fillWidth: true; Layout.fillHeight: true
                    Layout.preferredWidth: 1
                    implicitHeight: lines.implicitHeight + 28
                    radius: 8; color: root.look.panel; border.color: root.look.edge
                    ColumnLayout {
                        id: lines
                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 14 }
                        spacing: 2
                        RowLayout {
                            Layout.bottomMargin: 4; spacing: 8
                            T64Icon { source: "qrc:/assets/icons/" + card.info.icon + ".svg"; color: root.look.accent; Layout.preferredWidth: Math.round(20 * root.look.textScale); Layout.preferredHeight: Layout.preferredWidth }
                            Label { text: card.info.title; font.pixelSize: Math.round(15 * root.look.textScale); font.weight: Font.DemiBold }
                        }
                        Rows {
                            model: card.info.rows.length
                            ItemDelegate {
                                id: tool
                                required property int index
                                readonly property var info: card.info.rows[index]
                                objectName: info.name || ""
                                Layout.fillWidth: true
                                implicitHeight: words.implicitHeight + 12
                                enabled: !info.idle || root.idle
                                opacity: enabled ? 1 : .5
                                Accessible.name: info.text
                                Accessible.description: info.detail
                                onClicked: info.run()
                                background: Rectangle { radius: 4; color: tool.hovered ? root.look.raised : "transparent"; border.width: tool.visualFocus ? 2 : 0; border.color: root.look.accent }
                                contentItem: Column {
                                    id: words
                                    spacing: 1
                                    Label { width: parent.width; text: tool.info.text.replace("…", ""); elide: Text.ElideRight }
                                    Label { width: parent.width; text: tool.info.detail; wrapMode: Text.WordWrap; color: root.look.muted; font.pixelSize: Math.round(11 * root.look.textScale) }
                                }
                            }
                        }
                    }
                }
            }
        }
        Label {
            Layout.fillWidth: true; Layout.bottomMargin: 12
            text: qsTr("Trait64 est un logiciel libre.") + " " + qsTr("Code sous AGPL-3.0-or-later.")
            color: root.look.muted; wrapMode: Text.WordWrap; font.pixelSize: Math.round(11 * root.look.textScale)
        }
    }
}

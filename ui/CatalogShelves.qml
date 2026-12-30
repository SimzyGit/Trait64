// SPDX-License-Identifier: AGPL-3.0-or-later
// Les rayons des bases à télécharger. `key` est la catégorie écrite dans catalog.json.
import QtQuick

QtObject {
    readonly property var list: [
        {key: "Grandes bases", text: qsTr("Grandes bases"), icon: "database"},
        {key: "reference", text: qsTr("Bases de référence"), icon: "reference"},
        {key: "Bases par année", text: qsTr("Bases par année"), icon: "database"},
        {key: "Champions du monde", text: qsTr("Champions du monde"), icon: "trophy"},
        {key: "Championnes du monde", text: qsTr("Championnes du monde"), icon: "trophy"},
        {key: "Histoire", text: qsTr("Histoire"), icon: "book"},
        {key: "Ouvertures", text: qsTr("Ouvertures"), icon: "openings"},
        {key: "Problèmes", text: qsTr("Problèmes"), icon: "puzzle"},
        {key: "syzygy", text: qsTr("Tables de finales"), icon: "endgame"},
        {key: "history", text: qsTr("Historique des imports"), icon: "file"}]
}

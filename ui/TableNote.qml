// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que disent les tables de finales pendant qu'on joue contre elles, en une ligne.
import QtQuick
import QtQuick.Controls
Label {
    required property var backend
    readonly property var table: backend.tablePlay
    objectName: "tableNote"
    visible: text !== ""; wrapMode: Text.WordWrap; maximumLineCount: 2; elide: Text.ElideRight
    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
    color: table.slip ? backend.preferences.bad : palette.placeholderText
    text: {
        if (!table.fen) return ""
        if (table.missing) return qsTr("Les tables ne répondent pas : le moteur joue à leur place.")
        const mate = table.mate ? " " + backend.counted(qsTr("Mat en %1 coup(s) au plus vite.").arg(table.mate)) : ""
        if (table.slip) return table.was === 1 ? (table.verdict === 0 ? qsTr("Ce coup laisse filer le gain : la position est nulle.") : qsTr("Ce coup perd une position gagnée.")) + mate
                                               : qsTr("Ce coup perd : la position était nulle.") + mate
        return (table.verdict === 1 ? qsTr("Tables : position gagnée.") : table.verdict === 0 ? qsTr("Tables : position nulle.") : table.verdict === -1 ? qsTr("Tables : position perdue.") : qsTr("Tables : verdict incertain.")) + mate
    }
}

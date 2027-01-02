// SPDX-License-Identifier: AGPL-3.0-or-later
// Les tables de finales : leur dossier, ce qu'il contient, et de quoi le remplir.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs as Native

ColumnLayout {
    spacing:10
    RowLayout {Layout.fillWidth:true
        TTextField {Layout.fillWidth:true;text:controller.preferences.syzygyPath;placeholderText:qsTr("Dossier des tablebases Syzygy locales (optionnel)");onEditingFinished:controller.setPreference("syzygyPath",text);selectByMouse:true}
        TButton {text:qsTr("Parcourir");onClicked:syzygyFolder.open()}
        Native.FolderDialog {id:syzygyFolder;title:qsTr("Dossier des tables Syzygy");onAccepted:controller.setPreference("syzygyPath",selectedFolder.toString())}
    }
    Label {objectName:"syzygyStatus";Layout.fillWidth:true;wrapMode:Text.WordWrap;color:controller.preferences.muted;font.pixelSize:Math.round(11*controller.preferences.textScale);text:(controller.syzygyDownload.running,controller.syzygyStatus(controller.preferences.syzygyPath))}
    // Télécharger les tables : chaque fichier est vérifié par la somme qu'il porte, et
    // un téléchargement interrompu reprend où il s'était arrêté.
    ColumnLayout {id:offer;Layout.fillWidth:true;spacing:6;visible:!controller.syzygyDownload.running
        readonly property var pack:(controller.syzygyDownload.running,controller.preferences.syzygyPath,controller.syzygyPack("3-4-5"))
        Flow {Layout.fillWidth:true;Layout.preferredWidth:1;spacing:8
        TButton {objectName:"syzygySmall";text:qsTr("Télécharger 3 à 5 pièces (939 Mio)");onClicked:controller.downloadSyzygy("3-4-5")}
        TButton {text:qsTr("6 pièces (149 Gio)");onClicked:controller.downloadSyzygy("6")
                 ToolTip.visible:hovered;ToolTip.text:qsTr("Plusieurs jours de téléchargement selon la connexion. Les 3 à 5 pièces suffisent à la plupart des finales.")}
        }
        Label {Layout.fillWidth:true;elide:Text.ElideMiddle;color:controller.preferences.muted;font.pixelSize:Math.round(11*controller.preferences.textScale)
               text:qsTr("%1 Gio libres dans %2").arg((offer.pack.free/1073741824).toLocaleString(Qt.locale(), "f", 1)).arg(offer.pack.folder)}
    }
    RowLayout {Layout.fillWidth:true;visible:!!controller.syzygyDownload.running
        ProgressBar {Layout.fillWidth:true;from:0;to:Math.max(1,controller.syzygyDownload.total||0);value:controller.syzygyDownload.done||0}
        Label {color:controller.preferences.muted;text:qsTr("%1 / %2 fichiers · %3 Mio reçus").arg(controller.syzygyDownload.done||0).arg(controller.syzygyDownload.total||0).arg(Math.round((controller.syzygyDownload.received||0)/1048576))}
        TButton {text:qsTr("Interrompre");onClicked:controller.cancelSyzygyDownload()}
    }
}

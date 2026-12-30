// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

TDialog {
    id: root
    required property var backend
    property var selected: []
    title: qsTr("Comparer les moteurs UCI")
    width: Math.min(940,parent.width-32)
    height: Math.min(730,parent.height-32)
    anchors.centerIn: parent
    modal: true
    standardButtons: Dialog.Close
    ScrollView {id:compareenginesViewport;anchors.fill:parent;contentWidth:availableWidth;clip:true;ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
ColumnLayout {width:compareenginesViewport.availableWidth;height:Math.max(compareenginesViewport.availableHeight,implicitHeight);
        spacing: 12
        Label {text:qsTr("Sélectionnez 2 à 4 profils enregistrés dans les paramètres. Chaque moteur analyse la même position avec son MultiPV et ses tables Syzygy.");Layout.fillWidth:true;wrapMode:Text.WordWrap}
        Flow {
            Layout.fillWidth:true
            spacing: 8
            Repeater {model:root.backend.preferences.engineProfiles
                TCheckBox {required property int index;required property var modelData;text:modelData.name
                    checked:root.selected.indexOf(index)>=0
                    onToggled:{let a=root.selected.slice();let n=a.indexOf(index);if(checked&&n<0)a.push(index);else if(!checked&&n>=0)a.splice(n,1);root.selected=a}
                }
            }
        }
        Label {visible:root.backend.preferences.engineProfiles.length<2;text:qsTr("Enregistrez au moins deux profils UCI pour démarrer.");Layout.fillWidth:true;wrapMode:Text.WordWrap}
        RowLayout {
            TButton {text:qsTr("Analyser la position");accent:true;enabled:root.selected.length>=2&&root.selected.length<=4;onClicked:root.backend.compareEngines(root.selected)}
            TButton {text:qsTr("Arrêter les moteurs");enabled:root.backend.comparison.running;onClicked:root.backend.comparison.stop()}
        }
        Label {text:qsTr("La comparaison suit la navigation de l’échiquier. Ressources plafonnées : 1 Gio de hash au total et partage des processeurs disponibles.");Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale);opacity:0.7}
        // La synthèse : le coup que choisissent le plus de moteurs, et l'écart de leurs
        // évaluations. Un accord large sur un écart faible vaut plus qu'un moteur seul.
        Label {
            objectName: "comparisonSummary"
            readonly property var s: root.backend.comparison.summary || ({})
            visible: (s.engines || 0) >= 2
            Layout.fillWidth: true; wrapMode: Text.WordWrap; font.bold: true
            text: (s.agree === s.engines ? qsTr("Les %1 moteurs s’accordent sur %2.").arg(s.engines).arg(s.move)
                                         : controller.counted(qsTr("%1 moteur(s) sur %2 choisissent %3 ; les autres : %4.").arg(s.agree).arg(s.engines).arg(s.move)
                                               .arg((s.others || []).map(o => o.move + " (" + o.engines.join(", ") + ")").join(", "))))
                  + " " + (s.mate ? qsTr("Un moteur au moins voit un mat.")
                                  : controller.counted(qsTr("Écart d’évaluation : %1 pion(s).").arg(Number(s.spread || 0).toLocaleString(Qt.locale(controller.preferences.language==="auto"?"":controller.preferences.language), "f", 2))))
        }
        // Quand ils ne jugent pas la position de la même façon, on dit qui pense quoi : c'est là
        // qu'il faut regarder soi-même, ou les laisser chercher plus longtemps.
        Label {
            objectName: "comparisonViews"
            readonly property var s: root.backend.comparison.summary || ({})
            readonly property var verdicts: ({"-2":qsTr("les Noirs gagnent"),"-1":qsTr("les Noirs sont mieux"),"0":qsTr("égalité"),"1":qsTr("les Blancs sont mieux"),"2":qsTr("les Blancs gagnent")})
            visible: (s.engines || 0) >= 2
            Layout.fillWidth: true; wrapMode: Text.WordWrap
            text: !s.disagree ? qsTr("Ils jugent la position de la même façon : %1.").arg(verdicts[((s.views||[])[0]||{}).verdict]||"")
                : qsTr("Ils ne la jugent pas de la même façon :") + " " + (s.views || []).map(v => qsTr("%1 dit « %2 » (%3, profondeur %4)").arg(v.name).arg(verdicts[v.verdict]).arg(v.eval).arg(v.depth)).join(" ; ")
                  + ". " + qsTr("Laissez-les chercher plus loin avant de trancher.")
        }
        ScrollView {
            id: comparisonScroll
            Layout.fillWidth:true;Layout.fillHeight:true;contentWidth:availableWidth;clip:true
            // Positioners own transient Repeater items. Hidden Qt 6.4 layouts can
            // retain removed items until polish, then crash during a window resize.
            Column {
                id: cards
                width:comparisonScroll.availableWidth;spacing:16
                Repeater {model:root.backend.comparison.rows
                    Frame {
                        id:card
                        required property int index
                        required property var modelData
                        width:cards.width
                        contentItem: Column {
                            id: variations
                            spacing: 5
                            Label {text:card.modelData.name+" · "+card.modelData.threads+" thread(s) · "+card.modelData.hash+" Mio";font.bold:true;width:parent.width;elide:Text.ElideRight}
                            Label {text:card.modelData.status;width:parent.width;wrapMode:Text.WordWrap;font.pixelSize:Math.round(11*controller.preferences.fontScale*controller.preferences.uiScale)}
                            Repeater {model:card.modelData.lines
                                RowLayout {
                                    required property int index
                                    required property var modelData
                                    width:variations.width
                                    Label {text:modelData.eval;Layout.preferredWidth:65;font.bold:true}
                                    Label {text:"d="+modelData.depth+" · TB "+modelData.tbhits;Layout.preferredWidth:95;font.pixelSize:Math.round(10*controller.preferences.fontScale*controller.preferences.uiScale)}
                                    Label {text:root.backend.moveLabel(modelData.san);Layout.fillWidth:true;wrapMode:Text.WordWrap;font.pixelSize:Math.round(12*controller.preferences.fontScale*controller.preferences.uiScale)}
                                    TButton {text:qsTr("Insérer");enabled:modelData.uci.length>0;onClicked:root.backend.addComparisonLine(card.index,index)}
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
}

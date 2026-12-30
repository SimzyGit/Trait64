// SPDX-License-Identifier: AGPL-3.0-or-later
// Guide de l'utilisateur : les sections à gauche, le texte à droite. Le texte vient de
// assets/guide/<langue>.md, découpé à chaque titre de niveau 2.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id:root
    property var backend
    property int current:0
    readonly property var sections:{
        const text=backend?backend.userGuide():""
        const result=[]
        for(const part of text.split(/^## /m)){
            const cut=part.indexOf("\n")
            if(cut>0)result.push({title:part.slice(0,cut).trim(),body:part.slice(cut+1).trim()})
        }
        return result
    }
    title:qsTr("Guide de l’utilisateur")
    anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
    width:Math.min(980,parent.width-32);height:Math.min(760,parent.height-32)
    function openAt(index){current=Math.max(0,Math.min(index,sections.length-1));open()}
    // Sur un écran étroit, le sommaire passe en liste déroulante au-dessus du texte.
    readonly property bool narrow:width<620
    // Une section répond à la recherche par son titre ou son texte, sans accents ni majuscules.
    function plain(text){return text.normalize("NFD").replace(/[\u0300-\u036f]/g,"").toLowerCase()}
    readonly property var found:{const wanted=plain(find.text.trim());return sections.map((s,i)=>({title:s.title,index:i,hit:!wanted||plain(s.title+" "+s.body).indexOf(wanted)>=0})).filter(s=>s.hit)}
    onFoundChanged:if(found.length&&!found.some(s=>s.index===current))current=found[0].index
    ColumnLayout {
    anchors.fill:parent;spacing:8
    TTextField {id:find;objectName:"guideSearch";Layout.fillWidth:true;Layout.maximumWidth:root.narrow?-1:Math.min(240,root.width*.3);placeholderText:qsTr("Chercher dans le guide…")}
    Label {visible:root.found.length===0;text:qsTr("Rien à ce sujet dans le guide.");color:root.appearance.muted}
    TComboBox {visible:root.narrow;Layout.fillWidth:true;translateOptions:false;model:root.found.map(s=>s.title);currentIndex:root.found.findIndex(s=>s.index===root.current);onActivated:root.current=root.found[currentIndex].index}
    RowLayout {
        Layout.fillWidth:true;Layout.fillHeight:true;spacing:12
        ListView {
            visible:!root.narrow
            id:index;objectName:"guideSections";Layout.preferredWidth:Math.min(240,root.width*.3);Layout.fillHeight:true
            clip:true;model:root.found;currentIndex:root.found.findIndex(s=>s.index===root.current)
            delegate:ItemDelegate { Accessible.name:text
                required property var modelData;required property int index
                width:ListView.view.width;text:modelData.title;highlighted:modelData.index===root.current
                onClicked:root.current=modelData.index
            }
        }
        ScrollView {
            id:page;Layout.fillWidth:true;Layout.fillHeight:true;clip:true;contentWidth:availableWidth
            ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
            ColumnLayout {
                width:page.availableWidth;spacing:12
                Label {text:root.sections.length?root.sections[root.current].title:"";font.pixelSize: Math.round(20 * controller.preferences.textScale);font.bold:true;Layout.fillWidth:true;wrapMode:Text.WordWrap}
                Text {
                    objectName:"guideText";Layout.fillWidth:true;wrapMode:Text.WordWrap;textFormat:Text.MarkdownText
                    color:root.appearance.foreground;font.pixelSize: Math.round(15 * controller.preferences.textScale);lineHeight:1.15
                    text:root.sections.length?root.sections[root.current].body:""
                }
            }
        }
    }
    }
    onCurrentChanged:page.contentItem.contentY=0
}

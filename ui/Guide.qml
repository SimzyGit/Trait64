// SPDX-License-Identifier: AGPL-3.0-or-later
// Guide de l'utilisateur : les sections à gauche, le texte à droite. Le texte vient de
// assets/guide/<langue>.md : « ## » ouvre une section, « ### » une question, et la ligne
// « <!-- … --> » qui la suit porte les mots que l'on taperait pour la trouver.
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
TDialog {
    id:root
    property var backend
    property int current:0
    property int openQuestion:-1 // la question dépliée, dans une section qui en a beaucoup
    property int marked:-1       // le bloc où la recherche a mené, surligné un instant
    readonly property real scale_:backend?backend.preferences.textScale:1
    readonly property string spoken:backend?backend.preferences.language:""
    readonly property var sections:{ // relues quand la langue change, pas à chaque réglage
        const result=[]
        for(const part of (spoken?backend.userGuide():"").split(/^## /m)){
            const cut=part.indexOf("\n")
            if(cut<=0)continue
            const blocks=blocksOf(part.slice(cut+1))
            result.push({title:part.slice(0,cut).trim(),blocks:blocks,folds:blocks.filter(b=>b.kind==="question").length>10})
        }
        return result
    }
    readonly property var section:sections.length?sections[Math.min(current,sections.length-1)]:({title:"",blocks:[],folds:false})
    // Un bloc par paragraphe, puce, ligne numérotée ou tableau : c'est là que mène un résultat.
    function blocksOf(body){
        const blocks=[]
        let question=-1,fresh=true
        for(const line of body.split("\n")){
            const words=line.match(/^<!--(.*)-->$/)
            if(words){if(question>=0)blocks[question].words=words[1];continue}
            if(!line.trim()){fresh=true;continue}
            if(line.startsWith("### ")){question=blocks.length;blocks.push({kind:"question",text:line.slice(4).trim(),words:"",question:question});fresh=true;continue}
            const item=/^(-|\d+\.) /.test(line),code=/^`[^`]+`$/.test(line)
            // Le numéro d'une étape est tenu à part : seul dans son bloc, le Markdown repartirait de 1.
            const step=(line.match(/^(\d+)\. /)||["",""])[1]
            if(fresh||item||code)blocks.push({kind:code?"code":"text",step:step,text:code?line.slice(1,-1):step?line.slice(step.length+2):line,words:"",question:question})
            else blocks[blocks.length-1].text+="\n"+line
            fresh=code
        }
        return blocks
    }

    // La recherche : les mots utiles de la question, sans accents, au début d'un mot du guide.
    // Un mot rare compte plus qu'un mot courant, un titre plus que le texte, et une faute de
    // frappe n'est tolérée que si rien d'autre ne répond à ce mot.
    readonly property var idle:new Set("a ai au aux avec c ca ce ces cet cette comment d dans de des du elle en est et fait faire faut il ils j je l la le les leur m ma mes mon n ne ni nos on ou par pas peut peux plus pour pourquoi puis qu quand que quel quelle quelles quels quelque qui quoi s sa se ses si son sont sur t ta tes ton trait64 un une vos votre vous y an and are can do does for from get how i in is it me my of on or the there this to what when where which who why will with you your".split(" "))
    function plain(text){return text.normalize("NFD").replace(/[\u0300-\u036f]/g,"").toLowerCase()}
    function wordsOf(text){return plain(text).split(/[^a-z0-9]+/).filter(w=>w.length>0)}
    readonly property var entries:{
        const list=[]
        sections.forEach((s,number)=>{
            const heading=wordsOf(s.title)
            let entry=null
            s.blocks.forEach((b,at)=>{
                if(b.kind==="question"||b.question<0){
                    entry={section:number,block:at,title:b.kind==="question"?b.text:"",text:b.kind==="question"?"":bare(b.text),
                           strong:b.kind==="question"?wordsOf(b.text):wordsOf((b.text.match(/\*\*(.+?)\*\*/)||["",""])[1]),hints:wordsOf(b.words),heading:heading}
                    list.push(entry)
                }else entry.text+=(entry.text?" ":"")+bare(b.text)
            })
        })
        for(const e of list)e.body=wordsOf(e.text)
        return list
    }
    function bare(text){return text.replace(/^(-|\d+\.) /,"").replace(/[*`|]/g,"").replace(/-{3,}/g,"").replace(/\s+/g," ").trim()}
    function meets(word,wanted){return word.startsWith(wanted)||(word.length>3&&wanted.startsWith(word)&&wanted.length-word.length<3)}
    // Une lettre de trop, en moins, changée, ou deux interverties.
    function near(word,wanted){
        if(Math.abs(word.length-wanted.length)>1||wanted.length<5)return false
        let i=0
        while(i<word.length&&word[i]===wanted[i])i++
        const a=word.slice(i),b=wanted.slice(i)
        return a.slice(1)===b.slice(1)||a.slice(1)===b||a===b.slice(1)||(a[0]===b[1]&&a[1]===b[0]&&a.slice(2)===b.slice(2))
    }
    function search(question){
        const all=wordsOf(question),useful=all.filter(w=>!idle.has(w)),wanted=Array.from(new Set(useful.length?useful:all))
        if(!wanted.length)return []
        const scores=entries.map(()=>0),hits=entries.map(()=>0)
        for(const word of wanted){
            let found=[]
            for(const test of [meets,near]){
                found=entries.map(e=>{const has=list=>list.some(w=>test(w,word));return has(e.strong)?6:has(e.hints)?4:has(e.body)?2:has(e.heading)?1:0})
                if(found.some(v=>v>0))break
            }
            const rarity=Math.log(1+entries.length/Math.max(1,found.filter(v=>v>0).length))
            found.forEach((v,i)=>{if(v){scores[i]+=v*rarity;hits[i]++}})
        }
        return entries.map((e,i)=>({section:e.section,block:e.block,title:e.title,text:e.text,score:scores[i]*hits[i]/wanted.length,hits:hits[i]}))
            .filter(e=>e.hits*2>=wanted.length&&e.hits>0).sort((a,b)=>b.score-a.score).slice(0,30)
            .map(e=>({section:e.section,block:e.block,title:e.title?e.title:sections[e.section].title,place:e.title?sections[e.section].title:"",excerpt:excerpt(e.text,wanted)}))
    }
    // Quelques mots autour du premier trouvé, ceux de la question en gras.
    function excerpt(text,wanted){
        const words=text.split(" "),hit=w=>wordsOf(w).some(p=>wanted.some(q=>meets(p,q)))
        const from=Math.max(0,words.findIndex(hit)-6)
        const safe=w=>w.replace(/&/g,"&amp;").replace(/</g,"&lt;")
        return (from?"… ":"")+words.slice(from,from+24).map(w=>hit(w)?"<b>"+safe(w)+"</b>":safe(w)).join(" ")+(from+24<words.length?" …":"")
    }

    readonly property bool searching:find.text.trim().length>1
    readonly property var results:searching?search(find.text):[]
    property bool reading:false // sur écran étroit : le résultat choisi remplace la liste
    onResultsChanged:{reading=false;if(results.length&&!narrow)show(results[0])}
    function show(result){
        current=result.section
        openQuestion=result.block
        marked=result.block
        column.forceLayout()
        Qt.callLater(function(){
            column.forceLayout()
            const item=blocks.itemAt(marked)
            if(item)page.contentItem.contentY=Math.max(0,Math.min(column.y+item.y-12,page.contentHeight-page.height))
            fade.restart()
        })
    }
    Timer {id:fade;interval:2500;onTriggered:root.marked=-1}

    title:qsTr("Guide de l’utilisateur")
    anchors.centerIn:parent;modal:true;standardButtons:Dialog.Close
    width:Math.min(1040,parent.width-32);height:Math.min(780,parent.height-32)
    // Sur un écran étroit, le sommaire passe en liste déroulante au-dessus du texte.
    readonly property bool narrow:width<620
    function openAt(index){choose(Math.max(0,Math.min(index,sections.length-1)));open()}
    function choose(index){find.clear();current=index;openQuestion=-1;marked=-1;page.contentItem.contentY=0}
    onOpened:if(!narrow)find.forceActiveFocus()

    ColumnLayout {
        anchors.fill:parent;spacing:8
        TTextField {
            id:find;objectName:"guideSearch";Layout.fillWidth:true;selectByMouse:true
            placeholderText:qsTr("Posez votre question : « comment ouvrir un PGN », « ordinateur lent »…")
            onAccepted:if(root.results.length){root.show(root.results[0]);root.reading=true}
        }
        TComboBox {visible:root.narrow&&!root.searching;Layout.fillWidth:true;translateOptions:false;model:root.sections.map(s=>s.title);currentIndex:root.current;onActivated:root.choose(currentIndex)}
        TButton {visible:root.narrow&&root.searching&&root.reading;text:qsTr("Retour aux résultats");onClicked:root.reading=false}
        Label {visible:root.searching&&!root.results.length;Layout.fillWidth:true;wrapMode:Text.WordWrap;color:root.appearance.muted
            text:qsTr("Rien à ce sujet dans le guide. Essayez un seul mot, ou Ctrl+K pour chercher une commande.")}
        RowLayout {
            Layout.fillWidth:true;Layout.fillHeight:true;spacing:14
            ListView {
                objectName:"guideSections";visible:!root.narrow&&!root.searching
                Layout.preferredWidth:Math.min(270,root.width*.3);Layout.fillHeight:true
                clip:true;model:root.sections;currentIndex:root.current
                delegate:ItemDelegate {
                    required property var modelData;required property int index
                    width:ListView.view.width;text:modelData.title;Accessible.name:text;highlighted:index===root.current
                    id:entry;palette.highlightedText:root.appearance.foreground
                    background:Rectangle {radius:5;color:entry.highlighted?Qt.alpha(root.accent,.16):entry.hovered?root.appearance.raised:"transparent"}
                    onClicked:root.choose(index)
                }
            }
            ListView {
                objectName:"guideResults";visible:root.searching&&(!root.narrow||!root.reading)
                Layout.preferredWidth:root.narrow?-1:Math.min(340,root.width*.38);Layout.fillWidth:root.narrow;Layout.fillHeight:true
                clip:true;spacing:2;model:root.results
                ScrollBar.vertical:ScrollBar {}
                delegate:ItemDelegate {
                    id:hit
                    required property var modelData
                    width:ListView.view.width;Accessible.name:modelData.title
                    background:Rectangle {radius:5;color:hit.highlighted?Qt.alpha(root.accent,.16):hit.hovered?root.appearance.raised:"transparent"}
                    highlighted:!root.narrow&&modelData.section===root.current&&modelData.block===root.openQuestion
                    onClicked:{root.show(modelData);root.reading=true}
                    contentItem:Column {
                        spacing:2
                        Label {width:parent.width;text:hit.modelData.title;font.bold:true;font.pixelSize:Math.round(13*root.scale_);wrapMode:Text.WordWrap}
                        Label {width:parent.width;visible:text.length>0;text:hit.modelData.place;color:root.appearance.muted;font.pixelSize:Math.round(11*root.scale_);elide:Text.ElideRight}
                        Label {width:parent.width;textFormat:Text.StyledText;text:hit.modelData.excerpt;color:root.appearance.muted;font.pixelSize:Math.round(12*root.scale_);wrapMode:Text.WordWrap;maximumLineCount:3;elide:Text.ElideRight}
                    }
                }
            }
            ScrollView {
                id:page;objectName:"guidePage";visible:!root.narrow||!root.searching||root.reading
                Layout.fillWidth:true;Layout.fillHeight:true;clip:true;contentWidth:availableWidth
                ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
                Column {
                    id:column;width:page.availableWidth;spacing:9
                    Label {width:parent.width;text:root.section.title;font.pixelSize:Math.round(20*root.scale_);font.bold:true;wrapMode:Text.WordWrap;bottomPadding:4}
                    Repeater {
                        id:blocks;model:root.section.blocks
                        Rectangle {
                            id:block
                            required property var modelData;required property int index
                            readonly property bool question:modelData.kind==="question"
                            readonly property bool code:modelData.kind==="code"
                            readonly property string step:modelData.step||""
                            readonly property bool folded:root.section.folds&&modelData.question>=0&&modelData.question!==root.openQuestion
                            visible:question||!folded
                            width:column.width-10;height:content.height+(code?16:question?8:2);radius:5
                            color:root.marked===index?Qt.alpha(root.accent,.2):code?root.appearance.raised:"transparent"
                            border.width:code?1:0;border.color:root.appearance.line
                            Text {
                                id:content
                                x:block.code?10:block.step?Math.round(28*root.scale_):4;y:block.code?8:block.question?5:1
                                width:parent.width-x-(block.code?copy.width+14:4)
                                wrapMode:block.code?Text.WrapAnywhere:Text.WordWrap;textFormat:block.code||block.question?Text.PlainText:Text.MarkdownText
                                text:block.question&&root.section.folds?(block.folded?"▸  ":"▾  ")+block.modelData.text:block.modelData.text
                                color:root.appearance.foreground;linkColor:root.accent;lineHeight:block.question?1:1.12
                                font.family:block.code?"monospace":root.font.family;font.bold:block.question
                                font.pixelSize:Math.round((block.code?13:15)*root.scale_)
                            }
                            Text {visible:block.step!=="";x:4;y:content.y;width:content.x-10;horizontalAlignment:Text.AlignRight;text:block.step+".";color:root.accent;font.bold:true;font.family:content.font.family;font.pixelSize:content.font.pixelSize;lineHeight:content.lineHeight}
                            TButton {
                                id:copy;visible:block.code;width:visible?implicitWidth:0;anchors {right:parent.right;rightMargin:6;verticalCenter:parent.verticalCenter}
                                text:qsTr("Copier");onClicked:root.backend.copyText(block.modelData.text)
                            }
                            TapHandler {enabled:block.question&&root.section.folds;onTapped:root.openQuestion=block.folded?block.index:-1}
                            HoverHandler {enabled:block.question&&root.section.folds;cursorShape:Qt.PointingHandCursor}
                        }
                    }
                }
            }
        }
    }
}

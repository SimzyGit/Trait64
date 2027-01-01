// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Controls

Item {
    id: root
    property var backend
    property bool coordinates: true
    // L'indice demandé pendant une partie : {fen, from}, cerné tant que la position dure.
    property var hint: ({})
    property var prefs: backend.preferences
    property var arrows: backend.state.arrows || []
    // Les coups d'une bifurcation : celui que → jouera plein, les autres estompés. Sur
    // l'échiquier de l'étude seulement, pas pendant un exercice qui les dévoilerait.
    readonly property var forkArrows: interactive && !backend.state.training && prefs.variationArrows !== false
        ? (backend.state.fork || []).map((m, i) => ({from: m.uci.slice(0, 2), to: m.uci.slice(2, 4),
                                                       color: i === backend.state.forkChoice ? "V" : "v"}))
        : []
    onForkArrowsChanged: drawing.requestPaint()
    // Les couleurs des flèches, dessinées à la main, changent avec le réglage.
    readonly property bool distinctColors: !!backend.preferences.distinctColors
    onDistinctColorsChanged: drawing.requestPaint()
    property var relations: backend.state.relations || []
    // L'échiquier sert aussi d'aperçu : il peut alors montrer une position qui n'est pas
    // celle de l'étude ouverte, et ne doit pas réagir aux clics.
    // Laissée vide, l'échiquier suit l'étude ouverte, case par case.
    property var squares: null
    function cellAt(n) { return (squares ? squares[n] : backend.cells["s"+n]) || ({}) }
    // Les pièces qui glissent : cases d'arrivée masquées le temps du trajet.
    property var hidden: ({})
    property var shown: []
    property var sliders: []
    property bool dropped: false
    property string position: squares ? "" : backend.state.fen
    onPositionChanged: if (hintMoves) drawing.requestPaint()
    // L'animation part du changement des pièces elles-mêmes : déclenchée par la FEN,
    // publiée avant elles, elle comparait l'ancienne position à elle-même puis faisait
    // glisser les pièces depuis de mauvaises cases au coup suivant.
    property var pieces: squares ? null : backend.state.pieces
    onPiecesChanged: if (!squares) slide()
    onSquaresChanged: slide()
    Component.onCompleted: slide()
    function place(n) {
        var d = root.flipped ? Math.floor(n/8)*8+7-n%8 : (7-Math.floor(n/8))*8+n%8
        return Qt.point(d%8*cell, Math.floor(d/8)*cell)
    }
    // On compare la position affichée à la nouvelle : une pièce disparue d'une case et
    // réapparue sur une autre glisse de l'une à l'autre. Cela vaut pour un coup joué,
    // un retour en arrière ou un roque, sans rien savoir du coup lui-même.
    function slide() {
        var now = [], gone = [], come = [], i
        if (squares) for (i = 0; i < 64; ++i) now.push((squares[i] || {}).code || "")
        else now = (backend.state.pieces || []).slice()
        var before = shown
        shown = now
        for (i = 0; i < sliders.length; ++i) sliders[i].destroy()
        sliders = []
        if (Object.keys(hidden).length) hidden = ({})
        var quiet = dropped || prefs.reduceMotion || prefs.moveSpeed === 0 || before.length !== 64
        dropped = false
        if (quiet) return
        for (i = 0; i < 64; ++i) {
            if (before[i] === now[i]) continue
            if (before[i]) gone.push(i)
            if (now[i]) come.push(i)
        }
        if (come.length === 0 || come.length > 2) return
        var mask = {}
        for (i = 0; i < come.length; ++i) {
            var to = come[i], from = -1
            for (var k = 0; k < gone.length; ++k)
                if (before[gone[k]] === now[to] && gone[k] !== to) { from = gone[k]; gone.splice(k, 1); break }
            if (from < 0) continue
            mask[to] = true
            sliders.push(slider.createObject(root, {code: now[to], from: from, to: to}))
        }
        if (sliders.length) hidden = mask
    }
    // Les pièces en volume tiennent debout : leur pied est dans la case, leur tête dépasse sur la
    // rangée du fond, et l'inclinaison du plateau ne les écrase pas.
    readonly property bool upright: prefs.pieceStyle === "relief"
    readonly property real pieceSize: cell*(upright ? 1.14 : .91)
    readonly property real pieceTop: upright ? cell*.96-pieceSize : (cell-pieceSize)/2
    readonly property real stretch: upright ? 1/Math.cos((prefs.boardTilt || 0)*Math.PI/180) : 1
    Component {
        id: slider
        Piece {
            id: sliding
            property int from: 0
            property int to: 0
            z: 2; visible: !root.blind
            width: root.pieceSize; height: width
            transform: Scale { origin.y: sliding.height; yScale: root.stretch }
            pieceStyle: root.prefs.pieceStyle; customPath: root.prefs.customPiecePath
            x: root.place(from).x + (root.cell-width)/2
            y: root.place(from).y + root.pieceTop
            ParallelAnimation {
                running: true
                NumberAnimation { target: sliding; property: "x"; to: root.place(sliding.to).x + (root.cell-sliding.width)/2; duration: root.prefs.moveSpeed ?? 140; easing.type: Easing.OutCubic }
                NumberAnimation { target: sliding; property: "y"; to: root.place(sliding.to).y + root.pieceTop; duration: root.prefs.moveSpeed ?? 140; easing.type: Easing.OutCubic }
                // La pièce reste en place, invisible, jusqu'au prochain coup : la détruire
                // ici, en pleine animation, ferait disparaître l'objet qui s'exécute.
                onFinished: {
                    var rest = Object.assign({}, root.hidden)
                    delete rest[sliding.to]
                    root.hidden = rest
                    sliding.visible = false
                }
            }
        }
    }
    property bool interactive: true
    // Un aperçu sans partie choisie ne bâtit pas ses cases.
    property bool built: true
    readonly property var premoves: interactive ? backend.state.premove || [] : []
    readonly property int selected: backend.state.selected ?? -1
    // Premiers coups des lignes du moteur, « e2e4 d2d4 » : dessinés en flèches discrètes,
    // la meilleure plus marquée que les suivantes.
    // À l'aveugle : l'échiquier principal garde ses cases, ses coups possibles et son
    // dernier coup, mais plus aucune pièce. Les aperçus de parties ne sont pas concernés.
    readonly property bool blind: !squares && !!prefs.blindfold
    property string hintMoves: ""
    // Les flèches montrent une menace : ce sont les coups de l'adversaire, en rouge.
    property bool hintThreat: false
    // La suite du moteur, en UCI : au lieu d'une flèche par coup, le chemin de chaque pièce.
    property string pathLine: ""
    onPathLineChanged: drawing.requestPaint()
    // [{white, squares: [case, case…]}] : une pièce prise s'arrête là où elle est.
    function piecePaths(line) {
        var found=[],at={},white=backend.state.whiteTurn
        var moves=line.split(" ").slice(0,12)
        for(var i=0;i<moves.length&&moves[i].length>=4;++i,white=!white) {
            var from=moves[i].substring(0,2),to=moves[i].substring(2,4),path=at[from]
            if(!path){path={white:white,squares:[from]};found.push(path)}
            delete at[from]
            path.squares.push(to);at[to]=path
        }
        return found
    }
    // Les trajets habituels, déjà mis en forme par l'explorateur : même dessin.
    property var routes: []
    onRoutesChanged: drawing.requestPaint()
    onHintThreatChanged: drawing.requestPaint()
    onHintMovesChanged: drawing.requestPaint()
    // Repères du bilan sur un coup fautif : coup joué, meilleur coup, réfutation.
    property var reviewMarks: []
    onReviewMarksChanged: drawing.requestPaint()
    property bool flipped: backend.state.flipped
    property string arrowFrom: ""
    property string draggedFrom: ""
    property real cell: width / 8
    // Coins arrondis de la planche (échiquier principal) : seules les quatre cases des
    // coins s'arrondissent, côté extérieur.
    property real cornerRadius: 0
    implicitWidth: 560
    implicitHeight: width
    function displayIndex(square) {
        var n = square.charCodeAt(0)-97+(square.charCodeAt(1)-49)*8
        return root.flipped ? Math.floor(n/8)*8+7-n%8 : (7-Math.floor(n/8))*8+n%8
    }
    function squareAt(x,y) {
        var col=Math.floor(x/cell),row=Math.floor(y/cell)
        if(col<0||col>7||row<0||row>7)return ""
        var n=backend.state.flipped ? row*8+7-col : (7-row)*8+col
        return String.fromCharCode(97+n%8)+String.fromCharCode(49+Math.floor(n/8))
    }
    // Les quatre cases d'angle arrondies : un carré arrondi, et deux moitiés droites qui rendent
    // leurs angles vifs aux trois coins intérieurs. Posées sous la grille, une seule fois.
    Repeater {
        model: root.cornerRadius > 0 ? [0, 7, 56, 63] : []
        Item {
            id: corner
            required property int modelData
            readonly property color tint: modelData===0||modelData===63 ? root.prefs.boardLight : root.prefs.boardDark
            x: modelData%8*root.cell; y: Math.floor(modelData/8)*root.cell; width: root.cell; height: root.cell
            Rectangle {anchors.fill:parent;radius:root.cornerRadius;color:corner.tint}
            Rectangle {width:parent.width/2;height:parent.height;x:corner.modelData%8===0?parent.width/2:0;color:corner.tint}
            Rectangle {width:parent.width;height:parent.height/2;y:corner.modelData<8?parent.height/2:0;color:corner.tint}
        }
    }
    // Chaque élément d'une case compte soixante-quatre fois : ce qui sert rarement (anneaux,
    // points des coups permis) n'est bâti que lorsqu'il se montre.
    Grid {
        anchors.fill: parent
        columns: 8
        Repeater {
            model: root.built ? 64 : 0
            delegate: Rectangle {
                id: tile
                required property int index
                readonly property int sqIndex: root.flipped ? Math.floor(index/8)*8+7-index%8 : (7-Math.floor(index/8))*8+index%8
                readonly property var cellData: root.cellAt(sqIndex)
                width: root.cell; height: root.cell
                color: root.cornerRadius > 0 && (index===0||index===7||index===56||index===63) ? "transparent"
                       : (Math.floor(index/8)+index%8)%2===0 ? root.prefs.boardLight : root.prefs.boardDark
                // L'échec, le coup anticipé en attente, la case choisie ou le dernier coup.
                Rectangle {
                    readonly property bool early: root.premoves.indexOf(tile.sqIndex) >= 0
                    readonly property bool chosen: root.selected === tile.sqIndex
                    anchors.fill:parent
                    visible: early || !!tile.cellData.check || chosen || (!!tile.cellData.last && root.prefs.lastMove)
                    color: early ? "#5b7fb8" : tile.cellData.check ? "#d34545" : root.prefs.boardHighlight
                    opacity: early ? .6 : tile.cellData.check ? .78 : chosen ? .85 : .48
                }
                // Pièce en prise : un anneau rouge, sous la pièce, pour ne rien cacher d'elle.
                Loader {
                    anchors.centerIn: parent
                    active: !!tile.cellData.hanging && !root.blind
                    sourceComponent: Rectangle {
                        width:root.cell*.9;height:width;radius:width/2
                        color:"transparent";border.color:"#e0473b";border.width:Math.max(2,root.cell*.06);opacity:.85
                    }
                }
                Piece {
                    id: standing
                    x: (root.cell-width)/2; y: root.pieceTop
                    width:root.pieceSize;height:width
                    transform: Scale { origin.y: standing.height; yScale: root.stretch }
                    code: tile.cellData.code || ""
                    pieceStyle:root.prefs.pieceStyle;customPath:root.prefs.customPiecePath
                    opacity: root.draggedFrom!=="" && root.draggedFrom===tile.cellData.square ? 0.35 : 1
                    visible: !root.hidden[tile.sqIndex] && !root.blind
                }
                Loader {
                    anchors.centerIn: parent
                    active: !!tile.cellData.legal && root.prefs.legalMoves
                    sourceComponent: Rectangle {
                        height: width
                        radius: width/2
                        // Analyse assistée : vert pour le meilleur coup, vert clair pour un coup qui
                        // le vaut presque, rouge pour un coup qui perd ; sinon la teinte habituelle.
                        readonly property color assistColor: tile.cellData.assist === "best" ? "#2e9e5b"
                                                           : tile.cellData.assist === "good" ? "#8bc34a"
                                                           : tile.cellData.assist === "bad" ? "#e0473b" : "transparent"
                        readonly property bool assisted: !!tile.cellData.assist
                        width: tile.cellData.occupied ? root.cell*0.88 : root.cell*(assisted ? 0.3 : 0.22)
                        color: tile.cellData.occupied ? "transparent" : assisted ? Qt.rgba(assistColor.r, assistColor.g, assistColor.b, .8) : "#55596751"
                        border.color: tile.cellData.occupied ? (assisted ? assistColor : "#8a384e39") : "transparent"
                        border.width: tile.cellData.occupied ? 5 : 0
                    }
                }
            }
        }
    }
    // Les coordonnées : huit chiffres à gauche, huit lettres en bas.
    Repeater {
        model: root.coordinates && root.built ? 16 : 0
        Text {
            required property int index
            readonly property bool rank: index < 8
            readonly property int step: index % 8
            x: rank ? 4 : (step+1)*root.cell-width-4
            y: rank ? step*root.cell+4 : 8*root.cell-height-4
            text: rank ? (root.flipped ? step+1 : 8-step) : "abcdefgh"[root.flipped ? 7-step : step]
            textFormat: Text.PlainText
            color: (rank ? step%2===0 : step%2===1) ? root.prefs.boardDark : root.prefs.boardLight
            font.pixelSize: Math.max(10, root.cell*0.15); font.bold: true
        }
    }
    // La radiographie, sous les flèches : rien n'est calculé tant qu'elle est éteinte.
    Loader {
        anchors.fill: parent
        active: !!root.prefs.showXray && root.interactive && !root.blind
        source: "BoardXray.qml"
        onLoaded: { item.backend = Qt.binding(() => root.backend); item.flipped = Qt.binding(() => root.flipped) }
    }
    Canvas {
        id: drawing
        anchors.fill: parent
        onPaint: {
            var ctx=getContext("2d");ctx.clearRect(0,0,width,height)
            var hints=root.hintMoves ? root.hintMoves.split(" ") : []
            for(var h=hints.length-1;h>=0;h--) {
                var hf=hints[h].substring(0,2),ht=hints[h].substring(2,4)
                var piece=root.cellAt(hf.charCodeAt(0)-97+(hf.charCodeAt(1)-49)*8)
                // Une ligne calculée pour la position d'avant ne doit pas flécher celle-ci.
                if(!piece.occupied||(piece.white===root.backend.state.whiteTurn)===root.hintThreat)continue
                var ha=root.displayIndex(hf),hb=root.displayIndex(ht)
                var hx1=(ha%8+0.5)*root.cell,hy1=(Math.floor(ha/8)+0.5)*root.cell,hx2=(hb%8+0.5)*root.cell,hy2=(Math.floor(hb/8)+0.5)*root.cell
                var hang=Math.atan2(hy2-hy1,hx2-hx1),hhead=root.cell*(h===0?0.3:0.22)
                ctx.strokeStyle=ctx.fillStyle=root.hintThreat?"#c9483a":"#3d7fc4";ctx.globalAlpha=h===0?.62:.3;ctx.lineWidth=root.cell*(h===0?0.12:0.07);ctx.lineCap="round"
                ctx.beginPath();ctx.moveTo(hx1,hy1);ctx.lineTo(hx2-hhead*0.45*Math.cos(hang),hy2-hhead*0.45*Math.sin(hang));ctx.stroke()
                ctx.beginPath();ctx.moveTo(hx2,hy2);ctx.lineTo(hx2-hhead*Math.cos(hang-0.5),hy2-hhead*Math.sin(hang-0.5));ctx.lineTo(hx2-hhead*Math.cos(hang+0.5),hy2-hhead*Math.sin(hang+0.5));ctx.closePath();ctx.fill()
            }
            // Les trajets : les pièces qui voyagent le plus ressortent, un point à chaque étape.
            var paths=root.pathLine?root.piecePaths(root.pathLine):root.routes
            for(var p=0;p<paths.length;p++) {
                var stops=paths[p].squares.map(s=>{var d=root.displayIndex(s);return {x:(d%8+.5)*root.cell,y:(Math.floor(d/8)+.5)*root.cell}})
                var shift=(p%3-1)*root.cell*.09,end=stops[stops.length-1],prior=stops[stops.length-2],turn=Math.atan2(end.y-prior.y,end.x-prior.x),tip=root.cell*.26
                ctx.save();ctx.translate(shift,shift)
                ctx.strokeStyle=ctx.fillStyle=paths[p].color?String(paths[p].color):paths[p].white?"#3d7fc4":"#c2703a";ctx.globalAlpha=stops.length>2?.8:.4;ctx.lineWidth=root.cell*(stops.length>2?.09:.06);ctx.lineCap=ctx.lineJoin="round"
                ctx.beginPath();ctx.moveTo(stops[0].x,stops[0].y)
                for(var st=1;st<stops.length-1;st++)ctx.lineTo(stops[st].x,stops[st].y)
                ctx.lineTo(end.x-tip*.45*Math.cos(turn),end.y-tip*.45*Math.sin(turn));ctx.stroke()
                for(st=0;st<stops.length-1;st++){ctx.beginPath();ctx.arc(stops[st].x,stops[st].y,root.cell*(st?.09:.06),0,Math.PI*2);ctx.fill()}
                ctx.beginPath();ctx.moveTo(end.x,end.y);ctx.lineTo(end.x-tip*Math.cos(turn-.5),end.y-tip*Math.sin(turn-.5));ctx.lineTo(end.x-tip*Math.cos(turn+.5),end.y-tip*Math.sin(turn+.5));ctx.closePath();ctx.fill()
                ctx.restore()
            }
            // Les repères du bilan, sous les flèches de l'étude : un peu plus fins qu'elles.
            var marks=root.reviewMarks||[]
            for(var m=0;m<marks.length&&!root.blind;m++) {
                var ma=root.displayIndex(marks[m].from),mb=root.displayIndex(marks[m].to)
                var mx1=(ma%8+0.5)*root.cell,my1=(Math.floor(ma/8)+0.5)*root.cell,mx2=(mb%8+0.5)*root.cell,my2=(Math.floor(mb/8)+0.5)*root.cell
                var mang=Math.atan2(my2-my1,mx2-mx1),mhead=root.cell*0.26
                ctx.strokeStyle=ctx.fillStyle=marks[m].color;ctx.globalAlpha=.78;ctx.lineWidth=root.cell*0.1;ctx.lineCap="round"
                ctx.beginPath();ctx.moveTo(mx1,my1);ctx.lineTo(mx2-mhead*0.45*Math.cos(mang),my2-mhead*0.45*Math.sin(mang));ctx.stroke()
                ctx.beginPath();ctx.moveTo(mx2,my2);ctx.lineTo(mx2-mhead*Math.cos(mang-0.5),my2-mhead*Math.sin(mang-0.5));ctx.lineTo(mx2-mhead*Math.cos(mang+0.5),my2-mhead*Math.sin(mang+0.5));ctx.closePath();ctx.fill()
            }
            // Relations d'attaque de la pièce choisie : fines, sous les flèches de l'étude.
            var rel=root.relations
            for(var r=0;r<rel.length&&!root.blind;r++) {
                var ra=root.displayIndex(rel[r].from),rb=root.displayIndex(rel[r].to)
                var rx1=(ra%8+0.5)*root.cell,ry1=(Math.floor(ra/8)+0.5)*root.cell,rx2=(rb%8+0.5)*root.cell,ry2=(Math.floor(rb/8)+0.5)*root.cell
                var rang=Math.atan2(ry2-ry1,rx2-rx1),rhead=root.cell*0.22
                ctx.strokeStyle=ctx.fillStyle=rel[r].defend?"#3f9a5a":"#d04a3c";ctx.globalAlpha=.7;ctx.lineWidth=root.cell*0.07;ctx.lineCap="round"
                ctx.beginPath();ctx.moveTo(rx1,ry1);ctx.lineTo(rx2-rhead*0.45*Math.cos(rang),ry2-rhead*0.45*Math.sin(rang));ctx.stroke()
                ctx.beginPath();ctx.moveTo(rx2,ry2);ctx.lineTo(rx2-rhead*Math.cos(rang-0.5),ry2-rhead*Math.sin(rang-0.5));ctx.lineTo(rx2-rhead*Math.cos(rang+0.5),ry2-rhead*Math.sin(rang+0.5));ctx.closePath();ctx.fill()
            }
            var shown=root.forkArrows.length?root.forkArrows.concat(root.arrows):root.arrows
            for(var i=0;i<shown.length;i++) {
                var a=root.displayIndex(shown[i].from),b=root.displayIndex(shown[i].to)
                var x1=(a%8+0.5)*root.cell,y1=(Math.floor(a/8)+0.5)*root.cell,x2=(b%8+0.5)*root.cell,y2=(Math.floor(b/8)+0.5)*root.cell
                var col=(root.distinctColors?{G:"#009e73",R:"#d55e00",B:"#3a7fd0",Y:"#f0e442",V:"#cc79a7",v:"#cc79a7"}:{G:"#599c46",R:"#d75050",B:"#4289cc",Y:"#dcac35",V:"#8a6bbf",v:"#8a6bbf"})[shown[i].color]||"#599c46";ctx.strokeStyle=col;ctx.fillStyle=col;ctx.globalAlpha=shown[i].color==="v"?.35:.82;ctx.lineWidth=root.cell*(shown[i].color==="v"?0.09:0.13);ctx.lineCap="round"
                if(a===b){ctx.beginPath();ctx.arc(x1,y1,root.cell*0.4,0,Math.PI*2);ctx.stroke();continue}
                var angle=Math.atan2(y2-y1,x2-x1),head=root.cell*0.3
                ctx.beginPath();ctx.moveTo(x1,y1);ctx.lineTo(x2-head*0.45*Math.cos(angle),y2-head*0.45*Math.sin(angle));ctx.stroke()
                ctx.beginPath();ctx.moveTo(x2,y2);ctx.lineTo(x2-head*Math.cos(angle-0.5),y2-head*Math.sin(angle-0.5));ctx.lineTo(x2-head*Math.cos(angle+0.5),y2-head*Math.sin(angle+0.5));ctx.closePath();ctx.fill()
            }
        }
    }
    // Les mots posés sur les cases, sous la pièce plutôt que dessus.
    Repeater {
        model: root.squares || root.blind ? [] : (root.backend.state.squareTexts || [])
        Rectangle {
            required property var modelData
            readonly property int at: root.displayIndex(modelData.square)
            objectName: "squareText" + modelData.square
            x: Math.max(0, Math.min(root.width - width, (at % 8 + .5) * root.cell - width / 2))
            y: (Math.floor(at / 8) + 1) * root.cell - height - root.cell * .04
            width: Math.min(words.implicitWidth + root.cell * .12, root.cell * 2.4); height: root.cell * .26; radius: height * .25
            color: "#e6fbf7ea"; border.color: "#8a7d5a"; border.width: .5
            Text {id: words; anchors.fill: parent; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                text: parent.modelData.text; textFormat: Text.PlainText; elide: Text.ElideRight; color: "#2b2720"
                font.pixelSize: Math.max(7, root.cell * .17); font.weight: Font.Medium}
        }
    }
    // Ctrl + Maj + clic droit : écrire sur la case.
    signal textRequested(string square)
    MouseArea {
        id: input
        // Désactivée pour un aperçu : on y fait défiler des coups, on n'y joue pas.
        enabled: root.interactive
        visible: root.interactive
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        // L'échiquier vit dans un panneau défilant, qui reprend la souris dès qu'elle
        // bouge de quelques pixels : sans cela, tout glisser de pièce était annulé avant
        // d'avoir commencé, et seul le clic-clic fonctionnait.
        preventStealing: true
        property real downX: 0
        property real downY: 0
        property string from: ""
        property bool moved: false
        // Qt émet doubleClicked au second appui, avant la relâche qui suit : sans ce
        // drapeau, celle-ci reposerait aussitôt l'annotation qu'on vient d'effacer.
        property bool cleared: false
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor
        // Double clic, gauche ou droit : flèches et cercles s'effacent tous. À gauche, la
        // relâche suit son cours : sur la même case, elle annule la sélection du premier clic.
        onDoubleClicked: function(mouse) {
            root.backend.clearAnnotations()
            if(mouse.button===Qt.RightButton)cleared=true
        }
        onPressed: function(mouse) {downX=mouse.x;downY=mouse.y;from=root.squareAt(mouse.x,mouse.y);moved=false;if(mouse.button===Qt.RightButton)root.arrowFrom=from}
        onPositionChanged: function(mouse) {if(pressed && pressedButtons===Qt.LeftButton && Math.abs(mouse.x-downX)+Math.abs(mouse.y-downY)>12){moved=true;root.draggedFrom=from}}
        onReleased: function(mouse) {
            var to=root.squareAt(mouse.x,mouse.y)
            if(cleared){cleared=false;root.draggedFrom="";return}
            if(mouse.button===Qt.RightButton && to!=="" && to===root.arrowFrom && (mouse.modifiers & Qt.ShiftModifier) && (mouse.modifiers & Qt.ControlModifier))root.textRequested(to)
            else if(mouse.button===Qt.RightButton && to!==""){root.backend.toggleAnnotation(root.arrowFrom,to,(mouse.modifiers & Qt.ShiftModifier)?"R":(mouse.modifiers & Qt.ControlModifier)?"B":(mouse.modifiers & Qt.AltModifier)?"Y":"G")}
            else if(to!==""){if(moved){root.dropped=true;root.backend.tryMove(from,to);root.dropped=false}else root.backend.clickSquare(to)}
            root.draggedFrom=""
        }
        onCanceled: {root.draggedFrom="";cleared=false}
    }
    // Ctrl + molette règle la taille sur place. Sans Ctrl la molette doit continuer à
    // faire défiler le panneau qui porte l'échiquier, d'où le filtre sur le modificateur.
    WheelHandler {
        acceptedModifiers: Qt.ControlModifier
        onWheel: function(event) {
            const step = event.angleDelta.y > 0 ? .05 : -.05
            // Après l'événement, comme TextZoom : la page se réagence sous lui sinon.
            Qt.callLater(root.backend.setPreference, "boardScale",
                         Math.max(.5, Math.min(1, Number(root.prefs.boardScale) + step)))
        }
    }
    // Réglage « Molette : parcourir les coups ». Sans lui la molette fait défiler le panneau.
    WheelHandler {
        enabled: root.interactive && !root.squares && !!root.prefs.wheelMoves
        acceptedModifiers: Qt.NoModifier
        onWheel: function(event) { if (event.angleDelta.y !== 0) root.backend.step(event.angleDelta.y > 0 ? -1 : 1) }
    }
    Piece {
        visible: root.draggedFrom!==""
        property int index: root.draggedFrom!=="" ? root.draggedFrom.charCodeAt(0)-97+(root.draggedFrom.charCodeAt(1)-49)*8 : 0
        property var cellData: root.cellAt(index)
        x: input.mouseX-width/2; y: input.mouseY-height/2
        width:root.cell*.94;height:width
        code:cellData.code||"";pieceStyle:root.prefs.pieceStyle;customPath:root.prefs.customPiecePath
    }
    onFlippedChanged: drawing.requestPaint()
    onArrowsChanged: drawing.requestPaint()
    onRelationsChanged: drawing.requestPaint()
    onWidthChanged: drawing.requestPaint()
    // Au clavier : Tab amène le focus sur l'échiquier, les flèches promènent un curseur de
    // case en case, Entrée ou Espace choisissent la pièce puis la case d'arrivée, Échap
    // rend la main. Un lecteur d'écran annonce chaque case et ce qu'elle porte.
    property int cursor: 12 // e2
    readonly property string cursorName: String.fromCharCode(97 + cursor % 8) + String.fromCharCode(49 + Math.floor(cursor / 8))
    function pieceName(code) {
        if (!code) return qsTr("vide")
        var names = {P: qsTr("pion"), N: qsTr("cavalier"), B: qsTr("fou"), R: qsTr("tour"), Q: qsTr("dame"), K: qsTr("roi")}
        return (names[code[1]] || code) + " " + (code[0] === "w" ? qsTr("blanc") : qsTr("noir"))
    }
    activeFocusOnTab: interactive
    Accessible.role: Accessible.Table
    Accessible.name: activeFocus ? qsTr("%1, %2").arg(cursorName).arg(pieceName(cellAt(cursor).code))
                                 : qsTr("Échiquier")
    Accessible.description: qsTr("Flèches pour changer de case, Entrée pour choisir une pièce puis sa case d’arrivée.")
    Keys.onShortcutOverride: event => event.accepted = [Qt.Key_Left, Qt.Key_Right, Qt.Key_Up, Qt.Key_Down,
                                                        Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].indexOf(event.key) >= 0
    Keys.onPressed: event => {
        // Les flèches suivent l'échiquier tel qu'il est affiché.
        var step = root.flipped ? -1 : 1, file = cursor % 8, rank = Math.floor(cursor / 8)
        if (event.key === Qt.Key_Left) file = Math.max(0, Math.min(7, file - step))
        else if (event.key === Qt.Key_Right) file = Math.max(0, Math.min(7, file + step))
        else if (event.key === Qt.Key_Up) rank = Math.max(0, Math.min(7, rank + step))
        else if (event.key === Qt.Key_Down) rank = Math.max(0, Math.min(7, rank - step))
        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            root.backend.clickSquare(cursorName); event.accepted = true; return
        } else if (event.key === Qt.Key_Escape) { root.nextItemInFocusChain(true).forceActiveFocus(); event.accepted = true; return }
        else return
        cursor = rank * 8 + file
        event.accepted = true
    }
    Rectangle {
        objectName: "boardCursor"
        visible: root.activeFocus
        x: root.place(root.cursor).x; y: root.place(root.cursor).y
        width: root.cell; height: root.cell
        color: "transparent"; border.color: root.prefs.accentColor || "#3d7be0"; border.width: Math.max(3, root.cell * .07)
    }
    Rectangle {
        readonly property string square: root.hint.fen === root.backend.state.fen ? root.hint.from || "" : ""
        readonly property int file: "abcdefgh".indexOf(square[0])
        readonly property int row: 8 - Number(square[1])
        objectName: "hintRing"
        visible: !!square; width: root.width / 8; height: width; radius: 6
        color: "transparent"; border.width: 4; border.color: root.prefs.accentColor
        x: (root.backend.state.flipped ? 7 - file : file) * width; y: (root.backend.state.flipped ? 7 - row : row) * width
    }
}

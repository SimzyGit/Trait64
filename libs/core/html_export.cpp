// SPDX-License-Identifier: AGPL-3.0-or-later
#include "html_export.h"
#include "training.h"
#include "qr.h"
#include <cstdio>
namespace t64 {
namespace {
std::string html(const std::string &text) {
    std::string out;
    for (const char c : text)
        switch (c) {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        case '"':
            out += "&quot;";
            break;
        default:
            out += c;
        }
    return out;
}
// Une chaîne JSON qui peut vivre dans une balise <script> : « < » y est écrit en
// échappement, pour qu'un commentaire contenant « </script> » ne ferme pas la page.
std::string json(const std::string &text) {
    std::string out = "\"";
    for (const unsigned char c : text) {
        if (c == '"' || c == '\\') {
            out += '\\';
            out += char(c);
        } else if (c == '<' || c == '>' || c == '&' || c < 0x20) {
            char buffer[8];
            std::snprintf(buffer, sizeof buffer, "\\u%04x", unsigned(c));
            out += buffer;
        } else
            out += char(c);
    }
    return out + "\"";
}
std::string tag(const Game &game, const char *name) {
    const auto found = game.tags.find(name);
    return found == game.tags.end() || found->second == "?" ? std::string() : found->second;
}
const char *const page = R"HTML(<style>
:root{color-scheme:light dark;--light:#ece0cb;--dark:#70828f;--mark:#d9b44a}
body{font:16px/1.5 system-ui,sans-serif;margin:0 auto;max-width:980px;padding:16px}
h1{font-size:1.3rem;margin:0}.meta,.foot{opacity:.7;font-size:.85rem;margin:.2rem 0 1rem}
.wrap{display:flex;flex-wrap:wrap;gap:20px;align-items:flex-start}
#board{display:grid;grid-template:repeat(8,1fr)/repeat(8,1fr);width:min(92vw,440px);aspect-ratio:1;border:1px solid #8888;user-select:none}
#board div{display:flex;align-items:center;justify-content:center;font-size:min(9.5vw,46px);line-height:1}
#board .l{background:var(--light)}#board .d{background:var(--dark)}#board .m{box-shadow:inset 0 0 0 4px var(--mark)}
#board .w{color:#fff;text-shadow:0 0 2px #000,0 0 2px #000,0 0 1px #000}#board .b{color:#111}
#side{flex:1 1 300px;min-width:260px}#moves{line-height:1.9}
#moves span{cursor:pointer;padding:1px 4px;border-radius:4px}#moves span.on{background:var(--mark);color:#111}
#moves .v{opacity:.8;font-size:.92em}#note{min-height:3em;margin-top:.8rem;padding:.5rem .7rem;border-left:3px solid var(--mark)}
button{font:inherit;padding:.25rem .7rem;margin:.6rem .3rem 0 0}
#board .p{box-shadow:inset 0 0 0 4px #3a8ee6}#quiz{margin-top:.8rem;padding:.6rem .8rem;border:1px solid var(--mark);border-radius:8px}
#quiz p{margin:.3rem 0}#score{font-weight:600}
.qr{margin:1.5rem 0 0;display:flex;gap:12px;align-items:center;font-size:.85rem;opacity:.85}.qr svg{width:120px;height:120px}
</style>
<div class="wrap"><div><div id="board"></div>
<button id="first" aria-label="Début">⏮</button><button id="back" aria-label="Coup précédent">◀</button><button id="next" aria-label="Coup suivant">▶</button><button id="last" aria-label="Fin">⏭</button><button id="flip" aria-label="Retourner">⇅</button></div>
<div id="side"><p id="score" hidden></p><div id="moves"></div>
<div id="quiz" hidden><p id="ask"></p><p id="hints"></p><p id="said"></p><button id="hint">Indice</button><button id="show">Voir la réponse</button></div>
<p id="note"></p></div></div>
<p class="foot">Étude exportée de Trait64 — flèches ← → pour parcourir, clic sur un coup pour y aller ; à une question, cliquez la pièce puis sa case.</p>
<script>
"use strict";
const glyph={k:"♚",q:"♛",r:"♜",b:"♝",n:"♞",p:"♟"},nag={1:"!",2:"?",3:"!!",4:"??",5:"!?",6:"?!"};
let at=0,flipped=false,asking=-1,tries=0,hints=0,got=0,out=0,pick="";
const quiz=nodes.some(n=>n.q),done=new Set(),$=id=>document.getElementById(id);
const board=document.getElementById("board"),moves=document.getElementById("moves"),note=document.getElementById("note");
function squares(fen){const out=[];for(const c of fen.split(" ")[0]){if(c==="/")continue;if(c>="1"&&c<="8")for(let i=0;i<+c;i++)out.push("");else out.push(c)}return out}
function draw(){
  const cells=squares(nodes[at].f),uci=nodes[at].u||"",mark=[uci.slice(0,2),uci.slice(2,4)];
  board.textContent="";
  for(let i=0;i<64;i++){
    const n=flipped?63-i:i,file=n%8,rank=8-Math.floor(n/8),name="abcdefgh"[file]+rank,piece=cells[n],cell=document.createElement("div");
    cell.dataset.sq=name;
    cell.className=((file+rank)%2?"l":"d")+(mark.includes(name)?" m":"")+(name===pick?" p":"")+(piece?(piece===piece.toUpperCase()?" w":" b"):"");
    cell.textContent=piece?glyph[piece.toLowerCase()]:"";board.appendChild(cell)}
  for(const s of moves.querySelectorAll("span"))s.classList.toggle("on",+s.dataset.n===at);
  note.textContent=nodes[at].c||"";note.style.visibility=nodes[at].c?"visible":"hidden"}
function label(id,forced){
  const parent=nodes[nodes[id].p].f.split(" "),white=parent[1]==="w";
  return (white?parent[5]+". ":forced?parent[5]+"… ":"")+nodes[id].s+(nodes[id].g||[]).map(g=>nag[g]||"").join("")}
// Une question pas encore résolue cache son coup et tout ce qui suit.
function hidden(id){for(let n=id;n>0;n=nodes[n].p)if(nodes[n].q&&!done.has(n))return true;return false}
function line(id,into,forced){
  for(;;){
    if(hidden(id)){into.append("… ");return}
    const span=document.createElement("span");span.dataset.n=id;span.textContent=label(id,forced);into.append(span," ");
    forced=!!nodes[id].c;
    const parent=nodes[nodes[id].p];
    if(parent.k[0]===id)for(const other of parent.k.slice(1)){
      const side=document.createElement("span");side.className="v";side.style.cursor="auto";side.append("( ");line(other,side,true);side.append(") ");into.append(side);forced=true}
    if(!nodes[id].k.length)return;id=nodes[id].k[0]}}
function go(n){if(n>=0&&n<nodes.length&&!hidden(n)){at=n;draw()}}
function render(){moves.textContent="";if(nodes[0].k.length)line(nodes[0].k[0],moves,true);draw()}
// Les questions de l'entraîneur : on clique la pièce puis sa case ; chaque essai manqué et
// chaque indice coûtent un point, le troisième essai manqué donne la réponse.
function fill(text,...args){return args.reduce((t,a,i)=>t.replace("%"+(i+1),a),text)}
function say(text){$("said").textContent=text}
function sentence(text){return text&&!/[.!?…]$/.test(text)?text+".":text}
function best(q){return Math.max(...q.a.map(a=>a[2]))}
function ask(id){
  asking=id;tries=hints=0;pick="";go(nodes[id].p);$("quiz").hidden=false;
  $("ask").textContent=nodes[id].q.t||"Trouvez le meilleur coup.";$("hints").textContent="";say("")}
function finish(points,text){
  const id=asking;got+=points;out+=best(nodes[id].q);done.add(id);asking=-1;pick="";
  $("quiz").hidden=true;$("score").textContent=fill("Score : %1 / %2",got,out);render();go(id);
  note.textContent=text+(nodes[id].c?" "+nodes[id].c:"");note.style.visibility="visible"}
function answer(uci){
  const q=nodes[asking].q,same=a=>a[0].slice(0,4)===uci,right=q.a.find(a=>a[2]>0&&same(a));
  if(right)return finish(Math.max(0,right[2]-tries-hints),sentence(right[1]||"Bonne réponse.")+
    (same([nodes[asking].u])?"":" "+fill("L’étude continue par %1.",nodes[asking].s)));
  tries++;
  let why=(q.a.find(a=>a[2]===0&&same(a))||[])[1]||"";
  const v=nodes[nodes[asking].p].k.find(k=>nodes[k].u.slice(0,4)===uci);
  if(v!==undefined)why=sentence(why||nodes[v].c)+(nodes[v].k.length?" "+fill("Réfutation : %1.",nodes[nodes[v].k[0]].s):"");
  if(tries<3)return say("Ce n’est pas ce coup."+(why?" "+sentence(why):"")+" "+fill("Encore %1 essai(s).",3-tries));
  finish(0,fill("Le coup à trouver était %1.",nodes[asking].s))}
board.addEventListener("click",e=>{
  const sq=e.target.dataset.sq;if(asking<0||!sq)return;
  if(!pick){pick=sq;draw();return}
  const uci=pick+sq;pick="";draw();if(uci.slice(0,2)!==uci.slice(2))answer(uci)});
$("hint").onclick=()=>{const q=nodes[asking].q;
  $("hints").textContent=hints<q.h.length?q.h.slice(0,hints+1).join(" · "):fill("La pièce à jouer est en %1.",nodes[asking].u.slice(0,2));hints++};
$("show").onclick=()=>finish(0,fill("Réponse : %1.",nodes[asking].s));
if(quiz){$("score").hidden=false;$("score").textContent=fill("Score : %1 / %2",0,0)}
render();
moves.addEventListener("click",e=>{const n=e.target.dataset.n;if(n!==undefined)go(+n)});
const step={first:()=>go(0),back:()=>go(Math.max(0,nodes[at].p)),
  next:()=>{const k=nodes[at].k[0];if(k===undefined||asking>=0)return;hidden(k)?ask(k):go(k)},
  last:()=>{let n=at;while(nodes[n].k.length&&!hidden(nodes[n].k[0]))n=nodes[n].k[0];go(n)},flip:()=>{flipped=!flipped;draw()}};
for(const id in step)document.getElementById(id).onclick=step[id];
document.addEventListener("keydown",e=>{const k={ArrowLeft:"back",ArrowRight:"next",Home:"first",End:"last"}[e.key];if(k){step[k]();e.preventDefault()}});
</script>
)HTML";
// Les phrases de la page, dans la langue de l'interface. Une traduction ne doit pas fermer
// la chaîne JavaScript ou la balise qui la contient.
std::string translated(const Translate &translate, const std::string &text) {
    if (!translate)
        return text;
    std::string out;
    for (const char c : translate(text))
        out += c == '"' ? "\u201d" : c == '<' ? "\u2039" : c == '>' ? "\u203a" : c == '\\' ? "/" : std::string(1, c);
    return out;
}
std::string localPage(const Translate &translate) {
    std::string out = page;
    if (!translate)
        return out;
    static const char *const phrases[] = {
        "Début", "Coup précédent", "Coup suivant", "Fin", "Retourner", "Indice", "Voir la réponse",
        "Étude exportée de Trait64 — flèches ← → pour parcourir, clic sur un coup pour y aller ; à une "
        "question, cliquez la pièce puis sa case.",
        "Trouvez le meilleur coup.", "Score : %1 / %2", "Bonne réponse.", "L’étude continue par %1.",
        "Réfutation : %1.", "Ce n’est pas ce coup.", "Encore %1 essai(s).", "Le coup à trouver était %1.",
        "La pièce à jouer est en %1.", "Réponse : %1."};
    for (const std::string phrase : phrases) {
        const auto local = translated(translate, phrase);
        // Entre guillemets (JavaScript, attributs) ou entre balises (texte de la page).
        for (const auto &[open, close] : {std::pair{"\"", "\""}, std::pair{">", "<"}}) {
            const auto from = open + phrase + close, to = open + local + close;
            for (auto at = out.find(from); at != std::string::npos; at = out.find(from, at + to.size()))
                out.replace(at, from.size(), to);
        }
    }
    return out;
}
} // namespace
std::string studyHtml(const Game &game, const Translate &translate, const std::string &language,
                      const Translate &moveText) {
    const auto white = tag(game, "White"), black = tag(game, "Black");
    const auto title = white.empty() && black.empty() ? translated(translate, "Étude") : white + " — " + black;
    std::string meta;
    for (const char *name : {"Event", "Site", "Date", "Result", "ECO"})
        if (const auto value = tag(game, name); !value.empty() && value != "????.??.??" && value != "*")
            meta += (meta.empty() ? "" : " · ") + value;
    std::string out = "<!doctype html>\n<html lang=\"" + html(language) + "\">\n<meta charset=\"utf-8\">\n"
                      "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">\n<title>" +
                      html(title) + "</title>\n<h1>" + html(title) + "</h1>\n<p class=\"meta\">" +
                      html(meta) + "</p>\n<script>const nodes=[";
    for (size_t i = 0; i < game.nodes.size(); ++i) {
        const auto &node = game.nodes[i];
        // Les directives graphiques ([%cal …], [%eval …]) sont du PGN, pas du texte à lire.
        std::string comment;
        for (size_t at = 0; at < node.comment.size(); ++at) {
            if (node.comment.compare(at, 2, "[%") == 0) {
                const auto end = node.comment.find(']', at);
                if (end == std::string::npos)
                    break;
                at = end;
                continue;
            }
            comment += node.comment[at];
        }
        while (!comment.empty() && comment.front() == ' ')
            comment.erase(comment.begin());
        out += (i ? ",\n" : "\n") + std::string("{p:") + std::to_string(node.parent) +
               ",s:" + json(moveText ? moveText(node.san) : node.san) + ",u:" + json(node.uci) + ",f:" + json(node.fen) +
               ",c:" + json(comment) + ",k:[";
        for (size_t k = 0; k < node.children.size(); ++k)
            out += (k ? "," : "") + std::to_string(node.children[k]);
        out += "],g:[";
        for (size_t k = 0; k < node.nags.size(); ++k)
            out += (k ? "," : "") + std::to_string(node.nags[k]);
        out += "]";
        // La question de l'entraîneur : l'énoncé, les indices et les réponses.
        if (const auto question = i ? trainingQuestion(node.comment, node.uci) : std::nullopt) {
            out += ",q:{t:" + json(question->text) + ",h:[";
            for (size_t k = 0; k < question->hints.size(); ++k)
                out += (k ? "," : "") + json(question->hints[k]);
            out += "],a:[";
            for (size_t k = 0; k < question->answers.size(); ++k)
                out += (k ? ",[" : "[") + json(question->answers[k].uci) + "," + json(question->answers[k].feedback) +
                       "," + std::to_string(question->answers[k].points) + "]";
            out += "]}";
        }
        out += "}";
    }
    // La position finale en QR code : un téléphone l'ouvre sur l'échiquier d'analyse de
    // Lichess. Rien n'est chargé par la page elle-même.
    const auto &last = game.nodes[game.mainline().back()];
    const auto url = lichessAnalysisUrl(last.fen, game.chess960);
    std::string qr;
    if (const auto svg = qrSvg(url); !svg.empty())
        qr = "<figure class=\"qr\">" + svg + "<figcaption>" + translated(translate, "Position finale sur Lichess") +
             " — <a href=\"" + html(url) + "\">" + translated(translate, "ouvrir") + "</a></figcaption></figure>\n";
    return out + "\n];</script>\n" + localPage(translate) + qr + "</html>\n";
}
} // namespace t64

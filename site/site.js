// SPDX-License-Identifier: AGPL-3.0-or-later
"use strict";
const $ = id => document.getElementById(id);

// Le bouton du haut mène au fichier du système du visiteur, s'il y en a un.
const agent = navigator.userAgent;
const touchMac = /Macintosh/.test(agent) && navigator.maxTouchPoints > 1; // un iPad se dit Mac
const system = /Android/.test(agent) ? "android" : /Windows/.test(agent) ? "windows"
  : /Macintosh/.test(agent) && !touchMac ? "macos" : /Linux/.test(agent) && !/CrOS/.test(agent) ? "linux" : null;
const mine = system && document.querySelector(`[data-system=${system}]`);
if (mine) {
  mine.classList.add("mine");
  $("mine").href = mine.querySelector("a").href;
  $("mine").textContent = `${$("mine").dataset.for} ${mine.querySelector("h3").textContent}`;
}

// Le problème : deux coups blancs à trouver, une réponse forcée.
const line = [["b3", "b8"], ["d7", "b8"], ["d1", "d8"]];
const board = $("board"), start = board.innerHTML, hint = $("hint"), said = $("said").lastElementChild;
const at = square => board.querySelector(`[data-square=${square}]`);
let step = 0, picked = null, busy = false;

function pick(cell) {
  board.querySelector(".picked")?.classList.remove("picked");
  cell?.classList.add("picked");
  picked = cell;
}
function play([from, to]) {
  pick(null);
  board.querySelectorAll(".moved").forEach(cell => cell.classList.remove("moved"));
  const a = at(from), b = at(to);
  b.replaceChildren(a.firstChild);
  b.ariaLabel = `${to}${a.ariaLabel.slice(2)}`;
  a.ariaLabel = from;
  a.classList.add("moved");
  b.classList.add("moved");
  ++step;
}
function answer() {
  play(line[step]);
  if (step === line.length) {
    said.textContent = TEXT.done;
    hint.textContent = TEXT.again;
    board.classList.add("over");
    return;
  }
  busy = true;
  setTimeout(() => {
    play(line[step]);
    said.textContent = TEXT.good;
    busy = false;
  }, 500);
}
board.addEventListener("click", event => {
  const cell = event.target.closest("button");
  if (!cell || busy || step === line.length) return;
  if (cell.querySelector("img[src*='/w']")) return pick(cell === picked ? null : cell);
  if (!picked) return;
  const [from, to] = line[step];
  if (picked.dataset.square === from && cell.dataset.square === to) return answer();
  pick(null);
  said.textContent = TEXT.wrong;
});
// Les flèches parcourent l'échiquier.
board.addEventListener("keydown", event => {
  const move = {ArrowLeft: -1, ArrowRight: 1, ArrowUp: -8, ArrowDown: 8}[event.key];
  if (!move) return;
  event.preventDefault();
  board.children[[...board.children].indexOf(document.activeElement) + move]?.focus();
});
hint.hidden = false;
hint.addEventListener("click", () => {
  if (busy) return;
  if (step < line.length) return answer();
  board.innerHTML = start;
  board.classList.remove("over");
  step = 0;
  picked = null;
  said.textContent = TEXT.start;
  hint.textContent = TEXT.hint;
});

// Les fonctions : un onglet à la fois ; sans JavaScript, tout reste affiché à la suite.
const list = document.querySelector(".tabs"), tabs = [...list.children];
function show(tab) {
  for (const other of tabs) {
    const chosen = other === tab;
    other.ariaSelected = chosen;
    other.tabIndex = chosen ? 0 : -1;
    $(other.getAttribute("aria-controls")).hidden = !chosen;
  }
}
for (const tab of tabs) {
  const panel = $(tab.getAttribute("aria-controls"));
  panel.setAttribute("role", "tabpanel");
  panel.setAttribute("aria-labelledby", tab.id);
}
list.hidden = false;
show(tabs[0]);
list.addEventListener("click", event => event.target.role === "tab" && show(event.target));
list.addEventListener("keydown", event => {
  const move = {ArrowLeft: -1, ArrowRight: 1}[event.key];
  if (!move) return;
  const next = tabs.at((tabs.indexOf(document.activeElement) + move) % tabs.length);
  show(next);
  next.focus();
});

const copy = $("copy");
if (navigator.clipboard) {
  copy.hidden = false;
  copy.addEventListener("click", async () => {
    await navigator.clipboard.writeText($("command").textContent);
    copy.textContent = TEXT.copied;
    setTimeout(() => copy.textContent = TEXT.copy, 2500);
  });
}

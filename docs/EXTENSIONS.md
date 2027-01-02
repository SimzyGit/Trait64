# Écrire une extension

Une extension lit la partie affichée et rend un texte, des commentaires ou des flèches. Dans Trait64 : *Accueil → Partie → Extensions…*, donnez un nom, *Créer un modèle*, puis *Ouvrir le dossier*.

```
extensions/mon-extension/
  extension.json   {"name": "…", "description": "…", "author": "…", "games": 0}
  main.js          function run(game) { … }
```

`game` contient :

| Champ | Contenu |
|---|---|
| `fen` | la position affichée |
| `moves` | la ligne principale, `[{ply, uci, san, fen, comment}]` ; le premier élément est la position initiale |
| `tags` | les en-têtes PGN : `White`, `Black`, `Event`… |
| `legal` | les coups possibles, en UCI |
| `games` | les parties de la liste affichée dans la bibliothèque, avec ses filtres : `[{white, black, whiteElo, blackElo, result, date, event, eco, plies…}]`. Vide, sauf si `extension.json` en demande : `"games": 500` (1000 au plus) |

`run` rend un texte, ou un objet dont tout est facultatif :

| Champ | Effet |
|---|---|
| `text` | un texte affiché dans la fenêtre |
| `comments` | `{ply: "commentaire"}`, ajoutés à la partie ; Ctrl+Z les retire |
| `arrows` | `[{from: "e2", to: "e4", color: "G"}]` sur la position affichée (`G`, `R`, `Y`, `B`) |
| `chart` | un graphique : `{title, kind: "bars" ou "line", rows: [{label, value}]}`, 60 barres ou 500 points au plus |

Exemple, signaler chaque prise de dame :

```js
function run(game) {
    var comments = {}
    game.moves.forEach(function(m) { if (/^Q.*x/.test(m.san)) comments[m.ply] = "La dame prend." })
    return {comments: comments, text: Object.keys(comments).length + " prise(s) de dame."}
}
```

Exemple, vos parties par ouverture (avec `"games": 1000` dans `extension.json`) :

```js
function run(game) {
    var count = {}
    game.games.forEach(function(g) { if (g.eco) count[g.eco] = (count[g.eco] || 0) + 1 })
    var rows = Object.keys(count).map(function(eco) { return {label: eco, value: count[eco]} })
    rows.sort(function(a, b) { return b.value - a.value })
    return {chart: {title: "Parties par ouverture", kind: "bars", rows: rows.slice(0, 20)}}
}
```

Le script tourne dans un moteur JavaScript nu, dans son propre processus : pas de fichiers, pas de réseau, pas d'accès au logiciel, un mégaoctet de code et dix secondes au plus.

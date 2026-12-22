# Écrire une extension

Une extension lit la partie affichée et rend un texte, des commentaires ou des flèches. Dans Trait64 : *Accueil → Partie → Extensions…*, donnez un nom, *Créer un modèle*, puis *Ouvrir le dossier*.

```
extensions/mon-extension/
  extension.json   {"name": "…", "description": "…", "author": "…"}
  main.js          function run(game) { … }
```

`game` contient :

| Champ | Contenu |
|---|---|
| `fen` | la position affichée |
| `moves` | la ligne principale, `[{ply, uci, san, fen, comment}]` ; le premier élément est la position initiale |
| `tags` | les en-têtes PGN : `White`, `Black`, `Event`… |
| `legal` | les coups possibles, en UCI |

`run` rend un texte, ou un objet dont tout est facultatif :

| Champ | Effet |
|---|---|
| `text` | un texte affiché dans la fenêtre |
| `comments` | `{ply: "commentaire"}`, ajoutés à la partie ; Ctrl+Z les retire |
| `arrows` | `[{from: "e2", to: "e4", color: "G"}]` sur la position affichée (`G`, `R`, `Y`, `B`) |

Exemple, signaler chaque prise de dame :

```js
function run(game) {
    var comments = {}
    game.moves.forEach(function(m) { if (/^Q.*x/.test(m.san)) comments[m.ply] = "La dame prend." })
    return {comments: comments, text: Object.keys(comments).length + " prise(s) de dame."}
}
```

Le script tourne dans un moteur JavaScript nu, dans son propre fil : pas de fichiers, pas de réseau, pas d'accès au logiciel, un mégaoctet de code et dix secondes au plus.

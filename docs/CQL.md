# Requêtes CQL

*Bases → Recherche avancée → Requête CQL.* Trait64 lit la plus grande partie du
[Chess Query Language](https://www.gadycosteff.com/cql/) (CQL 6, de Gady Costeff et Lewis
Stiller). Une requête décrit une position ; la recherche garde les parties dont une position,
variantes comprises, y répond. Toute la bibliothèque est rejouée, sur tous les cœurs : la
réponse est ensuite gardée jusqu'à ce qu'une partie change.

## Quelques exemples

| Requête | Ce qu'elle trouve |
| --- | --- |
| `Ra8 kg8 mate` | un mat du couloir en a8 |
| `P & passedpawns & [a-h6-7]` | un pion blanc passé sur la sixième ou la septième |
| `#[QRBNqrbn] == 2 r R` | une finale de tours |
| `power A - power a >= 5 result "0-1"` | cinq points de plus, et pourtant perdue |
| `N attacks [qr] move from N capture [qr]` | un cavalier qui prend une pièce lourde |
| `line --> check+ --> mate` | une série d'échecs qui finit par le mat |
| `flipcolor { Ph7 Kg8 }` | un motif, d'un côté ou de l'autre |
| `piece x in N x & f3 find x & h8` | le cavalier de f3 qui finira en h8 |
| `player "Capablanca" move from K to [c-f4-5]` | un roi qui monte au centre |

## Ce qui est lu

- **Pièces et cases** : `K Q R B N P` et `k q r b n p`, `A` et `a` (toute pièce d'un camp),
  `_` (case vide), `[Qq]`, `e4`, `a-h7`, `[a-d1-4]`, `[e4,d5]`.
- **Logique** : `and`, `or`, `not`, `{ … }`, `( … )`, `if … then … else`, `true`, `false`.
- **Ensembles et nombres** : `&`, `|`, `~`, `#`, `+ - * / %`, `== != < <= > >=`, `power`, `file`,
  `rank`, `distance`, `max`, `min`.
- **Position** : `check`, `mate`, `stalemate`, `wtm`, `btm`, `attacks`, `attackedby`, `pin`, `ray`,
  `between`, `on`, `light`, `dark`, `passedpawns`, `isolatedpawns`, `doubledpawns`, `connectedpawns`.
- **Directions** : `up`, `down`, `left`, `right`, `northeast`…, `diagonal`, `orthogonal`,
  `anydirection`, `horizontal`, `vertical`, avec une portée (`up 1 2 e4`).
- **Symétries** : `flip`, `flipcolor`, `flipvertical`, `fliphorizontal`, `flipdihedral`,
  `rotate90`, `shift`, `shifthorizontal`, `shiftvertical`, `reversecolor`.
- **Coups** : `move` (le coup qui suit), `from`, `to`, `capture`, `promote`, `castle`, `o-o`,
  `o-o-o`, `enpassant`, `legal`, `previous`, `primary`, `secondary`, `count`.
- **Suites** : `line` avec `-->` et `<--`, répétitions `* + ? {2,4}`, `next`, `previous`, `find`.
- **Variables** : `x = …`, `piece x in …` (la pièce est suivie dans ses déplacements), `square x in …`.
- **Partie** : `player`, `event`, `site`, `eco`, `date`, `year`, `elo`, `result`, `tag`,
  `originalcomment`, `initial`, `terminal`, `mainline`, `variation`, `depth`, `ply`, `movenumber`.
- **En-tête** : `cql(player "Tal" year 1957 1962 result "1-0")` ; les options de sortie sont acceptées
  et sans effet, puisque le résultat s'affiche dans la liste des parties.

## Ce qui ne l'est pas

`while`, `loop`, `function`, `echo`, `persistent`, `path`, `dictionary`, `xray` et les variables de
position. Un mot non compris est nommé dans le message d'erreur : rien n'est ignoré en silence.

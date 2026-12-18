**Titre :** Le mode entraîneur de Trait64 : transformer une étude en exercice noté

**Introduction :** Pour les profs, les clubs et ceux qui s'entraînent seuls : écrivez une question sur un coup, ajoutez des indices et des points, et laissez le logiciel expliquer les erreurs. Puis envoyez l'exercice à vos élèves sous forme de page web.

**Image de couverture :** `docs/social-preview.png`

**Sujets :** Tutorial · Software Development · Lichess · Strategy

---

Les études de Lichess sont formidables pour montrer une idée. Mais un élève apprend surtout en **cherchant** le coup, en se trompant, et en comprenant pourquoi il s'est trompé. ChessBase propose depuis longtemps des « questions d'entraînement » dans ses parties ; les logiciels libres, rien d'équivalent.

**Trait64** comble ce manque. Voici comment ça marche, sur un exemple de débutant.

## 1. Partir d'une étude

N'importe quelle étude convient :

- une étude écrite dans Trait64 ;
- une **étude Lichess** : sur Lichess, téléchargez-la en PGN, puis importez ce PGN dans la page **Études** de Trait64 ;
- un **livre** : Trait64 transforme un EPUB, un PDF ou une page HTML en étude, un chapitre par chapitre.

Prenons `1.e4 e5 2.Cf3`. On veut que l'élève trouve **2.Cf3** et comprenne pourquoi **2.Dh5** est prématuré.

## 2. Rédiger la question

Placez-vous sur le coup **2.Cf3**, puis **Entraînement → Rédiger la question…** :

- **la question** : « Développez une pièce en gagnant du temps. » ;
- **deux indices**, dévoilés un par un : « Quelle pièce n'a pas encore bougé ? », puis « Le pion e5 est-il défendu ? » ;
- **les points** en jeu, de 1 à 99 ;
- **un commentaire** affiché quand l'élève trouve.

En dessous, l'éditeur liste **les autres variantes de l'étude à cet endroit**. Pour chacune, vous choisissez :

- **acceptée**, avec ses propres points : par exemple `2.d4`, bonne mais moins thématique, à 2 points ;
- ou **refusée**, avec une explication : le commentaire de la variante `2.Dh5` (« Prématuré : la dame sort trop tôt ») sera montré à l'élève, suivi de la réfutation, `2…Cc6`.

## 3. Ce que vit l'élève

**Entraînement → Répondre aux questions de l'étude.** L'étude se déroule, puis s'arrête sur chaque question. Un panneau au-dessus de l'échiquier affiche la question, les points à prendre et les essais restants.

- L'élève joue **2.Dh5** : Trait64 répond « Prématuré : la dame sort trop tôt. Réfutation : Cc6. » Il perd un point et réessaie.
- Il clique sur **Indice** : le premier indice apparaît, contre un point. Le suivant révèle le second indice, puis la case de la pièce à jouer.
- Il trouve **2.d4** : « Bonne réponse. », avec les points de cette réponse, et « L'étude continue par Cf3. »

À la fin : « Questions terminées : 4 point(s) sur 6 (67 %). »

Chaque essai raté et chaque indice coûte un point. C'est simple, et ça pousse à **réfléchir avant de jouer**.

## 4. Envoyer l'exercice aux élèves

Dans **Partie → Exporter cette étude**, choisissez **Page HTML autonome**. Vous obtenez **un seul fichier** :

- il s'ouvre dans n'importe quel navigateur, même sur téléphone, même sans connexion ;
- les coups à trouver sont cachés ;
- l'élève joue en cliquant sur la pièce puis sur la case ;
- les indices, les explications et le score fonctionnent comme dans le logiciel ;
- la page parle la langue de votre interface : français, anglais ou espagnol.

Vous pouvez l'envoyer par e-mail, le déposer sur le site du club ou dans un groupe de discussion. L'élève n'a rien à installer.

## 5. Compatible ChessBase

Les questions s'écrivent dans les commentaires du PGN, au **format de ChessBase** (`[%tqu …]`) :

- une étude préparée dans ChessBase garde ses questions dans Trait64 ;
- une étude écrite dans Trait64 s'ouvre avec ses questions dans ChessBase ;
- un club où chacun n'a pas le même logiciel peut partager ses exercices.

## Pour qui ?

- **Les profs et les clubs** : une séance devient une série d'exercices notés, que les élèves refont à la maison.
- **Les parents** qui accompagnent un enfant débutant.
- **Ceux qui s'entraînent seuls** : rédigez des questions sur vos propres parties et refaites-les une semaine plus tard. On apprend beaucoup en écrivant l'indice.

## L'essayer

Trait64 est libre, gratuit, sans compte, sur Linux, Windows et macOS : [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

Si vous l'utilisez avec un club ou des élèves, racontez-moi en commentaire ce qui manque : c'est ce genre de retour qui fait avancer le logiciel.

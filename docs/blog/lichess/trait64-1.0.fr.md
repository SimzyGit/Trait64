**Titre :** Trait64 1.0 : un ChessBase libre et gratuit, pensé pour Lichess

**Introduction :** Bases de parties, analyse Stockfish de toutes vos parties Lichess, répertoire confronté à votre jeu réel, mode entraîneur pour les clubs. Libre comme Lichess, sans compte ni abonnement, sur Linux, Windows et macOS.

**Image de couverture :** `docs/blog/lichess/images/cover-fr.png`

**Sujets :** Software Development · Analysis · Opening · Lichess

---

## Pourquoi un logiciel de plus ?

Lichess m'a appris qu'un outil d'échecs pouvait être excellent, libre et gratuit. Il me manquait l'équivalent pour le travail sur ordinateur : une vraie base de parties, comme ChessBase, gardée sur ma machine, utilisable hors connexion, sans compte ni abonnement.

Les logiciels libres existants sont solides, mais vieillissants (Scid) ou centrés sur l'analyse (En Croissant). ChessBase est payant et réservé à Windows. J'ai donc écrit **Trait64** : libre (AGPL, comme Lichess), gratuit, sans publicité ni télémétrie, sur **Linux, Windows et macOS**. Voici la version 1.0, en un seul billet.


## 1. Une vraie base de parties

![Une vraie base de parties](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/base-fr.png)

Trait64 importe des PGN de centaines de milliers de parties, et reprend l'import là où il s'était arrêté en cas de coupure. Il ouvre aussi les bases **ChessBase** (`.cbh`, `.2cbh` de ChessBase 18, archives `.cbv`) et **SCID** (`.si4`, `.si5`) : vos années de travail ne sont pas perdues.

On cherche ensuite :

- par joueur, ouverture, Elo, date, résultat ;
- par **position exacte** ou **structure de pions** ;
- par manœuvre (`Cf3-d2-f1`), finale atteinte ou thème (pion isolé, pions pendants, Carlsbad…) ;
- et même en CQL.

Pas de base sous la main ? **42 collections** se téléchargent en un clic : les champions du monde de Steinitz à Gukesh, les grandes championnes, les matchs historiques.

## 2. Toutes vos parties Lichess, analysées hors ligne

![Vos parties Lichess analysées](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/analyse-fr.png)

Sur Lichess, on analyse une partie à la fois. Parfait pour comprendre une défaite, moins pour voir une tendance sur six mois : est-ce que je perds mes positions gagnantes ? Est-ce que je m'effondre au temps ? Mes finales sont-elles pires que mes ouvertures ?

1. **Fichier → Comptes Lichess et Chess.com…** : tapez votre pseudo, sans mot de passe. Les synchronisations suivantes ne récupèrent que les nouvelles parties. Un compte Chess.com et votre fiche FIDE peuvent rejoindre le même profil.
2. Lancez le **bilan** : les parties passent dans une file d'analyse Stockfish en arrière-plan, qui reprend après une coupure. L'interface reste fluide (1,5 % d'un cœur).
3. Ouvrez **Fichier → Bilan de vos compétences…** :
   - précision **par phase** (ouverture, milieu de jeu, finale) ;
   - fautes pour cent coups ;
   - **conversion** (positions gagnantes gagnées), **défense** (positions perdues sauvées), **punition** des fautes adverses ;
   - **gestion du temps**, lue dans les horloges `[%clk]` de Lichess ;
   - force estimée avec sa marge d'erreur, évolution mois par mois, et une synthèse « Point fort : … À travailler : … ».

Chaque gaffe est **expliquée** à partir de vraies suites de coups (la réponse qui punit, le matériel perdu, le motif : fourchette, clouage…), puis **devient un puzzle** ou une carte à répétition espacée. Dans la partie, un point coloré marque chaque coup et un court récit dit qui est sorti de l'ouverture avec l'avantage.

## 3. Votre répertoire face à vos propres parties

![Votre répertoire face à vos parties](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/repertoire-fr.png)

On passe des heures sur une variante, et en partie on joue autre chose au huitième coup sans s'en rendre compte. Comme votre répertoire et vos parties vivent au même endroit, Trait64 vous montre **où vous quittez votre préparation** : à quel coup, dans combien de parties, avec quel résultat, et ce qui était prévu. Je n'ai trouvé cette fonction ni dans ChessBase, ni dans Scid, ni dans En Croissant.

- Un répertoire est une **étude** : écrite sur l'échiquier, importée d'un PGN (une étude Lichess exportée) ou d'un dossier En Croissant entier. Les transpositions sont reconnues.
- **Couverture estimée**, **réponses à préparer** classées par fréquence, et un bouton **Préparer la plus grande lacune**.
- Chaque position devient une **carte à répétition espacée**.
- L'**arbre d'ouvertures** tire ses statistiques de votre base, découpées **par force des joueurs** ; l'onglet **Lichess** montre ce qui se joue en ligne et chez les maîtres, avec l'analyse dans le nuage.

**Préparer un joueur…** prend un nom, un pseudo ou un identifiant FIDE, télécharge ses parties, montre son répertoire et ses faiblesses, et le confronte au vôtre (« coup 7 : Fc4 au lieu de Fe2 »). Le tout s'exporte en PDF.


## 4. Le mode entraîneur, pour les clubs et les profs

![Le mode entraîneur](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/entraineur-fr.png)

Un élève apprend en **cherchant** le coup et en comprenant son erreur. ChessBase a ses « questions d'entraînement » ; les logiciels libres n'avaient rien d'équivalent.

Sur `1.e4 e5 2.Cf3`, placez-vous sur **2.Cf3**, puis **Entraînement → Rédiger la question…** :

- la question : « Développez une pièce en gagnant du temps. » ;
- deux indices dévoilés un à un, les points en jeu, un commentaire de réussite ;
- pour chaque autre variante : **acceptée** avec ses points (`2.d4`), ou **refusée** avec une explication (`2.Dh5` : « Prématuré : la dame sort trop tôt »).

L'élève joue **2.Dh5** ? Trait64 répond « Prématuré : la dame sort trop tôt. Réfutation : Cc6. » Chaque essai raté et chaque indice coûte un point, et le score final s'affiche à la fin.

Avec **Partie → Exporter cette étude → Page HTML autonome**, l'exercice devient **un seul fichier** qui s'ouvre dans n'importe quel navigateur, même sur téléphone et hors connexion, dans la langue de votre interface. Les questions sont au **format ChessBase** (`[%tqu …]`) : elles passent d'un logiciel à l'autre.

## 5. Et tout le reste

- **Lichess partout** : puzzles de la base libre de Lichess, tables de finales à 7 pièces, retransmissions, lien de partie collé comme un PGN. Rien ne part vers Lichess tant que vous n'ouvrez pas ces panneaux.
- **Entraînement** : puzzles notés, méthode Woodpecker, exercice de Stoyko.
- **Jeu** contre le moteur à un Elo choisi, ou contre un adversaire « humain » qui se trompe selon son niveau.
- **Vos données restent les vôtres** : une base SQLite dans votre dossier, sauvegardée automatiquement, exportable en PGN à tout moment.

## Comparé aux autres

| | Trait64 | ChessBase 18 | Scid vs. PC | En Croissant |
| --- | :---: | :---: | :---: | :---: |
| Libre et gratuit | ✅ | ❌ | ✅ | ✅ |
| Linux, Windows, macOS | ✅ | Windows | ✅ | ✅ |
| Lit les bases ChessBase | ✅ | ✅ | ❌ | ❌ |
| Lit les bases SCID | ✅ | ❌ | ✅ | ❌ |
| Écart entre répertoire et parties | ✅ | ❌ | ❌ | ❌ |
| Questions d'entraînement | ✅ | ✅ | ❌ | ❌ |

ChessBase reste plus riche pour la recherche professionnelle ; Trait64 se veut l'outil libre qui couvre l'essentiel.

## L'essayer

- **Linux**, une commande :
  ```
  curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash
  ```
- **Windows et macOS** : [la page des versions](https://github.com/SimzyGit/Trait64/releases).
- Code, documentation et suivi des bugs : [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

Interface en français, anglais et espagnol. Les retours, bons ou mauvais, sont précieux : laissez un commentaire ici ou ouvrez une demande sur GitHub.

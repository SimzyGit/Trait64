**Titre :** Trait64 1.0 : un ChessBase libre et gratuit, pensé pour les joueurs de Lichess

**Introduction :** Après des mois de développement, Trait64 sort en version 1.0. Bases de parties, analyse Stockfish, préparation et entraînement, sur Linux, Windows et macOS. Libre comme Lichess, sans compte et sans abonnement.

**Image de couverture :** `docs/social-preview.png`

**Sujets :** Software Development · Analysis · Chess engine · Lichess

---

## Pourquoi un logiciel de plus ?

Lichess m'a appris qu'un outil d'échecs pouvait être excellent, libre et gratuit. Il me manquait l'équivalent pour le travail sur l'ordinateur : une vraie base de parties, comme ChessBase, que je puisse garder sur ma machine, ouvrir sans connexion, et qui ne me demande ni compte ni abonnement.

Les logiciels libres existants sont solides, mais vieillissants (Scid) ou centrés sur l'analyse (En Croissant). ChessBase, lui, est payant et réservé à Windows. J'ai donc écrit **Trait64**. Il est libre (licence AGPL, comme Lichess), gratuit, sans publicité et sans télémétrie, et il tourne sur **Linux, Windows et macOS**.

![Trait64 : échiquier, notation, Stockfish et arbre d'ouvertures](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/analysis.png)

## Une vraie base de parties

Trait64 importe des PGN de centaines de milliers de parties. Si l'import est interrompu, il reprend là où il s'était arrêté. Il ouvre aussi directement les bases **ChessBase** (`.cbh`, `.2cbh` de ChessBase 18, archives `.cbv`) et **SCID** (`.si4`, `.si5`) : si vous avez des années de travail dans ces formats, vous les retrouvez.

Ensuite, on cherche :

- par joueur, ouverture, Elo, date, résultat ;
- par **position exacte** ou **structure de pions** ;
- par manœuvre d'une pièce (`Cf3-d2-f1`), par finale atteinte, par thème (pion isolé, pions pendants, Carlsbad…) ;
- et même avec des requêtes CQL.

Pas de base sous la main ? **42 collections** se téléchargent en un clic : les champions du monde, de Steinitz à Gukesh, les grandes championnes, les matchs historiques.

![La bibliothèque : 7 878 parties](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/library.png)

## L'analyse, expliquée

Branchez Stockfish ou n'importe quel moteur UCI. Vous obtenez plusieurs lignes, les probabilités de gain, de nulle et de perte, et des flèches sur l'échiquier. Le **bilan de partie** fait passer le moteur dans les deux sens, puis donne :

- votre précision, pour la partie et pour chaque phase (ouverture, milieu de jeu, finale) ;
- les gaffes et imprécisions, **expliquées** à partir de suites de coups réelles, sans texte inventé ;
- les motifs tactiques reconnus : fourchettes, clouages, enfilades… ;
- un court récit de la partie : qui sort de l'ouverture avec l'avantage, et les coups qui ont fait basculer le résultat.

## Lichess, au cœur du logiciel

Trait64 est pensé pour ceux qui jouent sur Lichess :

- **vos parties Lichess** (et Chess.com) se synchronisent avec votre seul pseudo, sans mot de passe ; chaque synchronisation ne récupère que les nouvelles ;
- un onglet **Lichess** dans l'analyse montre ce qui se joue dans la position, sur Lichess ou chez les maîtres ;
- l'**analyse dans le nuage** de Lichess et les **tables de finales à 7 pièces** sont à un clic ;
- les **puzzles** viennent de la base libre de Lichess ;
- les **retransmissions** de Lichess se suivent dans le logiciel ;
- un **lien de partie Lichess** se colle directement comme un PGN.

Rien ne part vers Lichess tant que vous n'ouvrez pas ces panneaux.

## Préparation et entraînement

- **Répertoires** : Trait64 compare votre répertoire à vos propres parties et vous dit à quel coup vous en sortez, et ce que ça vous coûte. Je n'ai trouvé cette fonction dans aucun autre logiciel.
- **Préparer un adversaire** : son répertoire, tiré de votre bibliothèque et de ses parties en ligne.
- **Entraînement** : puzzles notés, puzzles tirés de **vos propres gaffes**, cartes à répétition espacée, méthode Woodpecker, exercice de Stoyko.
- **Mode entraîneur** : transformez une étude en exercice, avec une question, des indices et des points. Il a son propre billet dans cette série.
- **Jeu** : contre le moteur à un Elo choisi, ou contre un adversaire « humain » qui se trompe selon son niveau et peut même imiter un joueur de votre bibliothèque.

![Explorateur d'ouvertures sur votre base](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/openings.png)

## Vos données restent les vôtres

Tout est stocké dans une base SQLite, dans votre dossier personnel, avec des sauvegardes automatiques. Tout s'exporte en PGN. Si un jour Trait64 ne vous convient plus, vos parties restent lisibles partout.

## Comparé aux autres

| | Trait64 | ChessBase 18 | Scid vs. PC | En Croissant |
| --- | :---: | :---: | :---: | :---: |
| Libre et gratuit | ✅ | ❌ | ✅ | ✅ |
| Linux, Windows, macOS | ✅ | Windows | ✅ | ✅ |
| Lit les bases ChessBase | ✅ | ✅ | ❌ | ❌ |
| Lit les bases SCID | ✅ | ❌ | ✅ | ❌ |
| Écart entre répertoire et parties | ✅ | ❌ | ❌ | ❌ |
| Questions d'entraînement dans les études | ✅ | ✅ | ❌ | ❌ |

ChessBase reste plus riche pour la recherche professionnelle et ses données ; Trait64 se veut l'outil libre qui couvre l'essentiel.

## L'essayer

- **Linux**, une commande :
  ```
  curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash
  ```
- **Windows et macOS** : [la page des versions](https://github.com/SimzyGit/Trait64/releases).
- Le code, la documentation et le suivi des bugs : [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

Interface en français, en anglais et en espagnol. Les retours, bons ou mauvais, sont précieux : laissez un commentaire ici ou ouvrez une demande sur GitHub.

Prochain billet : **analyser ses parties Lichess hors ligne et suivre sa progression.**

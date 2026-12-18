**Titre :** Votre répertoire tient-il face à vos propres parties ? Le vérifier en un clic

**Introduction :** Apprendre des variantes ne suffit pas : encore faut-il les jouer, et savoir où l'adversaire vous en fait sortir. Trait64 croise votre répertoire, vos parties et celles de votre prochain adversaire.

**Image de couverture :** `docs/screenshots/openings.png`

**Sujets :** Opening · Analysis · Software Development · Lichess

---

Tout le monde a vécu cette scène : on a passé des heures sur une variante, et en partie on joue autre chose au huitième coup, sans s'en rendre compte. Ou bien l'adversaire répond par un coup jamais préparé, et c'est toujours le même.

Ces informations existent : elles sont dans vos parties. Encore faut-il les croiser avec votre répertoire. C'est ce que fait **Trait64**, le logiciel libre présenté dans les billets précédents, parce que votre répertoire et vos parties vivent au même endroit, sur votre machine.

## Construire son répertoire

Un répertoire, dans Trait64, est une **étude** avec ses variantes. Vous pouvez la construire de trois façons :

- l'écrire coup par coup sur l'échiquier ;
- importer un PGN, par exemple une étude Lichess exportée ;
- importer **d'un coup tout un dossier** venu d'En Croissant ou de Pawn Appétit, PGN compressés compris.

Les **transpositions** sont reconnues : une position atteinte par deux chemins partage ses réponses et ses révisions.

## La question qui compte : où est-ce que j'en sors ?

Dans la page des répertoires, Trait64 regarde vos parties déjà importées, par exemple vos parties Lichess synchronisées, et vous montre **où vous quittez votre propre préparation** :

- à quel coup ;
- dans combien de parties ;
- avec quel résultat ;
- et ce qui était prévu à la place.

Je n'ai trouvé cette fonction ni dans ChessBase, ni dans Scid, ni dans En Croissant. C'est pourtant la plus utile du logiciel pour moi.

## Combler les trous

- **Couverture estimée** : la part des parties de votre bibliothèque qui restent dans le répertoire jusqu'au bout de la préparation.
- **Réponses à préparer** : les coups adverses présents dans la bibliothèque mais absents de votre répertoire, du plus fréquent au plus rare.
- Un bouton **Préparer la plus grande lacune** vous emmène directement à la position qui vous fait sortir le plus souvent.
- **Deux répertoires comparés** : les positions où vos coups préparés diffèrent, utile pour fusionner ou pour comparer avec un ami.

Pour retenir, chaque position du répertoire devient une **carte à répétition espacée**. Le suivi distingue ce que vous avez mémorisé de ce que vous oubliez.

## L'arbre et le dossier d'une position

L'arbre d'ouvertures tire ses statistiques **de votre base** : vos parties, une collection de maîtres, ou les deux. Le **dossier d'une position** va plus loin :

- les coups joués et leur score ;
- un découpage **par force des joueurs**, parce qu'un coup qui marche à 1500 ne marche pas forcément à 2200 ;
- les parties modèles.

À côté, l'onglet **Lichess** montre ce qui se joue dans la même position sur Lichess ou chez les maîtres, et l'analyse dans le nuage donne l'avis du moteur sans rien calculer.

![Explorateur sur votre base](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/openings.png)

## Préparer un adversaire

Avant une partie de club ou de tournoi, **Préparer un joueur…** demande un nom, un pseudo en ligne ou un identifiant FIDE, puis :

- télécharge ses parties en ligne ; une nouvelle préparation ne récupère que les nouvelles ;
- montre son répertoire avec les Blancs et avec les Noirs, et ses scores ;
- relève ses **faiblesses**, c'est-à-dire les ouvertures où il score mal ;
- et surtout le confronte **à votre répertoire** : combien de ses parties passent par vos lignes, et à quel coup il en sort (« coup 7 : Fc4 au lieu de Fe2 »).

Le tout s'exporte en **dossier PDF**, à relire dans le train.

## Les classiques

- Classement **ECO automatique** des parties sans balise.
- **Livres Polyglot** en lecture et en écriture.
- **Détection des nouveautés** : le premier coup d'une partie absent de votre base.
- **Positions semblables** et **plans** d'une structure de pions : ce que les forts joueurs font dans ce type de position.

## L'essayer

Trait64 est libre, gratuit, sans compte, sur Linux, Windows et macOS : [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

Prochain billet : **le mode entraîneur, pour les clubs et les profs.**

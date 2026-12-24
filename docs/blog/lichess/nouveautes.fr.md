**Titre :** Où meurt votre roi ? 7 questions à poser à vos propres parties

**Introduction :** Quelle case est fatale à votre roi, combien de défaites tiennent à un seul coup, faut-il rejouer juste après avoir perdu : vos parties ont déjà les réponses. Voici comment les lire avec Trait64, libre et gratuit.

**Image de couverture :** `docs/blog/lichess/images/nouveautes/cover-fr.png`

**Texte de remplacement :** Échiquier dont les cases rougissent là où le roi est maté le plus souvent

**Sujets :** Analysis · Software Development · Lichess · Chess

---

![Nombre de rois matés sur chaque case](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/nouveautes/roi-mate.png)

J'ai pris 7 818 parties de Magnus Carlsen. 276 se terminent par un mat sur l'échiquier. Chaque nombre dit combien de rois sont tombés sur la case, celui de Carlsen ou celui de l'adversaire, toujours vus du côté du perdant.

Un tiers de ces mats tient sur trois cases : g1, h1 et h2. Le roque protège, puis il enferme.

Et le vôtre, il tombe où ? C'est l'une des sept questions auxquelles **Trait64** sait maintenant répondre. Il récupère vos parties Lichess et les passe à Stockfish sur votre ordinateur, sans compte à créer.

## 1. Où meurt votre roi ?

Les **cartes de chaleur** montrent trois choses, avec les Blancs puis avec les Noirs : la case où votre roi est maté, celles où vous commettez vos fautes, et celles où vous perdez vos pièces. Si h2 est toute rouge, vous savez quoi travailler.

## 2. Combien de vos défaites tiennent à un seul coup ?

Le bilan compte les parties perdues sur une seule faute, alors que la position était encore égale ou meilleure. Il en donne la cause : pièce laissée sans défense, tactique permise, mat permis, ou position qui se dégrade lentement.

Il compte aussi vos abandons prématurés, ceux où le moteur vous laissait encore au moins 30 % de chances.

## 3. Combien de parties gagnantes n'avez-vous pas gagnées ?

**Avantages gâchés** les retrouve et vous replace à la dernière position encore gagnante, face au moteur. À vous de finir le travail. C'est moins agréable qu'un puzzle, parce que la position vient de vous.

## 4. Faut-il rejouer juste après une défaite ?

Trait64 compare votre score après une défaite et après une victoire. Il le fait aussi selon l'heure, le jour et le rang de la partie dans la session. Certains découvriront que leur cinquième blitz de la soirée était de trop.

## 5. Où est le trou dans votre répertoire ?

**Angles morts et pièges** parcourt vos lignes en commençant par ce que vous avez le plus de chances de rencontrer, d'après les parties Lichess de votre tranche d'Elo. Vous révisez ce qui va vraiment arriver, et non la 14e variante d'une ligne que personne ne joue.

## 6. Quel est le plan, dans cette position ?

![Les structures de pions dans Trait64](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/formations.png)

Pion isolé, Carlsbad, Hérisson, Stonewall : seize **structures de pions** sont reconnues dans vos parties. Pour chacune, le plan des deux camps, votre score, des parties modèles, et la possibilité de la jouer contre le moteur.

## 7. Où passe votre temps ?

Temps moyen par coup dans l'ouverture, le milieu et la finale, part de parties en zeitnot, pertes au temps, longues réflexions : tout est détaillé par cadence.

---

## Et maintenant, sur Android

![Trait64 sur téléphone](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/nouveautes/telephone-fr.png)

L'application Android a été refaite. On y trouve huit adversaires de 800 à 2700, un coach qui prévient des gaffes si on le lui demande, une séance de 20 minutes, des puzzles, « Devinez l'Elo » et une pendule pour un vrai échiquier.

Cette interface est toute neuve : si quelque chose coince sur votre téléphone, dites-le-moi.

## Ce qui s'est ajouté d'autre depuis la 1.0

- **Bases** : diffusions Lichess et TWIC en un clic, plusieurs bases ouvertes ensemble, fusion sans toucher aux originales.
- **Puzzles** : par thème, par ouverture, en course contre la montre ou à deux.
- **Variantes** : Crazyhouse, Atomique, Roi de la colline, Trois échecs.
- **Clubs** : tournois suisses et toutes-rondes, simultanées, calcul Elo et normes FIDE.

## Ce qu'il ne fait pas

Il n'y a pas de version iPhone. L'analyse tourne chez vous : comptez du temps pour plusieurs centaines de parties, ou programmez-la la nuit. Et une statistique sur dix parties ne prouve rien, attendez d'en avoir une centaine.

---

Trait64 est libre, gratuit et sans publicité, pour Windows, macOS, Linux et Android : [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

Laquelle de ces sept questions vous fait le plus peur ? [À VOUS : donnez ici votre propre réponse, par exemple la case où votre roi tombe le plus souvent.]

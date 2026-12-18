**Titre :** Analyser toutes ses parties Lichess hors ligne, et voir enfin où l'on progresse

**Introduction :** Vos centaines de parties Lichess contiennent la réponse à « qu'est-ce que je dois travailler ? ». Voici comment les passer toutes au moteur sur votre ordinateur, gratuitement, et lire le bilan.

**Image de couverture :** `docs/screenshots/analysis.png`

**Sujets :** Analysis · Software Development · Lichess · Tutorial

---

Sur Lichess, on analyse une partie à la fois. C'est parfait pour comprendre une défaite, beaucoup moins pour voir une tendance sur six mois. Les questions utiles portent sur l'ensemble des parties :

- Est-ce que je perds mes positions gagnantes ?
- Est-ce que je m'effondre quand la pendule descend ?
- Est-ce que mes finales sont pires que mes ouvertures ?

Pour y répondre, il faut passer toutes ses parties au moteur et en tirer des chiffres. C'est ce que fait **Trait64**, un logiciel libre et gratuit présenté dans le [billet précédent](https://github.com/SimzyGit/Trait64). Tout le calcul se fait sur votre ordinateur, avec Stockfish.

## 1. Récupérer ses parties, sans mot de passe

Dans **Fichier → Comptes Lichess et Chess.com…**, tapez votre pseudo, puis **Ajouter et synchroniser**. Pas de mot de passe : Trait64 lit vos parties publiques. Les synchronisations suivantes ne récupèrent que les **nouvelles** parties.

Vous jouez aussi sur Chess.com ? Ajoutez ce compte au même **profil** : les deux historiques sont réunis, avec votre fiche FIDE si vous en avez une.

## 2. Lancer le bilan de tout le lot

Toujours depuis l'écran des comptes, lancez le **bilan** : chaque partie est ajoutée à une file d'analyse qui tourne en arrière-plan.

- Comptez environ soixante positions par partie : un gros lot demande plusieurs heures.
- La file se met en pause et **reprend après une coupure**, sans refaire ce qui est déjà calculé.
- Vous pouvez continuer à travailler pendant le calcul : l'interface ne prend que 1,5 % d'un cœur du processeur.

## 3. Lire son bilan de compétences

Ouvrez **Fichier → Bilan de vos compétences…**. Voici ce qu'on y trouve :

- **la précision par phase** : ouverture, milieu de jeu, finale. C'est souvent la première surprise : on croit perdre dans l'ouverture et on perd en finale ;
- **les fautes pour cent coups** : imprécisions, erreurs, gaffes ;
- **les domaines de jeu** :
  - *conversion* : les parties gagnées parmi celles où vous aviez une position gagnante ;
  - *défense* : les parties sauvées alors que vous étiez perdu ;
  - *punition* : les fautes adverses que vous avez sanctionnées ;
  - *gestion du temps* : vos fautes quand il reste moins de 10 % de la pendule, comparées au reste de la partie. Elle se lit dans les horloges `[%clk]` que Lichess enregistre ;
- **la force estimée** : l'Elo qu'ont, dans votre bibliothèque, les joueurs aussi précis que vous, avec sa marge d'erreur ;
- **mois par mois** : pour voir si le travail paie ;
- une phrase de synthèse : « Point fort : … À travailler : … ».

La comparaison se fait **avec vous-même**, à réglages de moteur égaux. Il n'y a pas de moyenne inventée ni de note magique.

## 4. Transformer ses fautes en exercices

Un bilan ne sert que si l'on travaille ensuite. Dans Trait64 :

- **vos gaffes deviennent des puzzles** : la position juste avant l'erreur, à résoudre ;
- une erreur d'ouverture peut devenir une **carte à répétition espacée**, qui revient jusqu'à ce que le bon coup soit acquis ;
- chaque faute du bilan est **expliquée** : la réponse qui punit votre coup, le matériel perdu, le motif tactique (fourchette, clouage…).

## 5. Et dans la partie elle-même

Ouvrez n'importe quelle partie analysée :

- un **point coloré** marque chaque coup dans la notation : vert pour un bon coup, rouge pour une gaffe ;
- la **courbe d'évaluation** montre les tournants ;
- un court **récit** dit qui est sorti de l'ouverture avec l'avantage et quels coups ont fait basculer le résultat.

## Pourquoi hors ligne ?

Parce que vos parties sont à vous. Elles restent dans une base sur votre disque, sauvegardée automatiquement, exportable en PGN à tout moment. Aucun compte Trait64 n'existe, aucune donnée ne part ailleurs. Et une fois les parties récupérées, tout fonctionne sans connexion, dans le train comme en tournoi.

## L'essayer

- Linux : `curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash`
- Windows et macOS : [page des versions](https://github.com/SimzyGit/Trait64/releases)
- Moteur : `sudo apt install stockfish`, ou **Bibliothèque → Téléchargements → Moteurs** dans le logiciel.

Prochain billet : **préparer ses ouvertures, et vérifier qu'on les joue vraiment.**

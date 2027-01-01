# Architecture

Trait64 est un logiciel de bureau et de téléphone en un seul programme, sans serveur. Le réseau ne sert qu’à la demande : télécharger, jouer en ligne, mettre à jour.

![Schéma des modules et de leurs dépendances](architecture.svg)

| Module | Rôle | Dépend de |
|---|---|---|
| `libs/core` | Règles, arbre, PGN, EPD, CQL, livres, motifs, FSRS, classements, vidéo ; C++ sans Qt | rien |
| `libs/database` | SQLite (schéma 21), index de positions, répertoires, statistiques, SCID, ChessBase, En Croissant | cœur, Qt SQL |
| `libs/engine` | UCI asynchrone, comparaison, tournois, analyse profonde | cœur |
| `libs/analysis` | File d’analyses reprenable, dans son propre fil | base, moteurs |
| `libs/content` | Catalogue, livres PDF et EPUB, tournois en direct, Syzygy, synchronisation chiffrée | cœur, réseau |
| `libs/updates` | Versions publiées, signature, installation et retour arrière | réseau |
| `app` | `Controller` et les objets que voit l’interface ; ligne de commande (`headless.cpp`) | tout ce qui précède |
| `ui` | Pages et fenêtres QML, bureau (`Main.qml`) et téléphone (`MobileMain.qml`) | `app` |
| `tests` | Règles, formats, base, moteurs, fichiers abîmés, interface, vitesse | |

CMake fait respecter le sens des flèches : une bibliothèque ne voit que les en-têtes de celles qu’elle déclare.

## Trois trajets

**Un coup joué.** L’échiquier QML appelle `Controller::move`. Le cœur valide le coup et l’ajoute à l’arbre, `state()` est relu par la notation et le graphe, puis le moteur reçoit `stop` et la nouvelle position. La session s’écrit 600 ms plus tard.

**Un import.** Un fil de travail lit le PGN partie par partie avec sa propre connexion SQLite, dépose les lignes dans des tables d’attente, puis les verse triées dans les index. L’offset est validé dans la même transaction : une coupure reprend là où elle a eu lieu.

**Un livre lu avec une étude.** `BookReader` reconnaît le coup ou le diagramme cliqué et le `Controller` l’ouvre dans l’onglet du livre. « Ajouter à l’étude » greffe ces coups (`Game::graft`) sur l’étude ouverte avant le livre, à la position qui correspond. Les annotations d’un PDF vivent à part (`annotations/<empreinte du livre>.json`) : le fichier n’est jamais modifié.

## Les règles à tenir

- **Un fil, une connexion.** Aucune connexion SQLite n’est partagée. Chaque travail long porte un drapeau d’annulation et un numéro de génération ; une réponse périmée est jetée.
- **Une transaction ou rien.** Import, migration et fusion sont atomiques. Une migration sauvegarde d’abord la base.
- **Le PGN fait foi.** Les index se reconstruisent, le PGN non. Flèches et cercles sont des commentaires `[%cal …]` et `[%csl …]`.
- **Un moteur, une recherche à la fois.** On attend l’ancien `bestmove` avant d’envoyer la suite, et chaque ligne reçue est revérifiée coup par coup.
- **Rien d’extérieur n’est cru sur parole.** Tailles et SHA-256 des moteurs sont dans le catalogue, l’extraction refuse liens et chemins sortants, les mises à jour sont signées.
- **Une page à la fois.** Les listes lisent 200 lignes par curseur, sans `OFFSET`. Les pages rares de l’interface sont bâties à la première visite (`LazyPage`, `LazyDialog`).

## Les points à revoir

Du plus utile au moins pressé, mesuré sur le code de décembre 2026.

1. **`Controller` en fait trop.** 511 méthodes et 109 propriétés sur un seul objet, réparties dans une soixantaine de fichiers mais avec le même état. Le lecteur de livres, le jeu Lichess et le contenu sont déjà des objets à part ; les suivants à sortir sont les répertoires, l’entraînement et les profils. Un domaine à la fois, avec ses tests.
2. **`state()` est refait en entier à chaque coup.** Une seule table porte la position, la notation et l’entraînement. La découper en objets plus petits éviterait de réévaluer des liaisons sans rapport.
3. **`Main.qml` compte environ 2 500 lignes.** Les menus, la bibliothèque et l’analyse y sont encore ; les autres pages ont leur fichier.
4. **La dernière phase d’une mise à jour bloque la fenêtre.** La sauvegarde qui précède l’installation est synchrone et se sent sur une très grande base.
5. **`app` lie tout.** Changer un en-tête du cœur recompile presque tout le projet. Des interfaces plus étroites raccourciraient l’attente.

## Détails par sujet

### Positions et statistiques

La clé d’une position est faite des quatre premiers champs de la FEN. Des déclencheurs tiennent les compteurs dans la même transaction que les écritures ; la corbeille retire et rend les contributions. Les noms passent par FTS5, avec repli sur `LIKE`. L’index `games_facts` garde la fiche des parties sans leur PGN pour les tris et les bilans. `sqlite3_progress_handler` interrompt une requête en cours (`cancellation.h`).

### Répertoires

Un répertoire est un graphe : positions partagées entre transpositions, arêtes, journal de rappels. L’export développe chaque position une seule fois, ce qui borne les cycles. Voir [REPERTOIRES-IMPORTS](REPERTOIRES-IMPORTS.md).

### File d’analyses

Un résultat et l’avancement sont validés ensemble. Le cache est limité à 10 000 positions, la progression à 10 notifications par seconde. Voir [ANALYSIS-QUEUE](ANALYSIS-QUEUE.md).

### Explications des suites du bilan

`libs/core/explanation.*` rejoue une liste UCI sur une copie de l’échiquier. Les
coups sont recherchés parmi les coups légaux avant toute mutation ; une erreur
rejette la ligne entière. Le résultat contient des faits par demi-coup et un
compte matériel conventionnel, sans estimation de qualité ni motifs tactiques
supposés. L’API du cœur refuse plus de 128 demi-coups.

Les lignes du bilan conservent le coup joué, les variantes moteur avant/après,
la FEN de départ, la variante, le moteur, le budget et les profondeurs. Le dialogue
calcule les faits à la demande, uniquement lorsqu’il est visible ; il ne stocke
pas toutes les positions développées de tous les coups. Une ligne dépassant la
limite est tronquée explicitement dans cette vue.

`openReviewLine` réutilise `replaceGame` pour ouvrir une étude annotée dans un
nouvel onglet. Le bilan d’origine reste associé à son étude. La copie part de la
FEN et ne prétend pas reproduire les répétitions précédentes. Aucun schéma SQL
ne change ; la file d’analyses persistante reste indépendante du bilan immédiat.

### Formats écrits

`basewriter.h` est l’interface commune des écrivains SCID et ChessBase : on ajoute les parties une à une, `finish()` pose les index, et une partie que le format ne sait pas dire lève `Unwritable`. `video.*` code du H.264 sans dépendance.

### Construction et publication

La CI construit dans deux conteneurs Debian indépendants, sur Windows, macOS et Android. `scripts/publish-release.py` contrôle les fichiers avant publication ; les clés ne sont lues que par les étapes qui signent.

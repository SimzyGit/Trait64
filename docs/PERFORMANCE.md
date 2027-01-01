# Mesures de lecture et limites de qualification

## Ce que Trait64 prend à l'ordinateur — 31 décembre 2026

Fenêtre ouverte sur l'accueil, moteur arrêté, 4 cœurs, rendu logiciel :

| | 1.15.0 | 1.16.0 | 1.17.0 |
|---|---:|---:|---:|
| Mémoire propre | 109 à 112 Mo | 109 Mo | 107 à 110 Mo |
| Processeur au repos, sur 15 s | 0 ms | 0 ms | 0 ms |
| Processeur au lancement | 1,2 à 1,3 s | 1,1 à 1,2 s | 1,1 s |

Maia-3 ne coûte rien tant qu'il ne sert pas : 32 Mo à la première position regardée, puis 80 ms d'un cœur par
niveau de jeu, hors du fil de l'interface et abandonnés dès que la position change. La page Statistiques d'un
joueur de 20 000 parties se calcule en 0,46 s au lieu de 1,7 s, elle aussi hors de ce fil.

La mémoire n'a donc pas baissé d'une version à l'autre : le lecteur, le guide et les nouvelles pages en
demandaient une dizaine de Mo de plus, que des échiquiers plus légers ont rendus.

Le moteur est de loin le premier consommateur : il part de la moitié des cœurs et d'un seizième de la mémoire
(512 Mio au plus), au lieu de tous les cœurs sauf un et du quart. Une case d'échiquier est passée de treize
éléments à cinq.

Le processeur occupé par une analyse sans fenêtre, sur 4 cœurs : 2,93 cœurs avec trois fils (la valeur d'avant),
1,97 au réglage Équilibré. Les moteurs tournent en priorité basse : face à quatre programmes ordinaires qui
veulent chacun un cœur, Stockfish à trois fils leur laissait 57 % de leur vitesse ; en priorité basse ils la
gardent à peu près entière (médianes de cinq essais, sur une machine partagée dont la vitesse varie beaucoup).
Un import de 10 000 parties occupe 1,5 cœur, quel que soit le réglage : la lecture des parties va plus vite que leur écriture.

## Cinq millions de parties — 30 décembre 2026

Base fabriquée, 6,2 Go :

| Demande | 200 000 parties | 5 000 000 |
|---|---:|---:|
| Page de la bibliothèque | 6,0 ms | 7,5 ms |
| Page éloignée | 1,5 ms | 1,6 ms |
| Joueur, nom exact | 0,2 ms | 3,6 ms |
| Joueur, morceau de nom | 3,6 ms | 103 ms |
| Arbre d'ouvertures | 0,03 ms | 0,03 ms |
| Joueurs les plus présents | 30 ms | 865 ms |
| Trous d'un répertoire | 101 ms | 2,6 s |
| Classer toutes les ouvertures | 3,8 s | 222 s |

## Bibliothèque de 780 000 parties — 29 décembre 2026

6 Go, 72 000 joueurs, 31 millions de positions. Durée de chaque demande, avant et après les mesures
prises sur les tables (`Database::updateStatistics`, 0,04 s ici, faites en arrière-plan) :

| Demande | Avant | Après |
|---|---:|---:|
| Fiche d'un joueur | 3 984 ms | 34 ms |
| Statistiques d'un profil | 2 225 ms | 14 ms |
| Causes des défaites | 2 097 ms | < 1 ms |
| Progression par semaine | 1 149 ms | 1 ms |
| Arbre d'un adversaire, position de départ | 1 230 ms | < 30 ms |
| Tableau d'un tournoi | 560 ms | 168 ms |

Sur la même bibliothèque, le plus long gel de la fenêtre pendant les gestes courants (changer de page,
ouvrir les bases, chercher, trier, préparer, fusionner, sauvegarder, restaurer) est de 91 ms :
`desktop_tests --library-walk <dossier>`. Une sauvegarde prend 5 s ; une restauration 107 s, contre
286 s quand elle recoupait chaque index au lieu de la seule structure du fichier.

Le bilan d'une finale (0,4 à 0,5 s) se calcule hors de la fenêtre et se garde en mémoire. Les tris de
toute la bibliothèque (Elo, tournoi, résultat : 0,6 à 1 s) restent des parcours complets, en
arrière-plan et annulables : un index de plus par colonne ralentirait chaque import.

## Import dans une grosse base — 29 décembre 2026

36 535 parties réelles (diffusions Lichess, 4,4 Ko chacune) ajoutées à une base de 455 672 parties, 5 Go,
version Release, 3 lecteurs, disque SSD de la machine de développement :

| | Avant | Après |
|---|---:|---:|
| Durée | 83,0 s | 45,0 s |
| Débit | 440 parties/s | 812 parties/s |
| Écrit sur le disque | 22,9 Go | 5,4 Go |

Dans une base vide, 10 000 parties : 1 075 → 1 203 parties/s. L'écart vient de trois endroits :

- les positions, rangées par empreinte, tombaient partout dans l'index : chaque lot de 5 000 parties le
  réécrivait presque en entier. Elles attendent maintenant dans des tables à part et se versent triées
  (`libs/database/incoming.cpp`) ;
- l'index de recherche des noms (FTS5) se refermait à chaque partie ; il se remplit une fois par lot ;
- les lots comptent 20 000 parties : une coupure en fait relire autant au plus.

Les index obtenus sont identiques, ligne à ligne, à ceux d'un import partie par partie ; `storage_tests`
coupe aussi le rangement à chaque étape. Dans une base de 1,3 million de parties
(11 Go), 18 000 parties plus courtes : 464 → 537 parties/s depuis que les joueurs se comptent aussi par lot.

## Trois millions de parties — 30 décembre 2026

Bibliothèque de 23 Go (3 002 496 parties, fabriquées en répétant 7 819 parties réelles), 4 cœurs, 15 Go de
mémoire. Première demande, aucun résultat gardé :

| | Temps |
|---|---:|
| Page récente, tri par date | 2 ms |
| Position dans les 20 premiers coups ; plus loin | 0,3 à 50 ms ; 1 à 3 ms |
| Arbre d'ouvertures | moins de 1 ms |
| Finales de tours | 42 ms |
| Même structure de pions | 0,3 s |
| Positions semblables | 0,9 s |
| Tri par Elo ou par tournoi | 2,4 s |
| Fragment d'un nom de joueur | 3,4 s |
| Trajets des pièces | 3,7 s |
| Bilan des finales d'un joueur (20 000 parties) | 4,1 s |
| Doublons | 7 s |
| Placement de pièces jamais demandé | 1 min 30 à 2 min 13 |
| Requête CQL jamais demandée | 4 min 03 |

Les deux dernières rejouent toute la bibliothèque, en arrière-plan ; le résultat est gardé tant que la base
ne change pas. Le placement demandait plus de cinq minutes : les parties dont le texte ne nomme pas les cases
voulues ne sont plus rejouées, le paquet suivant se lit pendant que le précédent se rejoue, et lire un coup ne
recopie plus l'échiquier (2,85 → 2,24 s pour 15 638 parties, positions et notations identiques). La requête CQL
a été mesurée avant ces deux derniers gains.

## Chercher et trier dans 1,3 million de parties — 29 décembre 2026

Lire l'Elo ou la date d'une partie obligeait SQLite à relire sa ligne, PGN compris. L'index `games_facts`
(`libs/database/facts.cpp`) ne garde que ces fiches, rangées par numéro : 180 octets par partie. Même
bibliothèque de 11 Go, déjà en mémoire, 4 cœurs :

| | Avant | Après |
|---|---:|---:|
| Tri par Elo, tournoi, lieu, ronde, longueur | 1,5 à 1,6 s | 0,22 à 0,24 s |
| Finales de tours | 1,6 s | 0,25 s |
| Bilan de toute la bibliothèque | 2,9 s | 1,5 s |
| Positions semblables | 2,6 à 3,0 s | 0,8 à 1,1 s |
| Plans d'une structure | 0,39 à 0,45 s | 0,11 à 0,12 s |
| Dossier de la position de départ, la première fois | 4,5 s | 3,4 s |
| Même structure de pions | 0,03 s | 0,03 s |

Les positions semblables et les plans rejouent leurs parties sur plusieurs cœurs. La bibliothèque est
fabriquée en répétant 65 096 parties réelles, noms, dates et positions décalés.

## Faut-il un autre langage ? — 29 décembre 2026

Non. Pendant un import, 60 à 65 % du calcul se passe dans SQLite, déjà écrit en C ; la lecture des
parties en prend 17 %, répartis sur trois fils. Ce qui restait à gagner tenait à du travail fait deux
fois, pas au C++. Version Release, 10 000 parties réelles lues par un seul fil, empreinte finale
identique : 3,87 → 2,99 s de calcul (chaque coup n'est plus écrit deux fois, l'échiquier n'est plus
recopié). Le logiciel affiche sa première image en 0,53 s, sans carte graphique.

Écrire pendant un import de 8 000 parties, dans une base qui en contient 65 000 : au pire 0,72 s
d'attente, aucun refus. Avant, sur la même base, l'attente atteignait 6,6 s, au-delà des 5 s que le
logiciel tolère. Une écriture toutes les 1,5 s ramène l'import de 667 à 539 parties/s.

Essayé puis abandonné : compter les ouvertures une fois par lot. Gain de 9 % sur une base vide,
perte de 4 % sur une base de 65 000 parties.

## Import parallèle et lots de 5 000 — 22 décembre 2026

Version Release, 3 lecteurs, 10 000 parties réelles dans une base vide : **611 → 1 056 parties/s**.
Les parties sont préparées (positions, empreintes, index) par les lecteurs ; l'écriture seule
reste en série.

Sur une base qui contient déjà 96 000 parties, chaque lot réécrit presque toutes les pages
d'index (8,5 Go écrits pour 8 000 parties avec des lots de 1 000). Débit relevé par tranches de 4 s :

| Lot | Parties/s |
|---|---:|
| 1 000 | 386–459 |
| 4 000 | 575–851 |

Le lot de 5 000 retenu n'a pas été mesuré séparément sur cette base. En contrepartie, une coupure
fait reprendre au plus 5 000 parties. Au-delà de 116 000 parties, ces réglages ne sont pas mesurés.

Gel le plus long de la fenêtre sur 116 000 parties (`desktop_tests --library-walk <dossier>`) :
ouvrir toutes les bases 64 ms, chercher un joueur 53 ms, fusionner 71 ms, supprimer une base 64 ms.

## Importer 697 600 parties de Lichess — 1er janvier 2027

Quatre cœurs, quatre fils de lecture, machine au repos, base neuve, toutes les positions indexées.

| Mesure | Résultat |
|---|---:|
| Import complet | 1 011 s (17 min), 690 parties/s |
| Base obtenue | 5,2 Go |
| Contrôle d'intégrité | correct, 103 s |
| Première page de la bibliothèque | 1,6 ms |

Les positions d'une partie attendent désormais leur rangement sur une seule ligne, au lieu d'une
ligne par position. Sur les 60 000 premières parties du même fichier, l'import passe de 1 725 à
2 046 parties/s. Le reste du temps va surtout à l'écriture (43 %) et au rangement des positions (23 %).

## Qualifier à 5 et 10 millions de parties — protocole, 23 novembre 2026

**Mesuré jusqu'à 3 millions** (plus haut) ; 10 millions demanderaient environ 80 Go. La machine de
développement n'a pas le disque : 5 millions de vraies parties y prendraient environ 38 Go. À la
vitesse mesurée le 1er janvier 2027 (section précédente), elles demanderaient au moins deux heures,
et plus en réalité, car l'import ralentit à mesure que la base grossit. Le
protocole ci-dessous se lance sur la machine visée ; ses rapports JSON viennent compléter
cette page.

Construire les outils de mesure :

```bash
cmake -S . -B build-bench -G Ninja -DCMAKE_BUILD_TYPE=Release -DT64_BENCHMARKS=ON && cmake --build build-bench
```

Prendre un mois de la base ouverte de Lichess (CC0), assez gros pour 10 millions de parties,
et le décompresser :

```bash
zstd -d lichess_db_standard_rated_2016-06.pgn.zst -o corpus.pgn
```

Importer 5 puis 10 millions de parties, avec un lecteur concurrent mesuré pendant l'import,
puis la sauvegarde et sa restauration :

```bash
build-bench/pgn_benchmark --input corpus.pgn --database five.sqlite --threads 4 --limit 5000000 --probe-reads --backup --report import-5M.json
```

```bash
build-bench/pgn_benchmark --input corpus.pgn --database ten.sqlite --threads 4 --limit 10000000 --probe-reads --backup --report import-10M.json
```

Mesurer les recherches à froid sur chaque base (position exacte, matériel, structure de
pions, joueur, dossier de la position de départ) :

```bash
build-bench/search_probe ten.sqlite
```

Le dossier d'une position très jouée — la position de départ d'une telle base agrège toutes
ses parties — est gardé dans la bibliothèque depuis le schéma 16 : seule la première
ouverture coûte, les suivantes se relisent aussitôt tant qu'aucune partie ne change.

## Index allégé (schéma 12) — 12 novembre 2026

Corpus : parties de maîtres réelles (`mega2400` et `mega2600`, 79 demi-coups en moyenne,
1 217 564 parties en tout), Release GCC 13.3 / Qt 6.4.2, machine à **2 cœurs et 7 Go**,
deux lecteurs. `pgn_benchmark` : import par lots avec pause et reprise, puis empreinte
du fichier, contrôle d'intégrité et mesures de lecture. Les débits incluent tout cela.

| Parties | Index | Durée totale | Parties/s | Base | Par partie | Pic mémoire |
|---:|---|---:|---:|---:|---:|---:|
| 10 000 | ancien (schéma 11) | 76 s | 131 | 217 Mo | 21,7 Ko | 18 Mo |
| 10 000 | allégé | 24 s | 409 | 73 Mo | 7,3 Ko | 18 Mo |
| 100 000 | allégé | 330 s | 303 | 697 Mo | 7,0 Ko | 803 Mo |
| 500 000 | allégé | 2 309 s | 217 | 3 604 Mo | 7,2 Ko | 1 170 Mo |
| 1 000 000 | allégé | 5 109 s (85 min) | 196 | 7 505 Mo | 7,5 Ko | 1 165 Mo |

Sur les 10 000 parties, les PGN normalisés, les empreintes de doublons et les positions
des 40 premiers demi-coups sont **identiques** à ceux de l'ancien index, ligne à ligne. Le pic mémoire vient du cache de pages prêté à l'import
(un huitième de la mémoire, 64 Mo à 1 Go) ; il est rendu à la fin.

Lectures sur la base de 500 000 parties, première exécution, cache de fichiers chaud (`search_probe`) :

| Recherche | Temps |
|---|---:|
| Page des 200 parties récentes | 2 ms |
| Position exacte au 15ᵉ coup (indexée) | 1 ms |
| Position exacte au 30ᵉ coup, puis la dernière de la partie (rejouées) | 1 ms |
| Arbre d'ouvertures, position de départ ou 4ᵉ coup | < 1 ms |
| Même structure de pions qu'au 30ᵉ coup | 66–80 ms |
| Matériel d'une finale de tours | 17 ms |
| Matériel de la position finale d'une partie | 100 ms |
| Fragment de nom de joueur | 15–19 ms |
| Liste des joueurs | 9–11 ms |
| Dossier d'une position du 4ᵉ coup | 23–26 ms |
| Position exacte au 4ᵉ coup (des dizaines de milliers de parties) | 1,3–1,7 s |
| Recherche des doublons | 1,7–1,8 s |
| Dossier de la position de départ | 2,2–2,7 s |

Sur la base d'**un million** de parties (deux passes, la première avec un cache de fichiers froid) :

| Recherche | Temps |
|---|---:|
| Page des 200 parties récentes | 3 ms |
| Position exacte au 15ᵉ ou au 30ᵉ coup | 1 ms |
| Dernière position d'une partie (rejouée) | 98–144 ms |
| Arbre d'ouvertures | < 1 ms |
| Position exacte au 4ᵉ coup | 101–247 ms |
| Même structure de pions qu'au 30ᵉ coup | 239–320 ms |
| Matériel (finale de tours, position finale) | 22–38 ms |
| Fragment de nom de joueur | 41–56 ms |
| Liste des joueurs | 14–76 ms |
| Dossier d'une position du 4ᵉ coup | 113 ms |
| Recherche des doublons | 3,2 s |
| Dossier de la position de départ | 6–17 s |

Réouverture de la base : 2 ms. Contrôle d'intégrité complet : 6 min 22 s.

**Limites.** Le débit baisse avec la taille (303 → 217 → 196 parties/s de 100 000 à un
million) : les index rangés par clé de position sont écrits partout à la fois. Le dossier
d'une position jouée dans presque toutes les parties agrège un million de lignes — 3 s
une fois les pages en mémoire, bien plus à froid ; un index couvrant sur `games` a été
essayé et n'y change rien (2,9 s), le temps est dans l'agrégat lui-même. La machine de
mesure n'a ni le corpus (1,2 million de parties) ni le disque pour 2, 5 et 10 millions :
ces paliers ne sont pas mesurés.

## Import réel : deux optimisations ciblées — 23 octobre 2026

Trois exécutions successives sur les mêmes **10 000 parties / 661 314 positions**
Lichess de janvier 2013 (CC0), Release GCC 13.3 / Qt 6.4.2. Quatre lecteurs,
transactions de 250, pause/fermeture/reprise à 5 000. Même outil de mesure dans
les trois exécutables ; seule l'implémentation de `database.cpp` change.

| Code mesuré | Import complet | Pic RSS du processus | SQLite et journaux |
|---|---:|---:|---:|
| Avant les deux corrections (`06a4321`) | 93,114 s | 18 788 Kio | 371 650 560 octets |
| Index des empreintes (`69250f0`) | 57,649 s | 18 684 Kio | 371 662 848 octets |
| Index + matériel (`e21e8d3`) | 42,498 s | 18 304 Kio | 371 658 752 octets |

Temps réduit de **54,4 %** dans cet essai (26,3 % supplémentaires par rapport
au seul dédoublonnage). Hôte partagé, une mesure par variante, caches du système
non purgés ; pas d'intervalle de confiance ni de promesse de débit sur Voyager.
Les tailles peuvent différer légèrement : UUID et dates d'import sont propres
à chaque exécution. L'intégrité, les sauvegardes et les restaurations passent.
La sauvegarde du dernier état prend 3,090 s ; la restauration avec ouverture et
contrôle prend 3,525 s. Le parsing et SHA-256 canonique prennent 11,063 s avec
un lecteur, 3,345 s avec quatre, avec mêmes parties/positions et empreinte.

La première correction contraint la recherche de doublons à l'index `games_digest`
existant : sans statistiques ANALYZE, SQLite parcourait parfois toutes les
parties actives à chaque insertion. La seconde évite la compilation répétée
d'une expression régulière pour chaque position ; un filtrage des lettres FEN
suivi du même tri conserve exactement la clé matérielle historique. Les deux
corrections conservent le schéma 7 et les protections transactionnelles.

Les corrections sont intégrées à **dev.55**. Le palier CLI de 100 000 est mesuré
ci-dessous ; la réactivité Qt est qualifiée séparément. Aucun résultat à
500 000/1/2/5/10 millions ni sur le PC Voyager n'est revendiqué.

Rapports : [benchmarks/2026-10-23](notes/VALIDATION.md).
Protocole : [REPRODUCE.md](notes/VALIDATION.md).

## 100 000 parties réelles — hôte local, 24 octobre 2026

Même fichier source : 100 000 parties / 6 817 385 positions, quatre lecteurs,
pause à 50 000, réouverture/reprise et une lecture concurrente suivie d'une attente de 100 ms avant la suivante.
Ce protocole et la charge de l'hôte partagé diffèrent de la comparaison de 10k
ci-dessus : ne pas transformer leur rapport en facteur de ralentissement ou
d'accélération du code. Une observation, caches non purgés, SQLite 3.45.1,
Qt 6.4.2, Release GCC 13.3 ; aucune compilation locale simultanée.

| Opération | Résultat observé |
|---|---:|
| Import avec tous les index, vérifications et reprise | 1 250,857 s (20 min 51 s) |
| Réouverture SQLite, après import | 2,785 ms |
| Contrôle d'intégrité de l'original | 110,028 s ; OK |
| Sauvegarde complète | 36,032 s ; copie vérifiée ensuite |
| Restauration, ouverture et contrôle | 228,293 s ; OK |
| Pic RSS du processus d'import | 18 352 Kio |
| Base et journaux | 3 836 055 552 octets |

La RSS ne comprend pas le cache de fichiers du noyau. L'import s'arrête
volontairement en pause à 100 000 sur les 121 332 parties du fichier. Aucune
partie n'est dupliquée pour atteindre le volume.

Lectures finales, cinq échantillons avec cache non purgé :

| Lecture | Médiane | Maximum |
|---|---:|---:|
| Première page de 200 parties | 1,768 ms | 2,231 ms |
| Page suivante par curseur | 2,378 ms | 3,630 ms |
| Joueur exact | 1,453 ms | 4,489 ms |
| Fragment de joueur | 2,411 ms | 6,274 ms |
| Chargement d'une partie | 2,549 ms | 2,953 ms |
| Position finale d'une partie | 18,269 ms | 45,731 ms |
| Arbre depuis le départ | 0,142 ms | 0,198 ms |

Pendant l'import, **11 045 lectures** donnent une médiane de **3,014 ms**, un
p95 de **12,506 ms** et un maximum de **4 031,415 ms**. Cette longue attente
reste à caractériser avec des traces horodatées et des répétitions contrôlées ;
elle ne doit pas être masquée par la médiane. Ce n'est pas une mesure de Qt.
Les filtres peu sélectifs, matériaux fréquents, pages éloignées et combinaisons
complexes ne sont pas couverts exhaustivement par ces lectures.

Rapport complet : [material-100k.json](notes/VALIDATION.md).
Les valeurs ont été récupérées depuis la sortie complète observée avant la
réinitialisation du dossier temporaire, puis enregistrées dans Git ; provenance
et limites : [recovery-provenance.json](notes/VALIDATION.md).

## Qualification GitHub terminée — 25 octobre 2026

[Résultats, JSON bruts et protocole](notes/VALIDATION.md).
Code produit dev.55 (`550f28f`), sonde instrumentée `67f49ee`.
**Deux runners différents** pour Qt et le stockage, chacun avec deux CPU logiques ;
une mesure par scénario, caches non purgés. Ne pas comparer ces temps entre eux
ou avec l'hôte local pour en déduire un gain du code.

| Mesure | Résultat |
|---|---:|
| Qt : import réel de 100 000 parties | 1 842,604 s (30 min 42 s) |
| Qt : intervalle du timer de 10 ms, médiane / p95 / maximum | 10,106 / 10,786 / 32,742 ms |
| Qt : changements Accueil/Analyse / avertissements QML | 1 842 réussis / 0 |
| Qt : pic RSS du processus entier | 125 400 Kio |
| CLI : 100k avec pause/reprise à 50k | 2 224,097 s (37 min 4 s) |
| CLI : 21 961 lectures concurrentes, médiane / p95 / maximum | 1,068 / 1,487 / 7,506 ms |
| CLI : intégrité / sauvegarde / restauration contrôlée | 37,774 / 98,014 / 92,731 s ; OK |
| CLI : pic RSS du processus entier | 22 736 Kio |
| Réindexation complète de 10 000 parties | 49,642 s ; intégrité OK |

Qt utilise un rendu logiciel sans écran. Le timer mesure des intervalles entre
événements, pas la latence d'un clic ni la cadence d'images. Le démarrage sur
bibliothèque vide prend 729,219 ms ; l'ouverture complète de l'application sur
100k n'est pas mesurée. La garde de la sonde a été portée de 30 à 90 minutes et
le rapport est émis avant les assertions ; la cible est atteinte sans expiration.

Les 100 000 PGN de l'original, de la sauvegarde et de la restauration ont tous
l'empreinte canonique attendue, avec 6 817 385 lignes dans chacune des deux tables
de positions. Il ne s'agit pas d'une comparaison de chaque octet des index.
Original fermé : 3 836 047 360 octets ; copies compactées par sauvegarde :
3 530 797 056 octets chacune.

Le profil `dbstat` attribue **93,82 % des pages** aux positions, ouvertures et
index associés. Réduire ce coût exige de préserver les recherches exactes,
variantes, agrégats et clés historiques ; un changement du schéma nécessitera
une migration 8 sauvegardée. Les paliers 500k et plusieurs millions ne sont
toujours pas qualifiés.

Le pic SQL local de 4,031 s n'a pas été reproduit sur ce runner différent.
Sa cause reste inconnue ; les nouvelles valeurs ne remplacent pas l'ancienne
observation. Aucun essai matériel Voyager n'est revendiqué.

## Vérification manuelle d'intégrité — dev.57

La durée locale de 110,028 s a conduit à retirer le contrôle manuel du fil UI.
La [PR #12](https://github.com/SimzyGit/Trait64/pull/12)
utilise un worker et une connexion dédiée, avec annulation SQLite, état visible
et fermeture attendue. Les tests d'interruption et de relance réentrante passent
localement et en CI. Ce correctif ne constitue pas une nouvelle mesure 100k.
La sauvegarde manuelle et le contrôle préalable à l'ouverture restent synchrones.
Voir [ASYNC-INTEGRITY.md](notes/ASYNC-INTEGRITY.md).

## Mesures historiques conservées

Mesure du 10 octobre 2026 sur l’environnement de développement Linux x86_64 partagé, GCC 13.3 et Qt 6.4.2, compilation **Debug**. 11 lectures consécutives par opération, médiane et maximum observé ; la médiane représente surtout les lectures avec cache chaud.

Le générateur prépare **1 000 000 lignes de métadonnées synthétiques et 1 000 000 arêtes d’ouverture** avec les mêmes index, FTS5 et déclencheurs que l’application. Il ne charge pas toutes les positions de longues parties et ne mesure pas le parseur/importateur PGN. Ce résultat n’est donc **pas une certification de gestion de millions de parties complètes**.

| Opération via l’API Database | Médiane (ms) | Maximum (ms) |
|---|---:|---:|
| Première page, 1 000 lignes | 8.392 | 9.906 |
| Recherche de fragment, 100 résultats | 17.404 | 19.100 |
| Joueur exact, 100 résultats | 0.880 | 1.135 |
| Compteurs de bibliothèque | 0.074 | 0.275 |
| Arbre depuis la position initiale | 0.026 | 0.058 |
| Classement des 1 000 joueurs les plus présents | 4.073 | 4.733 |

Préparation du jeu synthétique : 119.8 s. Base après checkpoint : 1,020,379,136 octets. Ces nombres dépendent du matériel et ne prédisent pas la performance sur le PC utilisateur.

Le test a mis en évidence une sélection d’index défavorable aux filtres de joueur et aux recherches FTS suivies d’un tri. L’ajout d’index joueur/date de modification et le parcours guidé par FTS ont réduit, sur le même jeu, la médiane du joueur exact d’environ 283 ms à 0,88 ms, et celle du fragment de 145 ms à 17,4 ms. C’est une comparaison entre deux implémentations intermédiaires de 0.3, pas un benchmark des logiciels concurrents.

À qualifier ensuite : PGN réels, variantes, index de toutes les positions, import annulé/repris, migration et sauvegarde de grosses bases, recherche de positions communes/rares, tris globaux et pages très éloignées. Depuis le 12 octobre, la recherche s’exécute dans un worker avec annulation SQLite et pagination par curseur (200 lignes dans l’interface). La liste reste une QVariantList bornée ; les exports, certains profils statistiques et les migrations peuvent encore bloquer l’interface. Les mesures historiques ci-dessus portent sur le schéma 3, pas sur ces nouveaux scénarios.

Reproduction : voir [TESTING.md](TESTING.md). Données brutes : [performance-2026-10-10.json](notes/VALIDATION.md).


## Pages éloignées — 13 octobre 2026, schéma 4

Même générateur, **1 000 000 métadonnées synthétiques et une arête par partie**, toutes avec la même date de modification, afin d’exercer le cas de nombreuses égalités. Lecture de 200 résultats après les 900 000 premiers ; 11 lectures par opération, compilation Debug, GCC 13.3, Qt 6.4.2, SQLite 3.45.1, environnement Linux x86_64 partagé.

| Parcours mesuré | Médiane (ms) | Maximum (ms) |
|---|---:|---:|
| Curseur corrigé, deux plages bornées | 2.475 | 2.980 |
| OFFSET 900000, mêmes 200 lignes | 52.590 | 56.298 |
| Première page historique, 1 000 lignes | 11.469 | 11.940 |
| Recherche exacte de joueur | 1.212 | 1.513 |
| Fragment FTS | 17.450 | 18.882 |

Le test compare aussi le contenu exact des deux pages. Le premier prototype de curseur par comparaison `(updated,id)` était **plus lent** : médiane 121.698 ms dans la mesure du 12 octobre, contre 53.251 ms pour OFFSET. L’examen du plan montrait une recherche d’index limitée à `updated`. La correction sépare les identifiants restants de la même date et les dates antérieures, borne chaque branche et fusionne les résultats triés. Elle utilise `updated` et `id` sans parcourir toutes les égalités précédentes. Ces résultats ne constituent pas une comparaison avec d’autres logiciels ni une garantie pour chaque tri/filtre ou corpus.

Base synthétique après checkpoint : 1 097 678 848 octets ; préparation : 128.108 s. Pic RSS du **processus de benchmark**, mesuré par `getrusage(RUSAGE_CHILDREN)` depuis Python : 14 300 Kio ; ce n’est ni la RAM de l’application graphique ni une mesure d’import PGN. Temps du processus complet : 129.227 s.

Données brutes : [avant correction](notes/VALIDATION.md), [après correction](notes/VALIDATION.md). La commande `./build/database_benchmark 1000000` inclut les deux parcours. Les tests de non-régression vérifient aussi les passages entre groupes de dates, les valeurs absentes et les cinq tris.

Les essais sur 1, 2, 5 et 10 millions de **parties PGN réelles avec toutes leurs positions et variantes** ne sont pas encore réalisés. Les tris globaux et filtres peu sélectifs restent à mesurer : le worker évite de bloquer l’interface, sans rendre automatiquement toute requête rapide.

## Import reprenable (13 octobre 2026)

Le nouveau mode conserve un lot de 250 parties par transaction et un curseur en octets dans la même transaction. Avec un seul lecteur, la mémoire ne contient qu’une partie parsée à la fois (limite de 64 Mio par enregistrement PGN) et un tampon SHA-256 de 1 Mio. Une reprise relit le fichier complet pour vérifier son empreinte, puis rejoint directement le point de parsing conservé. Le débit et le temps restant affichés concernent la lecture et l’indexation après cette vérification ; ils restent des estimations observées pendant la session.

Les tests fonctionnels vérifient la reprise après arrêt du processus ; ils ne constituent pas un benchmark de 1/2/5/10 millions de PGN réels. Ces mesures, la parallélisation du parsing et la réduction du coût d’indexation restent à qualifier.

Les répertoires et leurs fichiers PGN sont bornés (16 Mio/200 parties par import dans l’éditeur). Leur import, export, agrégation de rappels et détection de lacunes restent synchrones : une très grande préparation peut encore bloquer brièvement l’éditeur. Le calcul filtré des statistiques de préparation est asynchrone et annulable, avec l’index de positions existant ; les combinaisons sur des corpus réels de plusieurs millions ne sont pas encore mesurées.

## Import parallèle et protocole sur un vrai PGN — 15 octobre 2026

Le dialogue d'import permet désormais de choisir de 1 à 8 lecteurs (2 par défaut).
Le cadrage des enregistrements reste séquentiel ; seul leur parsing est parallèle.
La restitution se fait dans l'ordre du fichier sur le thread appelant. SQLite
conserve un seul écrivain et les mêmes transactions/points de reprise. La file
est bornée à deux enregistrements par lecteur et 32 Mio de texte brut en attente,
à l'exception d'un enregistrement isolé de 64 Mio maximum. La mémoire des arbres
parsés s'ajoute à ces octets : 32 Mio n'est pas une limite de RAM du processus.

Le benchmark optionnel accepte un PGN local réel et mesure parsing, import,
reprise, recherches et sauvegarde. Les sorties doivent être de nouveaux fichiers.
Il refuse les collisions entre rapport, base, journaux SQLite et sauvegarde,
y compris via un alias de dossier. Le corpus et les bases volumineuses ne sont
pas ajoutés au dépôt GitHub.

```sh
cmake -S . -B build-perf -G Ninja -DCMAKE_BUILD_TYPE=Release -DT64_BENCHMARKS=ON
cmake --build build-perf --target pgn_benchmark --parallel 1
./build-perf/pgn_benchmark --input /chemin/corpus.pgn --threads 1 --limit 10000 --report /chemin/parse-1.json
./build-perf/pgn_benchmark --input /chemin/corpus.pgn --threads 4 --limit 10000 --report /chemin/parse-4.json
./build-perf/pgn_benchmark --input /chemin/corpus.pgn --threads 4 --limit 10000 --pause-at 5000 --database /chemin/nouvelle-base.sqlite --backup --report /chemin/import.json
```

La comparaison du parsing exige un même nombre de parties/positions et la même
empreinte du PGN réexporté. Une mesure sur 10 000 parties ne qualifie pas les
objectifs de 1, 2, 5 et 10 millions de parties complètes.

Mesure réelle : premières **10 000 parties / 661 314 positions** du corpus
[Lichess janvier 2013](https://database.lichess.org/standard/lichess_db_standard_rated_2013-01.pgn.zst),
sous [CC0](https://database.lichess.org/), sur l'hôte Linux partagé, GCC 13.3,
Qt 6.4.2, compilation Release. PGN de 92 811 021 octets ; empreintes et rapports
bruts dans [performance-pgn-2026-10-15.json](notes/VALIDATION.md).
L'identifiant embarqué `0.3.0-dev.1` est celui de la configuration locale de
mesure ; ce n'est pas une nouvelle version distribuée.

| Opération | Temps | Pic RSS du processus |
|---|---:|---:|
| Parsing, réexport et SHA-256 canonique — 1 lecteur | 10,126 s | 9 008 Kio |
| Parsing, réexport et SHA-256 canonique — 4 lecteurs | 3,637 s | 9 316 Kio |
| Import avec index, pause à 5 000, fermeture/réouverture et reprise à 10 000 | 72,462 s | 18 452 Kio |

Les deux sorties de parsing ont exactement la même empreinte canonique.
L'import s'arrête volontairement en pause à la limite de 10 000 ; le reste du
corpus n'est pas importé dans cet essai. La base avec journaux occupe
371 634 176 octets. Contrôle d'intégrité réussi ; sauvegarde effectuée en 0,809 s
puis rouverte et vérifiée. Les lectures chaudes mesurées sur cinq passages ont
des médianes de 0,700 ms (première page de 200), 0,992 ms (page suivante),
0,899 ms (joueur exact) et 0,091 ms (arbre depuis la position initiale).
Ce sont des observations ponctuelles sur cet hôte/corpus, pas une garantie de
débit sur Voyager ni une comparaison avec d'autres logiciels.

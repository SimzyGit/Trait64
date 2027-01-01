<div align="center">

<img src="assets/trait64.svg" alt="" width="104" height="104">

# Trait64

**Votre base de parties, votre analyse, votre progression — sur votre machine.**

Un logiciel d’échecs libre pour Linux, Windows, macOS et Android, dans l’esprit de ChessBase et de SCID :<br>
bases de parties, analyse Stockfish, préparation d’ouvertures et entraînement.<br>
Sans compte, sans cloud, sans publicité, sans télémétrie.

[![Version](https://img.shields.io/github/v/release/SimzyGit/Trait64?include_prereleases&label=version)](https://github.com/SimzyGit/Trait64/releases)
[![Téléchargements](https://img.shields.io/github/downloads/SimzyGit/Trait64/total?label=t%C3%A9l%C3%A9chargements)](https://github.com/SimzyGit/Trait64/releases)
[![License: AGPL-3.0-or-later](https://img.shields.io/badge/licence-AGPL--3.0--or--later-blue.svg)](LICENSE)
![Linux · Windows · macOS · Android](https://img.shields.io/badge/plateformes-Linux%20%C2%B7%20Windows%20%C2%B7%20macOS%20%C2%B7%20Android-2f66ad.svg)
[![Intégration continue](https://github.com/SimzyGit/Trait64/actions/workflows/linux.yml/badge.svg?event=workflow_dispatch)](https://github.com/SimzyGit/Trait64/actions/workflows/linux.yml)

[**Télécharger**](#télécharger) · [Captures](#en-images) · [Comparatif](#trait64-face-aux-autres) · [Fonctions](#ce-que-fait-trait64) · [FAQ](#questions-fréquentes)

[English](README.md) · **Français**

</div>

![Trait64 au travail : une partie de la bibliothèque, rejouée avec Stockfish et l’arbre d’ouvertures](docs/screenshots/tour-fr.gif)

<p align="center"><sub>Leko – Carlsen, Tata Steel 2013, analysée par Stockfish ; l’arbre tire ses statistiques des 7 819 parties de la bibliothèque.</sub></p>

## En bref

|  |  |
| --- | --- |
| 🗂️ **Une vraie base de parties** | Import PGN de centaines de milliers de parties, reprenable s’il est interrompu ; trier plus d’un million de parties prend une fraction de seconde. Lit directement les bases **ChessBase** (`.cbh`, `.2cbh` de ChessBase 18, archives `.cbv` et `.cbz`) et **SCID** (`.si3`, `.si4`, `.si5`), et sait en écrire. Les tournois retransmis, TWIC et la base élite de Lichess se téléchargent d’un clic. |
| 🔍 **Une recherche de pro** | Joueur, ouverture, Elo, date, position exacte, structure de pions, manœuvre d’une pièce, finale atteinte, requêtes CQL. |
| 📈 **L’analyse expliquée** | Stockfish ou tout moteur UCI, plusieurs lignes, probabilités gain/nulle/perte. Le bilan de partie donne votre précision par phase et explique chaque faute. |
| 🧠 **Ce qu’un humain jouerait** | **Maia-3** est intégré et marche sans connexion : il prédit le coup d’un vrai joueur, de 600 à 2600. Jouez contre lui, ou voyez à côté de Stockfish ce que choisissent les joueurs de votre niveau, si la position est difficile et qui la gagne d’ordinaire. |
| 🎯 **Votre préparation, vérifiée** | Vos répertoires et vos parties sont au même endroit : Trait64 vous montre où vous quittez votre préparation, et ce que ça vous coûte. Avant une partie, une fiche d’une page résume l’adversaire et votre plan, jusqu’aux structures de pions à viser contre lui. |
| 📊 **Vos parties, comprises** | Statistiques par période, cadence, couleur et force de l’adversaire, vos pires ouvertures avec un bouton pour les travailler, la façon dont vos parties finissent et la carte du monde de vos adversaires. |
| 🏋️ **Un entraînement qui vous suit** | Une séance de 20 minutes prête chaque jour, seize structures de pions au choix, visualisation, conversion d’un avantage. Vos parties Lichess et Chess.com sont relues, et vos propres fautes reviennent juste avant d’être oubliées, jusqu’à être acquises. Dix mille puzzles inclus. |
| 📚 **Vos livres à côté de l’échiquier** | Votre dossier de PDF et d’EPUB, rangé comme vos études : un clic sur un diagramme le pose sur l’échiquier, un clic sur les coups les joue. On surligne et on annote sans toucher au fichier. Et 50 parties commentées par Capablanca et Tarrasch, 36 finales à jouer. |
| 🧑‍🏫 **Un mode entraîneur** | Transformez une étude en exercice : une question, des indices, des points, des erreurs expliquées. Exportez-le en page web pour vos élèves. |
| 📱 **Dans la poche aussi** | L’application Android a sa propre interface : jouer, analyser, réviser, ouvrir un PGN reçu d’un ami. Visite guidée au premier lancement, tablette et mode paysage compris. |
| 🤝 **À plusieurs** | La même étude chez vous et chez un ami, un élève ou votre entraîneur, par Internet, sans compte et chiffrée de bout en bout. |
| ♞ **Jouer sur Lichess** | Cherchez un adversaire ou défiez un ami avec votre compte, sans quitter Trait64. Le moteur reste coupé pendant la partie, qui s’ouvre ensuite dans l’analyse. |
| 🎲 **De quoi s’amuser** | Huit adversaires du débutant au maître avec un coach qui prévient des gaffes, mats types, « quelle ouverture ? », « devinez l’Elo », défis de l’échiquier et partie du jour. Un mode enfant lit les leçons à voix haute. |
| 🔒 **Vos données restent chez vous** | Une base SQLite dans votre dossier, des sauvegardes automatiques, du PGN en entrée comme en sortie. Rien ne part sur Internet sans que vous le demandiez. |

## En images

### À vous de choisir

Trois présentations toutes faites, un thème clair et un thème sombre, ou votre propre disposition des barres et des panneaux. On en change quand on veut dans les paramètres : vos parties ne bougent pas.

<table>
<tr>
<td width="50%"><img src="docs/screenshots/analysis.png" alt="Présentation Trait64"><br><b>Trait64</b> — barre latérale repliable, et en haut les commandes de la page ouverte.</td>
<td width="50%"><img src="docs/screenshots/croissant.png" alt="Présentation En Croissant"><br><b>En Croissant</b> — barre latérale à gauche et barre de menus classique.</td>
</tr>
<tr>
<td width="50%"><img src="docs/screenshots/chessbase.png" alt="Présentation ChessBase"><br><b>ChessBase</b> — ruban de commandes et fenêtres en onglets.</td>
<td width="50%"><img src="docs/screenshots/analysis-dark.png" alt="Thème sombre"><br><b>Thème sombre</b> — avec n’importe laquelle des trois, pour les longues soirées d’analyse.</td>
</tr>
</table>

### Page par page

<table>
<tr>
<td width="50%"><img src="docs/screenshots/humans.png" alt="Humains"><br><b>Humains</b> — ce que jouent ici les joueurs de votre niveau, à côté du moteur.</td>
<td width="50%"><img src="docs/screenshots/statistics.png" alt="Vos statistiques"><br><b>Vos statistiques</b> — classement par cadence, filtres, ouvertures à travailler.</td>
</tr>
<tr>
<td width="50%"><img src="docs/screenshots/library.png" alt="Bibliothèque de parties"><br><b>Bibliothèque</b> — 7 819 parties, triées et filtrées à la volée.</td>
<td width="50%"><img src="docs/screenshots/openings.png" alt="Explorateur d’ouvertures"><br><b>Ouvertures</b> — chaque suite jouée dans votre base, avec ses scores.</td>
</tr>
<tr>
<td><img src="docs/screenshots/charts.png" alt="Graphiques de la bibliothèque"><br><b>Statistiques</b> — résultats, années et niveau de la sélection.</td>
<td><img src="docs/screenshots/players.png" alt="Joueurs de la bibliothèque"><br><b>Joueurs</b> — une fiche par joueur : scores, ouvertures, adversaires.</td>
</tr>
<tr>
<td><img src="docs/screenshots/appearance.png" alt="Apparence"><br><b>Apparence</b> — jeux de pièces, une vingtaine de plateaux, vos propres pièces SVG.</td>
<td><img src="docs/screenshots/palette.png" alt="Palette de commandes"><br><b>Ctrl K</b> — toutes les commandes au clavier.</td>
</tr>
<tr>
<td><img src="docs/screenshots/formations.png" alt="Structures de pions"><br><b>Structures de pions</b> — les plans, les parties modèles, et vous jouez avec ou contre.</td>
<td><img src="docs/screenshots/performances.png" alt="Performances FIDE"><br><b>Performances FIDE</b> — par période, par tournoi et par couleur, avec la marge d’erreur.</td>
</tr>
</table>

### Sur le téléphone

<table>
<tr>
<td width="25%"><img src="docs/screenshots/phone-home.png" alt="Accueil"><br><b>Accueil</b></td>
<td width="25%"><img src="docs/screenshots/phone-play.png" alt="Jouer"><br><b>Jouer</b></td>
<td width="25%"><img src="docs/screenshots/phone-board.png" alt="Échiquier"><br><b>Échiquier</b></td>
<td width="25%"><img src="docs/screenshots/phone-train.png" alt="S’entraîner"><br><b>S’entraîner</b></td>
</tr>
</table>

## Trait64 face aux autres

|  | **Trait64** | ChessBase 18 | Scid vs. PC | En Croissant | Lichess (site) |
| --- | :---: | :---: | :---: | :---: | :---: |
| Libre et gratuit | ✅ AGPL | ❌ payant | ✅ | ✅ | ✅ |
| Linux · Windows · macOS | ✅ ✅ ✅ | ❌ ✅ ❌ | ✅ ✅ ✅ | ✅ ✅ ✅ | navigateur |
| Fonctionne hors ligne, sans compte | ✅ | ✅ | ✅ | ✅ | ❌ |
| Lit les bases ChessBase (`.cbh`, `.2cbh`, `.cbv`) | ✅ | ✅ | ❌ | ❌ | ❌ |
| Lit les bases SCID (`.si3`, `.si4`, `.si5`) | ✅ | ❌ | ✅ | ❌ | ❌ |
| Écrit ces deux formats | ✅ `.cbh` · `.si4` | ◐ le sien | ◐ le sien | ❌ | ❌ |
| Recherche par position, structure, manœuvre | ✅ | ✅ | ✅ | ◐ | ◐ |
| Moteurs UCI locaux, plusieurs lignes | ✅ | ✅ | ✅ | ✅ | ◐ dans le navigateur |
| Bilan de partie avec précision par phase | ✅ | ✅ | ◐ | ✅ | ✅ |
| Écart entre votre répertoire et vos parties | ✅ | ❌ | ❌ | ❌ | ❌ |
| Synchronisation Lichess et Chess.com | ✅ | ✅ | ◐ | ✅ | ◐ Lichess seul |
| Questions d’entraînement dans les études | ✅ | ✅ | ❌ | ❌ | ◐ |
| Puzzles et répétition espacée | ✅ | ✅ | ◐ | ✅ | ✅ |
| Tournois entre moteurs (Elo, LOS) | ✅ | ✅ | ✅ | ❌ | ❌ |

✅ oui · ◐ en partie ou autrement · ❌ non. ChessBase reste plus riche pour la recherche professionnelle et son écosystème de données ; Scid vs. PC a des années d’outils spécialisés derrière lui. Le détail, avec les sources et une vingtaine d’autres outils, est dans le [comparatif complet](docs/COMPARISON.md).

## Télécharger

**Linux** — une seule commande, aucune compilation, aucun mot de passe :

```bash
curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash
```

Elle prend la dernière version, vérifie son empreinte SHA-256 et ajoute Trait64 au menu des applications. Les mises à jour se font ensuite depuis le logiciel (**Aide → Mises à jour**). Pour désinstaller : la même commande suivie de `-s -- --uninstall`.

Ou bien, depuis la [page des versions](https://github.com/SimzyGit/Trait64/releases) :

| Votre système | Fichier | Installation |
| --- | --- | --- |
| Windows 10 ou 11 (64 bits) | `Trait64-…-windows-x86_64.zip` | décompressez, lancez `trait64.exe` |
| Windows 11 (ARM) | `Trait64-…-windows-arm64.zip` | décompressez, lancez `trait64.exe` |
| macOS (puce Apple) | `Trait64-…-macos-arm64.dmg` | ouvrez l’image, glissez dans Applications |
| macOS (puce Intel) | `Trait64-…-macos-x86_64.dmg` | ouvrez l’image, glissez dans Applications |
| Debian 12 · 13 | `trait64_…_debianXX_amd64.deb` | `sudo apt install ./fichier.deb` |
| Android (64 bits) | `Trait64-…-android-arm64.apk` | ouvrez le fichier, autorisez l’installation |
| Autre Linux 64 bits | `Trait64-…-linux-x86_64.AppImage` | rendez exécutable, puis ouvrez |
| Linux ARM (Raspberry Pi 64 bits…) | `Trait64-…-linux-aarch64.AppImage` ou `trait64_…_arm64.deb` | comme ci-dessus |

Avec un gestionnaire de paquets :

| | |
| --- | --- |
| Homebrew (macOS) | `brew tap simzygit/trait64 https://github.com/SimzyGit/Trait64`, puis `brew install --cask trait64` |
| AUR (Arch, Manjaro) · winget (Windows) | recettes prêtes dans [`packaging`](packaging), pas encore déposées |

Les mises à jour sont signées et vérifiées par le logiciel. Les paquets n’ont en revanche pas de certificat Microsoft ni Apple : au premier lancement, Windows (SmartScreen) et macOS (Gatekeeper) demandent une confirmation. Sur macOS, faites clic droit → **Ouvrir**.

<details>
<summary><b>Quelles distributions Linux ?</b></summary>

L’AppImage demande la glibc 2.36 : elle est mesurée, et relancée sur chacune des distributions ci-dessous à chaque version ([le test](.github/workflows/distributions.yml)).

| Fonctionne | Trop ancien pour l’AppImage |
| --- | --- |
| Debian 12 et 13 · Ubuntu 24.04 et suivantes (26.04 comprise) · Linux Mint 22 · Fedora · Rocky et Alma 10 · Arch · Manjaro · openSUSE Leap 15.6, 16 et Tumbleweed | Ubuntu 22.04 · Linux Mint 21 · Debian 11 · RHEL, Rocky et Alma 9 |

Sur un système trop ancien, ou s’il manque une bibliothèque graphique, l’AppImage le dit en clair et indique le paquet à installer au lieu d’échouer en silence. Il reste alors la [compilation depuis les sources](docs/BUILDING.md).

Le paquet Debian s’installe depuis un terminal : le double-clic ne mène nulle part, Debian n’installant plus d’installateur graphique de `.deb` par défaut.
</details>

**Un moteur, ensuite.** Maia-3, qui joue comme un humain, est inclus ; pour l’analyse la plus forte, ajoutez le moteur de votre choix. Installez Stockfish depuis votre distribution (`sudo apt install stockfish`), ou prenez Stockfish, Arasan ou PlentyChess dans **Moteur → Télécharger un moteur**.

## Premiers pas

1. Sur l’accueil, cliquez **Exemples**, puis ouvrez une partie dans la **Bibliothèque** — ou téléchargez une des 42 collections (championnats du monde, grands joueurs) dans **Bases → À télécharger**.
2. Parcourez les coups avec ← et →. Jouez un autre coup pour créer une variante.
3. Installez un moteur, puis **Analyser** pour la position, ou **Bilan** pour toute la partie.
4. Ajoutez vos comptes avec **Fichier → Comptes Lichess et Chess.com**, synchronisez, puis lancez le bilan du lot importé.
5. Ouvrez **Fichier → Bilan de vos compétences** pour voir où vous en êtes.

## Ce que fait Trait64

<details>
<summary><b>Bases et recherche</b></summary>

- **Bibliothèque** — import PGN reprenable, lecture directe des bases ChessBase (`.cbh`, `.2cbh` de ChessBase 18, archives `.cbv` et `.cbz`) et SCID 4 et 5 (`.si4`, `.si5`), fiches joueurs, collections, dossiers, marque-pages, corbeille, sauvegardes automatiques. Plusieurs bases s’ouvrent ensemble ou se fusionnent sans toucher aux originales.
- **Recherche** — joueur, ouverture, Elo, date, résultat, position exacte, structure de pions, pièces sur des cases, manœuvre d’une pièce (`Cf3-d2-f1`), finale atteinte, clés stratégiques (pion isolé, pions pendants, Carlsbad…), requêtes CQL ; positions semblables et plans d’une structure.
- **Grandes bases** — opens et tournois retransmis, TWIC, base élite de Lichess : les mois récents, une année ou tout, puis seulement ce qui manque.
- **Comptes en ligne** — Lichess et Chess.com, sans mot de passe ; chaque synchronisation ne récupère que les parties nouvelles.
- **Profils de joueur** — un seul profil rassemble vos comptes et votre fiche FIDE, dont les classements se lisent dans les listes officielles de la fédération. Vos parties à la pendule s’y ajoutent : feuille de partie recopiée (notation française ou anglaise) ou fichier PGN, pour vous comme pour un adversaire que vous préparez. Le carnet de tournois en tire score, performance et variation Elo estimée.
- **Performances FIDE** — par période, par tournoi et par couleur, avec la marge d’erreur ; calculateur d’Elo et de normes.
- **Feuille de partie en photo** — recopiez les coups à côté de l’image ; ceux qui sont illisibles se retrouvent d’après la suite.
</details>

<details>
<summary><b>Analyse</b></summary>

- **Moteurs** — Stockfish ou tout moteur UCI, plusieurs variantes avec probabilités gain/nulle/perte, comparaison de moteurs côte à côte, file d’analyse en arrière-plan reprenable, évaluation du nuage Lichess sur demande.
- **Humains** — Maia-3 dit quels coups choisissent les joueurs d’un Elo donné, si la position est difficile ou piégeuse, et à partir de quel niveau le bon coup se trouve d’ordinaire.
- **Bilan de partie** — le moteur passe dans un sens puis dans l’autre ; graphe d’évaluation, précision par phase, gaffes et imprécisions expliquées, motifs tactiques reconnus, récit de la partie, annotation du PGN, et un point coloré par coup dans la notation.
- **Rapport d’analyse en PDF**, **profil de style** comparé à votre bibliothèque, **analyse de nuit** des nouvelles parties et **arbre graphique des variantes**.
- **Trajets des pièces** — le chemin de chaque pièce dans la ligne du moteur, dessiné sur l’échiquier.
- **Mon analyse d’abord** — notez vos doutes, le moteur ne répond qu’à la fin. **Radiographie** de la position : cases faibles, colonnes ouvertes, pression sur les rois.
- **Bilan de toute une base** — après une synchronisation ou un import, un bouton passe en revue le lot entier, sans refaire ce qui a déjà été vu.
- **Statistiques** — vos parties, tous comptes réunis, filtrées par période, cadence, couleur, force de l’adversaire, fin de partie ou compte ; pires ouvertures par rapport à ce que l’Elo promettait, adversaires par pays, et l’arbre de vos parties dans l’analyse.
- **Tableau de bord** — précision, fautes pour cent coups, réussite tactique, progression mois par mois : la comparaison se fait avec vous-même, pas avec une moyenne inventée.
</details>

<details>
<summary><b>Ouvertures et préparation</b></summary>

- **Arbre d’ouvertures** de votre base, probabilités et tendances des finales, analyse dans le nuage de Lichess, classement ECO automatique, dossier d’une position (coups joués, score, découpage par force des joueurs, parties modèles), livres Polyglot, ChessBase (`.ctg`), Arena (`.abk`) et Shredder (`.bkt`), et la base de coups de chessdb.cn.
- **Répertoires** avec transpositions et détection des nouveautés, import d’un dossier venu d’En Croissant ou de Pawn Appétit, et comparaison avec vos parties : à quel coup vous quittez votre préparation, et ce qui était prévu à la place. Angles morts et pièges sont mesurés à votre niveau.
- **Nouveautés de la semaine** dans vos lignes, chez les forts joueurs, et **joueurs suivis** dont les nouvelles parties sont signalées.
- **Alerte de sortie de répertoire** sous l’échiquier, **répertoire tiré de vos parties**, **classement FIDE officiel** de tout joueur de la bibliothèque.
- **Préparer un adversaire** — son répertoire tiré de votre bibliothèque et de ses parties en ligne, puis une **fiche d’avant-match** à imprimer : ses lignes, votre réponse prévue, vos rappels.
</details>

<details>
<summary><b>Études et entraînement</b></summary>

- **Études** — notation avec titres de rubrique, diagrammes (PNG, SVG, ou toute la partie en GIF animé ou en vidéo verticale), position lue dans une capture d’écran, étiquettes, lecteur PDF avec surligneur, notes et crayon, livres (EPUB, HTML, PDF) convertis en études.
- **Mode entraîneur** — *Rédiger la question…* sur un coup : énoncé, deux indices, points en jeu, autres réponses acceptées. L’élève voit la question, chaque essai raté ou indice coûte un point, et un coup faux est expliqué par la variante de l’étude et sa réfutation. Les questions s’écrivent au format de ChessBase et s’exportent en page HTML interactive.
- **Entraînement** — puzzles notés par thème ou par ouverture (dix mille inclus, base Lichess complète à télécharger, vos propres fautes, mats tirés de votre bibliothèque), puzzle du jour et sa série, cartes à répétition espacée, course aux puzzles contre la montre et duel à deux, calcul de tête (visualisation, trouver le plan, juger une position, tactique ou coup calme, trouver la menace, gaffe ou bon coup ?), **structures de pions au choix**, avantage à convertir ou nulle à tenir contre le moteur, mini-jeux de pions, *séance de 20 minutes* prête chaque jour, finales théoriques avec records, révision de répertoire, exercice de Stoyko, méthode Woodpecker.
- **Jeu** — contre le moteur avec huit adversaires nommés du débutant au maître ou à un Elo choisi, un coach et des indices, contre un adversaire qui se fatigue ou s’affaiblit quand vous jouez bien, ou contre un adversaire humain : Maia-3 de 600 à 2600, ou l’imitation d’un joueur de votre bibliothèque ; *Main et cerveau*, *Humain ou machine ?*, ouvertures et finales répétées contre des réponses de votre niveau ; une ligue de rivaux inventés, avec son propre classement ; à deux avec pendule (Fischer, Bronstein, délai, périodes) ; handicap, partie à l’aveugle, annonce vocale des coups pour jouer sur un vrai échiquier, reprise de n’importe quelle position contre le moteur ; **variantes** Crazyhouse, Roi de la colline, Trois échecs et Atomique, à deux ou contre Fairy-Stockfish ; tournois entre moteurs avec Elo, marge d’erreur et LOS ; organisation d’un tournoi de club (suisse ou toutes-rondes, équipes, départages, impression, export PGN et FIDE TRF, saisie liée aux appariements, affichage plein écran, page web du tournoi) ; simultanée ; incrustation de l’échiquier dans OBS pour le direct.
- **Au-delà de l’écran** — échiquiers électroniques DGT, Chessnut et Millennium (écrits d’après leurs protocoles publics, pas encore essayés sur un vrai plateau), parties par correspondance ICCF, extensions écrites par vous.
</details>

<details>
<summary><b>Confort</b></summary>

- Barre latérale et une seule ligne de commandes, menus classiques, ou votre propre disposition ; échiquier redimensionnable ; notation en liste ou en ligne ; treize jeux de sons (et vos MP3) ; thème clair ou sombre ; taille d’interface réglable ; français, anglais, espagnol, allemand, italien, portugais, néerlandais, russe, ukrainien, polonais, tchèque, turc, grec, ouzbek et chinois ; **Ctrl K** pour la palette de commandes.
- **Synchronisation entre appareils** par un dossier, un serveur WebDAV (Nextcloud…) ou FTP, toujours chiffrée par votre phrase de passe.
- **Version portable** : le logiciel et vos bases sur une clé USB.
- Démarrage en une demi-seconde environ ; l’interface ne consomme que 1,5 % d’un cœur pendant que le moteur calcule.
</details>

Toutes les fonctions, raccourcis et limites : [docs/FEATURES.md](docs/FEATURES.md).

## Questions fréquentes

<details>
<summary><b>Mes bases ChessBase s’ouvrent-elles ?</b></summary>

Oui : ouvrez le fichier `.cbh`, `.2cbh`, `.cbv` ou `.cbz`, dont le mot de passe est demandé (ou glissez-le sur la fenêtre). Les fichiers voisins (`.cbg`, `.cba`, …) doivent rester à côté. Trait64 les lit sans les modifier et copie les parties dans sa propre bibliothèque.
</details>

<details>
<summary><b>Faut-il une connexion Internet ?</b></summary>

Non. Seules les fonctions qui parlent d’Internet par nature en ont besoin : synchroniser vos comptes, télécharger une collection ou un moteur, l’onglet Lichess de l’analyse, les tournois à venir, l’analyse à plusieurs. Elles ne partent que quand vous les ouvrez.
</details>

<details>
<summary><b>Où sont mes données ? Puis-je partir avec ?</b></summary>

Dans une base SQLite de votre dossier personnel, sauvegardée automatiquement. Tout s’exporte en PGN : le jour où Trait64 ne vous convient plus, vos parties restent lisibles partout.
</details>

<details>
<summary><b>Trait64 ne démarre pas, que faire ?</b></summary>

Une fenêtre dit ce qui bloque (disque plein, bibliothèque illisible, logiciel déjà ouvert) et propose une solution. Après un arrêt brutal au lancement, rouvrez-le : il se passe alors de la carte graphique. Si rien n’y fait, joignez le fichier `journal.txt` du dossier des données (sous Linux, `~/.local/share/Trait64/Trait64/`) à une [demande](https://github.com/SimzyGit/Trait64/issues/new/choose).
</details>

<details>
<summary><b>Pourquoi un import prend-il du temps ?</b></summary>

Trait64 ne copie pas seulement les parties : il range chaque position pour que l’arbre d’ouvertures et les recherches répondent ensuite tout de suite. C’est fait une fois pour toutes. Vous pouvez mettre l’import en pause, ou remettre à plus tard le classement qui le termine.
</details>

<details>
<summary><b>Est-ce vraiment gratuit ?</b></summary>

Oui, et libre : le code est sous licence AGPL v3. Pas de version payante, pas d’abonnement, pas de publicité.
</details>

<details>
<summary><b>Quel est l’état du projet ?</b></summary>

Trait64 est **stable depuis la version 1.0** : les formats sont figés et les mises à jour reprennent vos bibliothèques existantes. Voir les [notes de version](docs/RELEASE-NOTES.md), l’[état du projet](docs/PROJECT-STATUS.md) et la [feuille de route](docs/ROADMAP.md).
</details>

## Documentation

| | |
| --- | --- |
| [Fonctions en détail](docs/FEATURES.md) | tout ce que fait Trait64, raccourcis, données et limites |
| [Installer et compiler](docs/BUILDING.md) | paquets, AppImage, compilation depuis les sources |
| [Comparatif complet](docs/COMPARISON.md) | Trait64 face à ChessBase, Scid, En Croissant, Fritz, HIARCS, Lichess, Chess.com et une quinzaine d’autres outils |
| [Moteurs et bases](docs/ENGINES-DATABASES.md) · [Mises à jour](docs/UPDATES.md) | catalogue vérifié et canaux de mise à jour |
| [Toute la documentation](docs/README.md) | guides, suivi du projet et notes de travail |
| [Architecture](docs/ARCHITECTURE.md) · [Tests](docs/TESTING.md) · [Performances](docs/PERFORMANCE.md) | pour contribuer au code |

## Contribuer

Les signalements de bugs, les idées et les contributions sont bienvenus : lisez [CONTRIBUTING.md](CONTRIBUTING.md), puis ouvrez une [demande](https://github.com/SimzyGit/Trait64/issues/new/choose). Une faille de sécurité se signale en privé ([SECURITY.md](SECURITY.md)). Si Trait64 vous est utile, une ⭐ sur le dépôt aide d’autres joueurs à le trouver.

## Licence et composants

Code Trait64 : **GNU AGPL v3 ou ultérieure** — [LICENSE](LICENSE), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Le nom et l’identité visuelle restent distincts de la licence du code ; voir [TRADEMARKS.md](TRADEMARKS.md).

Trait64 réutilise `chess-library`, Fathom, CityHash et le générateur de QR codes de Nayuki sous MIT, et lie Qt dynamiquement. Les moteurs UCI restent des programmes séparés : le catalogue télécharge des versions vérifiées de Stockfish, Arasan et PlentyChess ; aucun n’est incorporé au binaire. Seule exception : le réseau Maia-3, du CSSLab de l’université de Toronto (AGPL-3.0), que Trait64 calcule lui-même. Les collections PGN proviennent de leurs sources d’origine. Un moteur que vous choisissez s’exécute avec vos droits : ne lancez que des exécutables de confiance.

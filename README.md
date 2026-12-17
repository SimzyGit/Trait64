<div align="center">

<img src="assets/trait64.svg" alt="" width="104" height="104">

# Trait64

**Votre base de parties, votre analyse, votre progression — sur votre machine.**
Un logiciel d’échecs libre, dans l’esprit de ChessBase et SCID : bases de parties, analyse Stockfish, préparation d’ouvertures et entraînement. Sans compte, sans cloud, sans publicité.

[![Version](https://img.shields.io/github/v/release/SimzyGit/Trait64?include_prereleases&label=version)](https://github.com/SimzyGit/Trait64/releases)
[![License: AGPL-3.0-or-later](https://img.shields.io/badge/licence-AGPL--3.0--or--later-blue.svg)](LICENSE)
![Linux · Windows · macOS](https://img.shields.io/badge/plateformes-Linux%20%C2%B7%20Windows%20%C2%B7%20macOS-2f66ad.svg)
[![Intégration continue](https://github.com/SimzyGit/Trait64/actions/workflows/linux.yml/badge.svg)](https://github.com/SimzyGit/Trait64/actions/workflows/linux.yml)

[English](README.en.md) · **Français**

</div>

![Trait64 : échiquier, notation, arbre et moteur](docs/screenshots/analysis.png)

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
| macOS (puce Apple) | `Trait64-…-macos-arm64.dmg` | ouvrez l’image, glissez dans Applications |
| Debian 12 · 13 | `trait64_…_debianXX_amd64.deb` | `sudo apt install ./fichier.deb` |
| Autre Linux 64 bits | `Trait64-…-linux-x86_64.AppImage` | rendez exécutable, puis ouvrez |

**Quelles distributions Linux ?** L'AppImage demande la glibc 2.36 : elle est mesurée, et relancée sur chacune des distributions ci-dessous à chaque version ([le test](.github/workflows/distributions.yml)).

| Fonctionne | Trop ancien pour l'AppImage |
| --- | --- |
| Debian 12 et 13 · Ubuntu 24.04 et suivantes · Linux Mint 22 · Fedora · Arch · Manjaro · openSUSE Leap 15.6 et Tumbleweed | Ubuntu 22.04 · Linux Mint 21 · Debian 11 · RHEL, Rocky et Alma 9 |

Sur un système trop ancien, ou s'il manque une bibliothèque graphique, l'AppImage le dit en clair et indique le paquet à installer au lieu d'échouer en silence. Il reste alors la [compilation depuis les sources](docs/BUILDING.md).

Le paquet Debian s'installe depuis un terminal : le double-clic ne mène nulle part, Debian n'installant plus d'installateur graphique de `.deb` par défaut.

Les paquets ne sont pas signés : au premier lancement, Windows (SmartScreen) et macOS (Gatekeeper) demandent une confirmation. Sur macOS, faites clic droit → **Ouvrir**.

**Un moteur, ensuite.** Aucun n’est imposé ni incorporé. Installez Stockfish depuis votre distribution (`sudo apt install stockfish`), ou prenez Stockfish, Arasan ou PlentyChess dans **Bibliothèque → Téléchargements**.

## Pourquoi Trait64

**Vos données restent vos données.** Une base SQLite dans votre dossier personnel, des sauvegardes automatiques, du PGN et du FEN en entrée comme en sortie. Pas de compte à créer, aucune télémétrie, et rien ne part sur un serveur sans que vous le demandiez : seuls l'onglet Lichess de l'analyse et le dossier en ligne envoient la position affichée à Lichess, et seulement quand vous les ouvrez. Le jour où Trait64 ne vous convient plus, vos parties sont toujours lisibles ailleurs.

**Une vraie base, pas une liste.** L’import PGN avale des centaines de milliers de parties et reprend où il s’était arrêté si vous l’interrompez. Vous cherchez ensuite par joueur, ouverture, Elo, date, résultat, position exacte ou structure de pions.

**L’analyse de Stockfish, expliquée.** Le bilan d’une partie passe le moteur dans un sens puis dans l’autre, puis vous donne un pourcentage de précision — pour la partie entière, et séparément pour l’ouverture, le milieu de jeu et la finale. Chaque faute est située, classée et expliquée.

**Ce que personne d’autre ne peut vous dire.** Votre répertoire et vos parties sont au même endroit, sur votre machine : Trait64 croise les deux et vous montre à quel coup vous quittez votre propre préparation, dans quelle proportion, et avec quel résultat.

**Vos progrès, mesurés sur vos parties.** Reliez vos comptes Lichess et Chess.com à un profil, lancez un bilan sur vos dernières parties, et le tableau de bord vous dit où vous en êtes : précision par phase, gaffes pour cent coups, réussite tactique, et l’évolution mois par mois. La comparaison se fait avec vous-même, pas avec une moyenne inventée.

## Ce que fait Trait64

- **Bibliothèque** — import PGN reprenable, lecture directe des bases ChessBase (`.cbh`, `.2cbh` de ChessBase 18, archives `.cbv`) et SCID 4 et 5 (`.si4`, `.si5`), fiches joueurs, collections, médailles, corbeille, sauvegardes automatiques.
- **Recherche** — joueur, ouverture, Elo, date, résultat, position exacte, structure de pions, pièces sur des cases, manœuvre d’une pièce (`Cf3-d2-f1`), finale atteinte, clés stratégiques (pion isolé, pions pendants, Carlsbad…), requêtes CQL ; positions semblables et plans d’une structure.
- **Comptes en ligne** — Lichess et Chess.com, sans mot de passe ; chaque synchronisation ne récupère que les parties nouvelles.
- **Profils de joueur** — un seul profil rassemble vos comptes et votre fiche FIDE, dont les classements se lisent dans les listes officielles de la fédération.
- **Analyse** — Stockfish ou tout moteur UCI, plusieurs variantes avec probabilités gain/nulle/perte, bilan de partie et ses moments clés, comparaison de moteurs côte à côte, file d’analyse en arrière-plan reprenable, évaluation du nuage Lichess affichée aussitôt dans le panneau du moteur (sur demande).
- **Bilan de partie** — graphe d’évaluation, précision par phase, gaffes et imprécisions expliquées, motifs tactiques reconnus, annotation du PGN, et un point coloré par coup dans le carnet : vert pour un bon coup, rouge pour une gaffe, violet quand un mat entre dans le compte.
- **Bilan de toute une base** — après une synchronisation ou un import, un bouton passe en revue le lot entier à la profondeur de votre choix, sans refaire ce qui a déjà été vu.
- **Tableau de bord** — précision, fautes pour cent coups, tactique, progression mois par mois.
- **Ouvertures** — arbre statistique de votre base, probabilités et tendances des finales, analyse dans le nuage de Lichess, classement ECO automatique des parties qui n’en portent pas, dossier d’une position (coups joués, score, découpage par force des joueurs, parties modèles), livres Polyglot, répertoires avec transpositions, détection des nouveautés, dossier de préparation contre un adversaire donné.
- **Répertoires** — import d’un dossier entier venu d’En Croissant ou de Pawn Appétit, PGN compressés compris, et une comparaison avec vos propres parties : à quel coup vous quittez votre préparation, et ce qui était prévu à la place.
- **Études** — notation avec titres de rubrique, diagrammes et questions d’entraînement, étiquettes à l’import, recueils d’études tenus à l’écart des statistiques de joueurs.
- **Entraînement** — puzzles notés (base Lichess libre, vos propres gaffes, mats tirés de votre bibliothèque), cartes à répétition espacée, révision de répertoire, exercice de Stoyko, méthode Woodpecker (une série fixe refaite en cycles chronométrés).
- **Jeu** — contre le moteur à six niveaux tout faits ou à un Elo choisi, à un rythme de réflexion humain, coup repris (Ctrl + Retour arrière) et bilan lancé à la fin de la partie, à deux avec pendule, tournois entre moteurs avec Elo, marge d’erreur et probabilité de supériorité (LOS).
- **Confort** — interface façon ChessBase (ruban et onglets), façon En Croissant (barre latérale) ou profils personnalisés, échiquier redimensionnable à la souris, notation en liste ou en ligne, sons de coups (dont vos MP3), thème clair ou sombre, taille d’interface réglable, français, anglais et espagnol, **Ctrl K** pour la palette de commandes.

![Bibliothèque de parties](docs/screenshots/library.png)

Trait64 est en **bêta** (0.6) et évolue vite : voir les [nouveautés](docs/CHANGELOG.md), l’[état du projet](docs/PROJECT-STATUS.md) et la [feuille de route](docs/ROADMAP.md).

## Premiers pas

1. Sur l’accueil, cliquez **Exemples**, puis ouvrez une partie dans la **Bibliothèque**.
2. Parcourez les coups avec ← et →. Jouez un autre coup pour créer une variante.
3. Installez un moteur (**Bibliothèque → Téléchargements → Moteurs**), puis **Analyser** pour la position, ou **Bilan** pour toute la partie.
4. Ajoutez vos comptes avec **Fichier → Comptes Lichess et Chess.com**, synchronisez, puis lancez le bilan du lot importé.
5. Ouvrez **Fichier → Bilan de vos compétences** pour voir où vous en êtes.

## Documentation

| | |
| --- | --- |
| [Fonctions en détail](docs/FEATURES.md) | tout ce que fait Trait64, raccourcis, données et limites |
| [Installer et compiler](docs/BUILDING.md) | paquets, AppImage, compilation depuis les sources |
| [Comparaison](docs/COMPARISON.md) | Trait64 face à ChessBase, Scid, En Croissant, Fritz, HIARCS, Lichess, Chess.com et une quinzaine d’autres outils |
| [Moteurs et bases](docs/ENGINES-DATABASES.md) · [Mises à jour](docs/UPDATES.md) | catalogue vérifié et canaux de mise à jour |
| [Architecture](docs/ARCHITECTURE.md) · [Tests](docs/TESTING.md) | pour contribuer au code |

## Contribuer

Les signalements de bugs, les idées et les contributions sont bienvenus : lisez [CONTRIBUTING.md](CONTRIBUTING.md), puis ouvrez une [demande](https://github.com/SimzyGit/Trait64/issues/new/choose). Une faille de sécurité se signale en privé ([SECURITY.md](SECURITY.md)).

## Licence et composants

Code Trait64 : **GNU AGPL v3 ou ultérieure** — [LICENSE](LICENSE), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Le nom et l’identité visuelle restent distincts de la licence du code ; voir [TRADEMARKS.md](TRADEMARKS.md).

Trait64 réutilise `chess-library`, Fathom, CityHash et le générateur de QR codes de Nayuki sous MIT, et lie Qt dynamiquement depuis les paquets système. Les moteurs UCI restent des programmes séparés : le catalogue télécharge des versions vérifiées de Stockfish, Arasan et PlentyChess, mais aucun moteur n’est incorporé au binaire. Les collections PGN proviennent également de leurs sources d’origine. Aucun compte, publicité, télémétrie ou service distant n’est nécessaire à l’usage local. Un moteur que vous choisissez s’exécute avec vos droits : ne lancez que des exécutables de confiance.

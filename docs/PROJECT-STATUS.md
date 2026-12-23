# Trait64 — état du projet au 23 décembre 2026

> **Version 1.12 · C++23 / Qt6/QML · SQLite · Linux, Windows, macOS et Android · AGPL-3.0-or-later**

Ce document présente **le code fusionné dans `main` et les versions réellement publiées**. Le détail des changements est dans le [journal](CHANGELOG.md), ce qui reste à faire dans la [feuille de route](ROADMAP.md), les mesures dans [PERFORMANCE.md](PERFORMANCE.md). L'interface, le moteur et les données restent utilisables localement, sans compte ni connexion obligatoire.

## Dernière version publiée

**[v1.12.0](https://github.com/SimzyGit/Trait64/releases/tag/v1.12.0)** — décembre 2026. Séance du jour, structures de pions au choix, jugement et conversion, performances FIDE et normes, fiche d'avant-match, simultanée, page web de tournoi, incrustation OBS, feuille de partie, version portable ([notes de version](RELEASE-NOTES.md)).

**[v1.1.1](https://github.com/SimzyGit/Trait64/releases/tag/v1.1.1)** — décembre 2026. Mises à jour signées, visuel retravaillé (échiquier pleine hauteur, bilan façon Chess.com), collage direct, parties OTB et grandes bases dans les statistiques, Lc0 et Maia, quatre langues de plus ([notes de version](RELEASE-NOTES.md)).

**[v1.0.0](https://github.com/SimzyGit/Trait64/releases/tag/v1.0.0)** — décembre 2026. Première version stable : formats figés (schéma 20, migrations vérifiées depuis les schémas 15, 16, 18 et 20), lecture des bases ChessBase 18 (`.2cbh`) et des archives `.cbv`, mode entraîneur complet avec page HTML d'exercices traduite, premier lancement en 0,4 s ([notes de version](RELEASE-NOTES.md)).

## Ce qui est intégré

| Domaine | Capacités réellement développées |
| --- | --- |
| Interface | Navigation latérale, panneaux adaptables, clavier, thèmes clair et sombre, contrôles communs à une seule mesure, sept langues, styles ChessBase et En Croissant |
| Échiquier | Glisser ou clic-clic, pièces animées, sons des coups, flèches du moteur, menace, pièces prises et avance matérielle, lecture automatique, molette en option |
| Études | Variantes, Chess960, titres de rubrique, diagrammes, questions d'entraînement rédigées par l'entraîneur (énoncé, indices, plusieurs réponses, erreurs expliquées) et page HTML d'exercices interactive pour l'élève, étiquettes à l'import, PGN annoté, onglets, explorateur de fichiers avec arbre, corbeille du système, export PGN, EPD et page HTML autonome |
| Moteurs | UCI, détection des moteurs installés, catalogue téléchargeable, MultiPV, comparaison de 2 à 4 moteurs, recherche sans plafond de profondeur, de fils ni de mémoire autre que la machine |
| Analyse | Graphique et bilan, file persistante, cache, précision ; explication de chaque coup avec sa raison tirée des deux suites du moteur |
| Recherche | Position exacte, structure de pions, pièces sur des cases, manœuvres, finales atteintes, clés stratégiques, requêtes CQL (sous-ensemble), positions semblables, plans d'une structure |
| Motifs | Fourchette, clouage et enfilade au roi, échec à la découverte, échec double, pièce en prise, attaque à la découverte, menace de mat en un coup |
| Bibliothèques | SQLite schéma 20 (ouverture vérifiée depuis les schémas 15, 16, 18 et 20 publiés), index allégé (positions sur 20 coups, signatures au-delà, recherche de position complète), import parallèle et reprenable, bases `.db3` d'En Croissant et `.si4` et `.si5` de SCID, `.cbh` et `.2cbh` (ChessBase 18) de ChessBase, archives `.cbv` et `.cbz`, fusion, dossiers, bases des tournois retransmis, TWIC et élite de Lichess |
| En ligne (facultatif) | Explorateur Lichess, base des maîtres, analyse dans le nuage, tables de finales, retransmissions en direct, comptes Lichess et Chess.com, lien de partie ou d'étude Lichess |
| Ouvertures et préparation | ECO, livres Polyglot et `.ctg`, répertoires par position, angles morts et pièges, dossier de position, préparation filtrée, fiche d'avant-match, nouveautés de la semaine |
| Entraînement | Puzzles classés (dont mats tirés de la bibliothèque), cartes issues des erreurs, répétition des répertoires, exercice de coordonnées, exercice de Stoyko, force estimée, visualisation, structures de pions, conversion et défense contre le moteur, séance de 20 minutes |
| Club et direct | Tournoi de club suisse ou toutes rondes (TRF, équipes, page web), simultanée, incrustation OBS, échiquiers électroniques (non essayés sur du matériel réel), correspondance ICCF, extensions |
| Distribution | Paquets .deb, AppImage vérifiant son hôte, Flatpak (manifeste Flathub prêt), Windows et macOS construits et testés en CI, mise à jour proposée à chaque version |

## Mesures de référence

Un million de parties de maîtres réelles : import en 85 minutes sur deux cœurs, 7,5 Go, intégrité vérifiée ; page de parties en 3 ms, position du 30ᵉ coup en 1 ms. Le dossier de la position de départ y demande encore 6 à 17 s. Deux, cinq et dix millions ne sont pas mesurés.

## Limites à ne pas présenter comme levées

- Les explications reposent sur les suites calculées par le moteur : un calcul plus long peut dire autre chose. Les explications ne parlent ni de déviation, ni de surcharge, ni de plan ; l'explorateur de plans et les clés stratégiques décrivent les structures, ils n'expliquent pas un coup.
- L'import d'étude Lichess et les requêtes Lichess en ligne ne sont testés que par faux réseau.
- Les sons ont été vérifiés sous Linux en enregistrant la sortie d'un serveur PulseAudio ; sous Windows et macOS ils sont seulement compilés.
- Aucun essai sur le matériel réel de l'utilisateur (Voyager, Wayland, écran 120 Hz).
- ChessBase 18 (2CBH) et archives `.cbv` sont lus d'après la spécification publiée par cbvault et des bases d'essai synthétiques : aucune vraie base ChessBase 18 n'a pu être essayée. Les questions d'entraînement natives du 2CBH ne sont pas lues.
- Échiquiers électroniques et correspondance : écrits d'après les protocoles publics, à confirmer sur du matériel et sur un vrai compte. CQL n'est lu qu'en partie.
- Le format `.t64` reste expérimental et **hors du gel de la v1** : PGN est le format d'échange garanti, la bibliothèque SQLite le format de travail garanti.

## Historique des jalons vérifiés

| Version | Évolution principale |
| --- | --- |
| [dev.177](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.177) | Pourquoi un coup est mauvais, menace, pièces prises, études Lichess, export HTML, coordonnées |
| [dev.175](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.175) | Index allégé (schéma 12), un million de parties qualifié, sons des coups |
| [dev.173](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.173) | Échiquier fluide, pièces qui glissent, détection des moteurs, flèches du moteur |
| [dev.171](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.171) | Explorateur d'études, moteur sans plafond de puissance |
| [dev.168](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.168) | Lichess en ligne (explorateur, maîtres, finales), bases `.db3` d'En Croissant, test sur 12 distributions |
| [dev.64](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.64) | Refonte native, navigation latérale, lecture personnalisable et régressions visuelles |
| [dev.57](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.57) | Vérification d'intégrité en arrière-plan et annulable, relance réentrante protégée |
| [dev.55](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.55) | Import PGN accéléré, protocole de performance et restauration |
| [dev.52](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.52) | Audit massif, corrections de fiabilité et tests ASan/UBSan élargis |
| [dev.46](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.46) | Motifs tactiques, flèches et annotations PGN |
| [dev.43](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.43) | Compréhension des variantes du bilan |
| [dev.42](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.42) | Répertoires asynchrones et publication directe sans archives Actions |
| [dev.33](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.33) | Imports reprenables, répertoires et préparation |
| [dev.25](https://github.com/SimzyGit/Trait64/releases/tag/v0.3.0-dev.25) | Catalogue moteurs/bases et recherches annulables |

Les changements précis sont détaillés dans les [Releases](https://github.com/SimzyGit/Trait64/releases), le [changelog](CHANGELOG.md), la [roadmap](ROADMAP.md) et les [tests](TESTING.md).

## Principes de communication

- Différencier **codé**, **testé localement**, **validé en CI**, **testé sur le PC cible** et **publié**.
- Ne présenter ni les mesures synthétiques ni une PR ouverte comme une fonctionnalité stabilisée.
- Ne pas attribuer un Elo fictif d’après une seule partie.
- Ne pas promettre le jeu en ligne : Trait64 est un atelier local d’analyse et de préparation.
- Respecter la licence AGPL-3.0-or-later et les licences de tous les composants et corpus externes.

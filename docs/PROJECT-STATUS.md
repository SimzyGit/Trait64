# Trait64 — état du projet au 29 décembre 2026

> **Version 1.14 · C++23 / Qt6/QML · SQLite · Linux, Windows, macOS et Android · AGPL-3.0-or-later**

Ce document présente **le code fusionné dans `main` et les versions réellement publiées**. Le détail des changements est dans le [journal](CHANGELOG.md), ce qui reste à faire dans la [feuille de route](ROADMAP.md), les mesures dans [PERFORMANCE.md](PERFORMANCE.md). L'interface, le moteur et les données restent utilisables localement, sans compte ni connexion obligatoire.

## Dernière version publiée

**[v1.14.0](https://github.com/SimzyGit/Trait64/releases/tag/v1.14.0)** — décembre 2026. Téléchargements réparés sur Android, exercices tirés de ses propres fautes, dix mille puzzles inclus, structures de pions dans le bilan et la préparation, livres PDF et EPUB à côté de l'échiquier, étude à plusieurs, tournois à venir, six langues traduites en partie, paquets Linux ARM et Mac Intel. Le téléchargement est vérifié sur un Android 14 simulé, sans appareil réel. ([Notes de version](RELEASE-NOTES.md)).

Les versions précédentes sont dans les [notes de version](RELEASE-NOTES.md).

## Ce qui est intégré

| Domaine | Capacités réellement développées |
| --- | --- |
| Interface | Navigation latérale, panneaux adaptables, clavier, thèmes clair et sombre, contrôles communs à une seule mesure, treize langues, styles ChessBase et En Croissant |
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

Un million de parties de maîtres réelles : import en 85 minutes sur deux cœurs (avant la 1.14.1), 7,5 Go, intégrité vérifiée ; page de parties en 3 ms, position du 30ᵉ coup en 1 ms. Le dossier de la position de départ demande quelques secondes la première fois, puis reste en base.

Depuis la 1.14.1, sur 1,3 million de parties : tri par Elo ou tournoi en 0,2 s, finales en 0,25 s ; import dans une base de 455 000 parties à 812 parties/s au lieu de 440. Au-delà, rien n'est mesuré. Détail dans [PERFORMANCE.md](PERFORMANCE.md).

## Limites connues

- Les explications reposent sur les suites calculées par le moteur : un calcul plus long peut dire autre chose. Elles ne décrivent pas de plan ; l'explorateur de plans et les clés stratégiques décrivent les structures, ils n'expliquent pas un coup.
- L'import d'étude Lichess et les requêtes Lichess en ligne ne sont testés que par faux réseau.
- Les sons ont été vérifiés sous Linux en enregistrant la sortie d'un serveur PulseAudio ; sous Windows et macOS ils sont seulement compilés.
- Android : interface parcourue en simulation, jamais encore qualifiée sur une gamme de vrais téléphones.
- ChessBase 18 (2CBH) et archives `.cbv` sont lus d'après la spécification publiée par cbvault et des bases d'essai synthétiques : aucune vraie base ChessBase 18 n'a pu être essayée. Les questions d'entraînement natives du 2CBH ne sont pas lues.
- Les bases `.cbh` écrites par Trait64 se relisent avec Trait64 ; aucune n'a été ouverte dans ChessBase, faute de licence. Les `.si4` sont comparés octet par octet à des bases écrites par SCID.
- La synchronisation WebDAV et FTP est éprouvée contre de petits serveurs d'essai, en clair ; un vrai Nextcloud et un serveur FTPS restent à essayer.
- Échiquiers électroniques et correspondance : écrits d'après les protocoles publics, à confirmer sur du matériel et sur un vrai compte. CQL n'est lu qu'en partie.
- Le format `.t64` reste expérimental et **hors du gel de la v1** : PGN est le format d'échange garanti, la bibliothèque SQLite le format de travail garanti.

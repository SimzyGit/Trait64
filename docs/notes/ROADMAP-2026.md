# Périmètre livré et travaux restants

## Ce qui reste à faire — 21 novembre 2026

Liste confrontée au code du jour, du plus utile au moins urgent. Les sections qui suivent gardent l'historique des comparatifs ; en cas de désaccord, celle-ci fait foi.

**1. Petits défauts** — tous corrigés le 21 novembre : nombres à la française dans les compteurs, intitulés alignés dans « Modifier le profil », messages du cœur traduits (121 phrases), journal de diagnostic exportable, feuille de route remise à jour.

**2. Très grandes bases** (le point le plus faible face à ChessBase)
- [ ] ◐ Import qualifié à 5 et 10 millions de parties : protocole prêt (PERFORMANCE.md), mesure à faire sur la machine visée (≈ 7 h et 14 h d'import). Dossier d'une position très courante : ✅ schéma 16.
- [x] Ouverture rapide des positions très courantes sur une grosse base. — 22 nov. (dossier gardé en base, jeté dès qu'une partie change)
- [x] Fusion intelligente des doublons, annotations comprises. — 22 nov.
- [x] Réparation d'une base abîmée. — 22 nov. (copie de ce qui se lit, original gardé)
- [x] Comparaison de deux bases, statistiques de tournoi avancées. — 22 nov. (Buchholz, ±Elo, catégorie FIDE)

**3. Analyse et bilan**
- [x] Erreur montrée avec sa réfutation sur l'échiquier ; coup joué et meilleur coup comparés visuellement. — 21 nov.
- [x] Explications : sécurité du roi, colonnes ouvertes et cases faibles, structure de pions, séquences forcées, déviations et surcharges. — 21 nov. (faits constatés sur les deux positions et la suite du moteur ; pas de plan stratégique)
- [ ] ◐ Possibilités manquées ✅ 21 nov. ; erreurs stratégiques relevées ; entraînement tiré des erreurs (cartes et puzzles des erreurs existent).
- [x] Synthèse des conclusions de plusieurs moteurs. — 21 nov.

**4. Préparation contre un adversaire**
- [x] Réponses les plus fréquentes, variantes régulières, évolution de ses choix dans le temps. — 22 nov. (fiche Joueurs)
- [ ] Nouveautés repérées au-delà de la base locale.
- [x] Dossier exporté en PDF. — 22 nov.

**5. Entraînement**
- [x] Exercices de calcul et de visualisation. — Stoyko, puzzle à l'aveugle (21 nov.)
- [x] Entraînement sur les erreurs récurrentes, programme personnalisé. — programme du jour (21 nov.)
- [x] Parcours complet après une erreur : rejouer, comprendre, voir la réfutation, continuer. — 21 nov.
- [x] Répétition espacée adaptée à la difficulté. — 21 nov.
- [x] Mode entraîneur — questions rédigées (énoncé, deux indices, points, plusieurs bonnes réponses, erreurs prévues expliquées avec leur réfutation), au format `[%tqu]` de ChessBase ; l'élève y répond dans Trait64 ou dans une page HTML d'exercices interactive. — 17 déc.

**6. Études**
- [x] Sous-chapitres, liens entre études, recherche dans le texte des commentaires. — 22 nov.
- [x] Rapports PDF personnalisables. — 22 nov.
- [ ] ◐ Diagramme reconnu dans une image numérique ✅ 22 nov. ; feuille de notation manuscrite et photo de biais : demanderaient un modèle de reconnaissance d'écriture, hors de portée sans service en ligne.

**7. Diffusion et fiabilité**
- [ ] ◐ Paquet Flatpak ✅ 22 nov. (manifeste, AppStream, construit en CI) ; publication sur Flathub : demande à déposer par le mainteneur.
- [x] Versions signées. — 22 nov. (attestations Sigstore, `gh attestation verify`)
- [ ] ◐ Essais sous X11 et Wayland ✅ 22 nov. (CI) ; sécurité : ASan/UBSan déjà en CI ; installation sur une vraie machine : à faire par une personne.
- [x] Accessibilité : échiquier au clavier et annoncé aux lecteurs d'écran. — 22 nov.
- [x] Dispositions de travail enregistrables, panneaux détachables. — 22 nov.

## Comparatif du 15 novembre 2026 : ChessBase 18, Scid vs. PC, chess.ceo

Relevé fonction par fonction d'après l'aide de ChessBase 18, l'index de l'aide de Scid vs. PC et la fiche de chess.ceo (application iPhone/iPad de CHESSGM, gratuite avec abonnement). Colonne Trait64 vérifiée dans le code ce jour : ✅ fait, ◐ partiel, ✗ absent. La lettre renvoie à la priorité plus bas (A performances … K avancé, J ergonomie).

### Bases, recherche et maintenance

| Fonction | ChessBase | Scid vs. PC | chess.ceo | Trait64 | Prio. |
|---|---|---|---|---|---|
| Tri par clic sur l'en-tête des colonnes de la liste | ✅ | ✅ | — | ✅ 15 nov. | **J1** |
| Tableau croisé d'un tournoi, avec départages | ✅ | ✅ | ◐ classement en direct | ✅ 15 nov. | **D1** |
| Correction des noms (orthographe des joueurs, tournois, sites) | ✅ | ✅ fichier d'orthographe | — | ✅ 15 nov., joueurs et tournois | **D1** |
| Recherche dans les commentaires et par symbole (!!, ?, ±) | ✅ | ✅ | — | ✅ 15 nov., sans index | **D1** |
| Meilleures parties d'une position (par Elo) depuis l'arbre local | ✅ | ✅ | ✅ | ✅ 15 nov. | **D2** |
| Recherche de tournois (lieu, date, catégorie) | ✅ | ✅ | — | ✅ 15 nov. : nom, année, joueurs, Elo moyen | D2 |
| Recherches enregistrées | ✅ | ✅ masques d'arbre | — | ✅ 15 nov. | D2 |
| Recherche de manœuvres (Cf3-d2-f1) | ✅ | — | — | ✅ 16 nov., ligne principale (recherche avancée) | D3 |
| Positions semblables, même structure de pions | ✅ | ✅ motif de pions | — | ◐ même structure de pions (filtre de position) ; positions semblables ✅ 19 nov. (même matériel, écart case par case) | B/D3 |
| Classement des finales et clés stratégiques/tactiques | ✅ | — | — | ◐ finales atteintes ✅ 16 nov. (onze types, recherche avancée) ; clés stratégiques ✅ 19 nov. (dix thèmes de structure et de matériel) | D3 |
| Langage de requêtes (CQL) | — | ✅ | — | 🟡 19 nov. : sous-ensemble (pièces, cases, échec, mat, pat, trait, attaques, dernier coup, not/or/{}) ; ni séquences, ni comptes, ni rayons | K |
| Drapeaux multiples sur les parties, médailles | ✅ | ✅ | — | ✅ favoris, collections, les seize médailles de ChessBase 16 nov. | D3 |
| Graphes de la base (années, résultats, Elo du filtre) | ✅ | ✅ | — | ✅ 16 nov. (*Base → Graphiques de la sélection*) | D3 |
| Bases ChessBase, SCID 5 | ✅ | ✅ SCID | — | ✅ ChessBase classique (.cbh) 16 nov., 2CBH et .cbv 17 déc., SCID 4 ✅, SCID 5 (.si5) ✅ 19 nov. | D |
| Grande base de référence en ligne | ✅ 8 M | — | ✅ 14 M | ✅ maîtres et parties Lichess | — |

### Joueurs et préparation

| Fonction | ChessBase | Scid vs. PC | chess.ceo | Trait64 | Prio. |
|---|---|---|---|---|---|
| Préparer un adversaire depuis ses parties en ligne (pseudo Lichess/Chess.com) | ✅ | — | ✅ | ✅ 15 nov. | **E1** |
| Fiche joueur : courbe Elo, ouvertures, liens FIDE/Lichess/Chess.com | ✅ photos | ✅ | ✅ | ✅ fiche, courbe Elo, Elo FIDE ; liens Lichess, Chess.com et fiche FIDE 16 nov. | E2 |
| Rapport de style (agressivité, risque) et rapport d'erreurs (« Elo des gaffes ») | ✅ | — | — | ◐ précision par phase ; style ✅ 16 nov. (décisives, longueur, échecs, prises, roques opposés) ; « Elo des gaffes » ✅ 19 nov. (force estimée, étalonnée sur la bibliothèque) | C2 |
| Retrouver le compte en ligne d'un joueur anonyme | ✅ | — | — | ✗ écarté : vie privée | — |

### Analyse et compréhension

| Fonction | ChessBase | Scid vs. PC | chess.ceo | Trait64 | Prio. |
|---|---|---|---|---|---|
| Relations d'attaque : pièces en prise, attaquées, défendues | ✅ | — | — | ✅ pièces en prise 15 nov., flèches d'attaque et de défense de la pièce choisie 16 nov. | **B1** |
| Analyse assistée : couleur des cases selon la valeur du coup | ✅ | — | — | ✅ 16 nov., option « Analyse assistée » (Affichage) | B2 |
| Détection des sacrifices | ✅ | — | — | ✅ 15 nov., dans le bilan | B2 |
| Explorateur de plans (plans joués depuis une structure) | ✅ | — | — | ✅ 17 nov. (manœuvres et ruptures par camp, onglet Arbre) | B3 |
| Probabilités de finale, tendances | ✅ | — | — | ◐ score du matériel en finale ✅ 16 nov. (onglet Arbre) ; tendances ✅ 19 nov. (score selon l'écart d'Elo) | B3 |
| Moteurs distants (nuage) | ✅ | — | ✅ payant | ◐ analyse dans le nuage de Lichess ✅ 18 nov. (lignes déjà calculées) ; pas de moteur distant à soi | K |
| Gaviota | ✅ | ✅ | — | ✗ (Syzygy ✅) | — |

### Saisie, notation, publication

| Fonction | ChessBase | Scid vs. PC | chess.ceo | Trait64 | Prio. |
|---|---|---|---|---|---|
| Saisir un coup au clavier (taper « Cf3 », « e4 ») | ✅ | ✅ | — | ✅ 15 nov. | **J1** |
| Ctrl + molette : taille du texte de la notation et des listes | ✅ | — | — | ✅ 15 nov. | J2 |
| Diagrammes, titres et rubriques dans la notation | ✅ | — | — | ✅ diagrammes ($220) 16 nov., titres de rubrique 19 nov. | G |
| Questions d'entraînement dans une partie (« trouvez le coup », points) | ✅ | — | — | ✅ 16 nov., trois essais, 3-2-1 points | F2 |
| Export HTML/JS jouable, QR code | ✅ | — | — | ✅ page HTML autonome, PDF, PNG, SVG ; QR code vers Lichess 16 nov. | G |
| Lecture vocale des commentaires, saisie à la voix | ✅ | — | — | ✗ | J3 |

### Entraînement, en ligne, matériel

| Fonction | ChessBase | Scid vs. PC | chess.ceo | Trait64 | Prio. |
|---|---|---|---|---|---|
| Retransmissions en direct : échiquiers, barre d'éval par échiquier, classement | ✅ payant | — | ✅ | ✅ 16 nov. : échiquiers, pendules, barre d’éval du moteur local par échiquier, suivi dans l’analyse | **E1** |
| Calcul de variantes (exercice de Stoyko), mat en N | — | ✅ | — | ✅ puzzles ; mats en 1, 2 et 3 tirés de la bibliothèque, exercice de Stoyko 16 nov. | F2 |
| Récolter du matériel d'entraînement d'une base entière | ✅ | — | — | ◐ depuis vos erreurs | F3 |
| Correspondance (Xfcc) | ✅ | ✅ | — | ✅ | D3 |
| Échiquiers électroniques (DGT) | ✅ | ✅ | — | ✅ | K |
| Synchronisation entre appareils, application mobile | ✅ | — | ✅ | ✗ | K |
| Langues | 8+ | 10+ | 7 | 3 (français, anglais, espagnol ✅ 16 nov.) | J3 |

### Interface : ce qui rendrait Trait64 plus beau, vu sur les captures du jour

- **J1 Bibliothèque** : onze boutons sur deux rangées (Téléchargements, Exporter, Polyglot, Importer, Comptes, Mes compétences, Imports reprenables, Exporter cette base, Classer, Ranger…) écrasent la recherche. Garder Importer et Rechercher, ranger le reste dans un menu « Base ». Filtres en pastilles au lieu de grandes cases vides ; liste sur toute la largeur avec l'aperçu dans un panneau redimensionnable ; en-têtes triables ; pagination discrète.
- **J1 Accueil** : un second grand échiquier qui répète l'analyse. Le remplacer par un tableau de bord : dernières parties, révisions du jour, puzzle du jour, nouvelles parties des comptes synchronisés, reprise de l'étude en cours avec une vignette.
- **J2** La barre de menus et la rangée d'onglets disent deux fois la même chose. Une seule navigation (barre latérale à icônes, comme ChessBase 18 et En Croissant) — ✅ 15 nov.
- **J2** Barre d'évaluation sans moteur : déjà estompée, avec une infobulle qui dit de lancer l'analyse (vérifié le 15 nov.).
- **J2** Icônes cohérentes sur les boutons d'action (ChessBase 18 a refait les siennes) ; mode « échiquier seul » plein écran (le « Pro board » de chess.ceo) — ✅ 15 nov. (Ctrl+B, F11).

- **J2** Contrôles communs à une seule mesure (28 px), cases, compteurs, onglets et dialogues redessinés ; nombres des compteurs à la française — ✅ 20 nov. (voir CHANGELOG, « Contrôles d'interface »).

Fait le 15 novembre : bibliothèque, saisie au clavier, tableau croisé, pièces en prise, recherche dans les commentaires, correction des noms, accueil.

Ordre retenu pour coder : **J1 bibliothèque** (tri par en-tête, barre d'outils, filtres) → **J1 saisie au clavier** → **D1 tableau croisé** → **B1 relations d'attaque** → **D1 recherche dans les commentaires** → **D1 correction des noms** → **J1 accueil** → **E1 préparation d'un adversaire en ligne** → **E1 retransmissions en direct**.

## Ce que font les autres, relevé du 12 novembre 2026

Passage en revue de ChessBase, Scid vs. PC, En Croissant, Lichess (analyse) et Arena, côté échiquier et analyse.

| Option | Vue chez | État |
|---|---|---|
| Glisser les pièces | tous | ✅ réparé |
| Pièces qui glissent vers leur case | ChessBase, Lichess, En Croissant | ✅ ajouté |
| Flèches du meilleur coup du moteur | Lichess, En Croissant, ChessBase | ✅ ajouté |
| Lecture automatique d’une partie | Scid vs. PC, ChessBase, Arena | ✅ ajouté |
| Haut/bas pour changer de variante | Lichess, Scid vs. PC | ✅ ajouté |
| Détection des moteurs installés | Arena, En Croissant (téléchargement) | ✅ ajouté |
| Affichage d’un coup sous une image (16 ms) | — | ✅ 55 → 7 ms |
| Sons des coups | Lichess, ChessBase, En Croissant | ✅ ajouté : .deb, AppImage, Windows, macOS |
| Afficher la menace (coup nul) | ChessBase, Scid vs. PC | ✅ ajouté |
| Pièces prises et écart de matériel près de l’échiquier | Lichess, En Croissant | ✅ ajouté |
| Molette pour parcourir les coups | ChessBase, Scid vs. PC | ✅ ajouté, en option |
| Deviner le coup, jouer à l’aveugle | ChessBase, Scid vs. PC | ✅ ajoutés |
| Recherche par placement partiel de pièces | ChessBase, Scid vs. PC | ✅ ajouté, sans index : rejoue toutes les parties |
| Import léger des très grosses bases (positions des 30–40 premiers demi-coups) | Scid vs. PC, En Croissant | à décider |

## Interface native — dev.64, 28 octobre 2026

Navigation latérale, grand échiquier, panneaux adaptables, commandes clavier, police et tailles réglables, contraste renforcé et libellés français/anglais. Débordements, palette des dialogues et profil Joueurs vide corrigés. Treize suites en CI et 1 180 contrôles locaux (captures comprises), schéma 7 conservé. [Périmètre et limites](UI-REDESIGN.md) · [Publication](VALIDATION.md).

## Performances et intégrité — dev.55 / dev.57, 25 octobre 2026

Deux corrections mesurées de l'import (choix de l'index des doublons, calcul du
matériel), sans migration. Sur 10 000 parties réelles : 93,114 → 42,498 s dans
la comparaison conservée. Corrections intégrées et publiées dans dev.55 ;
voir PERFORMANCE et VALIDATION. La qualification Qt séparée a réussi sur 100 000 parties, avec 1 842 navigations
et zéro avertissement QML ; tous les PGN restaurés et la réindexation 10k sont
contrôlés. La vérification manuelle d'intégrité est asynchrone et annulable dans
dev.57 (PR #12), sans changement du schéma.

Paliers conservés : **10 000, 100 000, 500 000, 1, 2, 5 et 10 millions**. Les deux
premiers possèdent des rapports CLI terminés ; Qt est également mesuré sur 100k,
en rendu logiciel sans écran. Les modèles
incrémentaux, l'export asynchrone, les migrations volumineuses, la fusion et la
réparation restent des travaux distincts. Les autres objectifs restent prévus.

La version 0.3 est une nouvelle étape de l’application locale. Elle n’achève pas le catalogue d’environ 245 fonctions envisagé pour Trait64. Les fonctions ci-dessous sont celles réellement présentes dans le code.

| Domaine | Fonctions présentes après 0.3 | Travaux restants |
|---|---|---|
| Apparence | 4 jeux SVG + Unicode, import SVG personnel, 9 palettes, couleurs des cases/fond/repères, préférences persistantes | Textures, animations avancées, logo final |
| Échiquier | Chess960, 960 départs numérotés, éditeur graphique FEN, flèches/cercles persistants | Autres variantes |
| Études | 16 onglets restaurables, annuler/rétablir, duplication, fusion d’arbres, diagramme PNG, étude PDF | Chapitres, références et documents attachés, mise en page avancée |
| Fichiers | EPD classique, import PGN et export de bibliothèque par flux | Polyglot, SCID SI4, ChessBase, T64 compact Move16/TLV/BLAKE3 |
| Bibliothèque | Schéma 7, import PGN parallèle (1–8 lecteurs) par lots reprenable et vérifié, bases nommées, historique PGN, FTS5, index variantes/matériel/Elo/joueurs, compteurs et arbres incrémentaux, filtres combinés, recherche annulable en arrière-plan, pagination par curseur, doublons, réindexation annulable | Qualification sur des corpus PGN réels de plusieurs millions de parties, modèles Qt incrémentaux, dédoublonnage avec choix de fusion, recherche structurelle fine |
| Analyse | Bilan principal, graphe, pertes en centipions, annotations, profils avec options UCI validées, comparaison simultanée de 2 à 4 UCI, MultiPV, profondeur, Syzygy via UCI, file persistante avec variantes/pause/reprise, cache avec provenance et export annoté | Budgets adaptatifs, interface de tablebases dédiée |
| Ouvertures | ECO CC0, classement automatique des parties sans balise, dossier d'une position (coups, score, tranches de force, parties modèles), écart entre un répertoire et les parties jouées, répertoires nommés Blancs/Noirs, transpositions, annotations/priorités, création/fusion/import PGN (compressés compris) et export annulables en arrière-plan, parties modèles, couverture locale asynchrone, analyse moteur de toutes les variantes via copie persistante | Couverture probabiliste globale, comparaison de deux répertoires entre eux, nouveautés théoriques, Polyglot |
| Entraînement | Cartes depuis erreurs, activité quotidienne/hebdomadaire, rappels espacés par position de répertoire, réponses préparées multiples et suivi des rappels manqués | Équivalences validées par moteur, cours de finales, calcul/visualisation, agenda adaptatif, certification tactique |
| Jeu local | Deux humains ou moteur, pendule avec incrément, abandon/réclamation de nulle | Moteur-moteur, périodes multiples, handicap et arbitrage complet |
| Préparation | Fiches joueurs ; statistiques par position, source, nom exact/couleur, période et Elo ; requête annulable, parties exemples et export CSV | Styles d’adversaires, tendances par période, préparation et gestion de tournois |
| Interface | 7 espaces, navigation latérale compacte/développée, commandes clavier, police et tailles réglables, contraste renforcé, libellés français/anglais, fenêtres à partir de 960 × 640 | Panneaux détachables, raccourcis personnalisables, traduction des diagnostics C++ et descriptifs de catalogue |
| Plateforme | Paquets Debian 12/13 amd64, AppImage, installateur source, tests CI et Releases automatisées sans archives Actions | Qualification sur le PC Voyager cible, Flatpak, Windows/macOS, API/plugins |
| Fiabilité | Vérification manuelle d'intégrité asynchrone et annulable, sauvegardes périodiques, avant mise à jour/migration, corbeille, session atomique et préservation des sessions illisibles | Restauration guidée de tout le dossier utilisateur, installation et sauvegarde pré-mise à jour entièrement asynchrones |
| Réseau | Vérification facultative GitHub Releases, trois canaux, SHA-256, notification, téléchargement et installation | Signature indépendante du mainteneur, import distant volontaire, partage ; jeu en ligne exclu du périmètre |
| Fonctions avancées | Études PDF/PNG, bilan moteur expliqué par suites légales et événements matériels, copies annotées, exercices issus des erreurs | Reconnaissance de diagrammes depuis images, rapports de répertoire, détection de faiblesses, cours pédagogiques complets |

Priorité suivante : qualifier les gros corpus et développer les explications vérifiables, puis approfondir les répertoires et l’entraînement. La refonte demandée le 26 octobre est livrée ; préserver ses contrôles visuels. Aucune estimation de niveau Elo à partir d’une partie ne sera développée. Voir [PROJECT-STATUS.md](../PROJECT-STATUS.md) pour reprendre sans recréer l’application. Conserver PGN et les sauvegardes SQLite comme sorties récupérables pendant l’évolution du format T64 expérimental.

## Lot explications — 16 octobre 2026

Le bilan immédiat propose « Comprendre ce coup » : coup joué et réponse moteur,
proposition moteur avant le coup, faits de captures/promotions/échecs/mats/pats,
compte matériel conventionnel et ouverture d’une copie navigable. Les lignes
sont légalement rejouées, avec moteur/budget/profondeur visibles. Ce premier lot
est complété par les motifs tactiques de la PR #8 : fourchettes, clouages au roi,
enfilades du roi, échecs à la découverte et doubles échecs, avec repères PGN.
Les plans, réfutations démontrées et équivalences restent ouverts. Guide : [MOVE-EXPLANATIONS.md](MOVE-EXPLANATIONS.md).

## Lot répertoires — 15 octobre 2026

- [x] Création, fusion, import et export annulables en arrière-plan, progression et transactions atomiques.
- [x] Statistiques et couverture locale asynchrones, annulation et rejet des résultats d’une ancienne bibliothèque.
- [x] Analyse moteur de la copie complète d’un répertoire, profils et budget par position, sans modifier les notes ni les révisions.

Le lot est distribué dans v0.3.0-dev.42 : 11/11 suites sur Debian 12 et 13, paquets et empreintes distantes vérifiés, zéro archive Actions. Les preuves et le commit exact figurent dans VALIDATION.json. Les éditions ponctuelles restent synchrones, les transpositions sont développées une seule fois, et la couverture probabiliste/comparaison des répertoires restent ouvertes.

## Catalogue validé localement — 12 octobre 2026

Trois moteurs amont avec versions, tailles et SHA-256 épinglés ; options et profils indépendants ; téléchargement/extraction asynchrones sans exécution automatique. Bibliothèque de sources PGN : 18 champions classiques, quatre champions FIDE de la période du titre scindé, huit championnes disponibles chez le fournisseur, six matchs historiques et six sélections d’ouvertures. Les collections ne prétendent pas couvrir chaque partie de la carrière ni toutes les championnes. PGN Mentor autorise le téléchargement gratuit mais ne précise pas de licence ouverte de redistribution ; ses fichiers ne sont pas incorporés au dépôt.

## Cahier de continuation accepté

> **Rapproché du code le 12 novembre 2026.** Une case n'est cochée que si la fonction existe dans `main` et qu'un test ou une lecture du code le confirme. `◐` signale une fonction commencée, avec ce qui manque. Les cases vides n'ont pas été trouvées dans le code.

Les listes suivantes représentent les objectifs détaillés demandés le 11 octobre. Une case ouverte signifie que l’objectif complet reste à terminer, même lorsqu’une première capacité figure dans le tableau ci-dessus. Les fonctions déjà utilisables doivent rester opérationnelles. Les mesures de performances seront publiées avec leur protocole, sans comparaison non étayée.

### A. Performances et grandes bases de données — PRIORITÉ CRITIQUE

Je veux que Trait64 puisse travailler efficacement avec plusieurs millions de parties réelles.

Implémente :

- [ ] ◐ Un importateur PGN parallèle et performant — partiel : 1 à 8 lecteurs, qualifié à 500 000 et un million de parties réelles (voir PERFORMANCE.md) ; 2, 5 et 10 millions restent à mesurer.
- [x] Une importation reprenable après interruption.
- [x] Une progression détaillée des importations.
- [x] L'indexation progressive des positions — index allégé du schéma 12 : 20 premiers coups position par position, le reste par signature (matériel, pions).
- [x] Des index persistants réutilisables. — clés Zobrist et index SQLite conservés dans la base
- [x] Des recherches annulables en arrière-plan.
- [x] Une pagination efficace par curseur.
- [ ] ◐ Des modèles Qt incrémentaux — partiel : pages par curseur ; à qualifier au million.
- [ ] ◐ Le chargement paresseux des parties — partiel : la liste est paginée ; le reste à mesurer.
- [ ] ◐ L'optimisation des requêtes SQLite — partiel : requêtes préparées gardées, recherche de position menée par ses résultats quand elle est rare ; le dossier d'une position très courante reste lent sur une grosse base.
- [ ] La fusion intelligente des doublons.
- [ ] La conservation des annotations lors des fusions.
- [x] Une recherche structurelle par matériel et configuration des pions. — filtre matériel et « même structure de pions »
- [x] Une recherche combinant joueur, Elo, couleur, position, tournoi, date et ouverture. — recherche avancée de la bibliothèque
- [x] Une surveillance de l'intégrité des bases. — contrôle en arrière-plan, annulable
- [ ] ◐ Une procédure de restauration et de réparation — partiel : sauvegarde complète et restauration ; pas de réparation d'une base abîmée.
- [x] Une gestion fiable des migrations. — schéma 12, sauvegarde avant chaque migration

Teste le logiciel sur de véritables corpus PGN de 1, 2, 5 et 10 millions de parties.

Mesure systématiquement les temps d'importation, la consommation mémoire, les temps d'ouverture et les performances des recherches.

Compare les résultats avec les benchmarks publiés par Pragma Chess, à matériel et conditions comparables lorsqu'ils sont reproductibles.

Ne prétends jamais que Trait64 est plus rapide sans preuve mesurée.

### B. Analyse et compréhension des coups — PRIORITÉ CRITIQUE

Créer un véritable système d'explication échiquéenne inspiré des meilleurs outils existants, notamment le mode Explain de Pragma Chess.

Fonctionnalités :

- [x] Bouton « Comprendre ce coup » dans le bilan.
- [ ] Réfutations visuelles des erreurs.
- [x] Affichage de la variante moteur avant le coup et de sa réponse au coup joué.
- [x] Faits de captures/promotions et variation du compte matériel dans la suite ; gain forcé non déduit.
- [x] Détection des fourchettes/attaques multiples dans les suites du bilan (captures laissant le roi en sécurité, sans gain forcé revendiqué).
- [x] Détection des clouages absolus au roi (les clouages relatifs restent à développer).
- [x] Détection des enfilades du roi (autres enfilades à développer).
- [ ] Détection des attaques à la découverte : échecs à la découverte et doubles échecs implémentés ; attaques sans échec à développer.
- [ ] Détection des déviations et surcharges.
- [x] Détection des sacrifices tactiques justifiés (bilan : offre d'au moins deux points sans perte d'évaluation).
- [x] Reconnaissance des menaces de mat. — mat en un coup si l'adversaire passait
- [ ] Explication des séquences forcées.
- [ ] Analyse des structures de pions. — commencé : ce qu'un coup change (isolé, doublés, passé) est dit dans l'explication ; pas d'analyse d'ensemble
- [ ] Analyse de la sécurité des rois.
- [ ] Identification des colonnes ouvertes et des cases faibles.
- [ ] Explication des plans stratégiques lorsque des éléments concrets les justifient.
- [ ] Comparaison visuelle entre le coup joué et le meilleur coup.
- [x] Analyse automatique des variantes secondaires.
- [x] File de tâches d'analyse persistante.
- [ ] Budgets de calcul adaptatifs.
- [ ] ◐ Comparaison détaillée des conclusions de plusieurs moteurs — partiel : 2 à 4 profils côte à côte, sans synthèse.
- [ ] ◐ Exploitation des tables de finales Syzygy — chemin transmis au moteur, tables à 7 pièces en ligne, lecture des tables locales dans l'explorateur, téléchargement vérifié et reprenable des paquets 3-4-5 et 6 pièces.
- [x] Conservation et réutilisation des évaluations précédentes.
- [ ] ◐ Explications pédagogiques en français — partiel : suites légales et cinq motifs ; pas encore le « pourquoi ».

Les explications doivent s'appuyer sur de véritables calculs et des caractéristiques échiquéennes vérifiables.

Si une explication ne peut pas être établie avec suffisamment de confiance, le logiciel doit le préciser plutôt que d'inventer une justification.

Prévois une architecture permettant éventuellement l'intégration ultérieure d'une IA locale, sans la rendre obligatoire.

### C. Refonte et amélioration du bilan de partie

**Consigne importante : je ne veux aucune estimation artificielle du niveau Elo à partir d'une partie.**

Ne développe surtout pas les fonctions du type :

« Tu as joué comme un 2200 Elo. »

Je considère cette information peu utile et potentiellement trompeuse.

À la place, le bilan doit fournir :

- [x] Un graphique d'évaluation. — bilan de partie
- [ ] Les moments critiques.
- [x] Les imprécisions, erreurs et gaffes.
- [x] La perte en centipions.
- [ ] ◐ L'évolution des chances de gain si elle peut être calculée correctement — partiel : WDL affiché quand le moteur le fournit.
- [ ] Les coups ayant réellement changé le cours de la partie.
- [x] Les meilleures alternatives.
- [x] Les variantes justificatives. — suites légales rejouées
- [ ] ◐ Les erreurs tactiques — partiel : limitées aux motifs reconnus.
- [ ] Les erreurs stratégiques suffisamment identifiables.
- [ ] Les possibilités manquées.
- [ ] ◐ Les phases de la partie à retravailler — partiel : précision par phase.
- [x] Des exercices créés à partir des erreurs. — cartes et puzzles tirés du bilan
- [ ] ◐ Une comparaison avec les erreurs récurrentes des parties précédentes — partiel : tableau de bord d'un profil, sans rapprochement partie par partie.
- [ ] Des recommandations d'entraînement justifiées.

Ajouter des paramètres permettant de régler la profondeur, le moteur et le temps consacré au bilan.

Le bilan doit être sérieux, informatif et pédagogique, sans gamification artificielle ni compliments automatiques.

### D. Bases de données et interopérabilité

Ajouter :

- [x] Importation directe de parties Lichess. — compte synchronisé, lien de partie collable
- [x] Importation directe de parties Chess.com.
- [x] Synchronisation facultative de ces sources. — seules les nouvelles parties sont téléchargées
- [ ] Importation des formats ChessBase compatibles.
- [x] Importation du format SCID SI4 (le SI5 reste à faire).
- [x] Lecture et création de livres Polyglot. — lecture `.bin` et export depuis la bibliothèque
- [x] Gestionnaire de bases téléchargeables. — 42 collections
- [x] Gestionnaire de sources de données. — bases nommées, recueils qui suivent leur fichier
- [x] Historique des importations.
- [ ] ◐ Vérification des licences des bases — partiel : licence affichée au catalogue, non vérifiée pour un fichier importé.
- [x] Bases consacrées aux champions du monde.
- [x] Bases de parties historiques.
- [x] Bases thématiques. — ouvertures
- [x] Collections personnalisables. — collections et favoris
- [x] Recherche de nouveautés par rapport à une base de référence. — première position absente de la base locale
- [ ] Statistiques avancées de tournois.
- [x] Exportation CSV des statistiques de préparation, avec filtres et FEN.
- [ ] Comparaison de plusieurs bases.
- [x] Recherche de positions indépendamment de l'ordre des coups. — index par position, variantes comprises

Privilégie les formats ouverts et les sources légalement réutilisables.

Ne contourne aucune protection d'accès aux bases propriétaires.

### E. Répertoires d'ouvertures et préparation d'adversaire

Créer un véritable système de préparation pour les joueurs compétitifs.

Ajouter :

- [x] Répertoires séparés pour les Blancs et les Noirs.
- [x] Variantes principales et secondaires.
- [x] Gestion des transpositions.
- [x] Couverture des réponses adverses — lacunes observées et couverture probabiliste d'après les fréquences de la bibliothèque
- [x] Détection des trous dans les répertoires. — lacunes observées dans la bibliothèque
- [x] Statistiques par position.
- [x] Statistiques par plage de la moyenne des deux Elo connus.
- [x] Statistiques par période (années).
- [x] Références vers des parties modèles.
- [x] Identification des positions peu maîtrisées par l’historique des rappels.
- [x] Comparaison de plusieurs répertoires. — deux à la fois : positions communes, propres, et coups préparés différents
- [ ] ◐ Détection des nouveautés théoriques — partiel : nouveauté dans la base locale seulement.
- [x] Entraînement du répertoire par positions dues et réponses préparées multiples.
- [x] Répétition espacée simple par position.
- [x] Importation et exportation PGN des répertoires.

Créer un mode **Préparation d'adversaire**.

L'utilisateur doit pouvoir sélectionner un adversaire et obtenir :

- [x] Ses ouvertures principales. — fiche joueur et préparation
- [ ] Ses réponses les plus fréquentes.
- [x] Ses résultats avec chaque couleur.
- [ ] ◐ Ses tendances selon les périodes — partiel : filtre de période, pas de courbe dans le temps.
- [ ] Les variantes qu'il joue régulièrement.
- [ ] Ses choix dans des positions précises.
- [ ] Les faiblesses statistiques réellement observables.
- [ ] Des propositions de préparation.
- [ ] Des parties de référence.
- [ ] ◐ Un dossier de préparation exportable — partiel : CSV ; pas de PDF.

Distingue toujours une nouveauté théorique d'un simple coup absent de la base utilisée.

### F. Entraînement intelligent et progression

Améliore fortement le système d'entraînement.

Ajouter :

- [x] Exercices tactiques par thème et difficulté. — puzzles Lichess, classement Elo, thèmes
- [x] Entraînement aux ouvertures. — révision des positions de répertoire
- [x] Entraînement aux finales. — huit finales de référence jouées contre le moteur ; pas de suivi des réussites
- [ ] Entraînement au calcul.
- [ ] Entraînement à la visualisation.
- [x] Échecs à l'aveugle. — pièces masquées sur l'échiquier d'analyse
- [x] Exercices de coordonnées. — trente secondes, vu des Blancs ou des Noirs
- [ ] Exercices personnalisés.
- [x] Exercices extraits des parties personnelles.
- [ ] Entraînement sur les erreurs récurrentes.
- [ ] ◐ Plusieurs solutions correctes acceptées lorsqu'elles sont vérifiées — partiel : pour le répertoire seulement, pas par moteur.
- [ ] ◐ Répétition espacée avancée — partiel : répertoires (version simple) et puzzles manqués (1, 3, 7 jours) ; pas d'intervalle ajusté à la difficulté
- [x] Calendrier de révision.
- [ ] ◐ Historique des entraînements — partiel : suivi quotidien et hebdomadaire.
- [x] Statistiques de progression par thème. — réussite par thème des puzzles ; pas d'évolution dans le temps
- [x] Objectifs personnels. — objectif quotidien
- [ ] Programmes d'entraînement personnalisés.
- [x] Un mode entraîneur pour créer des exercices destinés aux élèves. — 17 déc.

Créer également un entraîneur interactif proposant, après une erreur :

- [ ] Rejouer le coup.
- [ ] Comprendre l'erreur.
- [ ] Voir la réfutation.
- [ ] Continuer malgré l'erreur.

Étudier l'utilisation facultative de moteurs inspirés du jeu humain, tels que Maia, pour diversifier les entraînements.

### G. Études et outils pédagogiques

Ajouter :

- [ ] ◐ Organisation des études en chapitres — partiel : un recueil PGN tient lieu de chapitres.
- [ ] Sous-chapitres.
- [x] Titres et sous-titres. — titres de rubrique `[%title …]` 19 nov.
- [x] Paragraphes pédagogiques. — commentaires longs, questions d'entraînement `[%tqu 1]`
- [x] Images et diagrammes. — diagrammes `$220` dans la notation 16 nov., export PNG/SVG
- [ ] Références vers des parties.
- [ ] Liens entre plusieurs études.
- [ ] Réutilisation d'analyses sans duplication inutile.
- [ ] Projets de travail enregistrables.
- [ ] ◐ Organisation des documents de préparation — partiel : explorateur d'études : dossiers, renommage, déplacement.
- [ ] ◐ Recherche globale dans les études — partiel : noms de fichiers et parties ; pas le texte des commentaires.
- [ ] ◐ Historique des modifications — partiel : annuler/rétablir et instantanés.
- [x] Instantanés récupérables. — 14 instantanés automatiques
- [x] Importation d'études Lichess. — lien d'étude ou de chapitre collable ; jamais vu répondre en vrai (pas d'accès à Lichess en test)

## Pistes retenues pour se distinguer (6 novembre 2026)

Trois ajouts qui n'existent chez aucun concurrent libre, et que l'architecture locale de Trait64 rend possibles.

- [x] **Suivre les tournois en direct.** (15 novembre : échiquiers de la ronde et partie suivie dans l'analyse ; reste l'entrée et la sortie du répertoire signalées en direct.) Lichess diffuse ses retransmissions en PGN par une API publique et gratuite. Suivre une partie coup par coup avec son propre moteur, et voir en direct quand elle entre dans son répertoire et où elle en sort. ChessBase fait payer cet usage.
- [x] **Partager sans serveur.** Exporter une étude ou un bilan en un fichier HTML autonome, échiquier et variantes compris. Cela règle la faiblesse du « tout local » sans renier la promesse : un fichier n'est pas un compte. — fait pour une étude (export HTML) ; pas pour un bilan
- [ ] **Saisir une partie depuis une feuille de notation.** Photographier la feuille et en tirer le PGN. C'est le point de douleur du joueur de club, et personne ne le fait bien. Le plus coûteux des trois.
- [ ] ◐ Rapports PDF avancés — partiel : étude en PDF avec diagramme et notation.
- [x] Exportation de diagrammes SVG.
- [ ] Modèles personnalisables de rapports.

L'objectif est de permettre à Trait64 de servir aussi bien à un joueur qu'à un entraîneur, un auteur ou un club.

### H. Gestionnaires de moteurs et de bases

Ajouter des gestionnaires permettant à l'utilisateur :

- [x] De rechercher les moteurs disponibles. — détection des moteurs installés, 12 novembre
- [x] De télécharger des moteurs open source. — Stockfish, Arasan, PlentyChess
- [x] De les installer.
- [x] De les supprimer.
- [ ] De les mettre à jour.
- [x] De créer différents profils.
- [x] De configurer indépendamment les threads, le Hash, le MultiPV et les autres options UCI.
- [x] De télécharger des bases de parties.
- [x] De consulter leur taille, source et licence.
- [ ] De gérer les versions installées.
- [x] De télécharger des tables Syzygy adaptées à son stockage disponible.

Respecter les licences et vérifier les téléchargements.

Ne jamais exécuter automatiquement un fichier non fiable.

### I. Système de mises à jour, fiabilité et sécurité

Le système GitHub existe déjà. Il faut le conserver et le perfectionner.

Ajouter ou vérifier :

- [ ] Signatures cryptographiques indépendantes des publications.
- [x] Vérification d'intégrité des téléchargements. — SHA-256
- [x] Restauration guidée après échec. — liste des sauvegardes, restauration qui sauvegarde d'abord la bibliothèque remplacée
- [x] Sauvegardes complètes avant migration.
- [x] Installation asynchrone.
- [ ] Gestion correcte des interruptions.
- [x] Conservation des préférences.
- [x] Conservation des bases de données.
- [ ] Gestion des versions incompatibles.
- [ ] ◐ Tests d'installation sur Voyager/Debian — partiel : Debian 12/13 et 10 autres images en CI ; jamais sur la machine réelle.
- [ ] Tests Wayland et X11.
- [x] Tests de régression. — 20 suites, parcours rejoués à vrais clics
- [ ] Tests de sécurité.
- [ ] ◐ Journaux de diagnostic exportables — partiel : page Intégrité & diagnostic, sans export.
- [x] Vérification des dépendances. — lanceur de l'AppImage, 12 distributions testées à chaque version

Éviter toute télémétrie obligatoire.

### J. Plateformes, ergonomie et accessibilité

Poursuivre le support Linux, puis préparer :

- [x] Windows. — installateur publié à chaque version
- [x] macOS. — image `.dmg` puce Apple
- [ ] Flatpak.
- [ ] Distribution Flathub.
- [ ] ◐ Traductions complètes — partiel : interface français/anglais ; diagnostics techniques non traduits.
- [x] Libellés français/anglais de l’interface et changement de langue conservant les valeurs des listes.
- [ ] Compléter les traductions des diagnostics C++ et descriptifs de catalogue.
- [x] Navigation principale et palette de commandes au clavier.
- [ ] Audit exhaustif du parcours clavier et des technologies d’assistance.
- [x] Raccourcis personnalisables. — les dix-huit raccourcis de l'analyse et des études
- [ ] Améliorations d'accessibilité.
- [x] Gestion des petites résolutions. — vérifiée à 960 × 640
- [x] Panneaux détachables si compatibles avec notre conception.
- [x] Dispositions de travail enregistrées.
- [x] Configuration de plusieurs espaces de travail.
- [x] Tutoriel de première utilisation. — le guide s'ouvre sur « Premiers pas » au premier lancement
- [x] Documentation utilisateur intégrée — guide de l'utilisateur en douze sections (Aide), français et anglais

Conserve l'identité visuelle actuelle. L'esthétique n'est pas notre priorité immédiate : nous y reviendrons plus tard.

### K. Fonctionnalités avancées à prévoir

Lorsque les fonctions principales seront suffisamment robustes :

- [x] Reconnaissance de diagrammes à partir d'images.
- [x] Validation manuelle des FEN reconnues.
- [x] Prise en charge des échiquiers électroniques.
- [x] Tournois moteur contre moteur. — toutes rondes, 2 à 8 profils
- [ ] Benchmarks automatisés de moteurs.
- [ ] Assistant IA pédagogique facultatif.
- [ ] Modèles IA locaux.
- [ ] API publique versionnée.
- [x] Gestionnaire d'extensions.
- [x] Synchronisation chiffrée facultative entre appareils.
- [x] Application compagnon mobile.
- [x] Rapports approfondis sur les faiblesses.
- [ ] Bibliothèques de cours.
- [ ] ◐ Compatibilité avec d'autres variantes d'échecs lorsque cela ne fragilise pas les fonctions principales — partiel : Chess960.

---


Références étudiées et précautions de réutilisation : [SOURCES.md](SOURCES.md). Ordre de travail et reprise : [PROJECT-STATUS.md](../PROJECT-STATUS.md).

13 octobre : répertoires par position, partage des transpositions, PGN et rappels espacés implémentés. Les réponses adverses absentes sont détectées par rapport à la bibliothèque ; couverture probabiliste globale, comparaison de répertoires et analyse moteur des branches restent à développer. Guide : [REPERTOIRES-IMPORTS.md](../REPERTOIRES-IMPORTS.md).

15 octobre : stockage Actions nettoyé (8,37 Go) et purge automatique intégrée par la PR #4. La PR #5 ajoute l'import parallèle, corrige la notation SAN historique et protège les sorties du benchmark. Dix suites réussissent sur Debian 12 et 13 ; corpus réel de 10 000 parties avec pause/reprise et sauvegarde vérifiées. Voir [PERFORMANCE.md](../PERFORMANCE.md). Prochain lot : file d'analyses persistante et explications vérifiables, puis entraînement et répertoires ; détails de reprise dans [PROJECT-STATUS.md](../PROJECT-STATUS.md).

15 octobre, lot analyses : file Qt/SQLite persistante, copie indépendante de l’étude, toutes les branches, pause/reprise après arrêt réel, MultiPV, cache borné tenant compte de l’historique et de l’identité moteur, export PGN annoté sans prolonger la ligne jouée. Les scores de mat ne produisent plus de pertes artificielles en centipions. Guide : [ANALYSIS-QUEUE.md](../ANALYSIS-QUEUE.md).

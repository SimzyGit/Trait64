## Premiers pas

Trait64 travaille sur votre appareil : vos parties, vos études et vos analyses restent chez vous, sans compte ni connexion obligatoire.

1. **Ouvrez une partie.** Depuis l'accueil, *Exemples* charge quelques parties ; *Fichier → Importer des parties* (Ctrl+O) lit un fichier PGN ou un texte collé. Un lien de partie ou d'étude Lichess se colle au même endroit.
2. **Installez un moteur.** Stockfish déjà installé est trouvé tout seul. Sinon, *Moteur → Télécharger un moteur* en installe un vérifié, et le bouton *Détecter* des paramètres relance la recherche.
3. **Analysez.** Dans l'onglet *Analyse*, *Analyser* lance le moteur sur la position affichée ; *Bilan* passe toute la partie en revue.

Trois présentations, au choix dans *Paramètres → Interface* :

- **ChessBase** (par défaut) : un ruban de commandes en haut (Fichier, Accueil, Base, Partie, Moteur, Entraînement, Affichage, Aide), les fenêtres en onglets dessous — Bases, Parties, Analyse… — et la fenêtre des bases à l'ouverture. Double-clic sur un onglet du ruban ou *Ctrl+F1* pour le replier.
- **En Croissant** : une barre de pages à gauche, la barre de menus, l'accueil à l'ouverture.
- **Personnalisé** : vous choisissez le ruban, la barre de menus, la barre latérale, les onglets et la page de démarrage ; *Enregistrer le profil* garde aussi la disposition des panneaux et le thème, sous un nom. Plusieurs profils se gardent et s'échangent.

*Ctrl+K* ouvre la palette de commandes, qui retrouve n'importe quelle action par son nom.

## Installer et configurer

### Comment l'installer sous Windows ?
<!-- pc smartscreen antivirus zip exe défaut inconnu éditeur bloqué -->
1. Sur la page des versions, prenez `Trait64-…-windows-x86_64.zip`.
2. Clic droit sur le fichier, *Extraire tout…*, dans un dossier à vous : `Documents\Trait64`, par exemple. Évitez `Program Files`, où les mises à jour ne peuvent pas écrire.
3. Ouvrez `trait64.exe`. Si Windows affiche « Windows a protégé votre ordinateur », cliquez *Informations complémentaires*, puis *Exécuter quand même* : le programme n'a pas de certificat Microsoft payant.
4. Pour l'avoir sous la main, clic droit sur l'icône de la barre des tâches, *Épingler*.

### Comment l'installer sur un Mac ?
<!-- macos apple gatekeeper dmg intel m1 m2 m3 non vérifié développeur bloqué homebrew -->
1. Menu *Pomme → À propos de ce Mac* : une puce *Apple M…* demande le fichier `macos-arm64.dmg`, un processeur *Intel* le fichier `macos-x86_64.dmg`.
2. Ouvrez l'image et glissez Trait64 dans *Applications*.
3. Au premier lancement, macOS le refuse. Faites clic droit → *Ouvrir* ; sur les versions récentes, allez dans *Réglages Système → Confidentialité et sécurité* et cliquez *Ouvrir quand même*.

### Comment l'installer sous Linux ?
<!-- ubuntu debian mint fedora arch appimage deb terminal commande exécutable raspberry -->
Le plus simple est d'ouvrir un terminal et de coller :

`curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash`

Le programme est vérifié et ajouté au menu des applications. À la main :

- **AppImage** (la plupart des distributions) : clic droit → *Propriétés → Permissions → Autoriser l'exécution*, puis double-clic.
- **Paquet Debian** (12 et 13) : `sudo apt install ./trait64_…_amd64.deb` dans un terminal ; le double-clic ne suffit pas.
- **Raspberry Pi 64 bits** : prenez les fichiers `aarch64` ou `arm64`.

Ubuntu 22.04, Mint 21 et Debian 11 sont trop anciens pour l'AppImage.

### Comment l'installer sur Android ?
<!-- apk téléphone tablette samsung source inconnue play store -->
Ouvrez le fichier `android-arm64.apk` depuis le téléphone. Android demande une fois d'autoriser l'installation depuis votre navigateur ou votre gestionnaire de fichiers : acceptez, puis revenez en arrière. Stockfish est déjà dedans. Il n'existe pas de version iPhone.

### Que faire après l'installation ?
<!-- débuter commencer première fois démarrer configuration initiale -->
1. **Le moteur** : *Paramètres → Détecter* trouve Stockfish s'il est installé. Sinon *Moteur → Télécharger un moteur*, puis Stockfish.
2. **L'effort de l'ordinateur** : *Paramètres → Effort de l'ordinateur*, voir « Régler selon son ordinateur ».
3. **Vos comptes** : *Fichier → Comptes Lichess et Chess.com*, votre pseudo suffit, sans mot de passe.
4. **Une base** : *Bases*, puis *Grandes bases* dans la colonne de gauche.
5. **L'allure** : *Affichage → Pièces, échiquier et couleurs*.

### Comment changer la langue ?
<!-- anglais français english traduction -->
*Affichage → Pièces, échiquier et couleurs*, puis *Langue*. Le changement est immédiat.

### Comment le désinstaller ?
<!-- supprimer enlever retirer effacer programme -->
- **Windows** : supprimez le dossier de Trait64. **Mac** : mettez l'application à la corbeille.
- **Linux** : `sudo apt remove trait64` pour le paquet, ou la commande d'installation suivie de `-s -- --uninstall`.
- Vos parties restent : elles vivent dans le dossier des données, que *Paramètres* indique. Supprimez-le aussi si vous voulez tout effacer.

## Régler selon son ordinateur

### Quel réglage choisir ?
<!-- puissance effort économe équilibré maximum performance configuration recommandée cœurs threads hash ram -->
Tout tient dans *Paramètres → Effort de l'ordinateur* :

| Votre machine | Réglage |
|---|---|
| Ordinateur ancien, 4 Go de mémoire, portable sur batterie | *Économe* |
| Ordinateur courant, 8 à 16 Go | *Équilibré* (au départ) |
| Grosse machine, analyse longue pendant une pause | *Maximum* |

*Économe* prend un quart des cœurs et s'arrête à la profondeur 22, déjà bien au-dessus du niveau humain. Aucun de ces réglages ne change la force de l'analyse à profondeur égale : seulement le temps pour y arriver.

Le réglage vaut pour tout : analyse, bilans, imports, tournois de moteurs. Les analyses en arrière-plan se contentent des cœurs que l'analyse affichée laisse libres, et les moteurs passent toujours après vos autres programmes. Un moniteur système peut donc montrer un processeur occupé sans que l'ordinateur ralentisse.

### L'ordinateur chauffe, ventile ou rame. Que faire ?
<!-- lent lenteur lag saccade ventilateur bruit chaud batterie ressource processeur cpu mémoire freeze gèle -->
1. Arrêtez le moteur quand vous ne lisez pas ses lignes : c'est lui qui consomme, pas l'échiquier. Fenêtre réduite, il se met en pause tout seul.
2. Passez en *Économe* dans *Paramètres*.
3. Regardez *Moteur → Analyses en arrière-plan* : une file de parties à relire tourne peut-être encore.
4. Cochez *Réduire les animations* dans *Affichage → Pièces, échiquier et couleurs*.
5. Si l'affichage lui-même saccade, essayez *Paramètres → Affichage sans la carte graphique*.

### Bien régler son moteur : Stockfish, Lc0 et Maia
<!-- tuto tutoriel pas à pas réglage engine moteur configurer stockfish lc0 leela maia profil variantes multipv niveau conseillé optimal -->
Chaque moteur a son usage : **Stockfish** pour analyser, **Lc0** pour un second avis plus stratégique, **Maia** pour jouer contre un adversaire qui se trompe comme un humain. Tout se règle dans *Moteur → Paramètres du moteur…*

**Installer.** Sous Linux, *Moteur → Télécharger un moteur* les propose tous les trois. Sous Windows et sur Mac, ces téléchargements ne conviennent pas : prenez le moteur sur son site officiel, puis désignez-le avec *Parcourir*. Sur Android, Stockfish est déjà dans l'application.

**Stockfish, pour analyser**

1. *Effort de l'ordinateur* : *Équilibré*, ou *Économe* sur un portable. Les cœurs et la mémoire suivent.
2. *Variantes* et *Profondeur d'analyse*, selon ce que vous cherchez :

| Vous voulez | Variantes | Profondeur |
|---|---|---|
| Revoir une partie | 3 | sans limite |
| Trouver le meilleur coup d'une position difficile | 1 | sans limite |
| Préparer une ouverture | 4 ou 5 | 25 à 30 |
| Ménager la batterie | 1 ou 2 | 20 à 22 |

3. Pour les finales, *Télécharger 3 à 5 pièces* (939 Mio) : le moteur connaît alors leur résultat exact.
4. *Démarrer / appliquer*, puis donnez un nom au réglage et choisissez *Mémoriser*. Vous le retrouverez avec *Charger*.

**Lc0, pour un second avis**

1. Mémorisez d'abord votre réglage de Stockfish : charger un autre profil remplace les valeurs affichées.
2. Choisissez le profil *Lc0*, puis *Charger*. Hors de Linux, il lui faut aussi un fichier de réseau, à placer dans son dossier.
3. Laissez-lui du temps. Sans carte graphique, il examine bien moins de positions que Stockfish : ne comparez pas leurs profondeurs, et fiez-vous à Stockfish pour la tactique.
4. *Moteur → Comparer plusieurs moteurs…* les montre côte à côte.

**Maia, pour jouer et pour se comparer**

1. Rien à installer : Maia-3 est dans le logiciel, sur tous les systèmes. Elle a appris sur des parties de Lichess, de 600 à 2600.
2. Dans *Partie → Jouer une partie…*, choisissez une force et le style *Maia*. Elle joue les coups d'un vrai joueur de ce niveau, fautes comprises.
3. Dans l'analyse, l'onglet *Humains*, à côté de *Moteur*, montre ce que jouerait votre niveau. Laissez Stockfish chercher en même temps : c'est lui qui dit si ces coups sont bons.
4. Les réseaux Maia 1100 à 1900 à télécharger restent là pour les tournois entre moteurs.

Les autres options du moteur, en bas des *Paramètres*, peuvent rester telles quelles.

### Comment régler les cœurs et la mémoire à la main ?
<!-- threads fils hash table hachage mio avancé -->
Dans *Paramètres*, *Fils de calcul* est le nombre de cœurs du moteur : jamais plus que la machine n'en a. *Mémoire* est sa table de travail : 256 à 512 Mio suffisent pour quelques minutes d'analyse, davantage ne sert que pour des heures sur une même position. Gardez au moins la moitié de la mémoire de l'ordinateur libre. *Démarrer / appliquer* prend en compte les changements.

### Le texte est trop petit ou trop grand
<!-- taille police zoom écran 4k haute définition lire vue lisible grossir agrandir -->
*Affichage → Pièces, échiquier et couleurs* règle à part la *Taille du texte*, la *Taille de l'interface* et la *Taille de l'échiquier*. La police pour la dyslexie, le contraste renforcé et les flèches pour daltoniens sont au même endroit. *Ctrl* + molette au-dessus de l'échiquier change sa taille.

### Combien de place faut-il sur le disque ?
<!-- espace stockage gigaoctet go disque plein taille base -->
Quelques centaines de mégaoctets pour le programme et vos parties. Une grande base compte environ 1,2 Go par million de parties. Les sauvegardes ne dépassent jamais 4 Go. *Outils → Compacter la bibliothèque* rend la place des parties supprimées.

### Utiliser la puissance d'un autre ordinateur
<!-- distant serveur ssh cloud à distance -->
*Paramètres → Moteur d'un autre ordinateur…* fait calculer une machine plus rapide par SSH. Il faut pouvoir s'y connecter avec une clé, sans mot de passe.

### L'emporter sur une clé USB
<!-- portable usb école club sans installer -->
*Fichier → Trait64 sur une clé USB…* y copie le programme et vos données. Il se lance ensuite depuis la clé, sans rien laisser sur l'ordinateur.

## Questions fréquentes

### Est-ce gratuit ? Que devient ce que j'y mets ?
<!-- prix payer abonnement publicité vie privée données compte confidentialité télémétrie libre -->
Oui, entièrement, sans publicité ni compte. C'est un logiciel libre (licence AGPL). Vos parties, études et analyses restent sur votre appareil ; rien n'est envoyé sans que vous le demandiez.

### Ça marche sans Internet ?
<!-- hors ligne avion connexion réseau -->
Oui : échiquier, moteur, bibliothèque, dix mille puzzles, leçons et livres. Il faut une connexion pour vos comptes en ligne, les téléchargements, les statistiques Lichess et les tournois en direct.

### Comment ouvrir un fichier PGN ?
<!-- importer charger partie coller texte glisser lire fichier -->
*Fichier → Importer des parties* (Ctrl+O). On peut aussi glisser le fichier dans la fenêtre, ou copier le texte de la partie et faire *Ctrl+V* : elle s'ouvre sur l'échiquier.

### Comment récupérer mes parties Lichess ou Chess.com ?
<!-- compte synchroniser import pseudo télécharger mes parties en ligne -->
*Fichier → Comptes Lichess et Chess.com* : tapez votre pseudo, choisissez la période, synchronisez. Aucun mot de passe n'est demandé. Les fois suivantes, seules les nouvelles parties arrivent. *Chercher les nouvelles parties chaque jour* s'en charge seul.

### Comment saisir une partie jouée en club ?
<!-- otb feuille papier entrer noter tournoi pendule photo -->
*Fichier → Nouvelle étude* (Ctrl+N), puis jouez les coups sur l'échiquier ou tapez-les (Ctrl+L). *Partie → Informations de la partie…* reçoit les noms et le résultat, *Ctrl+S* enregistre. *Partie → Feuille de partie en photo…* aide à la recopier.

### Comment trouver mes erreurs ?
<!-- analyser bilan gaffe faute revoir comprendre ordinateur review précision -->
Ouvrez la partie, puis *Bilan*. Chaque coup est classé, la courbe montre où la partie a tourné, et un clic sur une faute explique pourquoi. Pour les rejouer en exercice : *Entraînement → Puzzles tactiques*, puis vos propres fautes.

### Aucun moteur n'est trouvé
<!-- stockfish absent installer marche pas analyse rien ne se passe uci détecter -->
*Moteur → Télécharger un moteur* en installe un vérifié. Si vous en avez déjà un, *Paramètres → Parcourir* permet de désigner le fichier. Un moteur du dossier *Téléchargements* n'est jamais choisi tout seul : utilisez *Détecter*.

### Quel moteur choisir ?
<!-- meilleur stockfish maia lc0 plentychess arasan niveau fort -->
Pour analyser : Stockfish. Pour s'entraîner contre quelqu'un qui joue comme un humain : Maia, comprise dans le logiciel, de 600 à 2600.

### Que veut dire +1,5 ou −0,8 ?
<!-- évaluation score chiffre barre avantage signification mat -->
L'avantage en pions, vu des Blancs : +1,5 vaut un pion et demi pour eux, −0,8 un peu moins d'un pion pour les Noirs. « M4 » annonce un mat en quatre coups. En dessous de 0,5, la partie est équilibrée.

### Où télécharger des parties de maîtres ?
<!-- base database grande référence twic lichess élite champion télécharger ffe fide -->
Tout est dans la page *Bases*, colonne de gauche, sous *À télécharger* : grandes bases, bases de référence (diffusions Lichess, tournois français), par année, champions, ouvertures, problèmes, tables de finales.

### Le téléchargement d'une base est interrompu
<!-- coupé arrêté bloqué échec reprendre erreur import -->
Relancez-le : il reprend où il en était. Un import interrompu reprend depuis *Fichier → Imports PGN reprenables*.

### Comment chercher une partie ?
<!-- recherche trouver joueur position ouverture filtre bibliothèque -->
*Bases → Recherche avancée* filtre par joueur, tournoi, année, Elo, ouverture ou matériel. Pour les parties passées par la position affichée, ouvrez l'onglet *Parties* de l'analyse.

### Puis-je ouvrir mes bases ChessBase, SCID ou En Croissant ?
<!-- cbh cbv si4 si5 db3 convertir migrer importer autre logiciel -->
Oui : importez le fichier comme un PGN. ChessBase (`.cbh`, avec les fichiers du même nom à côté), SCID (`.si3`, `.si4`), En Croissant (`.db3`). *Exporter cette base…* fait le chemin inverse.

### Comment créer un répertoire d'ouvertures ?
<!-- opening apprendre réviser lignes préparer blancs noirs -->
*Base → Mes répertoires…*, puis *Nouveau*. Ajoutez vos lignes en jouant sur l'échiquier, ou laissez *Me proposer un répertoire…* le bâtir d'après votre niveau. *Entraînement → Réviser un répertoire…* vous les fait retrouver.

### Comment me préparer contre un adversaire ?
<!-- préparation joueur tournoi ronde ouverture faiblesse dossier -->
*Base → Préparer un joueur…* : son pseudo, son nom ou son numéro FIDE. Trait64 montre ce qu'il joue, où il marque peu et où il sort de votre répertoire. *Dossier PDF…* l'imprime.

### Comment lire et annoter un livre PDF ?
<!-- pdf epub lecteur surligner note crayon dessiner livre -->
*Études → Livres*, puis un clic sur le livre : il s'ouvre à droite. Voir « Lire et annoter un livre ».

### Quelle différence entre lire un livre et le convertir en étude ?
<!-- convertir transformer pdf étude extraire coups -->
Lire montre les pages telles qu'imprimées. *Convertir en étude* en tire seulement les coups et les phrases autour, dans une étude à part. Une conversion dépend de la mise en page : relisez-la. Le livre n'est jamais modifié.

### Comment scanner un diagramme ou une position ?
<!-- photo image capture écran reconnaître fen échiquier caméra -->
*Édition → Éditer la position…*, puis *Lire une image…* ou *Coller une image*. *Lire un échiquier à l'écran…* prend un échiquier affiché dans une autre fenêtre.

### Comment jouer contre l'ordinateur à mon niveau ?
<!-- partie elo force facile débutant adversaire bot niveau -->
*Partie → Jouer une partie…* et réglez l'Elo. Le style *Maia* donne les coups d'un vrai joueur de ce niveau. Le coach prévient des gaffes si vous cochez son option. La *Ligue* propose des rivaux de votre force.

### Puis-je jouer en ligne contre quelqu'un ?
<!-- lichess ami défi multijoueur internet wifi -->
Oui : *Partie → Jouer sur Lichess…* avec votre compte, ou *Échiquier partagé…* avec un voisin sur le même Wi-Fi, sans compte. Contre un ami plus loin : *Partie → Jouer avec un ami…*, sans compte non plus.

### Que travailler avec vingt minutes par jour ?
<!-- progresser programme entraînement débutant conseil plan améliorer elo -->
Suivez le *programme du jour* de la page *Entraînement* : vos cartes dues, vos erreurs, votre thème le plus faible. C'est la répétition de vos propres fautes qui rapporte le plus.

### Comment revenir en arrière ? J'ai effacé quelque chose
<!-- annuler supprimer récupérer perdu corbeille restaurer undo -->
*Ctrl+Z* annule dans une étude. Une partie supprimée attend dans la corbeille de la bibliothèque. Pour une base entière : *Fichier → Restaurer une sauvegarde*.

### Mes parties ont disparu
<!-- perdu vide bibliothèque manquant introuvable -->
Regardez d'abord si un filtre est actif ou si une autre bibliothèque est ouverte (*Fichier → Ouvrir une bibliothèque…*). Sinon, *Restaurer une sauvegarde* liste les copies faites toutes les six heures.

### Comment passer mes données sur un nouvel ordinateur ?
<!-- transférer déplacer copier sauvegarde migration changer pc -->
Sur l'ancien, *Fichier → Sauvegarde complète…* crée un fichier. Sur le nouveau, *Ouvrir une bibliothèque…* le rouvre. Pour utiliser les deux en même temps : *Synchroniser entre appareils…*.

### Où sont mes fichiers ?
<!-- dossier données emplacement chemin library sqlite -->
*Paramètres* affiche le dossier en bas. D'ordinaire `~/.local/share/Trait64/Trait64` sous Linux, `%APPDATA%\Trait64\Trait64` sous Windows, `~/Library/Application Support/Trait64/Trait64` sur Mac.

### Comment le mettre à jour ?
<!-- nouvelle version update installer dernière -->
Trait64 le propose au démarrage. Pour vérifier tout de suite : *Aide → Mises à jour…*. La bibliothèque est sauvegardée avant. Sous Linux, un `.deb` de version 1.15.0 ou plus ancienne, hors Debian, se met à jour une fois à la main.

### Une mise à jour a échoué
<!-- erreur installation réseau vérification empreinte -->
Rien n'est changé tant que le fichier n'est pas vérifié : relancez. Si le dossier du programme est protégé, téléchargez la version depuis *Aide → Mises à jour…* et installez-la à la main.

### Il n'y a pas de son
<!-- muet volume audio bruit -->
*Affichage → Couper le son* est peut-être coché. Le volume et le jeu de sons sont dans *Pièces, échiquier et couleurs*.

### Un panneau a disparu
<!-- fenêtre disposition réorganiser notation moteur onglet rétablir interface -->
*Affichage → Panneaux* les réaffiche ; *Disposition d'origine* remet tout en place.

### L'échiquier est à l'envers
<!-- tourner retourner côté noirs blancs orientation -->
Touche *F*. *Mes parties de mon côté*, dans l'apparence, l'oriente selon votre couleur.

### La fenêtre reste noire ou se ferme toute seule
<!-- crash plante écran noir ferme bug démarrage carte graphique -->
Relancez-le : après un arrêt brutal, il s'affiche sans la carte graphique. Voir « Si Trait64 ne se lance pas ».

### Comment signaler un problème ou proposer une idée ?
<!-- bug aide contact support github erreur -->
*Accueil → Outils → Signaler un problème…* (sur téléphone : *Plus*). Racontez ce que vous faisiez, relisez le rapport, puis ouvrez GitHub : il y est déjà écrit. Vos noms, vos comptes et vos dossiers n’y sont pas, et rien ne part sans vous.

### Comment retrouver une fonction ?
<!-- chercher commande menu où est palette -->
*Ctrl+K*, puis quelques lettres. La recherche en haut de ce guide accepte aussi une question entière.

## Sur téléphone et tablette

Cinq onglets en bas de l'écran :

- **Accueil** : le puzzle du jour, ce qu'il y a à réviser, la partie du jour et votre activité.
- **Jouer** : choisissez un adversaire, une couleur, une cadence, puis *Jouer*. Plus bas : deux joueurs, pendule, variantes, positions à jouer.
- **Échiquier** : touchez une pièce puis sa case, ou glissez-la. L'ampoule lance ou arrête le moteur ; ☰ réunit tout ce qu'on peut faire de la position : bilan, plans, partage, GIF, éditeur… Les onglets montrent les coups, le moteur, le livre, vos notes et la courbe du bilan. Garder le doigt sur ◀ ou ▶ fait défiler les coups.
- **Parties** : la recherche part pendant la frappe. Un toucher ouvre une partie, un appui long propose de la mettre en favorite, de la fusionner ou de la jeter.
- **S'entraîner** : tous les exercices, et la séance de vingt minutes.

La **loupe**, en haut, trouve n'importe quelle fonction par son nom ; la roue dentée ouvre les paramètres. Le bouton retour ferme la fenêtre ouverte, puis revient à l'accueil.

- **Depuis une autre application** : partagez un PGN ou un lien Lichess vers Trait64, ou ouvrez un fichier `.pgn` : la partie s'ouvre.
- **Appui long sur l'icône** : puzzle du jour, partie, scan d'un diagramme, pendule. Un widget « Puzzle du jour » se pose aussi sur l'écran d'accueil.
- **Widgets** : prochaine ronde, cartes du jour et Elo se posent sur l'écran d'accueil, à côté du puzzle du jour. Ils se mettent à jour quand Trait64 est ouvert.
- **Cartes à réviser** : ce widget montre la première carte due du jour ; le toucher ouvre la séance. Il connaît les quinze jours à venir, même si Trait64 reste fermé.
- **Saisie rapide** (*Parties → Saisie rapide*) : recopier une partie d'une seule main, la pièce puis la case.
- **Batterie** : le moteur s'arrête quand vous quittez l'application ; *Paramètres → Cœurs utilisés* le rend plus sobre.
- **Rappel quotidien** : *Paramètres → Rappel quotidien* choisit l'heure. La notification ne part que s'il reste des cartes à réviser.
- **Tablette** : en paysage, les onglets passent sur le côté et l'accueil se range sur deux colonnes.

## L'échiquier

- **Jouer un coup** : glissez la pièce, ou cliquez-la puis cliquez sa case d'arrivée. Les coups possibles sont marqués.
- **Parcourir** : flèches gauche et droite, Début et Fin ; haut et bas passent d'une variante à l'autre. *Espace* lance la lecture automatique. La molette peut aussi parcourir les coups (réglage *Molette : parcourir les coups*).
- **Retourner l'échiquier** : *F*.
- **Annoter** : un clic droit glissé trace une flèche, un clic droit sur une case pose un cercle ; Maj, Ctrl ou Alt changent la couleur. Un double clic, gauche ou droit, efface toutes les flèches et tous les cercles.
- **À côté des noms** des joueurs s'affichent les pièces prises et l'avance matérielle.
- **Vos parties** s'ouvrent de votre côté : si vous jouez les Noirs (d'après vos profils et vos comptes), l'échiquier est retourné.
- **Sons** : coup, prise, échec, roque, promotion et mat ont chacun le leur, dans cinq jeux au choix (bois, feutre, clic, marbre, rétro) et au volume voulu. *Affichage → Couper le son* les fait taire d'un clic.

*Affichage → Pièces, échiquier et couleurs* règle les pièces, les couleurs, la taille, les sons, les flèches du moteur et le mode *À l'aveugle*. *Affichage → Raccourcis clavier* change les touches. *Affichage → Pièces en prise* entoure de rouge ce qu'une prise gagnerait.

- **Clavier et lecteurs d'écran** : *Tab* amène le focus sur l'échiquier ; les flèches promènent un cadre de case en case, *Entrée* ou *Espace* choisissent la pièce puis sa case d'arrivée, *Échap* rend la main. Chaque case est annoncée (« e4, pion blanc »).
- **Composer ma barre** (*Affichage → Composer ma barre…*) : les commandes que vous utilisez le plus, visibles dans tous les onglets.
- **Panneaux à la souris, comme dans Scid** : chaque panneau de l'analyse (notation, arbre, livre, Lichess, notes, moteur, courbe) a un onglet. Glissez-le sur une autre pile pour l'y ranger en onglet, au-dessus ou au-dessous d'elle pour l'empiler, ou sur le bord gauche, le bord droit ou le bas de l'analyse pour ouvrir une nouvelle colonne. Les poignées entre les piles règlent leur hauteur. Le menu ⋯ d'une pile ferme ou détache le panneau ; *Affichage → Panneaux* les réaffiche et rétablit la disposition d'origine.
- **Lignes du moteur** : de 1 à 100, comme dans ChessBase. Les boutons − et + du panneau Moteur les changent pendant l'analyse ; plus de lignes coûtent de la profondeur.
- **Deux échiquiers côte à côte** (*Affichage → Deux échiquiers côte à côte*) : le panneau *Second échiquier* montre une autre étude ouverte à gauche du principal. Le moteur, l'arbre et la notation suivent l'échiquier actif ; un clic sur le second (ou *Rendre actif*) les échange.
- **Fenêtres détachées et dispositions** : *Affichage → Détacher dans une fenêtre* ouvre l'échiquier, la notation ou la courbe du bilan dans une fenêtre à part, pour un second écran. *Affichage → Dispositions de travail…* enregistre la place de l'échiquier, la hauteur des panneaux et l'onglet de notation sous un nom, et les réapplique.
- **Échiquier 3D** (*Affichage → Pièces, échiquier et couleurs*) : des pièces en volume sur un échiquier incliné. Les mêmes pièces servent aussi à plat. *Déplacement des pièces* règle leur vitesse, d'immédiate à très lente.
- **Modes de travail** (*Affichage → Dispositions de travail*) : analyse, préparation, entraînement ou tournoi, chacun avec ses panneaux.
- **Concentration** (F9) : les barres et les messages disparaissent. Échap les ramène.
- **Capture d'écran** : un échiquier, plusieurs à la suite pour en faire une étude, ou une liste de coups (avec Tesseract).

## La notation et les variantes

Jouer un autre coup que celui de la partie crée une variante. La notation se lit en tableau ou en texte continu.

- **Supprimer un coup et sa suite** : clic droit sur le coup puis *Supprimer à partir d'ici*, ou touche *Suppr*. *Ctrl+Z* annule.
- **Promouvoir une variante** : clic droit sur l'un de ses coups, *Promouvoir la variante*.
- **Commentaires et symboles** (!, ?, !?, …) s'ajoutent au coup courant sous la notation.

Chaque étude ouverte a son onglet, jusqu'à seize ; ils sont retrouvés au redémarrage.

## Analyser avec un moteur

- *Analyser* lance le moteur sans limite de profondeur ; plusieurs lignes s'affichent (MultiPV). Un clic sur une ligne l'insère dans l'étude.
- Les flèches bleues montrent les meilleurs coups ; *Menace* (touche *M*) montre en rouge ce que jouerait l'adversaire si vous passiez votre tour.
- Le nombre de fils et la mémoire du moteur sont réglés d'après votre machine ; *Paramètres* permet de les changer.
- Plusieurs moteurs peuvent analyser côte à côte, et des tournois entre moteurs se jouent depuis *Moteur → Tournoi de moteurs*. Le classement donne l'écart d'Elo avec sa marge d'erreur à 95 % et la LOS, la probabilité que le moteur soit réellement plus fort : en dessous de 95 %, le résultat peut encore tenir du hasard.
- **Lc0 et Maia** : *Moteur → Télécharger un moteur* installe Lc0 (réseau de neurones, processeur seul) et Maia 1100 à 1900, qui jouent comme un humain de ce niveau : idéal pour s'entraîner contre un adversaire crédible. Un profil moteur est créé à l'installation.
- **Trajets des pièces** (*Affichage → Pièces, échiquier et couleurs*) : le chemin de chaque pièce dans la ligne du moteur, au lieu de simples flèches.
- **chessdb.cn** : dans l'onglet Lichess de l'analyse, cette base donne une note de moteur à chaque coup, même loin dans l'ouverture.

- **Coups pratiques** : les meilleurs coups, du plus dur au plus facile à parer. **Parties simulées** : le moteur joue des dizaines de parties rapides depuis la position, et le score dit ce qu'elle vaut en pratique.
- **Survoler une ligne** du moteur montre la position après chaque coup. *Clic droit* sur une ligne : écarter ce coup, ou ne chercher que quelques coups.
- **Analyse profonde** (menu du moteur, ou *Ctrl K*) : le moteur construit seul l'arbre des suites qui comptent, aussi longtemps que vous le laissez. Elle se met en pause, survit à la fermeture, et s'enregistre en étude.
- **Test SPRT** : dans *Tournoi de moteurs*, entre deux moteurs, choisissez un écart d'Elo ; le match s'arrête dès que la réponse est sûre à 95 %.
- **Moteur d'un autre ordinateur** (*Paramètres*) : il calcule là-bas par SSH, les lignes s'affichent ici. La clé SSH doit déjà être en place.
- **Humains** (onglet à côté de *Moteur*) : ce que joueraient des joueurs de votre niveau d'après Maia-3, avec la part de chaque coup. L'analyse lancée, il dit si la position est facile, difficile ou piégeuse, donne l'issue probable entre joueurs de cette force, et trace à partir de quel Elo le bon coup est trouvé. *Joueurs de…* change de niveau.
- **Mes moteurs** (menu du moteur) : un moteur pour l'analyse, un pour les bilans, un pour jouer. *Mesurer la vitesse* essaie plusieurs nombres de fils pendant quelques secondes et dit lequel prendre.
- **Formule du tournoi de moteurs** : toutes rondes, le premier contre tous, ou système suisse. *Mes débuts imposés* prend un début par ligne, joué avec les deux couleurs.

## Comprendre ses erreurs

*Bilan* analyse la partie et classe chaque coup. Si vous avez plusieurs moteurs, **Moteur** choisit celui qui juge ; ce choix vaut pour tous vos bilans, ceux des profils et des imports compris. Pour la position affichée, le bouton *Moteur* du panneau d'analyse change de moteur aussitôt. Choisissez d'abord la **profondeur** : 18 pour un aperçu rapide, 22 pour un bilan comparable à celui de Lichess, 26 ou 30 pour aller plus loin. Le moteur prend les cœurs prévus par *Paramètres → Effort de l'ordinateur* ; avec *Deux passages*, il parcourt la partie du début à la fin, puis de la fin vers le début en profitant de ce qu'il a appris. La profondeur réellement atteinte s'affiche sous la barre de progression, et les trois moments clés de la partie sont numérotés sur la courbe.

 En ouvrant l'explication d'un coup, un encadré dit **pourquoi** il est moins bon que celui du moteur : mat permis ou manqué, matériel perdu ou manqué (avec la pièce, la case et le coup qui le montre), pièce laissée en prise, sinon écart positionnel. Les motifs (fourchette, clouage, attaque à la découverte, menace de mat…) et ce que le coup change aux pions et à l'abri du roi sont donnés à côté.

Sur un coup fautif, l'échiquier montre le coup joué (flèche rouge), le meilleur coup (vert) et la réfutation du moteur (orange), nommés sous l'échiquier. Une faute qui laisse passer celle de l'adversaire est une *occasion manquée*.

**À travailler d'abord** : dans le *Bilan*, les fautes que les joueurs de votre niveau évitent d'ordinaire. Ce sont elles qui rapportent le plus. *Puzzles → Vos propres fautes* les propose aussi en exercices.

Ces explications viennent des suites calculées par le moteur : un calcul plus long peut dire autre chose.

**Second avis…** : dans le *Bilan*, un autre moteur refait la partie ; seuls s'affichent les coups qu'ils ne jugent pas pareil. Votre bilan reste celui du premier.

**Temps par coup** : si la partie garde ses pendules, une courbe sous celle du bilan montre le temps passé à chaque coup, et le nombre de fautes jouées plus vite que d'habitude.

- **Comparer deux de vos parties** : celles qui suivent le plus longtemps la même route sont en tête, et l'endroit où elles se séparent est montré.
- **Bilan d'un lot** : les parties affichées dans la bibliothèque (un tournoi, un mois) résumées sur une page, à garder en PDF.
- **Faciles à rater** (dans le bilan, avec Maia-3) : les positions où presque personne de votre niveau ne trouve le bon coup.
- **Modèles de commentaires** : gardez une phrase que vous écrivez souvent, elle s'insère ensuite d'une touche.
- **Manette de jeu** (Linux et Windows) : la croix avance et recule, les gâchettes hautes changent de partie, *A* lance la lecture, *X* retourne l'échiquier, *Y* passe en présentation.

## La bibliothèque

Toutes vos parties enregistrées (*Ctrl+S*) vivent dans la bibliothèque.

- **Rechercher** : par joueur, tournoi, date, résultat, Elo, ouverture ; par position exacte ; par matériel ; par structure de pions ; par pièces sur des cases (*Ke1 Pd4 pd5*, majuscule pour les Blancs — cette dernière recherche rejoue toutes les parties et peut être lente).
- **Fusionner** : *Base → Fusionner les parties affichées en une étude* fond le résultat d'une recherche en une seule étude, chaque partie devenant une variante là où elle s'écarte des autres.
- **Importer** de grosses bases : l'import est parallèle, reprenable, et vérifie l'intégrité. *Base → Tournois en direct* montre les retransmissions de Lichess : les échiquiers d'une ronde, et *Suivre* ouvre une partie dans l'analyse, où ses coups arrivent au fil du jeu. Le menu ⋮ d'une partie de la liste ouvre le *Tableau du tournoi* : classement, départages (Sonneborn-Berger, Buchholz), performance, variation d'Elo, Elo moyen et catégorie FIDE, et un clic sur un résultat ouvre la partie. Les bases `.db3` d'En Croissant et les bases SCID au format 4 (`.si4`, avec leurs `.sn4` et `.sg4` à côté) se lisent aussi.
- **Base FFE** : *Bases → Bases de référence → Télécharger les parties de la FFE* réunit dans la base « FFE — tournois français » toutes les parties des tournois français retransmis sur Lichess (championnats de France, Top 12, Top Jeunes, Coupe de France, Nationale 1, opens en France), sans doublon. Les tournois terminés ne sont plus redemandés ; un tournoi en cours est relu au passage suivant.
- **Doublons** : *Base → Doublons de coups* repère les parties en double ; *Fusionner les doublons* garde, pour les mêmes coups entre les mêmes joueurs, la partie la plus annotée, lui ajoute les commentaires, variantes et en-têtes des autres, et met celles-ci à la corbeille.
- **Comparer deux bases** : *Base → Comparer avec une autre base…* compte les parties communes et celles qui n'existent que d'un côté.
- **Réparer** : *Outils → Réparer la base* recopie ce qui se lit encore d'une bibliothèque abîmée dans une base neuve ; l'original reste dans les sauvegardes.
- **Joueurs** : la fiche d'un joueur montre ses lignes régulières avec chaque couleur et l'évolution de ses choix année par année ; *Dossier PDF…* l'exporte.
- **Portraits** : sur la fiche d'un joueur, *Choisir une image…* lui donne un visage, montré ensuite à côté de l'échiquier ; un clic sur le portrait en change. Dans *Paramètres → Échiquier*, *Photos des joueurs connus (Internet)* va chercher celles des grands maîtres sur Wikimedia Commons.
- **Dossier de position** : pour la position affichée, les coups joués, les résultats par niveau et les meilleures parties.
- **Télécharger une base** : dans la page *Bases*, la colonne de gauche range sous vos bases tout ce qui se télécharge : grandes bases, années, champions, ouvertures, problèmes et tables de finales. La recherche fouille tout le catalogue.
- **Grandes bases** : ce rayon installe d'un clic les parties des tournois retransmis sur Lichess (dont beaucoup d'opens), TWIC ou la base élite de Lichess : mois récents, une année ou tout. *Mettre à jour* ne prend que ce qui manque. Un `.zip`, un `.7z` ou un `.pgn.zst` s'importe aussi tel quel.
- **Plusieurs bases à la fois** : Ctrl-clic (ou Maj-clic) dans la liste des bases, puis *Ouvrir ensemble*. La recherche et l'arbre portent sur toutes.
- **Fusionner des bases** : choisissez-les, puis *Fusionner…*. Une nouvelle base les réunit ; les originales restent intactes et les parties ne prennent pas de place une seconde fois.
- **Retirer un joueur** : le menu d'une base (*Retirer les parties d'un joueur…*) enlève ses parties, et elles ne reviennent pas quand la base est actualisée.

- **Comparer deux joueurs** (menu *Base*) : leurs bilans, leurs parties l'un contre l'autre et les ouvertures où leurs répertoires se croisent.
- **Base de référence** (*Bases → Bases de référence*) : *Mettre à jour maintenant* (ou à chaque démarrage) ajoute les rondes terminées des diffusions Lichess à « Référence — diffusions Lichess », sans doublon et sans retélécharger les rondes déjà lues ; la date de la dernière mise à jour s'affiche. La base élite de Lichess et TWIC se téléchargent sur leur site puis s'importent ici, zip compris.
- **Parties d'une position** : le panneau *Parties* de l'analyse (onglet à côté de *Arbre*) liste les parties de la bibliothèque passées par la position affichée, les mieux classées d'abord, comme la liste de référence de ChessBase. Il suit chaque coup joué ; un double-clic ouvre la partie dans un onglet, sur le coup où elle atteint la position.
- **Téléchargements** : une connexion coupée ne fait rien perdre, le téléchargement reprend où il en était.
- **Chercher comme on parle** : tapez « mes défaites avec les Noirs depuis 2024 » dans la recherche. Une ligne *Compris : …* montre ce que Trait64 a lu ; *Filtrer ainsi* l'applique. « Mes » demande un profil.
- **Enchaîner des recherches…** (*Recherches*) : chaque étape garde, ajoute ou retire des parties, avec le nombre qui reste.
- **Surveiller un dossier…** (menu *Base*) : les fichiers PGN que l'on y dépose entrent tout seuls dans la bibliothèque.
- **Annuler le dernier import** (menu *Base*) : les parties ajoutées repartent, les autres restent.
- **Faire le ménage…** : dates impossibles, résultats manquants, noms en double, parties vides, pas à pas.
- **Portrait de la base…** : années, résultats, force des joueurs et ouvertures les plus jouées.
- **Longueur de l'arbre des ouvertures** (*Paramètres*) : 10 à 30 coups. Plus court, la base pèse moins et s'importe plus vite.

## Études et fichiers

La page *Études* montre l'arborescence de votre dossier de PGN : dossiers à déplier, recherche, création, renommage et déplacement de fichiers. Supprimer met à la corbeille du système, jamais définitivement.

- **Sous-chapitres** : un chapitre titré « Section / Chapitre » se range sous sa section dans le recueil.
- **Liens entre études** : écrivez `[[Titre]]` dans un commentaire ; un clic sur le lien ouvre le chapitre (ou le recueil) de ce nom.
- **Rechercher** : l'onglet du même nom cherche un texte dans les commentaires de tous les recueils, avec l'extrait trouvé.
- **Rapport PDF** (*Fichier → Exporter l'étude en PDF…*) : en-têtes, commentaires et variantes à cocher ; diagrammes à la position affichée, aux coups marqués d'un diagramme (symbole 220 ou `[#]` dans le commentaire) ou en plus tous les dix coups.
- **Diagramme depuis une image** : dans l'éditeur de position, *Lire une image…* ou *Coller une image* lit une capture d'écran ou un diagramme numérique recadré sur l'échiquier ; vérifiez la position avant de créer l'étude. Une photo prise de biais ou une feuille de notation manuscrite ne se lisent pas.
- **Étiquettes** : *Étiquettes…* (page Études, ou Bibliothèque une fois une base choisie) pose des étiquettes libres sur une base, un recueil ou un répertoire. Dans la page Études, un clic sur une étiquette filtre la liste.
- **Partie en vidéo verticale** (*Fichier*) : la partie coup par coup dans un MP4 au format des téléphones, prêt pour les réseaux sociaux.
- **Vers SCID ou ChessBase** (*Bibliothèque → Base → Exporter cette base…*) : choisissez le type `.si4` ou `.cbh`. Les parties de Chess960 n'y entrent pas.

*Exporter cette étude* (dans le menu ⋮ de l'analyse ou par Ctrl+K) écrit l'étude en PGN, la position en EPD, ou l'étude en **page HTML autonome** qui se consulte dans n'importe quel navigateur, sans Trait64.

- **Versions d'une étude** (*Accueil → Versions de l’étude…*) : Trait64 garde son état au début de chaque séance. Ouvrir une version remplace l'étude à l'écran ; enregistrez pour la garder, annulez pour revenir.
- **Actualiser depuis Lichess** : un chapitre venu d'une étude Lichess se complète de ce qui y a été ajouté, sans toucher à vos propres notes.
- **Image à partager…** : la partie, son bilan ou votre progression, en carré, vertical ou large.

## Ouvertures et répertoires

- **Mes parties** : en haut du panneau *Arbre* de l'analyse, choisissez la bibliothèque entière ou vos parties, tous comptes réunis, avec les Blancs ou les Noirs. *Moteur* y ajoute l'avis de l'ordinateur sur chaque coup.
- La page *Ouvertures* montre l'arbre des coups de vos parties, les livres Polyglot et le nom ECO de chaque position.
- Un **répertoire** rassemble les lignes que vous jouez. Son onglet des lacunes donne la **couverture estimée** — la part des parties de votre bibliothèque qui restent dans le répertoire — et les réponses adverses non préparées, de la plus fréquente à la plus rare.
- **Dossier de la position** : ce qu'on y joue selon la cadence, le niveau et l'année, et les trajets habituels de chaque pièce dessinés sur l'échiquier.
- *Comparer…* met deux répertoires côte à côte ; la *roue des ouvertures* montre tout un répertoire d'un coup d'œil, et un clic ouvre la ligne.
- *Organiser…* (*Mes répertoires*) classe vos lignes de la plus fréquente à la plus rare et compte ce qui manque pour votre objectif. Les autres onglets montrent les **ordres de coups** qui mènent à une position préparée, un **plan B** tiré de la bibliothèque et l'**historique** de vos changements.
- **Tour rapide** : les dix positions les plus probables, une fois chacune, juste avant une ronde.
- **Ajouter au répertoire**, sous l'échiquier, apparaît quand l'adversaire sort de ce que vous aviez préparé.
- **Fiche de l'ouverture** (onglet *Analyse* du ruban) : structure, plans en flèches, vos résultats, suite des forts joueurs et livres côte à côte.
- **Et si je jouais cela ?** : jouez le coup auquel vous pensiez ; le moteur montre la réponse et ce qui cloche.
- **Moteur témoin** (menu du moteur) : un second moteur suit l'analyse sur un seul cœur et signale ses désaccords. Le même menu ouvre *L'avis selon la profondeur*.
- **Interroger mes parties** et **Parties intéressantes** (menu de recherche rapide) : deux critères croisés, et les parties qui valent d'être revues.
- **Inscrits d'un tournoi** : ouvrez l'export Excel de Chess-Results dans la préparation, chaque joueur se prépare d'un clic.
- L'onglet *Lichess* de l'analyse montre ce qui se joue sur Lichess ou chez les maîtres dans la position affichée, et les tables de finales à huit pièces (connexion nécessaire). Lichess demande pour cela un compte : dans *Fichier → Comptes Lichess et Chess.com*, *Se connecter avec Lichess* ouvre le navigateur, vous autorisez Trait64, et le compte est ajouté ou relié. On peut aussi coller un jeton créé sur Lichess et choisir le compte auquel le lier. Si vous avez des tables Syzygy sur l'ordinateur, indiquez leur dossier dans les paramètres : les finales qu'elles couvrent se lisent alors sans réseau. Les paramètres savent aussi les télécharger : 3 à 5 pièces (939 Mio) suffisent à la plupart des finales.
- **Préparer un joueur** (*Base → Préparer un joueur…*, ou *Préparer ce joueur…* depuis sa fiche) : par pseudo Lichess ou Chess.com (ses parties arrivent dans « Préparation : <nom> », et préparer de nouveau ne télécharge que les nouvelles), par identifiant ou nom FIDE (nom officiel lu chez Lichess, puis ses parties de votre bibliothèque, diffusions comprises), ou par nom de la bibliothèque, toutes graphies réunies. On y lit son arbre de coups par couleur (parties, score, dernière date), l'évolution de ses choix année par année, les ouvertures où il marque peu, et les points où il sort de votre répertoire, chacun ouvrable sur l'échiquier ; *Dossier PDF…* exporte le tout avec des diagrammes.
- **Le plan contre lui** (*Préparer un joueur → Plan*) : choisissez votre couleur. Trait64 donne la ligne à viser, une ligne de réserve, et les suites les plus probables avec leurs chances. Ses points forts et faibles tiennent compte de l'Elo de ses adversaires : perdre contre plus fort que soi n'est pas une faiblesse. Filtrez par période, lieu, cadence ou force de ses adversaires. Une phrase dit toujours s'il y a assez de parties pour s'y fier.
- **Ses autres comptes** : son dossier ouvert, tapez un autre pseudo en haut puis *Lui rattacher ce compte*. Ses parties sont alors lues ensemble, et le dossier s'en souvient.
- **Partie d'essai** : *Jouer d'ici contre lui*, sous une suite probable, commence la partie à cet endroit. **Après la partie** : *Garder ce plan*, puis importez votre partie ; le dossier dit à quel coup l'un de vous a quitté la ligne. Vos notes restent dans son dossier et sur la fiche d'avant-match.
- **Tout un tournoi** (*Inscrits d'un tournoi… → Analyser leurs parties*) : lancez le moteur le soir, les fautes habituelles de chacun sont prêtes le matin.
- **Me proposer un répertoire…** (*Mes répertoires*) : choisissez votre couleur et une tranche d'Elo ; Trait64 garde à chaque position le coup qui marque le plus parmi ceux que le moteur approuve.
- **Ce qu'un humain jouerait** (*Mes répertoires*) : les réponses probables à votre niveau que rien ne prépare encore.
- **Trois arbres côte à côte** : vos coups, ceux de votre adversaire et ceux des joueurs de 2400 et plus dans la position affichée. **Rédiger l'étude** (*Dossier de la position*) en écrit une étude commentée.
- **Survoler une pièce** sur la page *Ouvertures* : ses trajets habituels, verts s'ils réussissent mieux que la moyenne, rouges sinon.
- **Cartes Anki** : à l'export d'un répertoire, choisissez ce type de fichier, puis importez-le dans Anki.
- **Fiche à imprimer…** (*Mes répertoires*) : vos lignes sur une ou deux pages, à relire avant une ronde, avec les positions que vous oubliez.
- **Contre la montre** (*Mes répertoires*) : le plus de coups retrouvés en une, trois ou cinq minutes ; trois erreurs arrêtent la course.
- **Nouveau dans vos lignes** (accueil) : à chaque import, les coups nouveaux des joueurs forts qui tombent dans vos répertoires.
- **Examiner…** (*Mes répertoires*) : en une seule liste, les lignes que le moteur réfute, celles que vous oubliez ou ne jouez jamais, et les réponses qui manquent. *Faire juger par le moteur* continue pendant que vous travaillez, et Trait64 prévient quand une nouvelle version du moteur change d'avis.
- **Avant la partie** (*Préparer un joueur → Face à mon répertoire*) : dix positions à revoir, celles que cet adversaire a le plus de chances de vous jouer.
- **Sa fiche FIDE** (*Préparer un joueur → Fiche FIDE*) : sa forme, ses résultats avec chaque couleur et ses derniers tournois, même si ses parties ne sont nulle part.
- **Apprendre une ligne…** (*Mes répertoires*) : la ligne est montrée coup par coup, puis vous la récitez.
- **Coups difficiles…** (*Mes répertoires*) : ceux que vous oubliez toujours, réunis.
- **Répertoire de poche** (*Répertoires*) : un carnet A6 à imprimer, une petite page par ouverture.
- **Test surprise** : une position prise au hasard ; quel coup aviez-vous préparé ?
- **Jamais vues** (dans le plan du répertoire) : les lignes que vos parties frôlent sans qu'on vous les joue. *Mettre de côté* les range dans un second répertoire, rien n'est perdu.
- **Vérifier la nuit** (*Paramètres → Analyse*) : le moteur relit vos lignes et signale au matin les coups qu'il met en doute.

## Lire et annoter un livre

*Études → Livres* montre votre dossier de livres. Un clic en ouvre un à droite, sur toute la place disponible : PDF, EPUB ou texte.

- **Votre dossier de livres** : choisissez-le une fois, il se rouvre à chaque fois, avec la page où vous en êtes. Sur téléphone, les livres ajoutés sont copiés dans Trait64.
- **Naviguer** : la molette, *Page suivante* et *Page précédente*, le sommaire du livre, la recherche d'un mot. *Ctrl* + molette agrandit ; *Page entière* et *Pleine largeur* recadrent ; le bouton d'agrandissement cache le reste de la page.
- **Annoter un PDF** : choisissez du texte à la souris, puis copiez, surlignez, soulignez ou commentez. Les outils du haut font de même d'un seul geste, avec en plus la note à poser, le crayon et la gomme ; quatre couleurs. Le bouton *Annuler* revient en arrière.
- **Retrouver ses notes** : l'onglet *Annotations* les liste ; un clic y mène. *Exporter les pages annotées…* en fait un PDF, suivi du texte des notes. Les pages exportées sont des images.
- **Le fichier du livre n'est jamais modifié** : les annotations vivent à part, et suivent le livre même renommé ou déplacé. La synchronisation entre appareils et la sauvegarde complète les emportent.
- **Coups et diagrammes** : cliquez un coup imprimé, la partie se joue jusque-là ; cliquez un diagramme, sa position s'affiche. Elle paraît en vignette ; *Voir sur l'échiquier* vous y mène.
- **À côté de l'échiquier** : le livre se range à gauche de l'analyse. *Ajouter à l'étude* y met en variante les coups cliqués ; *Exercices* cache la suite de la page sous un diagramme.
- **Convertir en étude** : tire du livre ses parties et ses variantes, dans une étude à part. Chaque partie devient un chapitre, avec ses joueurs quand ils sont écrits. Le résultat dépend de la mise en page du livre : relisez-le.
- **Livres scannés** : une page qui n'est qu'une image se lit au premier clic, si Tesseract (gratuit) est installé sur l'ordinateur ; l'application Android l'embarque. En cas de doute, comparez avec la page.

## S'entraîner

- **Puzzles** : classés selon votre niveau, par thème ; vos résultats par thème s'affichent, et un puzzle manqué revient le lendemain, puis de plus en plus tard à chaque réussite.
- **Cartes** : une ligne ou une erreur à retrouver, répétées juste avant que vous ne l'oubliiez. *Rappel visé* (page *Entraînement*) règle le rythme : plus haut, vous révisez plus souvent.
- **Répertoire** : retrouver vos coups préparés.
- **Deviner le coup** : rejouer une partie de maître en cherchant chaque coup d'un camp.
- **Leçons** : 50 parties commentées par Capablanca et Tarrasch, où l'on cherche les coups qui comptent, et 36 finales à jouer contre le moteur puis à lire.
- **Intuition** (*Calcul de tête*) : deux coups, dix secondes ; lequel gagne ?
- **Mode enfant** (*Paramètres → Jeu et entraînement*) : leçons lues à voix haute, indice au bout de vingt-cinq secondes, étoiles.
- **Finales à jouer** : les finales de base et les positions de Lucena et de Philidor, contre le moteur.
- **Coordonnées** : trente secondes pour cliquer les cases nommées ; la carte des 64 cases montre les plus faibles, et *Mes cases faibles* les travaille.
- **À l'aveugle** : les pièces disparaissent, les coups se jouent toujours.

Après un mauvais coup dans un puzzle ou une carte, le coup tenté est fléché en rouge et ce qui le punit en orange ; *Réessayer* efface, *Continuer* joue le bon coup. La page *Entraînement* propose un **programme du jour** : vos cartes dues, vos erreurs, votre thème le plus faible, du calcul et de la visualisation (un puzzle pièces masquées).

- **Mats types** : seize images de mat, à jouer soi-même ; ceux trouvés gardent leur coche.
- **Quelle ouverture ?** : une position, quatre noms.
- **Devinez l'Elo** : une partie de votre bibliothèque défile, noms cachés ; à quel niveau est-elle jouée ?
- **Défis de l'échiquier** : le tour du cavalier, les huit dames, la course du cavalier entre les cases gardées.
- **Mon activité** : un carré par jour, votre série et les étapes franchies.
- **Vos propres fautes** (*Entraînement → Puzzles tactiques*) : Trait64 relit les parties de vos profils Lichess et Chess.com, puis vous redonne à jouer les positions où vous vous êtes trompé. *Relire mes dernières parties* met les plus récentes dans la file d'analyse ; une case les relit d'elles-mêmes après chaque synchronisation. Une faute refaite dans une autre partie repasse en tête, même si vous aviez déjà réussi son exercice. Les étiquettes disent où elles se commettent (finale, fourchette, pièce en prise…) et ne donnent que celles-là d'un clic ; *Exporter en PGN…* les emporte ailleurs.
- **Trouver la menace** et **Gaffe ou bon coup ?** (*Entraînement → Calcul de tête*) : montrez en douze secondes ce que prépare l'adversaire ; jugez un coup de vos propres parties avant de voir l'avis du moteur (il faut avoir fait le bilan de quelques-unes).
- **Puzzles inclus** : dix mille puzzles de Lichess, de tous niveaux, sont là dès l'installation, sans connexion. *Télécharger la base complète* en ajoute plus de cinq millions.
- **Vos fautes par cause** : dans *Puzzles tactiques*, elles sont rangées par temps, calcul, ouverture et finale. Cliquez sur une cause pour ne travailler qu'elle.
- **Calcul de tête à votre mesure** : trois réponses justes de suite montent la difficulté, deux erreurs la baissent. Décochez *S'adapte* pour la fixer.
- **Parties récentes** (*Puzzles tactiques*) : des problèmes tirés des trois cents dernières parties entrées dans vos bases. Le moteur vérifie qu'un seul coup gagne.
- **Finales au hasard** (*Finales à jouer*) : choisissez le matériel, une position neuve sort à chaque fois. Les tables de finales garantissent qu'elle se gagne, ou se tient.
- **Résister** (*Finales à jouer*) : une position perdue de vos bases, à tenir le plus longtemps possible.
- **Duel de puzzles** (*Ctrl K*, *Simultanée*) : deux appareils du même réseau, la même série, le même temps.
- **À l'oreille** (*Calcul de tête*) : la position est dite à voix haute, sans échiquier ; donnez le coup au micro ou au clavier.
- **Préparer un tournoi** : la date et votre rythme suffisent ; Trait64 répartit le travail des semaines qui restent, et le programme du jour s'affiche à l'accueil.
- **Mes élèves et Mes devoirs** : l'entraîneur compose un devoir et envoie le fichier `.t64d` comme il veut. L'élève le fait dans Trait64 et renvoie ses réponses dans un autre fichier. Rien ne passe par un serveur.
- **Plan de la semaine** (*Ctrl K*) : indiquez vos minutes de chaque jour ; Trait64 les répartit entre vos fautes, vos lignes à revoir et votre domaine le plus faible.
- **Calcul progressif** (*Calcul de tête*) : toute la combinaison sans qu'une pièce bouge, un coup de plus à chaque palier.
- **Le seul coup qui tient** (*Calcul de tête*) : une position sous pression, un seul coup la sauve.
- **Gérer son temps** (*Calcul de tête*) : huit positions et une seule pendule ; le bilan montre où vos secondes sont passées.
- **Composition** (*Calcul de tête*) : mats directs, aidés et inverses. Les études d'auteurs se jouent contre le moteur dans *Finales à jouer*.
- **Séries et examen** (*Entraînement*) : composez une série (puzzles, fautes, origine, longueur, niveau, temps) et gardez-la pour la refaire. Un livre d'exercices en PGN se travaille en boucle, toujours dans le même ordre, et chaque tour se compare au précédent.
- **Examen blanc** : vingt questions de tactique, de calcul, de finale et de stratégie en quarante-cinq minutes, une note sur vingt, et vos notes précédentes.
- **Erreurs jumelles** : dix positions qui ressemblent à votre dernière erreur, prises dans d'autres parties.
- **Défenseur** : des positions sous pression, tirées de vos parties quand il y en a ; un seul coup tient.
- **Défi du club** : les mêmes positions pour tout le monde, dans un fichier. Chacun joue une fois et renvoie le sien ; ouvrez-les l'un après l'autre, le classement se complète.
- **Dans l'urgence** (*Calcul de tête*) : une faute commise presque sans temps revient, avec les secondes qui vous restaient alors.
- **Mat en un et demi** et **Remettre dans l'ordre** (*Calcul de tête*) : le coup après lequel tout est mat ; les coups mélangés d'une vraie partie.
- **Pièces qui s'effacent** (*Partie à l'aveugle*) : l'échiquier disparaît peu à peu au lieu d'un seul coup.
- **Note et étiquettes d'un puzzle** : ce que vous n'aviez pas vu. Une étiquette devient un thème que l'on retravaille.
- **Puzzles faits sur Lichess** : récupérez votre historique, les ratés reviennent ici.
- **Records et temps de travail** : vos meilleurs résultats par exercice, et vos heures semaine par semaine face à votre objectif.
- **Mon parcours…** : ce qu'il faut savoir à votre niveau, coché avec sa date, une semaine type, vos propres cours et la pause des révisions avant des vacances.
- **Positions à jouer…** : le cahier de finales, des avantages à convertir et des scénarios (roques opposés, finale de tours) contre le moteur, avec votre record.
- **Partie modèle** : devinez les coups d'une partie de maître dans une ouverture de votre répertoire.
- **Évaluer sans calculer** (*Jugez la position*) : choisissez cinq secondes ; la position s'efface et vous répondez d'instinct.
- **Forteresses** (*Finales*) : moins de matériel, et pourtant rien à craindre si l'on ne bouge pas le mur. Tenez la nulle.
- **Finales contre les tables** : jusqu'à sept pièces, l'adversaire joue sans une erreur, la distance au mat s'affiche et le coup qui change le résultat est signalé. Sans vos propres tables, elles sont lues sur Lichess.
- **Duel sur le même écran** : deux joueurs, les mêmes puzzles, le premier au bout gagne. Une faute coûte trois secondes.
- **Un cours tiré de vos fautes** (*Mon parcours → Créer depuis mes fautes*) : une étape par thème que vous manquez le plus. Il faut des parties déjà passées au bilan.
- **Échauffement** (*Mode tournoi → M'échauffer dix minutes*) : une courte série avant la ronde.

## Vos progrès

La page *Profils* réunit sous un seul nom vos comptes Lichess et Chess.com (*Fichier → Comptes Lichess et Chess.com*) et votre fiche FIDE. Une synchronisation récupère les parties de la période choisie pour chaque compte, puis seulement les nouvelles ; les parties de variantes (Crazyhouse, Atomic…) sont laissées de côté.

*Analyser le profil* envoie toutes les parties du profil dans la file d'analyse, à la profondeur choisie (12, 18, 22 comme Lichess, ou 24). Le rapport se complète à mesure : il dit combien de parties sont déjà passées en revue sur le total, et combien attendent encore. Une partie déjà vue aussi loin n'est pas refaite. Précision par phase, fautes pour cent coups, force estimée et progression mois par mois se lisent ensuite au même endroit.

**Parties à la pendule (OTB)** : dans le profil, la section *Parties OTB et FIDE* réunit vos parties de tournoi à celles jouées en ligne. Ajoutez les noms écrits sur les feuilles (« Dupont, Jean ») ; les graphies trouvées dans la bibliothèque sont proposées d'un clic. *Ajouter des parties…* ouvre la saisie : joueurs, résultat, tournoi, ronde, cadence, puis les coups tapés tels qu'écrits, en notation française (*Cf3, Fb5, Td1, Dh5, Rg1*) ou anglaise, ou rejoués sur l'échiquier. Un coup refusé est nommé avec son numéro pour corriger la feuille. *Importer un fichier PGN…* fait de même pour un fichier entier. La même saisie existe dans la préparation d'un adversaire, pour les parties de lui que vous avez sous la main.

**Bilan de l'année** : vos douze mois sur une carte, à enregistrer en image.

**Statistiques** : un clic sur une ouverture déplie les lignes réellement jouées, avec leur part et votre score. Les adversaires titrés (GM, MI…) et les adversaires par pays ont leur bilan ; *Chercher leur pays* complète les pays manquants depuis Lichess et Chess.com.

- **Statistiques d'un profil** (page Profils, onglet *Statistiques*) : tous les comptes du profil réunis, sa force par cadence (dernier classement inscrit et moyenne des vingt derniers, plus ses classements FIDE), sa performance par ouverture (formule FIDE) et sa régularité semaine par semaine sur douze semaines.
- **Mes tournois FIDE sans parties retransmises** (page Profils, onglet *Performances FIDE*) : indiquez d'abord votre identifiant FIDE dans le profil, puis *Reprendre mes tournois FIDE*. Trait64 lit sur le site de la FIDE chacune de vos parties classées : adversaire, Elo, résultat, coefficient K et variation publiée. Une partie déjà dans votre base n'est comptée qu'une fois. Le classique, le rapide et le blitz ont chacun leur performance. Seul votre identifiant FIDE est envoyé, et seulement quand vous le demandez ; relancez chaque mois pour lire les nouvelles fiches.
- **Saisir les coups d'une partie FIDE** : dans l'onglet *Tournois*, cliquez sur une partie non retransmise ; ses joueurs, sa ronde et son résultat sont déjà remplis.
- **Chaque mois** : cochez *Relire ma fiche chaque mois et m'annoncer la variation*. La courbe montre votre classement FIDE mois par mois, et un tournoi où vous remplissez les conditions d'une norme le signale.
- **L'Elo du jour** (onglet *Performances FIDE*) : la dernière liste publiée plus les tournois finis depuis. Plus bas : vos saisons de septembre à août, vos meilleurs tournois, et les matchs par équipes séparés du reste.
- **Votre Elo national à côté de la courbe FIDE** : *Ajouter mon Elo national…*, puis collez le tableau copié de votre fiche. Le bouton *Performance moins Elo* montre tournoi par tournoi si vous avez joué au-dessus de votre niveau.
- **Atteindre un Elo** (*Calculer mon Elo…*) : l'Elo visé, celui des adversaires et le nombre de parties donnent les points à marquer.
- **Fiche d'un tournoi** : dans vos tournois, ouvrez-en un puis *Fiche du tournoi en PDF…*.
- **Mes tournois à venir** (*Base → Tournois à venir…*, onglet *Les miens*) : gardez un tournoi de la liste ou ajoutez le vôtre, avec l'inscription, le voyage et le logement.
- **Être prévenu de son adversaire** (*Ma prochaine ronde*) : ouvrez le tournoi sur chess-results.com, cliquez sur votre nom, collez l'adresse de la page. Trait64 la relit toutes les cinq minutes tant qu'il est ouvert.
- **Tournoi de club** (*Base → Outils → Organiser un tournoi*) : suisse, toutes-rondes ou élimination directe. *Absents…* donne un demi-point demandé ou retire un joueur ; *F* note un forfait ; *Classement du club* réunit tous vos tournois.
- **Et si je finis à…** (*Calculateur Elo et normes*) : l'Elo et la performance que donnerait chaque score final.
- **Elo national** : la FFE ou l'USCF, à côté du classement FIDE. *Modifier* le profil pour se retrouver par son nom ou son numéro.
- **Heure et fatigue** (onglet *Statistiques*) : vos résultats et vos fautes selon l'heure, la ronde, et juste après une défaite.
- **Comparer** : deux périodes, ou vos parties en ligne et celles devant l'échiquier. *Enregistrer le rapport du mois* en fait un PDF.
- **Parties sauvées** : vos positions perdues tenues jusqu'au bout, à rejouer contre le moteur ; les avantages gâchés ont la même liste.
- **Filtres** : période, cadence, couleur, force de l'adversaire, fin de partie, compte. Toute la page se recalcule ; *Tout afficher* revient en arrière.
- **Vos pires ouvertures** : celles où vous marquez moins de points que l'écart d'Elo ne le promettait, au moins cinq parties jouées. *Travailler* les fait répéter contre Maia.
- **Comment vos parties finissent** : mat, temps, abandon ou nulle, par cadence. Lichess n'écrit pas les abandons : une partie finie sans mat ni chute au temps en est un.
- **Carte du monde** de vos adversaires, sous *Adversaires par pays*.
- **Finales** (page Profils) : vos résultats par type de finale, les gains laissés filer et les nulles sauvées ; un clic ouvre la position.
- **Structures** (page Profils et préparation d'un adversaire) : où un joueur gagne et où il perd. Près de trente terrains sont comptés — pion isolé, Carlsbad, roques opposés, dames échangées tôt, finales de tours… L'écart se lit par rapport à ce que l'Elo des adversaires laissait attendre ; en gris, trop peu de parties pour conclure. *Travailler* ouvre l'exercice de la structure. Dans la préparation, *À viser contre lui* croise ses faiblesses avec vos forces.

## Jouer

*Jouer une partie* oppose à un moteur à la force choisie (en Elo pour les moteurs qui le permettent), ou deux personnes sur le même ordinateur, avec pendule et incrément.

- **Le coach me prévient des gaffes** : quand votre coup perd gros, il le dit et propose de le reprendre.
- **Jouer avec Maia** (*Ctrl K*) : *Répéter* joue quelques coups d'une ouverture ou de la position affichée contre des réponses de votre niveau, puis ouvre le bilan. *Être la main* : Maia annonce la pièce, vous choisissez le coup. *Être le cerveau* : l'inverse.
- **Humain ou machine ?** (*Entraînement*) : deux suites de la même position, laquelle a été jouée par des humains ?
- **Ligue** : neuf rivaux inventés à peu près de votre force, une partie par ronde quand vous voulez, un classement qui bouge. Les deux premiers montent, les deux derniers descendent.
- **Règle spéciale** (fenêtre *Jouer*) : un adversaire qui perd 50 Elo à chaque coup, ou un autre que vos bons coups affaiblissent.
- **Style** (même liste) : l'attaquant vise votre roi, le défenseur échange, le piégeur tend des appâts.
- **Armageddon** (fenêtre *Jouer*) : les Noirs ont moins de temps, mais la nulle leur suffit.
- **Jouer sur Lichess** : avec votre compte, cherchez un adversaire, défiez un ami ou l'ordinateur de Lichess. La première fois, *Autoriser mon compte* ouvre le navigateur. Le moteur reste coupé pendant la partie ; à la fin, elle s'ouvre dans l'analyse.
- **Indice** : cerne la pièce à jouer.
- **À la fin** : le résultat, le tournant de la partie, la revanche couleurs inversées, et votre faute à rejouer contre le moteur.
- **Coup anticipé** : jouez pendant que l'ordinateur réfléchit, le coup part dès sa réponse. *Proposer nulle* marche aussi contre lui : il accepte s'il n'est pas mieux.
- **Échiquier partagé** : un code QR à scanner, et l'autre joue contre vous dans le navigateur de son téléphone, propose un coup que vous seul voyez, ou suit l'échiquier. Les deux appareils doivent être sur le même réseau Wi-Fi ; rien ne passe par Internet.
- **Pendule d'échecs** : pour une partie sur un vrai échiquier, l'appareil posé entre les joueurs.
- **Analyser à plusieurs** (*Partie → Analyser à plusieurs…*) : la même étude chez deux personnes ou plus, par Internet et sans compte. Envoyez l'invitation, ou montrez son code QR ; vos coups, variantes et commentaires apparaissent chez l'autre, et les siens chez vous. Seul l'onglet partagé est envoyé. Les messages sont chiffrés avec la clé de l'invitation : le relais public (ntfy.sh, ou le vôtre) ne voit ni les coups ni les noms. Une étude très longue ne passe pas : partagez un chapitre. Le relais public accepte environ 250 envois par jour et par connexion ; au-delà, prenez le vôtre.
- **Inviter quelqu'un sans Trait64** (*Analyser à plusieurs → Inviter quelqu'un sans Trait64…*) : Trait64 écrit une page web. Envoyez-la par message privé : qui l'ouvre dans son navigateur suit l'étude et propose des coups.
- **Se parler** (*Analyser à plusieurs → Parler*, sur ordinateur) : la voix passe chiffrée, directement d'un ordinateur à l'autre. Chacun voit alors l'adresse Internet de l'autre. Certains réseaux d'école ou d'entreprise l'empêchent : l'étude partagée continue sans la voix. Un casque évite l'écho.
- **Tournois à venir** (*Base → Tournois à venir…*) : la liste déclarée à la FIDE, par pays, avec les dates, la ville et la cadence. Un clic ouvre la page officielle ; *Agenda* l'enregistre pour votre calendrier.
- **Arènes Lichess** (*Base → Arènes Lichess…*) : la liste des arènes en cours et à venir. Inscrivez-vous et gardez *Jouer sur Lichess* ouvert : chaque partie s'y ouvre. Les moteurs sont coupés pendant que vous jouez.
- **Carnet de tournoi** (*Base → Carnet de tournoi…*) : sommeil, forme, humeur et résultat de chaque ronde, en une minute. Après cinq rondes de chaque côté, il compare vos résultats.
- **Ma prochaine ronde** (*Ctrl K*) : jour, heure, adversaire ; l'accueil et le widget du téléphone la rappellent, et *Préparer l'adversaire* ouvre sa fiche.
- **Mode tournoi** (*Partie → Mode tournoi…*) : sur une seule page, la ronde, vos rencontres passées, vos notes, la ligne prévue, puis la partie à recopier.
- **Photo d'un échiquier** (*Partie → Photo d'un échiquier…*) : placez les quatre points sur les coins. Si la partie est ouverte, la position y est retrouvée ; sinon Trait64 repère les cases occupées et vous nommez les pièces.
- **Interclubs** : votre équipe et ses Elo ; Trait64 propose la composition, vérifie l'ordre des échiquiers et tient le score du match et de la saison.
- **Adversaires** (*Partie → Adversaires…*) : vingt personnages, de 600 à 2600 Elo, chacun avec son style et ses ouvertures favorites ; votre score contre chacun est gardé. *Échelle* : douze échelons, une victoire ouvre le suivant. *Le mois* : un rival à thème qui change le premier de chaque mois, sans connexion.
- **Imiter un joueur** (même fenêtre) : quelqu'un de votre bibliothèque joue ses propres coups tant que la partie suit les siennes, puis Maia continue à son niveau. Les joueurs d'une fiche de préparation s'affrontent donc avant la vraie ronde.
- **Partie d'équipe** : deux contre deux, un coup chacun, sans se parler. Maia prend les places vides.
- **Partie à la voix** : l'échiquier reste vide, vous dites vos coups et Maia annonce les siens. Il faut la voix installée (*Paramètres*).
- **Partie pédagogique** (fenêtre *Jouer*) : limitez les reprises de coup, et faites noter chaque coup bon, moyen ou mauvais sans la solution. À la fin, le résumé dit ce que chaque reprise vous a évité.
- **Reprendre contre Maia** (clic droit sur l'échiquier) : la position d'une de vos parties, à jouer contre la force de l'adversaire d'alors.
- **Jouer avec un ami** (*Partie → Jouer avec un ami…*) : une invitation de trente-deux signes, et vous jouez à distance, avec ou sans pendule, sans compte. Les coups sont chiffrés avec l'invitation et passent par le même relais que l'analyse à plusieurs. Si la connexion tombe, la partie reprend où elle en était.
- **Correspondance Lichess** (*Jouer sur Lichess*) : vos parties lentes, celles où c'est à vous d'abord, et de nouvelles parties à un ou plusieurs jours par coup.
- **Variantes** (*Partie → Variantes…*) : Crazyhouse, Atomique, Roi de la colline, Trois échecs, Qui perd gagne, Horde et Course des rois, à deux ou contre Fairy-Stockfish.
- **Blitz à quatre** : deux échiquiers, deux équipes ; la pièce prise passe au partenaire. Les places libres reviennent à Fairy-Stockfish.
- **Partie par vote** (*Échiquier partagé*) : le club propose et vote depuis ses téléphones, l'ordinateur ou l'animateur répond.
- **Course de puzzles** (*Échiquier partagé*) : la même suite et le même temps pour tous, chacun sur son téléphone. Décochez *Je cours aussi* pour seulement animer.
- **Quiz de club** (*Échiquier partagé*) : vous posez une question, un puzzle ou la position de votre échiquier. Chacun répond de son téléphone : dix points par bonne réponse, jusqu'à cinq de plus pour la vitesse. *Ouvrir l'écran pour la salle* affiche la position, le code et le classement au vidéoprojecteur.
- **Diffuser sur Lichess** (*Partie → Incrustation pour le direct…*) : pour l'organisateur d'un tournoi. Créez la ronde sur lichess.org/broadcast sans source, collez son adresse : chaque coup de l'onglet y part. Il faut votre jeton Lichess avec le droit `study:write`.
- **Avant un tournoi** (*Tournois à venir → Les miens*) : un compte à rebours, un programme jour par jour, et le *Dossier à emporter*, un PDF avec adversaires, lignes et horaires.
- **Pour le club** : diplômes, feuilles de résultats et fiches de séance s'impriment depuis le tournoi et la page de l'entraîneur.

## Sauvegardes et mises à jour

- La bibliothèque est sauvegardée toutes les six heures quand elle a changé, et avant chaque mise à jour. Au-delà d'un gigaoctet, les copies s'espacent (une par jour, puis une par semaine) et ne dépassent pas quatre gigaoctets en tout, les deux dernières étant toujours gardées.
- *Fichier → Restaurer une sauvegarde* liste ces sauvegardes ; restaurer remplace la bibliothèque après l'avoir elle-même sauvegardée. *Supprimer* efface celle dont vous n'avez plus besoin.
- Quand une nouvelle version paraît, Trait64 la propose ; le bouton de version, en bas à droite, se colore.
- **Synchroniser entre appareils** (*Fichier → Synchroniser entre appareils…*) : choisissez un dossier déjà synchronisé (Syncthing, Nextcloud, Dropbox…) et une phrase de passe d'au moins huit caractères, la même sur chaque appareil. Trait64 y dépose un paquet chiffré en AES-256 : répertoires, études, profils, comptes (sans leurs jetons), dispositions et réglages d'affichage. Chaque synchronisation reçoit d'abord ce que l'autre appareil a déposé, sans rien retirer, puis dépose le tout. Aucun serveur Trait64 n'intervient.
- **Directement d'un appareil à l'autre** (même fenêtre) : sur le même réseau, l'un affiche un code QR, l'autre le scanne. Les deux s'échangent tout une fois, sans passer par Internet. Le code sert une seule fois, pendant dix minutes.
- **Sans dossier partagé** : la même fenêtre accepte l'adresse d'un serveur WebDAV (Nextcloud, ownCloud, un NAS) ou FTP, avec votre identifiant. Préférez https:// ou ftps://. Si un autre appareil est passé entre-temps, rien n'est écrasé : relancez.

Vos données sont dans le dossier indiqué par *Paramètres* ; la bibliothèque est `library.sqlite`.
- **Sans fenêtre** : dans un terminal, `trait64 import parties.pgn`, `trait64 export -o tout.pgn` et `trait64 analyse parties.pgn -o bilan.pgn --time 500` ; `trait64 --help` liste les options.
- **Copie sur une clé USB** (*Paramètres → Comptes et données*) : choisissez un dossier de la clé ; la bibliothèque y est copiée dès que vous la branchez. Attendez le message avant de la retirer.
- **Tous les réglages** sont dans *Paramètres*, rangés en huit onglets. Tapez un mot dans *Chercher un réglage…* : le bon onglet s'ouvre. Sur un ordinateur ancien, cochez *Mode économie* dans *Général*.

## Si Trait64 ne se lance pas

- Une fenêtre dit ce qui bloque : disque plein, bibliothèque illisible, autre fenêtre ouverte. Rien n'est effacé sans votre accord.
- S'il se ferme tout seul, relancez-le : il se passe alors de la carte graphique. *Paramètres → Affichage sans la carte graphique* rend ce choix permanent, ou l'annule.
- Le fichier `journal.txt` du dossier des données (`~/.local/share/Trait64/Trait64` sous Linux) raconte le dernier lancement, `journal-precedent.txt` celui d'avant : joignez-les à votre message si vous signalez le problème.

## Raccourcis par défaut

| Touche | Action |
|---|---|
| ← / → | Coup précédent / suivant |
| Début / Fin | Début / fin de la ligne |
| ↑ / ↓ | Variante précédente / suivante |
| Alt+← / Alt+→ | Partie précédente / suivante de la liste |
| Espace | Lecture automatique |
| F | Retourner l'échiquier |
| M | Menace |
| Ctrl+B / F11 | Échiquier seul / plein écran |
| F9 | Concentration : sans barres ni messages |
| Ctrl+L | Taper un coup (« Cf3 », « e4 », « O-O », ou « e2e4 ») puis Entrée |
| Ctrl+V | Coller une position FEN ou une partie PGN copiée ailleurs : elle s’ouvre sur l’échiquier |
| Suppr | Supprimer le coup et sa suite |
| Ctrl+Z / Ctrl+Maj+Z | Annuler / rétablir |
| Ctrl+N / Ctrl+O / Ctrl+S | Nouvelle étude / importer / enregistrer |
| Ctrl+K | Palette de commandes |

Tous se changent dans *Affichage → Raccourcis clavier*.

## Petit lexique

- **Avantage matériel** : la différence de valeur entre les pièces des deux camps (pion 1, cavalier et fou 3, tour 5, dame 9).
- **Avant-poste** : une case avancée, tenue par un pion, d'où aucun pion adverse ne peut chasser une pièce.
- **Bilan** : la relecture d'une partie entière par le moteur, qui note chaque coup.
- **Clouage** : une pièce qui ne peut bouger sans découvrir une pièce plus précieuse, ou le roi.
- **Colonne ouverte** : une colonne sans aucun pion ; les tours s'y plaisent.
- **Découverte** : un coup qui libère la ligne d'une autre pièce, laquelle attaque alors.
- **ECO** : le code d'une ouverture, de A00 à E99.
- **Elo** : le classement d'un joueur ; 200 points d'écart valent environ trois points sur quatre.
- **Enfilade** : une attaque en ligne où la pièce précieuse, en s'écartant, livre celle de derrière.
- **EPD et FEN** : une position écrite en une ligne de texte.
- **Fianchetto** : le fou développé en b2, g2, b7 ou g7.
- **Finale** : la phase où il reste peu de pièces et où le roi devient actif.
- **Fourchette** : une pièce qui en attaque deux à la fois.
- **Gaffe, erreur, imprécision** : un coup qui perd beaucoup, nettement ou un peu de chances de gain (??, ?, ?!).
- **Gambit** : un pion offert dans l'ouverture pour gagner du temps.
- **Incrément** : les secondes ajoutées à la pendule à chaque coup.
- **Opposition** : les rois face à face ; celui qui n'a pas le trait la tient.
- **Pat** : le joueur au trait n'a aucun coup et n'est pas en échec ; la partie est nulle.
- **PGN** : le format de texte des parties d'échecs, lu par tous les logiciels.
- **Pion arriéré, isolé, doublé** : un pion que ses voisins ne peuvent plus soutenir ; sans voisins ; derrière un autre de sa couleur.
- **Pion passé** : un pion qu'aucun pion adverse ne peut plus arrêter.
- **Précision** : de 0 à 100, à quel point vos coups gardent les chances de gain que donnait le meilleur.
- **Prise en passant** : un pion qui vient d'avancer de deux cases se prend comme s'il n'avait avancé que d'une.
- **Profondeur** : le nombre de demi-coups que le moteur a examinés.
- **Qualité** : la différence entre une tour et une pièce légère.
- **Répertoire** : les coups que vous avez choisi de jouer dans l'ouverture.
- **Roque** : le roi et la tour bougent ensemble ; interdit en échec, à travers un échec, ou s'ils ont déjà bougé.
- **Sacrifice** : du matériel donné pour une attaque, une position ou une promotion.
- **Structure de pions** : le squelette de la position, d'où viennent les plans.
- **Tablebases Syzygy** : toutes les finales de peu de pièces, résolues.
- **Tempo** : un temps ; en gagner un, c'est jouer un coup utile que l'adversaire doit parer.
- **Transposition** : la même position atteinte par un autre ordre de coups.
- **Triple répétition** : la même position trois fois ; un joueur peut réclamer la nulle.
- **Zeitnot** : le manque de temps à la pendule.
- **Zugzwang** : devoir jouer, alors que tout coup abîme sa position.

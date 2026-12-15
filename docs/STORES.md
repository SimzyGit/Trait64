# Publier Trait64 dans les logithèques Linux

Trait64 est prêt pour **Flathub** (GNOME Logiciels, KDE Discover, et la plupart des
distributions) et le **Snap Store** (Ubuntu). Dans ces deux paquets, la mise à jour
intégrée se tait : c'est la logithèque qui livre les nouvelles versions.

Les deux soumissions exigent un compte au nom de l'auteur ; elles ne peuvent pas partir
d'un automate.

## Flathub

Fichiers : `packaging/flathub/io.github.simzygit.Trait64.yml` (version épinglée par
étiquette et commit) et `packaging/flathub/flathub.json`.

1. Sur GitHub, *forker* `flathub/flathub` **en décochant** « Copy the master branch only ».
2. Dans le fork, partir de la branche `new-pr` et y créer une branche, par exemple
   `trait64`.
3. Y déposer les deux fichiers de `packaging/flathub/` à la racine.
4. Ouvrir une *pull request* vers la branche **`new-pr`** de `flathub/flathub`, intitulée
   « Add io.github.simzygit.Trait64 ».
5. Répondre aux relecteurs. Quand ils écrivent `bot, build`, Flathub bâtit le paquet et
   donne un lien de test. Une fois acceptée, un dépôt
   `flathub/io.github.simzygit.Trait64` est créé, avec l'auteur comme mainteneur.
6. Ensuite, chaque version : mettre à jour `tag` et `commit` dans ce dépôt (le robot
   `x-checker-data` ouvre la *pull request* tout seul quand une étiquette paraît).

L'identifiant `io.github.simzygit` est vérifié en se connectant à flathub.org avec le
compte GitHub `SimzyGit`.

Questions probables des relecteurs : l'accès réseau (comptes Lichess et Chess.com,
explorateur, bases téléchargées) et `xdg-documents` / `xdg-download` (dossiers d'études
et PGN). Stockfish n'est pas inclus : Trait64 le télécharge (SHA-256 épinglé) ou utilise
un moteur choisi.

## Snap Store

Fichier : `snap/snapcraft.yaml`. Le flux `.github/workflows/snap.yml` le bâtit à chaque
changement.

1. Créer un compte sur <https://snapcraft.io> et réserver le nom :
   `snapcraft register trait64`.
2. Créer un jeton de dépôt :
   `snapcraft export-login --snaps=trait64 --acls=package_access,package_push,package_release -`
3. Le coller dans le secret de dépôt GitHub **`SNAPCRAFT_STORE_CREDENTIALS`**
   (Settings → Secrets and variables → Actions).
4. Lancer le flux *Snap* à la main avec *Publier au Snap Store* coché : une préversion part
   sur le canal `beta`, une version finale sur `stable`.

## Version affichée

Les deux recettes bâtissent avec `-DT64_VERSION_FROM_METAINFO=ON` : la version vient de
la première entrée `<release>` de
`packaging/flatpak/io.github.simzygit.Trait64.metainfo.xml`, à tenir à jour à chaque
publication.

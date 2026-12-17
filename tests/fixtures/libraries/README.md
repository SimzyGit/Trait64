# Bibliothèques des versions publiées

Chaque fichier a été écrit par le code de la version qui le nomme (schéma SQLite entre
parenthèses) : 0.4.0-beta.1 (15), 0.5.0-beta.1 (16), 0.6.0-beta.1 (18), 0.6.0-beta.9 (20).

Contenu identique : trois parties (variante, commentaire, Elo), un favori, le recueil
« Fixtures », une carte et un répertoire. `storage_tests` les ouvre avec la version courante
et vérifie que rien ne se perd. À chaque nouveau schéma, ajouter la bibliothèque de la
dernière version publiée avant lui, produite de la même façon (`git worktree` sur l'étiquette,
petit programme qui appelle `Database::save`, `favorite`, `addCard` et `createRepertoire`).

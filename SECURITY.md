# Sécurité

Seule la dernière version publiée reçoit des correctifs.

Pour signaler une faille, utilisez le [signalement privé de GitHub](https://github.com/SimzyGit/Trait64/security/advisories/new), pas une demande publique. Décrivez la version, le système et les étapes pour reproduire. Vous recevrez une réponse sous sept jours.

Protections en place :

- **Textes venus d'ailleurs** : un nom de joueur ou un commentaire PGN peut contenir du HTML ; l'interface l'affiche tel quel et n'accède à aucune ressource réseau ni partage Windows, donc une image distante cachée dans un PGN ne part jamais.
- **Liens** : un lien `trait64:` arrive seul, sans option de lancement ; seules les adresses web s'ouvrent dans le navigateur.
- **Moteurs** : au démarrage, Trait64 ne choisit seul qu'un moteur installé, jamais un fichier des téléchargements.
- **Archives** : noms de sortie fixés par Trait64, liens et fichiers spéciaux refusés, tailles bornées.
- **Synchronisation** : paquet chiffré en AES-256 (WinZip AES, authentifié) ; un paquet en clair déposé dans le dossier partagé est refusé.
- **Jetons Lichess et GitHub** : jamais synchronisés ni copiés dans les diagnostics, jamais renvoyés vers un autre site par une redirection, exclus de la sauvegarde d'Android dans le nuage ; fichier de réglages et dossier de données lisibles par leur seul propriétaire.
- **Connexion Lichess** : OAuth avec PKCE et paramètre `state`, sur la boucle locale seulement.
- **Base de données** : requêtes SQL paramétrées ; une base `.db3` reçue s'ouvre en lecture seule, `trusted_schema` coupé, si bien qu'elle n'exécute rien par ses vues.
- **Réponses des sites** : taille bornée pour chacune ; au-delà, la connexion est coupée.
- **Formats hostiles** : chaque format lu est essayé avec des fichiers déformés au hasard, sous contrôle de la mémoire (voir [TESTING.md](docs/TESTING.md)).
- **Programme durci** : adresses aléatoires, pile protégée, tables de liens en lecture seule ; `/guard:cf` sous Windows.
- **Chaîne de publication** : actions GitHub fixées par empreinte, dépendances téléchargées vérifiées par leur SHA-256.
- **Mises à jour signées** : chaque paquet publié est signé en Ed25519 par la clé de publication (gardée dans les secrets GitHub) ; Trait64 ne propose qu'une version dont la signature, liée à la version, au nom et à l'empreinte SHA-256 du fichier, est valide. Un compte GitHub compromis ne suffit pas à diffuser une fausse version.

Points sensibles connus : Trait64 lance les moteurs UCI que vous choisissez avec vos droits, télécharge moteurs, bases et mises à jour en vérifiant leur empreinte SHA-256, et lit des fichiers PGN, EPD et `.t64` potentiellement hostiles (limites de taille et de profondeur décrites dans le README).

Limites connues : l'incrustation pour la diffusion (OBS) n'écoute que cet ordinateur, sans mot de passe ; une extension tourne dans son propre processus, arrêté après 10 s ou 400 Mio (sous Android, qui ne permet pas de lancer un processus, seules les 10 s s'appliquent).

*Security reports in English are welcome.*

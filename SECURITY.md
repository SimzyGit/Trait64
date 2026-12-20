# Sécurité

Seule la dernière version publiée reçoit des correctifs.

Pour signaler une faille, utilisez le [signalement privé de GitHub](https://github.com/SimzyGit/Trait64/security/advisories/new), pas une demande publique. Décrivez la version, le système et les étapes pour reproduire. Vous recevrez une réponse sous sept jours.

Protections en place :

- **Textes venus d'ailleurs** : un nom de joueur ou un commentaire PGN peut contenir du HTML ; l'interface n'accède à aucune ressource réseau, donc une image distante cachée dans un PGN ne part jamais.
- **Archives** : noms de sortie fixés par Trait64, liens et fichiers spéciaux refusés, tailles bornées.
- **Synchronisation** : paquet chiffré en AES-256 (WinZip AES, authentifié) ; un paquet en clair déposé dans le dossier partagé est refusé.
- **Jetons Lichess et GitHub** : jamais synchronisés ni copiés dans les diagnostics ; fichier de réglages et dossier de données lisibles par leur seul propriétaire.
- **Connexion Lichess** : OAuth avec PKCE et paramètre `state`, sur la boucle locale seulement.
- **Base de données** : requêtes SQL paramétrées.

Points sensibles connus : Trait64 lance les moteurs UCI que vous choisissez avec vos droits, télécharge moteurs, bases et mises à jour en vérifiant leur empreinte SHA-256, et lit des fichiers PGN, EPD et `.t64` potentiellement hostiles (limites de taille et de profondeur décrites dans le README).

*Security reports in English are welcome.*

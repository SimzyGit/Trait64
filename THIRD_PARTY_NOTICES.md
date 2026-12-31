# Composants tiers

## chess-library

- Source : https://github.com/Disservin/chess-library
- Révision copiée : `53e6a841dcda7059a2af363d85f785ef1817304a` (2026-07-26).
- Fichier : `third_party/chess-library/chess.hpp`, avec une adaptation de compatibilité GCC 12 documentée dans `third_party/chess-library/PATCHES.md`.
- SHA-256 du fichier amont avant adaptation : `f2c8e2e929641e2c71cbe9d8abd718cf3cac46c2a34531215ebd733905e98d7f`.
- Licence MIT, texte intégral conservé dans `third_party/chess-library/LICENSE`.
- Utilisé pour les règles, coups légaux, SAN/UCI, représentation des positions et fins de partie. Le parseur PGN avec arbre de variantes est propre à Trait64.

## Fathom

- Source : https://github.com/jdart1/Fathom
- Révision copiée : `c9c6fef0dddc05d2e242c183acf5833149ab676d` (2025-12-23), sans modification.
- Fichiers : `third_party/fathom/` (`tbprobe.c`, `tbprobe.h`, `tbchess.c`, `tbconfig.h`, `stdendian.h`). SHA-256 de `tbprobe.c` : `7ed0cc80626271342bfe413d6c421756b6851f977a064461f5f555e1b598df35`.
- Utilisé pour lire les tables de finales Syzygy posées sur l'ordinateur.
- Licence MIT :

```
The MIT License (MIT)

Copyright (c) 2013-2018 Ronald de Man
Copyright (c) 2015 basil00
Copyright (c) 2016-2025 by Jon Dart

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## CityHash

- Source : portage C de CityHash (Google) inclus dans https://github.com/syzygy1/tb, révision `0bb8aeee525f364bb750f96df312a1a7c9b54398` (2025-10-04).
- Fichiers : `third_party/cityhash/city-c.c`, `city-c.h`, `citycrc.h`, sans modification ; SHA-256 de `city-c.c` : `fcb2c167417a7dfd2c0660569ff44c6e0ceaf4c5739c629dc28c5f40f1213ebe`. `crc32c.c` (CRC-32C en logiciel) et `msvc_shim.h` sont écrits pour Trait64.
- Utilisé pour vérifier la somme de contrôle que chaque fichier Syzygy porte à sa fin.
- Licence MIT :

```
// Copyright (c) 2011 Google, Inc.
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// CityHash, by Geoff Pike and Jyrki Alakuijala
//
// This file provides CityHash64() and related functions.
//
// It's probably possible to create even faster hash functions by
// writing a program that systematically explores some of the space of
// possible hash functions, by using SIMD instructions, or by
// compromising on hash quality.
```

## QR Code generator (Nayuki)

- Source : https://github.com/nayuki/QR-Code-generator (révision `bcfe1b018cec5f1f91b5705eca5bb4cdd34e9f8d`, 2026-10-29), licence MIT.
- Repris tel quel dans `third_party/qrcodegen/` (`qrcodegen.hpp`, `qrcodegen.cpp`) : les QR codes de la position courante et de l'export HTML.
- Avis de licence, en tête de chaque fichier :

```
/* 
 * QR Code generator library (C++)
 * 
 * Copyright (c) Project Nayuki. (MIT License)
 * https://www.nayuki.io/page/qr-code-generator-library
 * 
 * Permission is hereby granted, free of charge, to any person obtaining a copy of
 * this software and associated documentation files (the "Software"), to deal in
 * the Software without restriction, including without limitation the rights to
 * use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
 * the Software, and to permit persons to whom the Software is furnished to do so,
 * subject to the following conditions:
 * - The above copyright notice and this permission notice shall be included in
 *   all copies or substantial portions of the Software.
 * - The Software is provided "as is", without warranty of any kind, express or
 *   implied, including but not limited to the warranties of merchantability,
 *   fitness for a particular purpose and noninfringement. In no event shall the
 *   authors or copyright holders be liable for any claim, damages or other
 *   liability, whether in an action of contract, tort or otherwise, arising from,
 *   out of or in connection with the Software or the use or other dealings in the
 *   Software.
 */
```

## Format ChessBase

- Sources : https://github.com/itshak/cbvault (révision `ce5a582d98c3d0ac62dc10b965b4fb32d102da97`, 2026-11-10) et https://github.com/asdfjkl/cbh2pgn (révision `42b3592738062db1f768239e85df1b98cb1cead9`, 2024-08-18), toutes deux sous licence MIT.
- Repris dans `libs/database/chessbase.cpp` : les trois tables de transcodage des coups (modes 0, 4 et 5), qui suivent la description publiée du format ; la disposition des fichiers suit `docs/format-spec.md` de cbvault. Le lecteur lui-même est écrit pour Trait64.
- `tests/chessbase/` : base d'essai écrite par l'encodeur de fixtures de cbvault, avec l'exemple `source/t64.rs` qui s'appuie sur lui.
- Licence MIT de cbvault :

```
MIT License

Copyright (c) 2026 cbvault Contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Livres Shredder, Arena, et écriture des bases

- `libs/core/shredderkeys.h` : les clés du format `.bkt`, nombres fixés par ce format, tirées de Brett — https://github.com/Lakis01/Brett, licence MIT.
- L'écriture des `.cbh` et `.si4` et la lecture des `.abk` et `.si3` sont propres à Trait64, d'après les descriptions publiées par cbvault et Morphy et le comportement de SCID.
- Licence MIT de Brett :

```text
MIT License

Copyright (c) 2026 Markus Hinterreiter

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## TweetNaCl

Daniel J. Bernstein, Wesley Janssen, Tanja Lange, Peter Schwabe — https://tweetnacl.cr.yp.to/
Domaine public. Utilisé pour vérifier la signature Ed25519 des mises à jour (`third_party/tweetnacl`).

## Qt 6

https://www.qt.io/ — modules Core, Gui, Qml, Quick, QuickControls2, Sql, Concurrent ; Test pour les tests. Bibliothèques système liées dynamiquement. Les licences des modules Qt distribués par Debian/Ubuntu s’appliquent (notamment LGPL-3.0/GPL-3.0 selon le module et sa distribution). Les sources et avis légaux Qt sont disponibles via le gestionnaire de paquets et https://code.qt.io/. Aucun fichier de Qt n’est incorporé dans les sources de Trait64.

Le module Qt PDF, qui affiche les livres, s'appuie sur PDFium (https://pdfium.googlesource.com/pdfium/), sous licence BSD à trois clauses et Apache-2.0. Il est livré avec les paquets de Trait64 sous forme de bibliothèque dynamique, non modifiée.

## Ruru Chess

https://github.com/RuruChess/ruru-chess (révision `5de3684`), GPL-3.0-or-later. Deux jeux de données en viennent :

- `assets/names/portraits.tsv` : noms, identifiants FIDE, années et noms de fichiers tirés de Wikidata, sous CC0 1.0 ; reconstruit par `tools/portraits.py`. Les photos ne sont pas livrées : elles viennent de Wikimedia Commons à la demande, chacune sous la licence indiquée sur la fiche du joueur
- `assets/lessons/lessons.json` : 50 parties commentées par Capablanca (*Chess Fundamentals*, 1921 ; *My Chess Career*, 1920) et Tarrasch (*Der Schachwettkampf Lasker–Tarrasch*, 1908), œuvres du domaine public, mises en notation moderne, traduites en anglais et en portugais et pourvues de questions par Ruru Chess ; 36 finales, dont la plupart adaptées d'articles de Wikipédia en anglais sous CC BY-SA 4.0 (l'article et sa révision sont liés dans chaque leçon), les autres de *Chess Fundamentals* ou écrites par Ruru Chess. La version française des présentations, des questions, des bilans et des solutions a été écrite pour Trait64 ; celle des finales tirées de Wikipédia reste sous CC BY-SA 4.0.
- `assets/names/players.txt` : noms de joueurs d'échecs tirés de Wikidata (https://www.wikidata.org/), CC0 1.0.

## Maia-3

`assets/maia/maia3-5m.bin` : les poids de [Maia3-5M](https://huggingface.co/UofTCSSLab/Maia3-5M), du Computational Social Science Lab de l'université de Toronto ([CSSLab](https://github.com/CSSLab)), AGPL-3.0. SHA-256 du fichier d'origine : `ba14208b2992d85502f5fb501934abf6aaaeb355e9f3fdf90e326911f562524f`. Seule modification : les nombres sont ramenés en demi-précision par `tools/convert_maia3.py`. Le calcul (`libs/engine/maia.cpp`) est écrit pour Trait64.

## Contours des pays

`ui/World.js` : Natural Earth au 1:110 000 000 (https://www.naturalearthdata.com/), domaine public, par [world-atlas](https://github.com/topojson/world-atlas) (Michael Bostock, ISC), arrondis au demi-degré.

`assets/names/pays.tsv` : noms des pays tirés du [CLDR](https://cldr.unicode.org/) d'Unicode (Unicode License v3, https://www.unicode.org/license.txt), par `tools/pays.py`.

## Stockfish

https://stockfishchess.org/ et https://github.com/official-stockfish/Stockfish — GPL-3.0. Moteur externe, non incorporé et non modifié. L’installateur demande le paquet `stockfish` de la distribution. La communication utilise UCI. Le niveau « Skill Level » est spécifique aux moteurs qui exposent cette option. Les sources correspondantes au paquet installé sont disponibles dans les dépôts source de la distribution.

## Jeux de pièces SVG

144 fichiers provenant de [lichess-org/lila](https://github.com/lichess-org/lila), révision `5ae58154b2be1033dcb0252173b4fff4bb02e73a`, et, pour les huit jeux ajoutés ensuite, révision `68f7c8e5d009e515e4e4ae766ace36bdc97d0ee3`, réutilisés selon leurs licences propres :

| Dossier | Auteur | Licence |
|---|---|---|
| `assets/pieces/cburnett` | Colin M. L. Burnett | GPL-2.0-or-later |
| `assets/pieces/merida` | Armando Hernandez Marroquin | GPL-2.0-or-later |
| `assets/pieces/spatial` | Maurizio Monge | MIT |
| `assets/pieces/pixel` | therealqtpi | AGPL-3.0-or-later |
| `assets/pieces/fantasy`, `assets/pieces/celtic` | Maurizio Monge | MIT |
| `assets/pieces/chessnut` | Alexis Luengas | Apache-2.0 |
| `assets/pieces/rhosgfx` | RhosGFX | CC0-1.0 |
| `assets/pieces/mpchess` | Maxime Chupin | GPL-3.0-or-later |
| `assets/pieces/kiwen-suwi` | neverRare | CC-BY-4.0 |
| `assets/pieces/totoy` | Kosal Sen | CC-BY-4.0 |
| `assets/pieces/papercut` | Nikolay Anzarov | CC-BY-4.0 |

Notices amont conservées dans `assets/pieces/LICHESS-COPYING.md`. Textes des licences GPL-2.0, AGPL-3.0, Apache-2.0 et MIT-Monge inclus dans ce dossier et installés avec le logiciel. Licence CC-BY-4.0 : https://creativecommons.org/licenses/by/4.0/legalcode. Les SVG ne sont pas modifiés. `assets/UPSTREAM.json` donne URL, taille et SHA-256 des ressources copiées. La présence d’autres noms dans la notice amont complète n’indique pas leur incorporation dans Trait64.

## Puzzles de Lichess

`assets/content/problemes.csv.zst` : 10 618 problèmes choisis dans la [base de puzzles de Lichess](https://database.lichess.org/#puzzles), mise à disposition sous CC0-1.0, répartis par niveau et par thème. La base complète, téléchargée à la demande depuis le même site, a la même licence.

## Traductions de RuruChess

Une partie des phrases russes, ukrainiennes, turques, ouzbèkes et chinoises de `translations/` vient de [RuruChess/ruru-chess](https://github.com/RuruChess/ruru-chess) (`src/web/locales`, branche `main` en décembre 2026), publié sous AGPL-3.0.

## Sons de Lichess

Les jeux `sfx`, `piano`, `nes` et `futuristic` de [lichess-org/lila](https://github.com/lichess-org/lila) (`public/sound`, branche `master` au 21 novembre 2026 ; empreintes dans `assets/UPSTREAM.json`), créés par Enigmahack et publiés sous AGPL-3.0-or-later. Ils sont convertis en WAV mono 16 bits à 44,1 kHz dans `assets/sounds/lichess-*`. Le roque reprend le son du coup, la promotion le début de `GenericNotify` et le mat le début de `Victory`, avec un fondu.

Le jeu standard de Lichess n'est pas libre et n'est donc pas livré. Le jeu `lisp` (CC BY-NC-SA) ne l'est pas non plus. Chacun peut placer ses propres fichiers dans un dossier et le choisir avec « Mes sons ».

## Sons de PyChess et de XBoard

Le jeu `pychess` vient de [PyChess](https://pychess.github.io/) 1.0.4 (© 2006 Thomas Dybdahl Ahle, GPL-3.0-or-later) et le jeu `xboard` de [XBoard](https://www.gnu.org/software/xboard/) 4.9.1 (© 1991 Digital Equipment Corporation, © 1992-2014 Free Software Foundation, GPL-3.0-or-later). Ils sont convertis en WAV mono 16 bits à 44,1 kHz, ramenés au même niveau et raccourcis avec un fondu. Les autres jeux (bois, feutre, clic, marbre, rétro, club, verre) sont fabriqués par `tools/make-sounds.py`.

## Dictionnaire d’ouvertures

[lichess-org/chess-openings](https://github.com/lichess-org/chess-openings), révision `65bb03f76c7f077984db01a2f2d0534e4181ddfe`, mise à disposition CC0-1.0. Sources `a.tsv` à `e.tsv`, notice amont et texte CC0 conservés dans `assets/openings`. `positions.tsv` est dérivé par `tools/build_opening_index.cpp` (3 865 positions). Les appellations d’ouverture restent celles de la source, généralement en anglais.

## SQLite et polices

SQLite est utilisé par le greffon Qt SQL système et lié dynamiquement pour son API d’annulation `sqlite3_progress_handler` (https://sqlite.org/). Son code est dans le domaine public ; les sources et notices du paquet système accompagnent les bibliothèques de l’AppImage. Le style Unicode utilise la police système DejaVu Sans installée séparément (https://dejavu-fonts.github.io/).

L’interface embarque IBM Plex Sans (graisses Regular, Medium, SemiBold et Bold), © 2017 IBM Corp., sous SIL Open Font License 1.1 (https://github.com/IBM/plex). Le texte de la licence est dans `assets/fonts/OFL-IBM-Plex.txt`. OpenDyslexic (Regular et Bold), © Abbie Gonzalez, est livrée sous la même licence (https://opendyslexic.org) ; son texte est dans `assets/fonts/OFL-OpenDyslexic.txt`. Le greffon SVG de Qt est une dépendance système.

Les exemples PGN sont des lignes pédagogiques écrites pour ce projet. Aucune base propriétaire ChessBase ni aucun actif de marque En Croissant n’est incorporé. Les ressources libres citées ci-dessus n’impliquent aucune affiliation à leurs auteurs ni à Lichess.

## Extraction des téléchargements

[libarchive](https://www.libarchive.org/) est une bibliothèque système liée dynamiquement, sous licence BSD. Trait64 utilise son API de lecture ZIP/tar/gzip et impose en plus des plafonds, une extraction dans un dossier provisoire et le rejet des chemins sortants, liens et fichiers spéciaux. Les avis et sources des bibliothèques embarquées dans l’AppImage sont collectés par le pipeline existant.

## Moteurs proposés dans le catalogue

Les exécutables restent des téléchargements externes depuis les publications officielles : Stockfish 19 (GPL-3.0), Arasan 26.0 (MIT avec composants Syzygy BSD), PlentyChess 8.0.0 (GPL-3.0). Les URLs de code source et les empreintes figurent dans `assets/content/catalog.json`. Les licences fournies dans les archives sont conservées. Le texte GPL-3.0 de PlentyChess est conservé dans `assets/content/PlentyChess-LICENSE.txt` car sa publication Linux générique est un binaire seul. Aucun exécutable n’est incorporé au dépôt. Un SHA-256 épinglé assure la correspondance avec le fichier examiné ; il n’est pas une signature indépendante du mainteneur.

## Sources de parties à la demande

[PGN Mentor](https://www.pgnmentor.com/files.html) propose des collections de joueurs, ouvertures et événements en téléchargement gratuit. Ce constat ne vaut pas licence ouverte de redistribution : les conditions et cette limite sont affichées dans le catalogue. Les fichiers sont téléchargés directement chez ce fournisseur sur demande ; ils ne sont pas redistribués dans Trait64, ni placés sous la licence AGPL du logiciel. Source et empreinte reçue sont conservées dans les reçus locaux et l’historique d’import.

## minimp3 (lieff)

- Source : https://github.com/lieff/minimp3 (révision `afb604c06bc8beb145fecd42c0ceb5bda8795144`), CC0 1.0 (domaine public).
- Repris tel quel dans `third_party/minimp3/` (`minimp3.h`, `LICENSE`) : le décodage des sons MP3 d'un dossier personnel (jeux de Lichess ou de Chess.com fournis par l'utilisateur).

## Noto Sans Math (extrait)

- Source : https://github.com/notofonts/math (fichier publié sur notofonts.github.io), Copyright 2022 The Noto Project Authors, SIL Open Font License 1.1 (`assets/fonts/OFL-Noto-Sans-Math.txt`).
- `assets/fonts/NotoSansMath-Symbols.ttf` n'en garde que les symboles d'annotation (± ∓ ∞ ⩲ ⩱ □ ⨀ ⟳ ↑ → ⇆ Δ ⊕ et quelques lettres), extraits avec fontTools (`pyftsubset`) ; ils servent de secours aux polices qui ne les ont pas.

## OpenSSL (paquet Android)

- Source : https://github.com/openssl/openssl, version 3.5.10, compilée depuis l'archive officielle par `packaging/android/openssl.sh`.
- Fichiers : `libcrypto_3.so` et `libssl_3.so`, livrés dans l'APK seulement ; empreinte de l'archive vérifiée à la construction. Seule modification : le suffixe `_3` que Qt attend dans le nom des fichiers.
- Utilisé par Qt pour les connexions https : bases, comptes, mises à jour.
- Licence Apache 2.0 : https://www.apache.org/licenses/LICENSE-2.0

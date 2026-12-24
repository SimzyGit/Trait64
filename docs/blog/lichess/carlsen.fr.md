**Titre :** Carlsen a raté ces 5 gains. Les trouverez-vous ?

**Introduction :** Cinq positions gagnantes, cinq coups manqués par Magnus Carlsen entre 16 et 20 ans. Dans chacune, une seule idée gagne. Les solutions sont en bas.

**Image de couverture :** `docs/blog/lichess/images/carlsen/cover-fr.png`

**Texte de remplacement :** Échiquier, trait aux Blancs, partie Carlsen – Navara, Wijk aan Zee 2007

**Sujets :** Tactics · Puzzle · Analysis · Chess Personalities

---

En janvier 2007, à Wijk aan Zee, Magnus Carlsen a seize ans et une position gagnante contre David Navara. Il lui suffit d'avancer un pion d'une case. Il avance l'autre, et perd la partie dix-huit coups plus tard.

Voici cette position, et quatre autres du même genre. Prenez deux minutes par diagramme avant de descendre.

## 1. Un pion, une case

![Trait aux Blancs](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-1.png)

**Trait aux Blancs.** Carlsen – Navara, Wijk aan Zee 2007. Il a joué 32.a5.

## 2. Deux tours et un roi tout nu

![Trait aux Noirs](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-2.png)

**Trait aux Noirs.** Howell – Carlsen, Londres 2009. Il a joué 52...Td7 pour parer les menaces blanches.

## 3. Le pion est-il vraiment protégé ?

![Trait aux Blancs](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-3.png)

**Trait aux Blancs.** Carlsen – Karjakin, Wijk aan Zee 2009. Il a joué 35.d5.

## 4. Où va le roi ?

![Trait aux Blancs](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-4.png)

**Trait aux Blancs.** Carlsen – Radjabov, Linares 2009. Il a joué 47.Rf3, le coup que presque tout le monde jouerait.

## 5. Le plus difficile

![Trait aux Noirs](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-5.png)

**Trait aux Noirs.** Aronian – Carlsen, Moscou 2011. Il a joué 35...Txf6. Le coup gagnant n'est ni une prise ni un échec.

---

## Solutions

### 1. 32.c6!

Le pion ouvre la cinquième rangée : la dame blanche attaque soudain la dame noire, et le pion attaque la tour.

- 32...bxc6 33.Dxf5 gagne la dame.
- 32...Dxb5 33.axb5 bxc6 34.bxc6 Txd6 35.Fxd6, et le pion c va à dame.

Après 32.a5 a6, le gain a disparu, et Navara gagne au 50e coup.

### 2. 52...Ta2+!

Pas besoin de défendre, le roi blanc ne s'échappe pas.

- 53.Rh3 Th1+ 54.Rg3 Txh7 gagne une tour.
- 53.Rg3 Tg1+ 54.Rh4 Th2 mat.
- 53.Rg3 Tg1+ 54.Rf4 Tf2+ 55.Rxe4 Txg4+, et le cavalier tombe au coup suivant.

La partie a fini nulle.

### 3. 35.Dxg6!

La tour h5 est attaquée et les Blancs menacent de mater. Les Noirs n'ont qu'un échec, 35...Txh4+ 36.Rg2, et il ne mène à rien : 36...Cg5 37.Fxg5 hxg5 38.Th1. Sur 36...De7, c'est 37.Dg7 mat.

Après 35.d5 Ce5, le cavalier revient défendre et l'avantage a disparu. Nulle.

### 4. 47.Rf1!

En arrière. Le roi doit rejoindre le pion d par e1. (47.Ta7+ d'abord, puis Rf1, gagne aussi.)

Dans la partie, 47.Rf3 a permis 47...Cb5! 48.Tb4 Cc3. Sur 49.Txb3 d2, la tour doit se sacrifier contre le pion. Radjabov a tenu la nulle.

### 5. 35...Tfg5!!

Un coup de tour tranquille, qui enferme le roi en h4 et menace ...Th5 mat.

- 36.Rh3 Th5 mat.
- 36.Dxg5 Txg5 37.Rxg5 c5, et les pions noirs décident.
- 36.Ff3, la meilleure défense, perd aussi après 36...c5.

Après 35...Txf6 36.Dc3, la dame blanche donne échec sans fin. Nulle.

---

## Combien en avez-vous trouvé ?

Dites-le en commentaire, avec celle qui vous a résisté. [À VOUS : dites ici votre propre score, et la position qui vous a surpris.]

Ces ratés viennent d'un joueur de 16 à 20 ans, en tournoi, face à une forte opposition. Un moteur voit ces coups en une seconde. Un humain au bout d'une longue partie, non.

## Comment ces positions ont été choisies

Stockfish a relu 968 parties que Carlsen n'a pas gagnées depuis 2007, en écartant de son mieux les parties rapides, et a retenu les coups qui faisaient tomber un avantage de plus de 2,3 pions à moins de 0,9. Il en est resté une douzaine, toutes vérifiées plus longuement. Les cinq ci-dessus sont celles où une seule idée gagne.

Et vos parties à vous ? Elles contiennent sûrement les mêmes. C'est une des raisons pour lesquelles je développe **Trait64**, un logiciel libre et gratuit : il récupère vos parties Lichess, les analyse sur votre ordinateur et transforme vos occasions manquées en exercices. Il est sur [GitHub](https://github.com/SimzyGit/Trait64), pour Windows, macOS, Linux et Android.

**Title:** Carlsen missed these 5 wins. Can you find them?

**Introduction:** Five winning positions, five moves missed by Magnus Carlsen between the ages of 16 and 20. In each one, only one idea wins. Solutions at the bottom.

**Cover image:** `docs/blog/lichess/images/carlsen/cover-en.png`

**Alt text:** Chessboard, White to move, Carlsen – Navara, Wijk aan Zee 2007

**Topics:** Tactics · Puzzle · Analysis · Chess Personalities

---

January 2007, Wijk aan Zee. Magnus Carlsen is sixteen and has a winning position against David Navara. All he has to do is push a pawn one square. He pushes the other one, and loses the game eighteen moves later.

Here is that position, and four more like it. Give each diagram two minutes before you scroll down.

## 1. One pawn, one square

![White to move](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-1.png)

**White to move.** Carlsen – Navara, Wijk aan Zee 2007. He played 32.a5.

## 2. Two rooks and a bare king

![Black to move](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-2.png)

**Black to move.** Howell – Carlsen, London 2009. He played 52...Rd7 to meet White's threats.

## 3. Is that pawn really protected?

![White to move](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-3.png)

**White to move.** Carlsen – Karjakin, Wijk aan Zee 2009. He played 35.d5.

## 4. Where does the king go?

![White to move](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-4.png)

**White to move.** Carlsen – Radjabov, Linares 2009. He played 47.Kf3, the move almost anyone would play.

## 5. The hardest one

![Black to move](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/carlsen/position-5.png)

**Black to move.** Aronian – Carlsen, Moscow 2011. He played 35...Rxf6. The winning move is neither a capture nor a check.

---

## Solutions

### 1. 32.c6!

The pawn opens the fifth rank: White's queen suddenly attacks Black's, and the pawn attacks the rook.

- 32...bxc6 33.Qxf5 wins the queen.
- 32...Qxb5 33.axb5 bxc6 34.bxc6 Rxd6 35.Bxd6, and the c-pawn queens.

After 32.a5 a6 the win is gone, and Navara won on move 50.

### 2. 52...Ra2+!

No need to defend: the white king cannot get away.

- 53.Kh3 Rh1+ 54.Kg3 Rxh7 wins a rook.
- 53.Kg3 Rg1+ 54.Kh4 Rh2 mate.
- 53.Kg3 Rg1+ 54.Kf4 Rf2+ 55.Kxe4 Rxg4+, and the knight falls next move.

The game was drawn.

### 3. 35.Qxg6!

The h5 rook is attacked and White threatens mate. Black has a single check, 35...Rxh4+ 36.Kg2, and it leads nowhere: 36...Ng5 37.Bxg5 hxg5 38.Rh1. On 36...Qe7 it is 37.Qg7 mate.

After 35.d5 Ne5 the knight is back in defence and the advantage is gone. Draw.

### 4. 47.Kf1!

Backwards. The king has to reach the d-pawn through e1. (47.Ra7+ first, then Kf1, wins too.)

In the game, 47.Kf3 allowed 47...Nb5! 48.Rb4 Nc3. After 49.Rxb3 d2 the rook has to give itself up for the pawn. Radjabov held the draw.

### 5. 35...Rfg5!!

A quiet rook move that locks the king on h4 and threatens ...Rh5 mate.

- 36.Kh3 Rh5 mate.
- 36.Qxg5 Rxg5 37.Kxg5 c5, and Black's extra pawns decide.
- 36.Bf3, the best defence, also loses after 36...c5.

After 35...Rxf6 36.Qc3 the white queen gives check forever. Draw.

---

## How many did you find?

Tell me in the comments, along with the one that beat you. [YOUR TURN: give your own score here, and the position that surprised you.]

These misses come from a player aged 16 to 20, in tournament play, against strong opposition. An engine sees these moves in a second. A human deep into a long game does not.

## How the positions were chosen

Stockfish went through 968 games Carlsen has not won since 2007, leaving out fast games as far as possible, and kept the moves that dropped an advantage of more than 2.3 pawns to under 0.9. About a dozen were left, all checked at greater length. The five above are the ones where a single idea wins.

What about your own games? They surely contain a few of these. It is one of the reasons I develop **Trait64**, a free and open source program: it fetches your Lichess games, analyses them on your computer and turns your missed chances into exercises. It is on [GitHub](https://github.com/SimzyGit/Trait64), for Windows, macOS, Linux and Android.

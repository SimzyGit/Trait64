**Title:** Where does your king die? 7 questions to ask your own games

**Introduction:** Which square is deadly for your king, how many losses come down to one move, should you play again right after losing: your games already hold the answers. Here is how to read them with Trait64, free and open source.

**Cover image:** `docs/blog/lichess/images/nouveautes/cover-en.png`

**Alt text:** Chessboard whose squares turn red where the king is mated most often

**Topics:** Analysis · Software Development · Lichess · Chess

---

![Number of kings mated on each square](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/nouveautes/roi-mate.png)

I took 7,818 of Magnus Carlsen's games. 276 end in checkmate on the board. Each number says how many kings fell on that square, Carlsen's or his opponent's, always seen from the loser's side.

A third of those mates happen on three squares: g1, h1 and h2. Castling protects the king, then it locks him in.

Where does yours fall? It is one of seven questions **Trait64** can now answer. It fetches your Lichess games and runs them through Stockfish on your own computer, with no account to create.

## 1. Where does your king die?

The **heat maps** show three things, with White and then with Black: the square where your king gets mated, the squares where you make your mistakes, and the ones where you lose your pieces. If h2 glows red, you know what to work on.

## 2. How many of your losses come down to one move?

The report counts the games you lost to a single mistake while the position was still equal or better. It names the cause: a piece left undefended, a tactic allowed, a mate allowed, or a position that slowly fell apart.

It also counts your premature resignations, when the engine still gave you at least a 30% chance.

## 3. How many winning games did you not win?

The program finds those **squandered advantages** and puts you back in the last position that was still winning, against the engine. Finish the job. It is less pleasant than a puzzle, because the position is your own.

## 4. Should you play again right after a loss?

Trait64 compares your score after a loss and after a win. It does the same by hour, by day and by the game's place in the session. Some of us will learn that the fifth blitz of the evening was one too many.

## 5. Where is the hole in your repertoire?

The **blind spots** search goes through your lines starting with what you are most likely to face, based on Lichess games in your rating range. You review what will really happen, and not the 14th branch of a line nobody plays.

## 6. What is the plan in this position?

![Pawn structures in Trait64](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/formations-en.png)

Isolated pawn, Carlsbad, Hedgehog, Stonewall: sixteen **pawn structures** are recognised in your games. For each one you get the plan for both sides, your score, model games, and the option to play it against the engine.

## 7. Where does your time go?

Average time per move in the opening, middlegame and endgame, share of games in time trouble, losses on time, long thinks: all of it by time control.

---

## And now on Android

![Trait64 on a phone](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/nouveautes/telephone-en.png)

The Android app has been rebuilt. It has eight opponents from 800 to 2700, a coach who warns you about blunders if you ask, a 20-minute session, puzzles, a guess-the-rating game and a clock for a real board.

This interface is brand new: if something gets stuck on your phone, let me know.

## What else has arrived since 1.0

- **Databases**: Lichess broadcasts and TWIC in one click, several databases open together, merging that leaves the originals alone.
- **Puzzles**: by theme, by opening, against the clock or for two players.
- **Variants**: Crazyhouse, Atomic, King of the Hill, Three-check.
- **Clubs**: Swiss and round-robin tournaments, simuls, FIDE rating and norm calculator.

## What it does not do

There is no iPhone version. The analysis runs on your machine: allow some time for several hundred games, or schedule it overnight. And a statistic over ten games proves nothing, so wait until you have a hundred or so.

---

Trait64 is free, open source and has no ads, for Windows, macOS, Linux and Android: [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

Which of the seven questions scares you most? [YOUR TURN: give your own answer here, for example the square where your king falls most often.]

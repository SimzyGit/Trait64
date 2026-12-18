**Title:** Analyse all your Lichess games offline, and finally see where you improve

**Intro:** Your hundreds of Lichess games hold the answer to "what should I work on?". Here is how to run all of them through an engine on your own computer, for free, and read the report.

**Cover image:** `docs/screenshots/analysis-en.png`

**Topics:** Analysis · Software Development · Lichess · Tutorial

---

On Lichess you analyse one game at a time. That is perfect for understanding a loss, much less for spotting a trend over six months. The useful questions are about all your games together:

- Do I throw away winning positions?
- Do I collapse when the clock runs low?
- Are my endgames worse than my openings?

To answer them, you need every game run through an engine and turned into numbers. That is what **Trait64** does. It is the free, open-source program introduced in the [previous post](https://github.com/SimzyGit/Trait64), and all the computing happens on your own computer, with Stockfish.

## 1. Fetch your games, no password

In **File → Lichess and Chess.com accounts…**, type your username, then **Add and sync**. No password: Trait64 reads your public games. Later syncs only fetch **new** games.

Also play on Chess.com? Add that account to the same **profile**: both histories are merged, together with your FIDE card if you have one.

## 2. Review the whole batch

From the accounts screen, start the **review**: every game joins an analysis queue that runs in the background.

- Expect about sixty positions per game, so a large batch takes a few hours.
- The queue can be paused and **resumes after an interruption**, without recomputing anything already done.
- You can keep working meanwhile: the interface uses only 1.5 % of one CPU core.

## 3. Read your skill report

Open **File → Your skills…**. Here is what you get:

- **accuracy per phase**: opening, middlegame, endgame. This is often the first surprise: you think you lose in the opening, and you lose in the endgame;
- **mistakes per hundred moves**: inaccuracies, mistakes, blunders;
- **areas of play**:
  - *conversion*: games won out of those where you had a winning position;
  - *defence*: games saved after you were lost;
  - *punishing*: opponent mistakes you actually made pay;
  - *time management*: your mistakes with less than 10 % of the clock left, compared with the rest of the game. It is read from the `[%clk]` clocks Lichess records;
- **estimated strength**: the rating of the players in your library who are as accurate as you, with its error margin;
- **month by month**: to see whether the work pays off;
- a one-line summary: "Strength: … To work on: …".

You are compared **with yourself**, at equal engine settings. There is no made-up average and no magic score.

## 4. Turn your mistakes into exercises

A report only helps if you train afterwards. In Trait64:

- **your blunders become puzzles**: the position just before the mistake, to solve;
- an opening mistake can become a **spaced-repetition card**, which comes back until the right move sticks;
- every mistake in the review is **explained**: the reply that punishes your move, the material lost, the tactical motif (fork, pin…).

## 5. And in the game itself

Open any analysed game:

- a **coloured dot** marks each move in the notation: green for a good move, red for a blunder;
- the **evaluation graph** shows the turning points;
- a short **story** says who left the opening better and which moves turned the result.

## Why offline?

Because your games are yours. They stay in a database on your disk, backed up automatically and exportable to PGN at any time. There is no Trait64 account, and no data goes anywhere else. Once your games are fetched, everything works without a connection, on a train or at a tournament.

## Try it

- Linux: `curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash`
- Windows and macOS: [releases page](https://github.com/SimzyGit/Trait64/releases)
- Engine: `sudo apt install stockfish`, or **Library → Downloads → Engines** inside the program.

Next post: **preparing your openings, and checking you actually play them.**

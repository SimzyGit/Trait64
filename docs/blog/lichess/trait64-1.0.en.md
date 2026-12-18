**Title:** Trait64 1.0: a free, open-source ChessBase built for Lichess players

**Intro:** Game databases, Stockfish analysis of all your Lichess games, a repertoire checked against how you really play, and a coach mode for clubs. Open source like Lichess, no account, no subscription, on Linux, Windows and macOS.

**Cover image:** `docs/blog/lichess/images/cover-en.png`

**Topics:** Software Development · Analysis · Opening · Lichess

---

## Why another chess program?

Lichess taught me that a chess tool can be excellent, free and open source. I was missing the same thing for desktop work: a real game database, like ChessBase, kept on my own machine, usable offline, with no account and no subscription.

The existing free programs are solid but ageing (Scid) or focused on analysis (En Croissant). ChessBase is paid and Windows-only. So I wrote **Trait64**: open source (AGPL, like Lichess), free, no ads, no telemetry, on **Linux, Windows and macOS**. Here is version 1.0, in a single post.


## 1. A real game database

![A real game database](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/base-en.png)

Trait64 imports PGN files of hundreds of thousands of games, and resumes an interrupted import where it stopped. It also opens **ChessBase** databases (`.cbh`, ChessBase 18 `.2cbh`, `.cbv` archives) and **SCID** ones (`.si4`, `.si5`): years of work are not lost.

Then you search:

- by player, opening, rating, date, result;
- by **exact position** or **pawn structure**;
- by piece manoeuvre (`Nf3-d2-f1`), endgame reached or theme (isolated pawn, hanging pawns, Carlsbad…);
- and even with CQL.

No database at hand? **42 collections** download in one click: world champions from Steinitz to Gukesh, the great women champions, historic matches.

## 2. All your Lichess games, analysed offline

![Your Lichess games, analysed](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/analyse-en.png)

On Lichess you analyse one game at a time. Great for understanding a loss, less so for spotting a six-month trend: do I throw away winning positions? Do I collapse on the clock? Are my endgames worse than my openings?

1. **File → Lichess and Chess.com accounts…**: type your username, no password. Later syncs only fetch new games. A Chess.com account and your FIDE profile can join the same profile.
2. Start the **review**: games go into a background Stockfish queue that resumes after an interruption. The interface stays smooth (1.5% of one core).
3. Open **File → Your skills…**:
   - accuracy **by phase** (opening, middlegame, endgame);
   - mistakes per hundred moves;
   - **conversion** (winning positions won), **defence** (lost positions saved), **punishing** opponent errors;
   - **time management**, read from Lichess `[%clk]` clocks;
   - estimated strength with its margin of error, month-by-month progress, and a summary: "Strength: … To work on: …".

Every blunder is **explained** from real move sequences (the punishing reply, the material lost, the motif: fork, pin…), then **becomes a puzzle** or a spaced-repetition card. Inside a game, a coloured dot marks each move and a short story tells who left the opening better.

## 3. Your repertoire against your own games

![Your repertoire against your games](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/repertoire-en.png)

You spend hours on a line, then play something else on move eight without noticing. Because your repertoire and your games live in the same place, Trait64 shows **where you leave your preparation**: on which move, in how many games, with what result, and what was planned instead. I haven't found this in ChessBase, Scid or En Croissant.

- A repertoire is a **study**: written on the board, imported from a PGN (an exported Lichess study) or from a whole En Croissant folder. Transpositions are recognised.
- **Estimated coverage**, **replies to prepare** ranked by frequency, and a **Prepare the biggest gap** button.
- Every position becomes a **spaced-repetition card**.
- The **opening tree** draws its statistics from your database, split **by player strength**; the **Lichess** tab shows what is played online and by masters, with cloud analysis.

**Prepare a player…** takes a name, a username or a FIDE ID, downloads their games, shows their repertoire and weak spots, and checks it against yours ("move 7: Bc4 instead of Be2"). Everything exports to PDF.


## 4. Coach mode, for clubs and teachers

![Coach mode](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/blog/lichess/images/entraineur-en.png)

Students learn by **searching** for the move and understanding their mistake. ChessBase has its "training questions"; free software had nothing similar.

On `1.e4 e5 2.Nf3`, go to **2.Nf3**, then **Training → Write the question…**:

- the question: "Develop a piece while gaining time.";
- two hints revealed one by one, the points at stake, a success comment;
- for every other variation: **accepted** with its own points (`2.d4`), or **rejected** with an explanation (`2.Qh5`: "Premature: the queen comes out too early").

The student plays **2.Qh5**? Trait64 replies "Premature: the queen comes out too early. Refutation: Nc6." Each wrong try and each hint costs a point, and the final score appears at the end.

With **Game → Export this study → Standalone HTML page**, the exercise becomes **a single file** that opens in any browser, even on a phone and offline, in your interface language. Questions use the **ChessBase format** (`[%tqu …]`): they travel between both programs.

## 5. And everything else

- **Lichess everywhere**: puzzles from Lichess's open database, 7-piece tablebases, broadcasts, a game link pasted like a PGN. Nothing is sent to Lichess until you open those panels.
- **Training**: rated puzzles, Woodpecker method, Stoyko exercise.
- **Play** against the engine at a chosen rating, or against a "human" opponent who errs according to their level.
- **Your data stays yours**: a SQLite database in your home folder, backed up automatically, exportable to PGN at any time.

## Compared with the others

| | Trait64 | ChessBase 18 | Scid vs. PC | En Croissant |
| --- | :---: | :---: | :---: | :---: |
| Free and open source | ✅ | ❌ | ✅ | ✅ |
| Linux, Windows, macOS | ✅ | Windows | ✅ | ✅ |
| Reads ChessBase databases | ✅ | ✅ | ❌ | ❌ |
| Reads SCID databases | ✅ | ❌ | ✅ | ❌ |
| Repertoire vs. games gap | ✅ | ❌ | ❌ | ❌ |
| Training questions | ✅ | ✅ | ❌ | ❌ |

ChessBase remains richer for professional research; Trait64 aims to be the free tool that covers the essentials.

## Try it

- **Linux**, one command:
  ```
  curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash
  ```
- **Windows and macOS**: [the releases page](https://github.com/SimzyGit/Trait64/releases).
- Code, documentation and bug tracker: [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

Interface in English, French and Spanish. Feedback, good or bad, is precious: leave a comment here or open an issue on GitHub.

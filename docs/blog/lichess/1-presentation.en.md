**Title:** Trait64 1.0: a free, open-source ChessBase built with Lichess players in mind

**Intro:** After months of work, Trait64 reaches version 1.0: game databases, Stockfish analysis, preparation and training on Linux, Windows and macOS. Open source like Lichess, no account, no subscription.

**Cover image:** `docs/social-preview.png`

**Topics:** Software Development · Analysis · Chess engine · Lichess

---

## Why another chess program?

Lichess taught me that a chess tool can be excellent, free and open source. What I was missing was the same thing for desktop work: a real game database, like ChessBase, that lives on my own computer, opens without a connection, and asks for neither an account nor a subscription.

The existing free programs are solid but ageing (Scid), or focused on analysis (En Croissant). ChessBase costs money and only runs on Windows. So I wrote **Trait64**. It is free and open source (AGPL, the same licence as Lichess), with no ads and no telemetry, and it runs on **Linux, Windows and macOS**.

![Trait64: board, notation, Stockfish and opening tree](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/analysis-en.png)

## A real game database

Trait64 imports PGN files with hundreds of thousands of games, and resumes where it stopped if the import is interrupted. It also opens **ChessBase** databases directly (`.cbh`, ChessBase 18 `.2cbh`, `.cbv` archives), as well as **SCID** (`.si4`, `.si5`). Years of work in those formats come with you.

Then you search:

- by player, opening, rating, date, result;
- by **exact position** or **pawn structure**;
- by piece manoeuvre (`Nf3-d2-f1`), endgame reached, or theme (isolated pawn, hanging pawns, Carlsbad…);
- even with CQL queries.

No database at hand? **42 collections** download in one click: the world champions from Steinitz to Gukesh, the great women champions, historic matches.

![The library: 7,878 games](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/library-en.png)

## Analysis that explains

Plug in Stockfish or any UCI engine to get multiple lines, win/draw/loss odds and arrows on the board. The **game review** runs the engine through the game in both directions, then gives you:

- your accuracy for the whole game and for each phase (opening, middlegame, endgame);
- blunders and inaccuracies, **explained** from real move sequences, with no made-up prose;
- the tactical motifs it recognises: forks, pins, skewers…;
- a short story of the game: who left the opening better, and which moves turned the result.

## Lichess at the heart of it

Trait64 is designed for people who play on Lichess:

- **your Lichess games** (and Chess.com ones) sync with just your username, no password; each sync only fetches new games;
- a **Lichess** tab in the analysis shows what is played in the position, on Lichess or among masters;
- Lichess **cloud analysis** and **7-piece tablebases** are one click away;
- the **puzzles** come from Lichess's open puzzle database;
- Lichess **broadcasts** can be followed inside the program;
- a **Lichess game link** pastes straight in, like a PGN.

Nothing is sent to Lichess until you open those panels.

## Preparation and training

- **Repertoires**: Trait64 compares your repertoire with your own games and tells you at which move you leave it, and what that costs you. I have not found this in any other program.
- **Prepare against an opponent**: their repertoire, drawn from your library and their online games.
- **Training**: rated puzzles, puzzles built from **your own blunders**, spaced-repetition cards, the Woodpecker method, the Stoyko exercise.
- **Coach mode**: turn a study into an exercise with a question, hints and points. It gets its own post in this series.
- **Play**: against the engine at a chosen rating, or against a "human" opponent that makes mistakes according to its level and can even imitate a player from your library.

![Opening explorer on your own database](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/openings-en.png)

## Your data stays yours

Everything is stored in a SQLite database in your home folder, with automatic backups, and everything exports to PGN. If Trait64 ever stops suiting you, your games remain readable everywhere.

## How it compares

| | Trait64 | ChessBase 18 | Scid vs. PC | En Croissant |
| --- | :---: | :---: | :---: | :---: |
| Free and open source | ✅ | ❌ | ✅ | ✅ |
| Linux, Windows, macOS | ✅ | Windows | ✅ | ✅ |
| Reads ChessBase databases | ✅ | ✅ | ❌ | ❌ |
| Reads SCID databases | ✅ | ❌ | ✅ | ❌ |
| Gap between repertoire and games | ✅ | ❌ | ❌ | ❌ |
| Training questions in studies | ✅ | ✅ | ❌ | ❌ |

ChessBase remains richer for professional search and data; Trait64 aims to be the free tool that covers the essentials.

## Try it

- **Linux**, one command:
  ```
  curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash
  ```
- **Windows and macOS**: [the releases page](https://github.com/SimzyGit/Trait64/releases).
- Source code, documentation and bug tracker: [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

The interface is in English, French and Spanish. Feedback, good or bad, is precious: leave a comment here or open an issue on GitHub.

Next post: **analysing your Lichess games offline and tracking your progress.**

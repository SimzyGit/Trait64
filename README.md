<div align="center">

<img src="assets/trait64.svg" alt="" width="104" height="104">

# Trait64

**Your games, your analysis, your progress — on your own machine.**

Free chess software for Linux, Windows, macOS and Android, in the spirit of ChessBase and SCID:<br>
game databases, Stockfish analysis, opening preparation and training.<br>
No account, no cloud, no ads, no telemetry.

[![Version](https://img.shields.io/github/v/release/SimzyGit/Trait64?include_prereleases&label=version)](https://github.com/SimzyGit/Trait64/releases)
[![Downloads](https://img.shields.io/github/downloads/SimzyGit/Trait64/total?label=downloads)](https://github.com/SimzyGit/Trait64/releases)
[![License: AGPL-3.0-or-later](https://img.shields.io/badge/license-AGPL--3.0--or--later-blue.svg)](LICENSE)
![Linux · Windows · macOS · Android](https://img.shields.io/badge/platforms-Linux%20%C2%B7%20Windows%20%C2%B7%20macOS%20%C2%B7%20Android-2f66ad.svg)
[![Continuous integration](https://github.com/SimzyGit/Trait64/actions/workflows/linux.yml/badge.svg?event=workflow_dispatch)](https://github.com/SimzyGit/Trait64/actions/workflows/linux.yml)

[**Download**](#download) · [Screenshots](#screenshots) · [Comparison](#how-trait64-compares) · [Features](#what-trait64-does) · [FAQ](#faq)

**English** · [Français](README.fr.md)

</div>

![Trait64 at work: a game from the library, replayed with Stockfish and the opening tree](docs/screenshots/tour-en.gif)

<p align="center"><sub>Leko – Carlsen, Tata Steel 2013, analysed by Stockfish; the tree draws its statistics from the 7,819 games in the library.</sub></p>

## At a glance

|  |  |
| --- | --- |
| 🗂️ **A real game database** | PGN import of hundreds of thousands of games, resumable if interrupted; sorting over a million games takes a fraction of a second. Reads **ChessBase** databases directly (`.cbh`, ChessBase 18 `.2cbh`, `.cbv` and `.cbz` archives) and **SCID** (`.si3`, `.si4`, `.si5`), and writes both. Broadcast tournaments, TWIC and the Lichess elite database download in one click. |
| 🔍 **Professional search** | Player, opening, rating, date, exact position, pawn structure, piece manoeuvre, endgame reached, CQL queries. |
| 📈 **Analysis that explains** | Stockfish or any UCI engine, multiple lines, win/draw/loss odds. The game review gives your accuracy per phase and explains every mistake. |
| 🧠 **What a human would play** | **Maia-3** is built in and works offline: it predicts the move of a real player rated 600 to 2600. Play against it, or see beside Stockfish what players of your level choose, how hard the position is and who usually wins it. |
| 🎯 **Your preparation, checked** | Your repertoires and your games live in the same place: Trait64 shows where you leave your preparation, and what it costs you. Before a game, a one-page sheet sums up your opponent and your plan, down to the pawn structures to aim for against them. |
| 📊 **Your games, understood** | Statistics by period, time control, colour and opponent strength, your worst openings with a button to work on them, how your games end, and a world map of your opponents. |
| 🏋️ **Training that follows you** | A 20-minute session ready every day, sixteen pawn structures to choose from, visualisation, converting an advantage. Your Lichess and Chess.com games are reviewed, and your own mistakes come back just before you forget them, until you master them. Ten thousand puzzles included. |
| 📚 **Your books beside the board** | Your folder of PDFs and EPUBs, browsed like your studies: click a diagram to set it up, click the moves to play them, highlight and take notes without touching the file. Plus 50 games annotated by Capablanca and Tarrasch and 36 endgames to play. |
| 🧑‍🏫 **A coach mode** | Turn a study into an exercise: a question, hints, points, explained mistakes. Export it as a web page for your students. |
| 📱 **In your pocket too** | The Android app has its own interface: play, analyse, review, open a PGN a friend sent you. A guided tour at first launch, tablets and landscape included. |
| 🤝 **Together** | The same study on your screen and a friend’s, a student’s or your coach’s, over the Internet, with no account and end-to-end encryption. |
| ♞ **Play on Lichess** | Find an opponent or challenge a friend with your own account, without leaving Trait64. The engine stays off during the game, which then opens in the analysis. |
| 🎲 **Room for fun** | Eight opponents from beginner to master with a coach that warns about blunders, typical mates, “which opening?”, “guess the Elo”, board challenges and a game of the day. A children’s mode reads the lessons aloud. |
| 🔒 **Your data stays with you** | A SQLite database in your home folder, automatic backups, PGN in and out. Nothing goes online unless you ask. |

## Screenshots

### Pick your look

Three ready-made looks, a light and a dark theme, or your own arrangement of bars and panels. Switch whenever you like in the settings: your games stay as they are.

<table>
<tr>
<td width="50%"><img src="docs/screenshots/analysis-en.png" alt="Trait64 look"><br><b>Trait64</b> — foldable sidebar, and at the top the commands of the open page.</td>
<td width="50%"><img src="docs/screenshots/croissant-en.png" alt="En Croissant look"><br><b>En Croissant</b> — sidebar on the left and a classic menu bar.</td>
</tr>
<tr>
<td width="50%"><img src="docs/screenshots/chessbase-en.png" alt="ChessBase look"><br><b>ChessBase</b> — a ribbon of commands and windows in tabs.</td>
<td width="50%"><img src="docs/screenshots/analysis-dark-en.png" alt="Dark theme"><br><b>Dark theme</b> — with any of the three, for long evenings of analysis.</td>
</tr>
</table>

### Page by page

<table>
<tr>
<td width="50%"><img src="docs/screenshots/humans-en.png" alt="Humans"><br><b>Humans</b> — what players of your level would play here, next to the engine.</td>
<td width="50%"><img src="docs/screenshots/statistics-en.png" alt="Your statistics"><br><b>Your statistics</b> — rating by time control, filters, openings to work on.</td>
</tr>
<tr>
<td width="50%"><img src="docs/screenshots/library-en.png" alt="Game library"><br><b>Library</b> — 7,819 games, sorted and filtered instantly.</td>
<td width="50%"><img src="docs/screenshots/openings-en.png" alt="Opening explorer"><br><b>Openings</b> — every continuation played in your database, with its score.</td>
</tr>
<tr>
<td><img src="docs/screenshots/charts-en.png" alt="Library charts"><br><b>Statistics</b> — results, years and strength of the selection.</td>
<td><img src="docs/screenshots/players-en.png" alt="Players in the library"><br><b>Players</b> — a card per player: scores, openings, opponents.</td>
</tr>
<tr>
<td><img src="docs/screenshots/appearance-en.png" alt="Appearance"><br><b>Appearance</b> — piece sets, some twenty boards, your own SVG pieces.</td>
<td><img src="docs/screenshots/palette-en.png" alt="Command palette"><br><b>Ctrl K</b> — every command from the keyboard.</td>
</tr>
<tr>
<td><img src="docs/screenshots/formations-en.png" alt="Pawn structures"><br><b>Pawn structures</b> — plans, model games, and you play with it or against it.</td>
<td><img src="docs/screenshots/performances-en.png" alt="FIDE performance"><br><b>FIDE performance</b> — by period, tournament and colour, with its margin of error.</td>
</tr>
</table>

### On the phone

<table>
<tr>
<td width="25%"><img src="docs/screenshots/phone-home-en.png" alt="Home"><br><b>Home</b></td>
<td width="25%"><img src="docs/screenshots/phone-play-en.png" alt="Play"><br><b>Play</b></td>
<td width="25%"><img src="docs/screenshots/phone-board-en.png" alt="Board"><br><b>Board</b></td>
<td width="25%"><img src="docs/screenshots/phone-train-en.png" alt="Train"><br><b>Train</b></td>
</tr>
</table>

## How Trait64 compares

|  | **Trait64** | ChessBase 18 | Scid vs. PC | En Croissant | Lichess (website) |
| --- | :---: | :---: | :---: | :---: | :---: |
| Free and open source | ✅ AGPL | ❌ paid | ✅ | ✅ | ✅ |
| Linux · Windows · macOS | ✅ ✅ ✅ | ❌ ✅ ❌ | ✅ ✅ ✅ | ✅ ✅ ✅ | browser |
| Works offline, without an account | ✅ | ✅ | ✅ | ✅ | ❌ |
| Reads ChessBase databases (`.cbh`, `.2cbh`, `.cbv`) | ✅ | ✅ | ❌ | ❌ | ❌ |
| Reads SCID databases (`.si3`, `.si4`, `.si5`) | ✅ | ❌ | ✅ | ❌ | ❌ |
| Writes both formats back | ✅ `.cbh` · `.si4` | ◐ its own | ◐ its own | ❌ | ❌ |
| Search by position, structure, manoeuvre | ✅ | ✅ | ✅ | ◐ | ◐ |
| Local UCI engines, multiple lines | ✅ | ✅ | ✅ | ✅ | ◐ in the browser |
| Game review with accuracy per phase | ✅ | ✅ | ◐ | ✅ | ✅ |
| Gap between your repertoire and your games | ✅ | ❌ | ❌ | ❌ | ❌ |
| Lichess and Chess.com sync | ✅ | ✅ | ◐ | ✅ | ◐ Lichess only |
| Training questions in studies | ✅ | ✅ | ❌ | ❌ | ◐ |
| Puzzles and spaced repetition | ✅ | ✅ | ◐ | ✅ | ✅ |
| Engine tournaments (Elo, LOS) | ✅ | ✅ | ✅ | ❌ | ❌ |

✅ yes · ◐ partly or differently · ❌ no. ChessBase remains richer for professional search and its data ecosystem; Scid vs. PC has years of specialised tools behind it. The details, with sources and some twenty other tools, are in the [full comparison](docs/COMPARISON.md) (French). Coming from ChessBase? Read [Trait64 or ChessBase?](docs/TRAIT64-OR-CHESSBASE.md)

## Download

**Linux** — one command, no compiling, no password:

```bash
curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash
```

It fetches the latest release, verifies its SHA-256 checksum and adds Trait64 to your applications menu. Later updates happen inside the app (**Help → Updates**). To uninstall, append `-s -- --uninstall` to the same command.

Or from the [releases page](https://github.com/SimzyGit/Trait64/releases):

| Your system | File | Install |
| --- | --- | --- |
| Windows 10 or 11 (64-bit) | `Trait64-…-windows-x86_64.zip` | unzip, run `trait64.exe` |
| Windows 11 (ARM) | `Trait64-…-windows-arm64.zip` | unzip, run `trait64.exe` |
| macOS (Apple silicon) | `Trait64-…-macos-arm64.dmg` | open the image, drag to Applications |
| macOS (Intel) | `Trait64-…-macos-x86_64.dmg` | open the image, drag to Applications |
| Debian 12 · 13 | `trait64_…_debianXX_amd64.deb` | `sudo apt install ./file.deb` |
| Android (64-bit) | `Trait64-…-android-arm64.apk` | open the file, allow the installation |
| Other 64-bit Linux | `Trait64-…-linux-x86_64.AppImage` | make executable, then open |
| Linux ARM (64-bit Raspberry Pi…) | `Trait64-…-linux-aarch64.AppImage` or `trait64_…_arm64.deb` | as above |

With a package manager:

| | |
| --- | --- |
| Homebrew (macOS) | `brew tap simzygit/trait64 https://github.com/SimzyGit/Trait64` then `brew install --cask trait64` |
| AUR (Arch, Manjaro) · winget (Windows) | recipes ready in [`packaging`](packaging), not submitted yet |

Updates are signed and verified by the app. The packages carry no Microsoft or Apple certificate, though: on first launch, Windows (SmartScreen) and macOS (Gatekeeper) ask for confirmation. On macOS, right-click → **Open**.

<details>
<summary><b>Which Linux distributions?</b></summary>

The AppImage needs glibc 2.36: this is measured, and re-run on each distribution below for every release ([the test](.github/workflows/distributions.yml)).

| Works | Too old for the AppImage |
| --- | --- |
| Debian 12 and 13 · Ubuntu 24.04 and later · Linux Mint 22 · Fedora · Arch · Manjaro · openSUSE Leap 15.6 and Tumbleweed | Ubuntu 22.04 · Linux Mint 21 · Debian 11 · RHEL, Rocky and Alma 9 |

On a system that is too old, or missing a graphics library, the AppImage says so plainly and names the package to install instead of failing silently. You can still [build from source](docs/BUILDING.md).

Install the Debian package from a terminal: double-clicking leads nowhere, as Debian no longer ships a graphical `.deb` installer by default.
</details>

**Then, an engine.** Maia-3, which plays like a human, is included; for the strongest analysis, add an engine of your choice. Install Stockfish from your distribution (`sudo apt install stockfish`), or get Stockfish, Arasan or PlentyChess from **Engine → Download an engine**.

## Getting started

1. On the home page, click **Examples**, then open a game in the **Library** — or download one of the 42 collections (world championships, great players) from **Databases → To download**.
2. Step through the moves with ← and →. Play another move to create a variation.
3. Install an engine, then **Analyze** for the position, or **Review** for the whole game.
4. Add your accounts with **File → Lichess and Chess.com accounts**, sync, then review the imported batch.
5. Open **File → Your skills** to see where you stand.

## What Trait64 does

<details>
<summary><b>Databases and search</b></summary>

- **Library** — resumable PGN import, direct reading of ChessBase databases (`.cbh`, ChessBase 18 `.2cbh`, `.cbv` and `.cbz` archives) and SCID 4 and 5 (`.si4`, `.si5`), player cards, collections, folders, bookmarks, trash, automatic backups. Several databases open together, or merge without touching the originals.
- **Search** — player, opening, rating, date, result, exact position, pawn structure, pieces on squares, piece manoeuvre (`Nf3-d2-f1`), endgame reached, strategic keys (isolated pawn, hanging pawns, Carlsbad…), CQL queries; similar positions and plans for a structure.
- **Large databases** — broadcast opens and tournaments, TWIC, the Lichess elite database: recent months, one year or everything, then only what is missing.
- **Online accounts** — Lichess and Chess.com, no password; each sync only fetches new games.
- **Player profiles** — one profile gathers your accounts and your FIDE card, whose ratings are read from the federation’s official lists. Your over-the-board games join them: a copied scoresheet (English or French notation) or a PGN file, for you or for an opponent you are preparing. The tournament log works out score, performance and estimated rating change.
- **FIDE performance** — by period, tournament and colour, with its margin of error; rating and norm calculator.
- **Scoresheet from a photo** — copy the moves next to the picture; illegible ones are worked out from what follows.
</details>

<details>
<summary><b>Analysis</b></summary>

- **Engines** — Stockfish or any UCI engine, multiple lines with win/draw/loss odds, side-by-side engine comparison, resumable background analysis queue, Lichess cloud evaluation on request.
- **Humans** — Maia-3 tells which moves players of a given rating choose, whether the position is hard or full of traps, and from what level the good move is usually found.
- **Game review** — the engine goes through the game forwards then backwards; evaluation graph, accuracy per phase, blunders and inaccuracies explained, tactical motifs recognised, a story of the game, PGN annotation, and a coloured dot per move in the notation.
- **Piece routes** — the way each piece takes in the engine line, drawn on the board.
- **My analysis first** — write down your doubts, the engine only answers at the end. **X-ray** of the position: weak squares, open files, pressure on the kings.
- **Review a whole database** — after a sync or an import, one button reviews the whole batch, without redoing what has already been seen.
- **Statistics** — your games from every account, filtered by period, time control, colour, opponent strength, ending or account; worst openings compared with what the ratings promised, opponents by country, and the tree of your own games inside the analysis.
- **Dashboard** — accuracy, mistakes per hundred moves, tactical success, month-by-month progress: you are compared with yourself, not with a made-up average.
</details>

<details>
<summary><b>Openings and preparation</b></summary>

- **Opening tree** of your database, odds and endgame trends, Lichess cloud analysis, automatic ECO classification, position report (moves played, score, breakdown by player strength, model games), Polyglot, ChessBase (`.ctg`), Arena (`.abk`) and Shredder (`.bkt`) books, and the chessdb.cn move database.
- **Repertoires** with transpositions and novelty detection, import of a folder from En Croissant or Pawn Appétit, and comparison with your games: at which move you leave your preparation, and what was planned instead. Blind spots and traps are measured at your level.
- **Novelties of the week** in your lines, from strong players, and **followed players** whose new games are announced.
- **Prepare against an opponent** — their repertoire drawn from your library and their online games, then a **pre-game sheet** to print: their lines, your planned answer, your reminders.
</details>

<details>
<summary><b>Studies and training</b></summary>

- **Studies** — notation with section titles, diagrams, the game as a GIF or a vertical video, tags, a PDF reader with highlights, notes and pen, books (EPUB, HTML, PDF) turned into studies.
- **Coach mode** — *Write the question…* on a move: a prompt, two hints, points at stake, other accepted answers. The student sees the question, each missed try or hint costs a point, and a wrong move is explained by the study’s variation and its refutation. Questions are written in ChessBase format and export to an interactive HTML page.
- **Training** — rated puzzles by theme or opening (ten thousand included, the full Lichess database to download, your own mistakes, mates taken from your library), spaced-repetition cards, puzzle rush, mental calculation (visualisation, find the plan, judge a position, tactic or quiet move, find the threat, blunder or good move?), **pawn structures of your choice**, an advantage to convert or a draw to hold against the engine, pawn mini-games, a *20-minute session* ready every day, theoretical endgames, repertoire review, Stoyko exercise, Woodpecker method.
- **Play** — against eight named opponents from beginner to master or at a chosen rating, with a coach and hints, against one that tires or weakens when you play well, or against a human-like opponent: Maia-3 from 600 to 2600, or one that imitates a player from your library; *Hand and brain*, *Human or machine?*, and openings or endgames rehearsed against replies of your level; a league of invented rivals with its own ratings; two players with a clock; variants (Crazyhouse, King of the Hill, Three-check, Atomic); engine tournaments with Elo, error margin and LOS; club tournaments (Swiss or round robin) with their web page; simultaneous exhibitions; board overlay for OBS.
- **Beyond the screen** — DGT, Chessnut and Millennium electronic boards (written from their public protocols, not yet tried on a real board), ICCF correspondence games, extensions you write yourself.
</details>

<details>
<summary><b>Comfort</b></summary>

- Sidebar and a single line of commands, classic menus, or your own arrangement; resizable board; list or inline notation; thirteen sound sets (and your own MP3s); light or dark theme; adjustable interface size; English, French, Spanish, German, Italian, Portuguese, Dutch, Russian, Ukrainian, Polish, Czech, Turkish, Greek, Uzbek and Chinese; **Ctrl K** for the command palette.
- **Sync between devices** through a folder, a WebDAV server (Nextcloud…) or FTP, always encrypted with your passphrase.
- **Portable version**: the app and your databases on a USB stick.
- Starts in about half a second; the interface uses only 1.5 % of a core while the engine is thinking.
</details>

Every feature, shortcut and limit: [docs/FEATURES.md](docs/FEATURES.md) (French).

## FAQ

<details>
<summary><b>Do my ChessBase databases open?</b></summary>

Yes: open the `.cbh`, `.2cbh`, `.cbv` or `.cbz` file, whose password is asked for (or drop it on the window). The sibling files (`.cbg`, `.cba`, …) must stay next to it. Trait64 reads them without changing them and copies the games into its own library.
</details>

<details>
<summary><b>Do I need an Internet connection?</b></summary>

No. Only the features that are online by nature need it: syncing your accounts, downloading a collection or an engine, the Lichess tab of the analysis. They only connect when you open them.
</details>

<details>
<summary><b>Where is my data? Can I take it with me?</b></summary>

In a SQLite database in your home folder, backed up automatically. Everything exports to PGN: if Trait64 no longer suits you one day, your games remain readable everywhere.
</details>

<details>
<summary><b>Trait64 does not start, what can I do?</b></summary>

A window says what is wrong (full disk, unreadable library, already running) and offers a way out. After a crash at startup, open it again: it then does without the graphics card. If that does not help, attach `journal.txt` from the data folder (on Linux, `~/.local/share/Trait64/Trait64/`) to an [issue](https://github.com/SimzyGit/Trait64/issues/new/choose).
</details>

<details>
<summary><b>Why does an import take time?</b></summary>

Trait64 does more than copy the games: it files every position, so that the opening tree and searches answer at once afterwards. This is done once and for all. You can pause the import, or postpone the arranging step that ends it.
</details>

<details>
<summary><b>Is it really free?</b></summary>

Yes, and open source: the code is under the AGPL v3 licence. No paid edition, no subscription, no ads.
</details>

<details>
<summary><b>What state is the project in?</b></summary>

Trait64 has been **stable since version 1.0**: formats are frozen and updates carry your existing libraries forward. See the [release notes](docs/RELEASE-NOTES.md), the [project status](docs/PROJECT-STATUS.md) and the [roadmap](docs/ROADMAP.md) (French).
</details>

## Documentation

| | |
| --- | --- |
| [Features in detail](docs/FEATURES.md) | everything Trait64 does, shortcuts, data and limits |
| [Install and build](docs/BUILDING.md) | packages, AppImage, building from source |
| [Full comparison](docs/COMPARISON.md) | Trait64 against ChessBase, Scid, En Croissant, Fritz, HIARCS, Lichess, Chess.com and some fifteen other tools |
| [Engines and databases](docs/ENGINES-DATABASES.md) · [Updates](docs/UPDATES.md) | verified catalogue and update channels |
| [All documentation](docs/README.md) (in French) | guides, project status and working notes |
| [Architecture](docs/ARCHITECTURE.md) · [Tests](docs/TESTING.md) · [Performance](docs/PERFORMANCE.md) | for code contributors |

## Contributing

Bug reports, ideas and contributions are welcome: read [CONTRIBUTING.md](CONTRIBUTING.md), then open an [issue](https://github.com/SimzyGit/Trait64/issues/new/choose). Report security issues privately ([SECURITY.md](SECURITY.md)). If Trait64 is useful to you, a ⭐ on the repository helps other players find it.

## Licence and components

Trait64 code: **GNU AGPL v3 or later** — [LICENSE](LICENSE), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). The name and visual identity are separate from the code licence; see [TRADEMARKS.md](TRADEMARKS.md).

Trait64 reuses `chess-library`, Fathom, CityHash and Nayuki’s QR code generator under MIT, and links Qt dynamically. UCI engines remain separate programs: the catalogue downloads verified releases of Stockfish, Arasan and PlentyChess; none is built into the binary. The one exception is the Maia-3 network, from the University of Toronto’s CSSLab (AGPL-3.0), which Trait64 runs itself. PGN collections come from their original sources. An engine you choose runs with your permissions: only run executables you trust.

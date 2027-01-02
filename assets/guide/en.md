## Getting started

Trait64 works on your device: your games, studies and analyses stay with you, with no account or connection required.

1. **Open a game.** From the home page, *Examples* loads a few games; *File → Import games* (Ctrl+O) reads a PGN file or pasted text. A Lichess game or study link can be pasted in the same place.
2. **Install an engine.** An installed Stockfish is found automatically. Otherwise, *Engine → Download an engine* installs a verified one, and the *Detect* button in the settings searches again.
3. **Analyse.** On the *Analysis* page, *Analyze* starts the engine on the position shown; *Review* goes through the whole game.

Three layouts, to choose in *Settings → Interface*:

- **ChessBase** (default): a command ribbon at the top (File, Home, Database, Game, Engine, Training, View, Help), tabbed windows below it — Databases, Games, Analysis… — and the databases window at startup. Double-click a ribbon tab or press *Ctrl+F1* to fold it.
- **En Croissant**: a page bar on the left, the menu bar, the home page at startup.
- **Custom**: you choose the ribbon, menu bar, sidebar, tabs and start page; *Save profile* also keeps the panel layout and theme, under a name. Several profiles can be kept and switched.

*Ctrl+K* opens the command palette, which finds any action by name.

## Installing and setting up

### How do I install it on Windows?
<!-- pc smartscreen antivirus zip exe default unknown publisher blocked setup -->
1. On the releases page, take `Trait64-…-windows-x86_64.zip`.
2. Right-click the file, *Extract All…*, into a folder of your own such as `Documents\Trait64`. Avoid `Program Files`, where updates cannot write.
3. Open `trait64.exe`. If Windows says “Windows protected your PC”, click *More info*, then *Run anyway*: the program has no paid Microsoft certificate.
4. To keep it at hand, right-click its taskbar icon and choose *Pin*.

### How do I install it on a Mac?
<!-- macos apple gatekeeper dmg intel m1 m2 m3 unverified developer blocked homebrew -->
1. *Apple menu → About This Mac*: an *Apple M…* chip needs the `macos-arm64.dmg` file, an *Intel* processor the `macos-x86_64.dmg` one.
2. Open the image and drag Trait64 into *Applications*.
3. macOS refuses the first launch. Right-click → *Open*; on recent versions, go to *System Settings → Privacy & Security* and click *Open Anyway*.

### How do I install it on Linux?
<!-- ubuntu debian mint fedora arch appimage deb terminal command executable raspberry -->
The simplest way is to open a terminal and paste:

`curl -fsSL https://raw.githubusercontent.com/SimzyGit/Trait64/main/install.sh | bash`

The program is verified and added to the applications menu. By hand:

- **AppImage** (most distributions): right-click → *Properties → Permissions → Allow executing*, then double-click.
- **Debian package** (12 and 13): `sudo apt install ./trait64_…_amd64.deb` in a terminal; a double-click is not enough.
- **64-bit Raspberry Pi**: take the `aarch64` or `arm64` files.

Ubuntu 22.04, Mint 21 and Debian 11 are too old for the AppImage.

### How do I install it on Android?
<!-- apk phone tablet samsung unknown source play store -->
Open the `android-arm64.apk` file on the phone. Android asks once to allow installing from your browser or file manager: accept, then go back. Stockfish is already inside. There is no iPhone version.

### What should I do after installing?
<!-- begin start first time setup initial configuration -->
1. **The engine**: *Settings → Detect* finds Stockfish if it is installed. Otherwise *Engine → Download an engine*, then Stockfish.
2. **The computer's effort**: *Settings → Computer effort*, see “Settings for your computer”.
3. **Your accounts**: *File → Lichess and Chess.com accounts*; your username is enough, no password.
4. **A database**: *Databases*, then *Large databases* in the left column.
5. **The look**: *View → Pieces, board and colours*.

### How do I change the language?
<!-- french english spanish translation -->
*View → Pieces, board and colours*, then *Language*. The change is immediate.

### How do I uninstall it?
<!-- remove delete erase program -->
- **Windows**: delete the Trait64 folder. **Mac**: move the application to the bin.
- **Linux**: `sudo apt remove trait64` for the package, or the install command followed by `-s -- --uninstall`.
- Your games stay: they live in the data folder, which *Settings* shows. Delete it too if you want to erase everything.

## Settings for your computer

### Which setting should I choose?
<!-- power effort light balanced maximum performance recommended cores threads hash ram -->
It all comes down to *Settings → Computer effort*:

| Your machine | Setting |
|---|---|
| Old computer, 4 GB of memory, laptop on battery | *Light* |
| Ordinary computer, 8 to 16 GB | *Balanced* (the default) |
| Powerful machine, long analysis during a break | *Maximum* |

*Light* takes a quarter of the cores and stops at depth 22, already far above human level. None of these settings changes the strength of the analysis at equal depth, only the time it takes to get there.

The setting covers everything: analysis, reviews, imports, engine tournaments. Background analyses make do with the cores the analysis on screen leaves free, and engines always run after your other programs. A system monitor can therefore show a busy processor while the computer stays responsive.

### My computer gets hot, loud or slow. What can I do?
<!-- lag laggy stutter fan noise heat battery resource processor cpu memory freeze -->
1. Stop the engine when you are not reading its lines: it does the consuming, not the board. It pauses by itself when the window is minimised.
2. Switch to *Light* in the *Settings*.
3. Look at *Engine → Background analyses*: a queue of games may still be running.
4. Tick *Reduce motion* in *View → Pieces, board and colours*.
5. If the display itself stutters, try *Settings → Display without the graphics card*.

### Setting up your engine: Stockfish, Lc0 and Maia
<!-- tutorial step by step setup engine configure stockfish lc0 leela maia profile variations multipv level recommended best -->
Each engine has its use: **Stockfish** to analyse, **Lc0** for a second, more strategic opinion, **Maia** to play against an opponent who errs like a human. Everything is set in *Engine → Engine settings…*

**Installing.** On Linux, *Engine → Download an engine* offers all three. On Windows and Mac those downloads do not fit: get the engine from its official site, then point to it with *Browse*. On Android, Stockfish is already in the app.

**Stockfish, to analyse**

1. *Computer effort*: *Balanced*, or *Light* on a laptop. Cores and memory follow.
2. *Variations* and *Analysis depth*, depending on what you are after:

| You want to | Variations | Depth |
|---|---|---|
| Go through a game | 3 | no limit |
| Find the best move in a hard position | 1 | no limit |
| Prepare an opening | 4 or 5 | 25 to 30 |
| Spare the battery | 1 or 2 | 20 to 22 |

3. For endgames, *Download 3 to 5 pieces* (939 MiB): the engine then knows their exact result.
4. *Start / apply*, then name the setup and choose *Remember*. *Load* brings it back.

**Lc0, for a second opinion**

1. Remember your Stockfish setup first: loading another profile replaces the values shown.
2. Choose the *Lc0* profile, then *Load*. Outside Linux it also needs a network file, placed in its folder.
3. Give it time. Without a graphics card it examines far fewer positions than Stockfish: do not compare their depths, and trust Stockfish for tactics.
4. *Engine → Compare engines…* shows them side by side.

**Maia, to play and to compare yourself**

1. Nothing to install: Maia-3 is part of the program, on every system. It learned from Lichess games, from 600 to 2600.
2. In *Game → Play a game…*, choose a strength and the *Maia* style. It plays the moves of a real player of that level, mistakes included.
3. In the analysis, the *Humans* tab, next to *Engine*, shows what your level would play. Let Stockfish search at the same time: it is the one that says whether those moves are good.
4. The Maia 1100 to 1900 networks can still be downloaded for engine tournaments.

The other engine options, at the bottom of the *Settings*, can stay as they are.

### How do I set cores and memory by hand?
<!-- threads hash table mib advanced -->
In the *Settings*, *Threads* is the number of cores the engine uses: never more than the machine has. *Memory* is its working table: 256 to 512 MiB is enough for a few minutes of analysis; more only helps for hours on one position. Keep at least half of the computer's memory free. *Start / apply* takes the changes into account.

### The text is too small or too big
<!-- size font zoom screen 4k high dpi read sight legible enlarge -->
*View → Pieces, board and colours* sets the *Text size*, the *Interface size* and the *Board size* separately. The dyslexia font, higher contrast and colour-blind arrows are there too. *Ctrl* + wheel over the board changes its size.

### How much disk space does it need?
<!-- storage gigabyte gb disk full size -->
A few hundred megabytes for the program and your games. A large database takes about 1.2 GB per million games. Backups never exceed 4 GB. *Tools → Compact the library* gives back the space of deleted games.

### Using the power of another computer
<!-- remote server ssh cloud -->
*Settings → Engine on another computer…* makes a faster machine compute over SSH. You must be able to connect to it with a key, without a password.

### Taking it on a USB drive
<!-- portable usb stick school club without installing -->
*File → Trait64 on a USB drive…* copies the program and your data there. It then starts from the drive, leaving nothing on the computer.

## Common questions

### Is it free? What happens to what I put in it?
<!-- price pay subscription ads privacy data account confidential telemetry open source -->
Yes, entirely, with no ads and no account. It is free software (AGPL licence). Your games, studies and analyses stay on your device; nothing is sent unless you ask for it.

### Does it work without the Internet?
<!-- offline plane connection network -->
Yes: board, engine, library, ten thousand puzzles, lessons and books. You need a connection for your online accounts, downloads, Lichess statistics and live tournaments.

### How do I open a PGN file?
<!-- import load game paste text drag read file -->
*File → Import games* (Ctrl+O). You can also drag the file into the window, or copy the text of the game and press *Ctrl+V*: it opens on the board.

### How do I get my Lichess or Chess.com games?
<!-- account sync import username download my online games -->
*File → Lichess and Chess.com accounts*: type your username, choose the period, synchronise. No password is asked. After that, only new games are fetched. *Look for new games every day* does it by itself.

### How do I enter a game played at the club?
<!-- otb over the board paper scoresheet type tournament clock photo -->
*File → New study* (Ctrl+N), then play the moves on the board or type them (Ctrl+L). *Game → Game information…* takes the names and the result, *Ctrl+S* saves. *Game → Scoresheet from a photo…* helps you copy it.

### How do I find my mistakes?
<!-- analyse review blunder error understand computer accuracy -->
Open the game, then *Review*. Every move is graded, the graph shows where the game turned, and a click on a mistake explains why. To replay them as exercises: *Training → Tactical puzzles*, then your own mistakes.

### No engine is found
<!-- stockfish missing install not working analysis nothing happens uci detect -->
*Engine → Download an engine* installs a verified one. If you already have one, *Settings → Browse* lets you point to the file. An engine in the *Downloads* folder is never chosen by itself: use *Detect*.

### Which engine should I choose?
<!-- best stockfish maia lc0 plentychess arasan level strong -->
To analyse: Stockfish. To practise against something that plays like a human: Maia, part of the program, from 600 to 2600.

### What does +1.5 or −0.8 mean?
<!-- evaluation score number bar advantage meaning mate -->
The advantage in pawns, seen from White: +1.5 is a pawn and a half for them, −0.8 a little less than a pawn for Black. “M4” announces mate in four. Below 0.5, the game is balanced.

### Where can I download master games?
<!-- database large reference twic lichess elite champion download ffe fide -->
Everything is on the *Databases* page, left column, under *To download*: large databases, reference databases (Lichess broadcasts, French tournaments), by year, champions, openings, puzzles, endgame tables.

### A database download was interrupted
<!-- cut stopped stuck failed resume error import -->
Start it again: it resumes where it was. An interrupted import resumes from *File → Resumable PGN imports*.

### How do I search for a game?
<!-- find player position opening filter library -->
*Databases → Advanced search* filters by player, event, year, Elo, opening or material. For games that reached the position shown, open the *Games* tab of the analysis.

### Can I open my ChessBase, SCID or En Croissant databases?
<!-- cbh cbv si4 si5 db3 convert migrate import other software -->
Yes: import the file like a PGN. ChessBase (`.cbh`, with the files of the same name beside it), SCID (`.si3`, `.si4`), En Croissant (`.db3`). *Export this database…* goes the other way.

### How do I build an opening repertoire?
<!-- learn review lines prepare white black -->
*Database → My repertoires…*, then *New*. Add your lines by playing them on the board, or let *Suggest a repertoire…* build one for your level. *Training → Review a repertoire…* makes you recall them.

### How do I prepare against an opponent?
<!-- preparation player tournament round opening weakness file -->
*Database → Prepare a player…*: a username, a name or a FIDE number. Trait64 shows what they play, where they score badly and where they leave your repertoire. *PDF file…* prints it.

### How do I read and annotate a PDF book?
<!-- pdf epub reader highlight note pencil draw book -->
*Studies → Books*, then click the book: it opens on the right. See “Reading and annotating a book”.

### What is the difference between reading a book and converting it into a study?
<!-- convert transform pdf study extract moves -->
Reading shows the pages as printed. *Convert into a study* only takes the moves and the sentences around them, into a separate study. The result depends on the layout: read it over. The book is never changed.

### How do I scan a diagram or a position?
<!-- photo image screenshot recognise fen board camera -->
*Edit → Edit position…*, then *Read an image…* or *Paste an image*. *Read a board on the screen…* takes a board shown in another window.

### How do I play against the computer at my level?
<!-- game elo strength easy beginner opponent bot level -->
*Game → Play a game…* and set the Elo. The *Maia* style gives the moves of a real player of that level. The coach warns you of blunders if you tick its option. The *League* offers rivals of your strength.

### Can I play someone online?
<!-- lichess friend challenge multiplayer internet wifi -->
Yes: *Game → Play on Lichess…* with your account, or *Shared board…* with someone on the same Wi-Fi, without an account. With a friend further away: *Game → Play a friend…*, no account either.

### What should I work on with twenty minutes a day?
<!-- improve programme training beginner advice plan elo -->
Follow the *daily programme* on the *Training* page: your due cards, your mistakes, your weakest theme. Repeating your own mistakes pays the most.

### How do I go back? I deleted something
<!-- undo delete recover lost bin restore -->
*Ctrl+Z* undoes inside a study. A deleted game waits in the library's bin. For a whole database: *File → Restore a backup*.

### My games have disappeared
<!-- lost empty library missing not found -->
First check whether a filter is active or another library is open (*File → Open a library…*). Otherwise, *Restore a backup* lists the copies made every six hours.

### How do I move my data to a new computer?
<!-- transfer copy backup migration change pc -->
On the old one, *File → Full backup…* creates a file. On the new one, *Open a library…* opens it. To use both at once: *Sync between devices…*.

### Where are my files?
<!-- folder data location path library sqlite -->
*Settings* shows the folder at the bottom. Usually `~/.local/share/Trait64/Trait64` on Linux, `%APPDATA%\Trait64\Trait64` on Windows, `~/Library/Application Support/Trait64/Trait64` on a Mac.

### How do I update it?
<!-- new version upgrade install latest -->
Trait64 offers it at startup. To check right away: *Help → Updates…*. The library is backed up first. On Linux, a `.deb` of version 1.15.0 or older outside Debian must be updated by hand once.

### An update failed
<!-- error installation network verification checksum -->
Nothing changes until the file is verified: try again. If the program's folder is protected, download the version from *Help → Updates…* and install it by hand.

### There is no sound
<!-- mute volume audio -->
*View → Mute sounds* may be ticked. The volume and the sound set are in *Pieces, board and colours*.

### A panel has disappeared
<!-- window layout rearrange notation engine tab restore interface -->
*View → Panels* shows them again; *Default layout* puts everything back.

### The board is upside down
<!-- flip turn side black white orientation -->
Press *F*. *My games from my side*, in the appearance settings, turns it to your colour.

### The window stays black or closes by itself
<!-- crash black screen quits bug startup graphics card -->
Start it again: after a sudden stop it displays without the graphics card. See “If Trait64 does not start”.

### How do I report a problem or suggest an idea?
<!-- bug help contact support github error -->
*Home → Tools → Report a problem…* (on a phone: *More*). Say what you were doing, read the report over, then open GitHub: it is already written there. Your names, accounts and folders are not in it, and nothing leaves without you.

### How do I find a function?
<!-- search command menu where is palette -->
*Ctrl+K*, then a few letters. The search box at the top of this guide also accepts a whole question.

## On phones and tablets

Five tabs at the bottom of the screen:

- **Home**: the daily puzzle, what there is to review, the game of the day and your activity.
- **Play**: choose an opponent, a colour and a time control, then *Play*. Further down: two players, clock, variants, positions to play.
- **Board**: tap a piece then its square, or drag it. The bulb starts and stops the engine; ☰ gathers everything you can do with the position: review, plans, sharing, GIF, editor… The tabs show the moves, the engine, the book, your notes and the review graph. Hold ◀ or ▶ to run through the moves.
- **Games**: the search runs as you type. A tap opens a game; a long press lets you favourite it, merge it or bin it.
- **Train**: every exercise, and the twenty-minute session.

The **magnifier**, at the top, finds any feature by its name; the cogwheel opens the settings. The back button closes the open window, then goes back to the home page.

- **From another app**: share a PGN or a Lichess link to Trait64, or open a `.pgn` file: the game opens.
- **Long press on the icon**: daily puzzle, game, diagram scan, clock. A “Daily puzzle” widget can also be placed on the home screen.
- **Widgets**: next round, today's cards and rating can sit on the home screen, next to the daily puzzle. They are refreshed when Trait64 is opened.
- **Review card**: this widget shows the first card due today; tap it to open the session. It knows the next fifteen days, even if Trait64 stays closed.
- **Quick entry** (*Games → Quick entry*): copy out a game with one hand, the piece and then the square.
- **Battery**: the engine stops when you leave the app; *Settings → Cores used* makes it lighter.
- **Daily reminder**: *Settings → Daily reminder* sets the time. The notification only comes when cards are due.
- **Tablet**: in landscape, the tabs move to the side and the home page uses two columns.

## The board

- **Play a move**: drag the piece, or click it then its destination square. Possible moves are marked.
- **Step through**: left and right arrows, Home and End; up and down switch between variations. *Space* starts automatic playback. The mouse wheel can also step through moves (setting *Mouse wheel: step through moves*).
- **Flip the board**: *F*.
- **Annotate**: right-click and drag draws an arrow, right-click on a square draws a circle; Shift, Ctrl or Alt change the colour. A double click, left or right, clears every arrow and circle.
- **Next to the players' names**, captured pieces and the material lead are shown.
- **Your games** open from your side: if you play Black (according to your profiles and accounts), the board is flipped.
- **Sounds**: move, capture, check, castling, promotion and mate each have their own, in five sets to choose from (wood, felt, click, marble, retro) and at the volume you like. *View → Mute sounds* silences them in one click.

*View → Pieces, board and colours* sets the pieces, colours, size, sounds, engine arrows and *Blindfold* mode. *View → Keyboard shortcuts* changes the keys. *View → Hanging pieces* circles in red what a capture would win.

- **Keyboard and screen readers**: *Tab* moves focus to the board; the arrow keys move a frame from square to square, *Enter* or *Space* picks the piece then its destination, *Esc* leaves. Each square is announced (“e4, white pawn”).
- **Build my toolbar** (*View → Build my toolbar…*): the commands you use most, visible in every tab.
- **Panels by mouse, as in Scid**: each analysis panel (notation, tree, book, Lichess, notes, engine, graph) has a tab. Drag it onto another stack to file it as a tab, above or below a stack to stack it, or onto the left edge, right edge or bottom of the analysis to open a new column. The handles between stacks set their height. A stack's ⋯ menu closes or detaches the panel; *View → Panels* shows them again and restores the default layout.
- **Engine lines**: 1 to 100, as in ChessBase. The − and + buttons of the Engine panel change them during analysis; more lines cost depth.
- **Two boards side by side** (*View → Two boards side by side*): the *Second board* panel shows another open study to the left of the main one. The engine, tree and notation follow the active board; clicking the second one (or *Make active*) swaps them.
- **Detached windows and layouts**: *View → Detach into a window* opens the board, the notation or the review graph in a separate window, for a second screen. *View → Work layouts…* saves the board's width, the panel heights and the notation tab under a name, and applies them again.
- **3D board** (*View → Pieces, board and colours*): pieces with depth on a tilted board. The same pieces also work flat. *Piece movement* sets their speed, from immediate to very slow.
- **Work modes** (*View → Work layouts*): analysis, preparation, training or tournament, each with its panels.
- **Focus** (F9): bars and messages disappear. Escape brings them back.
- **Screen capture**: one board, several in a row to make a study, or a list of moves (with Tesseract).

## Notation and variations

Playing a different move from the game's creates a variation. The notation can be read as a table or as continuous text.

- **Delete a move and what follows**: right-click the move then *Delete from here*, or press *Delete*. *Ctrl+Z* undoes it.
- **Promote a variation**: right-click one of its moves, *Promote variation*.
- **Comments and symbols** (!, ?, !?, …) are added to the current move below the notation.

Each open study has its own tab, up to sixteen; they come back after a restart.

## Analysing with an engine

- *Analyze* runs the engine with no depth limit; several lines are shown (MultiPV). Clicking a line inserts it into the study.
- Blue arrows show the best moves; *Threat* (key *M*) shows in red what the opponent would play if you passed your turn.
- The engine's threads and memory are set from your machine; *Settings* lets you change them.
- Several engines can analyse side by side, and engine tournaments are run from *Engine → Engine tournament*. The standings give the Elo gap with its 95% error margin and the LOS, the likelihood that the engine is really stronger: below 95%, the result may still be down to chance.
- **Lc0 and Maia**: *Engine → Download an engine* installs Lc0 (neural network, CPU only) and Maia 1100 to 1900, which play like a human of that level: ideal for practising against a believable opponent. An engine profile is created on installation.
- **Piece routes** (*View → Pieces, board and colours*): the way each piece takes in the engine line, instead of plain arrows.
- **chessdb.cn**: in the Lichess tab of the analysis, this database gives every move an engine score, even deep into the opening.

- **Practical moves**: the best moves, from the hardest to the easiest to meet. **Simulated games**: the engine plays dozens of fast games from the position, and the score shows what it is worth in practice.
- **Hover an engine line** to see the position after each move. *Right-click* a line to rule out that move, or to search only a few moves.
- **Deep analysis** (engine menu, or *Ctrl K*): the engine builds the tree of lines that matter on its own, for as long as you let it. It can be paused, survives closing the program, and can be saved as a study.
- **SPRT test**: in *Engine tournament*, between two engines, choose an Elo gap; the match stops as soon as the answer is 95 % certain.
- **Engine on another computer** (*Settings*): it calculates there over SSH, the lines appear here. The SSH key must already be set up.
- **Humans** (tab next to *Engine*): what players of your level would play according to Maia-3, with the share of each move. Once the analysis runs, it says whether the position is easy, hard or a trap, gives the likely result between players of that strength, and plots from which Elo the good move is found. *Players rated…* changes the level.
- **My engines** (engine menu): one engine for analysis, one for reviews, one to play against. *Measure the speed* tries several thread counts for a few seconds and says which to use.
- **Engine tournament format**: round robin, the first against all, or Swiss system. *My set openings* takes one opening per line, played with both colours.

## Understanding your mistakes

*Review* analyses the game and grades each move. If you have several engines, **Engine** picks the one that judges; the choice applies to all your reviews, including those of profiles and imports. For the position on the board, the *Engine* button of the analysis panel switches engines at once. First choose the **depth**: 18 for a quick look, 22 for a review comparable to Lichess's, 26 or 30 to go further. The engine uses the cores allowed by *Settings → Computer effort*; with *Two passes*, it goes through the game from start to end, then from the end back to the start, using what it learnt. The depth actually reached is shown under the progress bar, and the game's three key moments are numbered on the graph.

 Opening a move's explanation shows **why** it is worse than the engine's: mate allowed or missed, material lost or missed (with the piece, the square and the move that shows it), a piece left en prise, or otherwise a positional gap. Patterns (fork, pin, discovered attack, threat of mate…) and what the move changes to the pawns and the king's shelter are given alongside.

On a faulty move, the board shows the move played (red arrow), the best move (green) and the engine's refutation (orange), named under the board. A mistake that lets the opponent's own mistake go unpunished is a *missed chance*.

**Work on these first**: in the *Game review*, the mistakes that players of your level usually avoid. They are the ones worth the most. *Puzzles → Your own mistakes* also offers them as exercises.

These explanations come from the lines the engine computed: a longer calculation may say otherwise.

**Second opinion**: in the *Review*, another engine goes through the game again; only the moves they judge differently are shown. Your review stays that of the first.

**Time per move**: if the game kept its clocks, a curve under the review curve shows the time spent on each move, and how many mistakes were played faster than usual.

- **Compare two of your games**: those that follow the same path longest come first, and the point where they part is shown.
- **Batch report**: the games shown in the library (a tournament, a month) summed up on one page, to keep as a PDF.
- **Easy to miss** (in the review, with Maia-3): positions where almost nobody at your level finds the right move.
- **Comment templates**: keep a sentence you often write, then insert it with one key.
- **Gamepad** (Linux and Windows): the D-pad steps forward and back, the shoulder buttons change game, *A* starts playback, *X* flips the board, *Y* switches to presentation.

## The library

Every game you save (*Ctrl+S*) lives in the library.

- **Search**: by player, event, date, result, rating, opening; by exact position; by material; by pawn structure; by pieces on squares (*Ke1 Pd4 pd5*, uppercase for White — this last search replays every game and can be slow).
- **Merge**: *Database → Merge the games shown into one study* turns a search result into a single study, each game becoming a variation where it leaves the others.
- **FFE database**: *Databases → Reference databases → Download the FFE games* gathers in the “FFE — French tournaments” database every game of the French tournaments broadcast on Lichess (French championships, Top 12, Top Jeunes, Coupe de France, Nationale 1, opens in France), without duplicates. Finished tournaments are not requested again; an ongoing one is read again next time.
- **Import** large databases: importing is parallel, resumable and checks integrity. *Database → Live tournaments* shows Lichess broadcasts: the boards of a round, and *Follow* opens a game in the analysis, where its moves arrive as it is played. The ⋮ menu of a game in the list opens the *Tournament crosstable*: standings, tie-breaks, performance, and a click on a result opens the game. En Croissant `.db3` databases and SCID format 4 databases (`.si4`, with their `.sn4` and `.sg4` alongside) can be read too.
- **Duplicates**: *Database → Duplicate moves* finds games saved twice; *Merge duplicates* keeps, for the same moves between the same players, the most annotated game, adds the comments, variations and headers of the others, and moves those to the trash.
- **Compare two databases**: *Database → Compare with another database…* counts the shared games and those found on one side only.
- **Repair**: *Tools → Repair the database* copies everything still readable from a damaged library into a new one; the original stays among the backups.
- **Players**: a player's card shows their regular lines with each colour and how their choices changed year by year; *PDF file…* exports it.
- **Portraits**: on a player's card, *Choose a picture…* gives them a face, then shown next to the board; click the portrait to change it. In *Settings → Board*, *Photos of well-known players (Internet)* fetches those of grandmasters from Wikimedia Commons.
- **Position dossier**: for the position shown, the moves played, results by level and the best games.
- **Download a database**: on the *Databases* page, the left column lists, below your own databases, everything you can download: large databases, years, champions, openings, puzzles and endgame tablebases. The search covers the whole catalogue.
- **Large databases**: this shelf installs in one click the games of tournaments broadcast on Lichess (many opens among them), TWIC or the Lichess elite database: recent months, one year or everything. *Update* only fetches what is missing. A `.zip`, `.7z` or `.pgn.zst` also imports as is.
- **Several databases at once**: Ctrl-click (or Shift-click) in the list of databases, then *Open together*. Search and the tree cover all of them.
- **Merge databases**: select them, then *Merge…*. A new database brings them together; the originals stay untouched and the games take no extra space.
- **Removing a player**: a database's menu (*Remove a player's games…*) takes their games out, and they don't come back when the database is refreshed.

- **Compare two players** (*Database* menu): their results, their games against each other and the openings where their repertoires meet.
- **Reference database** (*Databases → Reference databases*): *Update now* (or at every start) adds the finished rounds of Lichess broadcasts to “Reference — Lichess broadcasts”, without duplicates and without downloading rounds already read; the date of the last update is shown. The Lichess elite database and TWIC are downloaded from their sites, then imported here, zip included.
- **Games from a position**: the analysis *Games* panel (tab next to *Tree*) lists the library games that reached the position shown, strongest first, like ChessBase's reference list. It follows every move; a double-click opens the game in a tab, at the move where it reaches the position.
- **Downloads**: a dropped connection loses nothing, the download resumes where it was.
- **Search the way you speak**: type “my losses with Black since 2024” in the search box. An *Understood: …* line shows what Trait64 read; *Filter like this* applies it. “My” needs a profile.
- **Chain searches…** (*Searches*): each step keeps, adds or removes games, and shows how many are left.
- **Watch a folder…** (*Database* menu): PGN files dropped there enter the library by themselves.
- **Undo the last import** (*Database* menu): the games it added go away, the others stay.
- **Clean up…**: impossible dates, missing results, duplicate names and empty games, step by step.
- **Portrait of the database…**: years, results, player strength and most played openings.
- **Length of the opening tree** (*Settings*): 10 to 30 moves. Shorter, the database is lighter and imports faster.

## Studies and files

The *Studies* page shows the tree of your PGN folder: folders to expand, search, creating, renaming and moving files. Deleting moves files to the system trash, never permanently.

- **Sub-chapters**: a chapter titled “Section / Chapter” is filed under its section in the collection.
- **Links between studies**: write `[[Title]]` in a comment; clicking the link opens the chapter (or collection) of that name.
- **Search**: the tab of that name looks for text in the comments of every collection, with the excerpt found.
- **PDF report** (*File → Export study as PDF…*): headers, comments and variations to tick; diagrams at the position shown, at moves marked with a diagram (symbol 220 or `[#]` in the comment), or also every ten moves.
- **Diagram from an image**: in the position editor, *Read an image…* or *Paste an image* reads a screenshot or a digital diagram cropped to the board; check the position before creating the study. A photo taken at an angle or a handwritten scoresheet cannot be read.
- **Tags**: *Tags…* (Studies page, or Library once a database is chosen) puts free tags on a database, a collection or a repertoire. On the Studies page, clicking a tag filters the list.
- **Game as a vertical video** (*File*): the game move by move in a phone-shaped MP4, ready for social networks.
- **To SCID or ChessBase** (*Library → Database → Export this database…*): choose the `.si4` or `.cbh` type. Chess960 games are left out.

*Export this study* (in the analysis ⋮ menu or through Ctrl+K) writes the study as PGN, the position as EPD, or the study as a **standalone HTML page** that opens in any browser, without Trait64.

- **Versions of a study** (*Home → Study versions…*): Trait64 keeps its state at the start of each session. Opening a version replaces the study on screen; save to keep it, undo to go back.
- **Update from Lichess**: a chapter that came from a Lichess study receives what was added there, without touching your own notes.
- **Image to share…**: the game, its review or your progress, square, vertical or wide.

## Openings and repertoires

- **My games**: at the top of the *Tree* panel in the analysis, choose the whole library or your own games, all accounts together, with White or Black. *Engine* adds the computer's opinion on each move.
- The *Openings* page shows the move tree of your games, Polyglot books and each position's ECO name.
- A **repertoire** gathers the lines you play. Its gaps tab gives the **estimated coverage** — the share of your library's games that stay within the repertoire — and the unprepared opponent replies, from most to least frequent.
- **Position dossier**: what is played there by time control, level and year, and the usual journeys of each piece drawn on the board.
- *Compare…* puts two repertoires side by side; the *openings wheel* shows a whole repertoire at a glance, and one click opens a line.
- *Organise…* (*My repertoires*) sorts your lines from the most common to the rarest and counts what is missing for your goal. The other tabs show the **move orders** that reach a prepared position, a **plan B** drawn from the library and the **history** of your changes.
- **Quick tour**: the ten likeliest positions, once each, right before a round.
- **Add to repertoire**, under the board, appears when the opponent leaves what you had prepared.
- **Opening sheet** (*Analysis* tab of the ribbon): structure, plans as arrows, your results, the strong players' line and books side by side.
- **What if I played this?**: play the move you had in mind; the engine shows the reply and what is wrong.
- **Second-opinion engine** (engine menu): another engine follows the analysis on a single core and reports when it disagrees. The same menu opens *Opinion by depth*.
- **Question my games** and **Interesting games** (quick command search): two criteria crossed, and the games worth looking at again.
- **Tournament entrants**: open the Excel export of Chess-Results in the opponent preparation, and each player can be prepared in one click.
- The *Lichess* tab of the analysis shows what is played on Lichess or by masters in the position shown, and eight-piece endgame tables (connection needed). Lichess requires an account for this: in *File → Lichess and Chess.com accounts*, *Sign in with Lichess* opens your browser, you authorise Trait64, and the account is added or linked. You can also paste a token created on Lichess and choose the account to link it to. If you have Syzygy tables on your computer, set their folder in the settings: the endgames they cover are then read offline. The settings can also download them: 3 to 5 pieces (939 MiB) cover most endgames.
- **Prepare a player** (*Database → Prepare a player…*, or *Prepare this player…* from the player card): by Lichess or Chess.com username (games go into “Preparation: <name>”, and preparing again downloads only new ones), by FIDE ID or name (official name read from Lichess, then the games in your library, broadcasts included), or by library name, all spellings combined. It shows the move tree by colour (games, score, last date), how the choices changed year by year, the openings where the player scores little, and where the player leaves your repertoire, each openable on the board; *PDF file…* exports everything with diagrams.
- **The plan against them** (*Prepare a player → Plan*): choose your colour. Trait64 gives the line to aim for, a line in reserve, and the likeliest continuations with their odds. Strong and weak points take the opponents' ratings into account: losing to a stronger player is not a weakness. Filter by period, place, time control or opponents' strength. One sentence always says whether there are enough games to rely on.
- **Their other accounts**: with a file open, type another username at the top, then *Attach this account*. All the games are then read together, and the file remembers it.
- **Practice game**: *Play from here against this player*, under a likely line, starts the game at that point. **After the game**: *Keep this plan*, then import your game; the file tells on which move one of you left the line. Your notes stay in the file and on the match sheet.
- **A whole tournament** (*Tournament entrants… → Analyze their games*): start the engine in the evening, everyone's usual mistakes are ready in the morning.
- **Suggest a repertoire…** (*My repertoires*): choose your colour and an Elo range; at each position Trait64 keeps the best-scoring move among those the engine approves.
- **What a human would play** (*My repertoires*): the likely replies at your level that nothing prepares yet.
- **Three trees side by side**: your moves, your opponent's and those of players rated 2400 and above in the current position. **Write the study** (*Position report*) turns it into an annotated study.
- **Hover a piece** on the *Openings* page: its usual paths, green when they do better than average, red otherwise.
- **Anki cards**: when exporting a repertoire, choose this file type, then import it into Anki.
- **Sheet to print…** (*My repertoires*): your lines on one or two pages, to read before a round, with the positions you forget.
- **Against the clock** (*My repertoires*): as many moves recalled as possible in one, three or five minutes; three mistakes end the run.
- **New in your lines** (home page): with each import, the new moves by strong players that fall within your repertoires.
- **Examine…** (*My repertoires*): in a single list, the lines the engine refutes, those you forget or never play, and the replies that are missing. *Ask the engine* carries on while you work, and Trait64 tells you when a new version of the engine changes its mind.
- **Before the game** (*Prepare a player → Against my repertoire*): ten positions to review, the ones this opponent is most likely to play against you.
- **Their FIDE record** (*Prepare a player → FIDE profile*): form, results with each colour and latest tournaments, even if none of their games can be found.
- **Learn a line…** (*My repertoires*): the line is shown move by move, then you recite it.
- **Hard moves…** (*My repertoires*): the ones you keep forgetting, gathered together.
- **Pocket repertoire** (*Repertoires*): an A6 booklet to print, one small page per opening.
- **Surprise test**: a random position; which move had you prepared?
- **Never met** (in the repertoire plan): lines your games come close to, yet nobody plays against you. *Set aside* moves them to a second repertoire, nothing is lost.
- **Check at night** (*Settings → Analysis*): the engine goes over your lines and reports in the morning the moves it doubts.

## Reading and annotating a book

*Studies → Books* shows your book folder. A click opens a book on the right, using all the room there is: PDF, EPUB or text.

- **Your book folder**: choose it once and it opens every time, with the page you are on. On a phone, added books are copied into Trait64.
- **Moving around**: the wheel, *Page Up* and *Page Down*, the table of contents, a word search. *Ctrl* + wheel zooms; *Whole page* and *Full width* fit the page; the enlarge button hides the rest of the window.
- **Annotating a PDF**: select text with the mouse, then copy, highlight, underline or comment. The tools at the top do the same in one gesture, plus a note to pin, a pencil and an eraser; four colours. The undo button goes back.
- **Finding your notes**: the *Annotations* tab lists them; a click takes you there. *Export the annotated pages…* makes a PDF of them, followed by the text of the notes. The exported pages are images.
- **The book's file is never changed**: annotations live apart, and follow the book even when it is renamed or moved. The sync between devices and the full backup carry them.
- **Moves and diagrams**: click a printed move and the game is played up to it; click a diagram and its position appears. It shows in a small board; *See on the board* takes you there.
- **Beside the board**: the book moves to the left of the analysis. *Add to the study* puts the clicked moves there as a variation; *Exercises* hides the rest of the page below a diagram.
- **Convert into a study**: takes the games and variations out of the book into a separate study. Each game becomes a chapter, with its players when they are printed. The result depends on the book's layout: read it over.
- **Scanned books**: a page that is only an image is read on the first click, if Tesseract (free) is installed on the computer; the Android app includes it. When in doubt, compare with the page.

## Training

- **Puzzles**: chosen for your level, by theme; your results by theme are shown, and a missed puzzle comes back the next day, then later and later with each success.
- **Cards**: a line or a mistake to find again, repeated just before you would forget it. *Target recall* (*Training* page) sets the pace: the higher it is, the more often you review.
- **Repertoire**: find your prepared moves.
- **Guess the move**: replay a master game, looking for each move of one side.
- **Lessons**: 50 games annotated by Capablanca and Tarrasch, where you look for the moves that matter, and 36 endgames to play against the engine, then read.
- **Intuition** (*Mental calculation*): two moves, ten seconds; which one wins?
- **Children's mode** (*Settings → Play and training*): lessons read aloud, a hint after twenty-five seconds, stars.
- **Endgames to play**: basic endgames and the Lucena and Philidor positions, against the engine.
- **Coordinates**: thirty seconds to click the named squares; the map of the 64 squares shows the weakest, and *My weak squares* works on them.
- **Blindfold**: the pieces disappear, moves are still played.

After a wrong move in a puzzle or card, the move tried is drawn in red and what punishes it in orange; *Try again* clears them, *Continue* plays the right move. The *Training* page offers a **plan for today**: your due cards, your mistakes, your weakest theme, calculation and visualisation (a puzzle with the pieces hidden).

- **Typical mates**: sixteen mating pictures, to play yourself; the ones you find keep their tick.
- **Which opening?**: one position, four names.
- **Guess the Elo**: a game from your library plays out, names hidden; what level is it?
- **Board challenges**: the knight's tour, the eight queens, the knight's race between guarded squares.
- **My activity**: one square per day, your streak and your milestones.
- **Your own mistakes** (*Training → Tactical puzzles*): Trait64 reviews the games from your Lichess and Chess.com profiles, then gives you the positions where you went wrong to play again. *Review my latest games* puts the most recent ones in the analysis queue; a checkbox reviews new ones after every sync. A mistake repeated in another game goes back to the top, even if you had already solved its exercise. The labels tell where they happen (endgame, fork, hanging piece…) and one click trains only those; *Export as PGN…* takes them elsewhere.
- **Find the threat** and **Blunder or good move?** (*Training → Mental calculation*): show in twelve seconds what your opponent is up to; judge a move from your own games before you see what the engine thinks (review a few of them first).
- **Included puzzles**: ten thousand Lichess puzzles of every level are there from the start, offline. *Download the full database* adds more than five million.
- **Your mistakes by cause**: in *Tactical puzzles* they are sorted by time, calculation, opening and endgame. Click a cause to work on it alone.
- **Mental calculation at your level**: three correct answers in a row raise the difficulty, two mistakes lower it. Untick *Adapts* to keep it fixed.
- **Recent games** (*Tactical puzzles*): puzzles taken from the last three hundred games added to your databases. The engine checks that only one move wins.
- **Random endgames** (*Endgames to play*): choose the material, a fresh position comes up each time. Endgame tables guarantee that it can be won, or held.
- **Hold out** (*Endgames to play*): a lost position from your databases, to be held as long as possible.
- **Puzzle duel** (*Ctrl K*, *Simul*): two devices on the same network, the same series, the same time.
- **By ear** (*Mental calculation*): the position is read aloud, without a board; give the move by voice or keyboard.
- **Prepare for a tournament**: the date and your pace are enough; Trait64 spreads the work over the remaining weeks, and the day's programme appears on the home page.
- **My students and My homework**: the coach puts together homework and sends the `.t64d` file any way they like. The student does it in Trait64 and sends the answers back in another file. Nothing goes through a server.
- **Plan for the week** (*Ctrl K*): enter your minutes for each day; Trait64 spreads them between your mistakes, the lines to review and your weakest area.
- **Step-by-step calculation** (*Mental calculation*): the whole combination without moving a piece, one move longer at each level.
- **The only move that holds** (*Mental calculation*): a position under pressure, and a single move saves it.
- **Managing your time** (*Mental calculation*): eight positions and one clock; the summary shows where your seconds went.
- **Chess problems** (*Mental calculation*): direct mates, helpmates and selfmates. Studies by composers are played against the engine in *Endgames to play*.
- **Series and exam** (*Training*): build a series (puzzles, mistakes, source, length, level, time) and keep it to do it again. A PGN exercise book is worked in a loop, always in the same order, and each round is compared with the previous one.
- **Mock exam**: twenty questions on tactics, calculation, endgames and strategy in forty-five minutes, a mark out of twenty, and your earlier marks.
- **Twin mistakes**: ten positions like your latest mistake, taken from other games.
- **Defender**: positions under pressure, from your own games when there are any; only one move holds.
- **Club challenge**: the same positions for everyone, in a file. Each player goes once and sends theirs back; open them one after the other and the table fills up.
- **In a hurry** (*Mental training*): a mistake made almost without time comes back, with the seconds you had left.
- **Mate in one and a half** and **Put in order** (*Mental training*): the move after which everything is mate; the shuffled moves of a real game.
- **Fading pieces** (*Blindfold game*): the board disappears bit by bit instead of all at once.
- **Note and labels on a puzzle**: what you had missed. A label becomes a theme you can work on.
- **Puzzles done on Lichess**: fetch your history, and the failed ones come back here.
- **Records and working time**: your best result in each exercise, and your hours week by week against your goal.
- **My path…**: what to know at your level, ticked with its date, a typical week, your own courses, and a pause for reviews before a holiday.
- **Positions to play…**: the endgame notebook, advantages to convert and scenarios (opposite castling, rook ending) against the engine, with your best result.
- **Model game**: guess the moves of a master game in an opening from your repertoire.
- **Judging without calculating** (*Judge the position*): choose five seconds; the position disappears and you answer by instinct.
- **Fortresses** (*Endgames*): less material, yet nothing to fear if the wall holds still. Hold the draw.
- **Endgames against the tables**: with up to seven pieces the opponent never errs, the distance to mate is shown and the move that changes the result is flagged. Without your own tables, they are read on Lichess.
- **Duel on one screen**: two players, the same puzzles, the first to finish wins. A mistake costs three seconds.
- **A course from your mistakes** (*My path → Create from my mistakes*): one step per theme you miss most. It needs games already reviewed.
- **Warm-up** (*Tournament mode → Warm up for ten minutes*): a short series before the round.

## Your progress

The *Profiles* page gathers your Lichess and Chess.com accounts (*File → Lichess and Chess.com accounts*) and your FIDE record under one name. A sync fetches the games of the period chosen for each account, then only the new ones; variant games (Crazyhouse, Atomic…) are left aside.

*Review this profile* sends every game of the profile to the analysis queue at the chosen depth (12, 18, 22 like Lichess, or 24). The report fills in as it goes: it says how many games have been reviewed out of the total, and how many are still waiting. A game already reviewed as deep is not redone. Accuracy by phase, errors per hundred moves, estimated strength and month-by-month progress are then read in the same place.

**Over-the-board games**: in a profile, the *OTB and FIDE games* section brings your tournament games together with those played online. Add the names written on scoresheets ("Smith, John"); spellings found in the library are offered in one click. *Add games…* opens the entry form: players, result, tournament, round, time control, then the moves typed as written, in English or French notation, or replayed on the board. A refused move is named with its number so you can correct the sheet. *Import a PGN file…* does the same for a whole file. The same form exists in an opponent's preparation, for the games of theirs you have at hand.

**Year in review**: your twelve months on one card, to save as an image.

**Statistics**: clicking an opening unfolds the lines actually played, with their share and your score. Titled opponents (GM, IM…) and opponents by country get their own record; *Look up their country* fills in missing countries from Lichess and Chess.com.

- **Profile statistics** (Profiles page, *Statistics* tab): all the profile's accounts combined, strength by time control (latest recorded rating and average of the last twenty, plus FIDE ratings), performance by opening (FIDE formula) and activity week by week over twelve weeks.
- **My FIDE tournaments without broadcast games** (Profiles page, *FIDE performance* tab): first enter your FIDE ID in the profile, then *Get my FIDE tournaments*. Trait64 reads each of your rated games on the FIDE site: opponent, rating, result, K-factor and published change. A game already in your library counts once. Standard, rapid and blitz each have their own performance. Only your FIDE ID is sent, and only when you ask; run it again each month to read the new sheets.
- **Entering the moves of a FIDE game**: in the *Tournaments* tab, click a game that was not broadcast; its players, round and result are already filled in.
- **Every month**: tick *Read my record every month and tell me the change*. The chart shows your FIDE rating month by month, and a tournament where you meet the conditions for a norm says so.
- **Today's rating** (*FIDE performance* tab): the last published list plus the tournaments finished since. Below: your seasons from September to August, your best tournaments, and team matches kept apart.
- **Your national rating next to the FIDE curve**: *Add my national rating…*, then paste the table copied from your page. *Performance minus rating* shows, event by event, whether you played above your level.
- **Reaching a rating** (*Calculate my Elo…*): the target, your opponents' rating and the number of games give the points you need.
- **Tournament sheet**: open one of your tournaments, then *Tournament sheet as PDF…*.
- **My upcoming tournaments** (*Database → Upcoming tournaments…*, *Mine* tab): keep one from the list or add your own, with entry fee, travel and lodging.
- **Knowing your opponent early** (*My next round*): open the tournament on chess-results.com, click your name and paste the page address. Trait64 reads it every five minutes while it is open.
- **Club tournament** (*Database → Tools → Run a tournament*): Swiss, round robin or knockout. *Absent players…* gives a requested half point or removes a player; *F* records a forfeit; *Club ranking* covers all your tournaments.
- **What if I finish with…** (*Elo and norm calculator*): the rating and performance each final score would give.
- **National rating**: FFE or USCF, next to the FIDE rating. *Edit* the profile to find yourself by name or number.
- **Time and fatigue** (*Statistics* tab): your results and mistakes by time of day, by round, and right after a loss.
- **Compare**: two periods, or your online games and those over the board. *Save the monthly report* turns it into a PDF.
- **Games saved**: the lost positions you held to the end, to replay against the engine; spoiled advantages have the same kind of list.
- **Filters**: period, time control, colour, opponent's strength, ending, account. The whole page is recomputed; *Show everything* goes back.
- **Your worst openings**: those where you score less than the Elo gap promised, with at least five games. *Work on it* rehearses them against Maia.
- **How your games end**: mate, time, resignation or draw, by time control. Lichess does not record resignations: a game that ends without mate or a flag is one.
- **World map** of your opponents, under *Opponents by country*.
- **Endgames** (Profiles page): your results by type of endgame, wins let slip and draws saved; a click opens the position.
- **Structures** (Profiles page and opponent preparation): where a player wins and where they lose. Nearly thirty grounds are counted — isolated pawn, Carlsbad, opposite-side castling, early queen trades, rook endgames… The gap is measured against what the opponents' Elo led to expect; in grey, too few games to conclude. *Practise* opens the exercise for that structure. In preparation, *To aim for against them* crosses their weaknesses with your strengths.

## Playing

*Play a game* sets you against an engine at the chosen strength (in Elo for engines that support it), or two people on the same computer, with a clock and increment.

- **The coach warns me about blunders**: when your move loses a lot, it says so and offers to take it back.
- **Play with Maia** (*Ctrl K*): *Rehearse* plays a few moves of an opening or of the position shown against replies of your level, then opens the review. *Be the hand*: Maia names the piece, you choose the move. *Be the brain*: the other way round.
- **Human or machine?** (*Training*): two continuations of the same position; which one was played by humans?
- **League**: nine made-up rivals of about your strength, one game per round whenever you like, and a rating that moves. The top two go up, the bottom two go down.
- **Special rule** (*Play* window): an opponent that loses 50 Elo with every move, or one that your good moves weaken.
- **Style** (same list): the attacker goes for your king, the defender trades, the trapper sets out bait.
- **Armageddon** (*Play* window): Black has less time, but a draw is enough.
- **Play on Lichess**: with your account, find an opponent, challenge a friend or the Lichess computer. The first time, *Authorise my account* opens your browser. The engine stays off during the game, which then opens in the analysis.
- **Hint**: circles the piece to move.
- **At the end**: the result, the turning point, a rematch with colours swapped, and your mistake to replay against the engine.
- **Premove**: play while the computer thinks, and the move goes out as soon as it has replied. *Offer a draw* works against it too: it accepts when it is not better.
- **Shared board**: a QR code to scan, and the other person plays against you in their phone's browser, suggests a move that only you see, or follows the board. Both devices must be on the same Wi-Fi network; nothing goes through the Internet.
- **Chess clock**: for a game on a real board, with the device between the players.
- **Analyse together** (*Game → Analyse together…*): the same study for two people or more, over the Internet and without an account. Send the invitation, or show its QR code; your moves, variations and comments appear on the other side, and theirs on yours. Only the shared tab is sent. Messages are encrypted with the key in the invitation: the public relay (ntfy.sh, or your own) sees neither the moves nor the names. A very long study will not fit: share one chapter. The public relay accepts about 250 messages a day per connection; beyond that, use your own.
- **Invite someone without Trait64** (*Analyse together → Invite someone without Trait64…*): Trait64 writes a web page. Send it in a private message: whoever opens it in a browser follows the study and suggests moves.
- **Talk** (*Analyse together → Talk*, on computers): voice travels encrypted, directly from one computer to the other. Each then sees the other's Internet address. Some school or company networks block it: the shared study goes on without voice. Headphones prevent echo.
- **Upcoming tournaments** (*Database → Upcoming tournaments…*): the list registered with FIDE, by country, with dates, city and time control. A click opens the official page; *Calendar* saves it for your calendar.
- **Lichess arenas** (*Database → Lichess arenas…*): the list of current and upcoming arenas. Join one and keep *Play on Lichess* open: each game opens there. Engines are switched off while you play.
- **Tournament journal** (*Database → Tournament journal…*): sleep, form, mood and result of each round, in a minute. After five rounds on each side, it compares your results.
- **My next round** (*Ctrl K*): day, time, opponent; the home page and the phone widget remind you, and *Prepare for the opponent* opens their card.
- **Tournament mode** (*Game → Tournament mode…*): on one page, the round, your past games, your notes, the planned line, then the game to copy out.
- **Photo of a board** (*Game → Photo of a board…*): place the four points on the corners. If the game is open, the position is found in it; otherwise Trait64 locates the occupied squares and you name the pieces.
- **Team matches**: your team and its ratings; Trait64 suggests the line-up, checks the board order and keeps the score of the match and the season.
- **Opponents** (*Game → Opponents…*): twenty characters, from 600 to 2600 Elo, each with a style and favourite openings; your score against each is kept. *Ladder*: twelve rungs, a win opens the next one. *Month*: a themed rival that changes on the first of each month, no connection needed.
- **Imitate a player** (same window): someone from your library plays their own moves as long as the game follows theirs, then Maia carries on at their level. So you can face the player you are preparing for before the real round.
- **Team game**: two against two, one move each, no talking. Maia takes the empty seats.
- **Voice game**: the board stays empty, you say your moves and Maia announces hers. The voice must be installed (*Settings*).
- **Teaching game** (*Play* window): limit the take-backs, and have each move graded good, fair or bad without the solution. At the end, the summary tells what each take-back saved you.
- **Resume against Maia** (right-click on the board): a position from one of your games, played against the strength of the opponent you had.
- **Play a friend** (*Game → Play a friend…*): an invitation of thirty-two characters, and you play remotely, with or without a clock, without an account. Moves are encrypted with the invitation and go through the same relay as shared analysis. If the connection drops, the game resumes where it was.
- **Lichess correspondence** (*Play on Lichess*): your slow games, those waiting for you first, and new games at one or more days per move.
- **Variants** (*Game → Variants…*): Crazyhouse, Atomic, King of the Hill, Three-check, Antichess, Horde and Racing Kings, for two people or against Fairy-Stockfish.
- **Bughouse**: two boards, two teams; a captured piece goes to the partner. Fairy-Stockfish takes the free seats.
- **Vote game** (*Shared board*): the club suggests and votes from its phones, the computer or the host answers.
- **Puzzle race** (*Shared board*): the same puzzles and the same time for everyone, each on their phone. Untick *I am racing too* to host only.
- **Club quiz** (*Shared board*): you ask a question, a puzzle or the position on your board. Everyone answers from their phone: ten points for a right answer, up to five more for speed. *Open the screen for the room* shows the position, the code and the standings on a projector.
- **Broadcast on Lichess** (*Game → Stream overlay…*): for a tournament organiser. Create the round on lichess.org/broadcast without a source and paste its address: every move of the tab goes there. You need your Lichess token with the `study:write` permission.
- **Before a tournament** (*Upcoming tournaments → Mine*): a countdown, a day-by-day plan, and the *Travel file*, a PDF with opponents, lines and schedule.
- **For the club**: diplomas, result slips and lesson sheets are printed from the tournament and the coach page.

## Backups and updates

- The library is backed up every six hours when it has changed, and before every update. Above one gigabyte, copies are made less often (daily, then weekly) and never exceed four gigabytes in all, the last two always being kept.
- *File → Restore a backup* lists these backups; restoring replaces the library after backing it up in turn. *Delete* erases one you no longer need.
- When a new version is published, Trait64 offers it; the version button, bottom right, changes colour.
- **Sync between devices** (*File → Sync between devices…*): choose a folder you already sync (Syncthing, Nextcloud, Dropbox…) and a passphrase of at least eight characters, the same on every device. Trait64 leaves an AES-256 encrypted bundle there: repertoires, studies, profiles, accounts (without their tokens), layouts and display settings. Each sync first receives what the other device left, removing nothing, then leaves everything. No Trait64 server is involved.
- **Without a shared folder**: the same window takes the address of a WebDAV server (Nextcloud, ownCloud, a NAS) or an FTP one, with your user name. Prefer https:// or ftps://. If another device has been there meanwhile, nothing is overwritten: sync again.

Your data is in the folder shown in *Settings*; the library is `library.sqlite`.
- **Without a window**: in a terminal, `trait64 import games.pgn`, `trait64 export -o all.pgn` and `trait64 analyse games.pgn -o report.pgn --time 500`; `trait64 --help` lists the options.
- **Copy to a USB stick** (*Settings → Accounts and data*): choose a folder on the stick; your library is copied there as soon as you plug it in. Wait for the message before removing it.
- **All settings** are in *Settings*, sorted into eight tabs. Type a word in *Search a setting…*: the right tab opens. On an old computer, tick *Economy mode* in *General*.

## If Trait64 does not start

- A window says what is wrong: disk full, unreadable library, another window already open. Nothing is erased without your consent.
- If it closes by itself, start it again: it then does without the graphics card. *Settings → Display without the graphics card* makes this permanent, or undoes it.
- `journal.txt` in the data folder (`~/.local/share/Trait64/Trait64` on Linux) records the last start and `journal-precedent.txt` the one before: attach both when you report the problem.

## Default shortcuts

| Key | Action |
|---|---|
| ← / → | Previous / next move |
| Home / End | Start / end of the line |
| ↑ / ↓ | Previous / next variation |
| Alt+← / Alt+→ | Previous / next game in the list |
| Space | Automatic playback |
| F | Flip the board |
| M | Threat |
| Ctrl+B / F11 | Board only / full screen |
| F9 | Focus: no bars, no messages |
| Ctrl+L | Type a move (“Nf3”, “e4”, “O-O”, or “e2e4”) then Enter |
| Ctrl+V | Paste a FEN position or a PGN game copied elsewhere: it opens on the board |
| Delete | Delete the move and what follows |
| Ctrl+Z / Ctrl+Shift+Z | Undo / redo |
| Ctrl+N / Ctrl+O / Ctrl+S | New study / import / save |
| Ctrl+K | Command palette |

All can be changed in *View → Keyboard shortcuts*.

## Short glossary

- **Accuracy**: from 0 to 100, how well your moves keep the winning chances the best move gave.
- **Backward, isolated, doubled pawn**: a pawn its neighbours can no longer support; one without neighbours; one behind another of its colour.
- **Blunder, mistake, inaccuracy**: a move that loses a lot, clearly or slightly in winning chances (??, ?, ?!).
- **Castling**: king and rook move together; not allowed in check, through check, or once they have moved.
- **Depth**: how many half-moves the engine has looked at.
- **Discovered attack**: a move that opens the line of another piece, which then attacks.
- **ECO**: the code of an opening, from A00 to E99.
- **Elo**: a player's rating; 200 points of difference are worth about three points out of four.
- **En passant**: a pawn that has just advanced two squares is taken as if it had advanced only one.
- **Endgame**: the phase with few pieces left, where the king becomes active.
- **EPD and FEN**: a position written as one line of text.
- **Exchange**: the difference between a rook and a minor piece.
- **Fianchetto**: the bishop developed to b2, g2, b7 or g7.
- **Fork**: one piece attacking two at once.
- **Gambit**: a pawn offered in the opening to gain time.
- **Increment**: the seconds added to the clock on every move.
- **Material advantage**: the difference in value between both sides' pieces (pawn 1, knight and bishop 3, rook 5, queen 9).
- **Open file**: a file without pawns; rooks love it.
- **Opposition**: kings face to face; the side not to move holds it.
- **Outpost**: an advanced square, held by a pawn, from which no enemy pawn can chase a piece.
- **Passed pawn**: a pawn that no enemy pawn can stop any more.
- **Pawn structure**: the skeleton of the position, where the plans come from.
- **PGN**: the text format of chess games, read by every program.
- **Pin**: a piece that cannot move without exposing a more valuable one, or the king.
- **Repertoire**: the moves you have chosen to play in the opening.
- **Review**: the engine going through a whole game and grading each move.
- **Sacrifice**: material given for an attack, a position or a promotion.
- **Skewer**: an attack along a line where the valuable piece steps aside and gives up the one behind.
- **Stalemate**: the player to move has no move and is not in check; the game is drawn.
- **Syzygy tablebases**: every endgame with few pieces, solved.
- **Tempo**: a unit of time; gaining one means a useful move the opponent must answer.
- **Threefold repetition**: the same position three times; a player may claim a draw.
- **Transposition**: the same position reached by another order of moves.
- **Zeitnot**: being short of time on the clock.
- **Zugzwang**: having to move when every move spoils the position.

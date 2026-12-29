# Trait64 or ChessBase?

A short, honest answer for players who know ChessBase and wonder whether a free program can
replace it. The feature-by-feature table, with sources, is in the
[full comparison](COMPARISON.md) (French).

## In one minute

**Choose ChessBase** if you prepare professionally against titled players, if you need its
annotated Mega Database and its online services every day, or if your coach and your team share
everything in that ecosystem.

**Choose Trait64** if you want a real database on Linux, macOS or Android as well as Windows, if
you would rather not pay or create an account, if you want your own games compared with your
repertoire, or if you simply want your files to stay yours.

You can also use both: they read the same files.

## Side by side

| | Trait64 | ChessBase 18 |
| --- | --- | --- |
| Price | free, open source (AGPL) | paid, proprietary |
| Systems | Linux, Windows, macOS, Android | Windows |
| Account | never needed | for the cloud services |
| Reads `.cbh`, `.2cbh`, `.cbv`, `.cbz` | yes | yes |
| Writes `.cbh` | yes, see the limits below | yes |
| Reads SCID `.si3`, `.si4`, `.si5` | yes | no |
| Opening books | Polyglot, `.ctg`, `.abk`, `.bkt` | `.ctg` |
| Search | players, ratings, dates, positions, pawn structures, manoeuvres, endgames, CQL | the same family of searches, more refined |
| Reference games | collections, broadcasts, TWIC and the Lichess elite database, downloaded on demand | Mega Database (paid), online database |
| Engines | any UCI engine | any UCI engine |
| Where you leave your own repertoire | shown for every game, with what it cost | no direct equivalent |
| Training questions in studies | same format as ChessBase | yes |

## Moving your databases over

1. **File → Open**, or drop the `.cbh`, `.2cbh`, `.cbv` or `.cbz` file on the window. Keep the
   sibling files (`.cbg`, `.cba`, `.cbp`…) next to it.
2. Trait64 reads the file without changing it and copies the games into its own library:
   variations, comments, symbols, coloured squares and arrows come along.
3. Books in `.ctg` format open as they are.

## Going back

In the library, select the database, choose **Database → Export this database…**, then the ChessBase or SCID file type.
PGN is always available too, and is the safest way to move games between programs.

Two limits to know about:

- The `.cbh` files are written from public descriptions of the format and checked by reading
  them back with Trait64. They have not been opened in ChessBase itself, for lack of a
  licence. If one does not open, please
  [tell us](https://github.com/SimzyGit/Trait64/issues/new/choose) and use PGN meanwhile.
- Chess960 games are left out of `.cbh` and `.si4` exports; Trait64 says how many.

## What ChessBase does better

- Annotated games by strong players in quantity, and a curated database updated every week.
- Decades of refinement in search and reports for professional preparation.
- Its cloud: shared databases, online training, video courses.

## What Trait64 does better

- It runs on your computer, whatever the system, and on an Android phone.
- It ties things together: your Lichess, Chess.com and over-the-board games, your repertoire, your
  mistakes turned into exercises that come back until you know them.
- Its library is a plain SQLite file, backed up automatically, and everything leaves as PGN.

ChessBase is a trademark of ChessBase GmbH. Trait64 is an independent project with no connection to it.

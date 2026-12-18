**Title:** Does your repertoire survive your own games? Check it in one click

**Intro:** Learning lines is not enough: you have to actually play them, and know where opponents take you out of them. Trait64 cross-checks your repertoire, your games and your next opponent's games.

**Cover image:** `docs/screenshots/openings-en.png`

**Topics:** Opening · Analysis · Software Development · Lichess

---

We have all been there: hours spent on a line, and in the game you play something else on move eight without noticing. Or the opponent answers with a move you never prepared, and it is always the same one.

That information exists: it is in your games. It just needs to be cross-checked with your repertoire. That is what **Trait64**, the free program introduced in the previous posts, does, because your repertoire and your games live in the same place, on your own computer.

## Building a repertoire

In Trait64, a repertoire is a **study** with its variations. You can build it in three ways:

- type it move by move on the board;
- import a PGN, such as an exported Lichess study;
- import a **whole folder at once** from En Croissant or Pawn Appétit, compressed PGNs included.

**Transpositions** are recognised: a position reached by two paths shares its answers and its reviews.

## The question that matters: where do I leave it?

On the repertoire page, Trait64 looks at the games you have already imported, such as your synced Lichess games, and shows **where you leave your own preparation**:

- at which move;
- in how many games;
- with what result;
- and what was planned instead.

I have not found this feature in ChessBase, Scid or En Croissant. For me, it is the most useful one in the program.

## Filling the gaps

- **Estimated coverage**: the share of games in your library that stay inside the repertoire until the end of your preparation.
- **Replies to prepare**: opponent moves found in the library but missing from your repertoire, from most to least frequent.
- A **Prepare the biggest gap** button takes you straight to the position that knocks you out most often.
- **Two repertoires compared**: the positions where your prepared moves differ, useful for merging or for comparing with a friend.

To remember it all, each repertoire position becomes a **spaced-repetition card**. The tracking separates what you have memorised from what you keep forgetting.

## The tree and the position report

The opening tree draws its statistics **from your database**: your games, a masters collection, or both. The **position report** goes further:

- moves played and their score;
- a breakdown **by player strength**, because a move that works at 1500 does not necessarily work at 2200;
- model games.

Alongside, the **Lichess** tab shows what is played in the same position on Lichess or among masters, and cloud analysis gives the engine's view without computing anything.

![Explorer on your own database](https://raw.githubusercontent.com/SimzyGit/Trait64/main/docs/screenshots/openings-en.png)

## Preparing for an opponent

Before a club or tournament game, **Prepare a player…** takes a name, an online username or a FIDE ID, then:

- downloads their online games; preparing again only fetches the new ones;
- shows their repertoire with White and with Black, and their scores;
- lists their **weaknesses**, the openings where they score badly;
- and above all, checks them **against your repertoire**: how many of their games go through your lines, and at which move they leave them ("move 7: Bc4 instead of Be2").

Everything exports to a **PDF dossier**, to reread on the train.

## The classics

- **Automatic ECO** classification of untagged games.
- **Polyglot books**, read and write.
- **Novelty detection**: the first move of a game that is not in your database.
- **Similar positions** and **plans** for a pawn structure: what strong players do in this kind of position.

## Try it

Trait64 is free, open source and account-free, on Linux, Windows and macOS: [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

Next post: **coach mode, for clubs and teachers.**

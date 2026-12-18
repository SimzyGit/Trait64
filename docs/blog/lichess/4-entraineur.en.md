**Title:** Trait64's coach mode: turn a study into a scored exercise

**Intro:** For teachers, clubs and self-learners: write a question on a move, add hints and points, and let the program explain mistakes. Then send the exercise to your students as a web page.

**Cover image:** `docs/social-preview.png`

**Topics:** Tutorial · Software Development · Lichess · Strategy

---

Lichess studies are wonderful for showing an idea. But students learn most by **searching** for the move, getting it wrong, and understanding why. ChessBase has long offered "training questions" inside games; free programs had nothing equivalent.

**Trait64** fills that gap. Here is how it works, on a beginner's example.

## 1. Start from a study

Any study will do:

- one written in Trait64;
- a **Lichess study**: on Lichess, download it as PGN, then import that PGN on Trait64's **Studies** page;
- a **book**: Trait64 turns an EPUB, a PDF or an HTML page into a study, one chapter per chapter.

Take `1.e4 e5 2.Nf3`. We want the student to find **2.Nf3** and understand why **2.Qh5** is premature.

## 2. Write the question

Go to the move **2.Nf3**, then **Training → Write the question…**:

- **the question**: "Develop a piece while gaining time.";
- **two hints**, revealed one at a time: "Which piece has not moved yet?", then "Is the e5 pawn defended?";
- **the points** at stake, from 1 to 99;
- **a comment** shown when the student finds it.

Below, the editor lists **the study's other variations at that point**. For each one, you choose:

- **accepted**, with its own points: for example `2.d4`, good but less thematic, worth 2 points;
- or **rejected**, with an explanation: the comment of the `2.Qh5` variation ("Premature: the queen comes out too early") is shown to the student, followed by the refutation, `2…Nc6`.

## 3. What the student sees

**Training → Answer the study's questions.** The study plays through and stops at each question. A panel above the board shows the question, the points available and the tries left.

- The student plays **2.Qh5**: Trait64 replies "Premature: the queen comes out too early. Refutation: Nc6." They lose a point and try again.
- They click **Hint**: the first hint appears, at the cost of a point. The next one reveals the second hint, then the square of the piece to move.
- They find **2.d4**: "Correct.", with that answer's points, and "The study continues with Nf3."

At the end: "Questions finished: 4 point(s) out of 6 (67 %)."

Every missed try and every hint costs a point. It is simple, and it pushes you to **think before you move**.

## 4. Send the exercise to your students

In **Game → Export this study**, choose **Standalone HTML page**. You get **a single file**:

- it opens in any browser, even on a phone, even offline;
- the moves to find are hidden;
- the student plays by clicking the piece, then the square;
- hints, explanations and the score work as in the program;
- the page speaks the language of your interface: English, French or Spanish.

Email it, put it on the club website or share it in a group chat. Students have nothing to install.

## 5. ChessBase-compatible

Questions are written in the PGN comments, in **ChessBase format** (`[%tqu …]`):

- a study prepared in ChessBase keeps its questions in Trait64;
- a study written in Trait64 opens with its questions in ChessBase;
- a club where not everyone uses the same program can still share its exercises.

## Who is it for?

- **Teachers and clubs**: a lesson becomes a series of scored exercises that students redo at home.
- **Parents** helping a beginner child.
- **Self-learners**: write questions on your own games and redo them a week later. You learn a lot by writing the hint.

## Try it

Trait64 is free, open source and account-free, on Linux, Windows and macOS: [github.com/SimzyGit/Trait64](https://github.com/SimzyGit/Trait64).

If you use it with a club or students, tell me in the comments what is missing: that kind of feedback is what moves the program forward.

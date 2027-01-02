// SPDX-License-Identifier: AGPL-3.0-or-later
// Les cartes d'entraînement, les leçons d'une étude et ses questions.
#include "controller.h"
#include "helpers.h"
#include "annotations.h"
#include "html_export.h"
#include "move_notation.h"
#include "qr.h"
#include "scheduling.h"
#include <QBuffer>
#include <QFile>
#include <QImage>
#include <QRegularExpression>
#include <QtConcurrent>
#include <algorithm>
#include <cstring>
using t64::require;

void Controller::createCard(const QString &title) {
    try {
        require(!busy_, "Traitement en cours.");
        require(!game_.chess960, "Les cartes de lignes concernent pour le moment les échecs classiques.");
        QStringList moves;
        int n = node_;
        while (!game_.nodes[n].children.empty() && moves.size() < 40) {
            n = game_.nodes[n].children[0];
            moves << qs(game_.nodes[n].uci);
        }
        require(!moves.empty(), "Placez-vous avant le premier coup à apprendre dans une ligne existante.");
        db_->addCard(title.isEmpty() ? "Ma position" : title, qs(game_.nodes[node_].fen), moves.join(' '));
        refreshLibrary();
        emit message(tr("Carte ajoutée à l’entraînement."));
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::startCard(qint64 id) {
    try {
        require(!busy_, "Attendez la fin de l’import avant une révision.");
        if (trainingActive())
            finishTraining();
        checkpoint();
        QVariantMap card;
        for (const auto &c : cards_)
            if (c.toMap()["id"].toLongLong() == id) {
                card = c.toMap();
                break;
            }
        require(!card.empty(), "Carte introuvable.");
        beforeTraining_ = game_;
        beforeNode_ = node_;
        beforeId_ = gameId_;
        beforeDirty_ = dirty_;
        beforeFlipped_ = flipped_;
        cancelReview();
        stopPlaying();
        cardId_ = id;
        solution_ = card["moves"].toString().split(' ', Qt::SkipEmptyParts);
        solutionIndex_ = 0;
        trainingComplete_ = trainingFailed_ = false;
        trainingMistake_.clear();
        game_ = t64::Game(card["fen"].toString().toStdString());
        node_ = 0;
        selected_ = -1;
        flipped_ = game_.boardAt(0).sideToMove() == chess::Color::BLACK;
        game_.tags["White"] = card["title"].toString().toStdString();
        game_.tags["Black"] = "Entraînement";
        forgetEngineLines();
        emit engineChanged();
        refresh();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::copyGuessComment(int node, int ply) {
    const auto line = beforeTraining_.mainline();
    if (ply + 1 < int(line.size())) {
        game_.nodes[node].comment = beforeTraining_.nodes[line[ply + 1]].comment;
        game_.nodes[node].nags = beforeTraining_.nodes[line[ply + 1]].nags;
    }
}
void Controller::startStudyLesson(qint64 source) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        QList<qint64> chapters;
        for (const auto &row : db_->sourceChapters(source))
            chapters << row.toMap()["id"].toLongLong();
        require(!chapters.isEmpty(), "Cette étude n’a pas encore de chapitre.");
        if (trainingActive())
            finishTraining();
        lesson_ = chapters;
        lessonIndex_ = -1;
        lessonFound_ = lessonAsked_ = 0;
        nextLessonChapter();
    } catch (const std::exception &e) {
        lesson_.clear();
        fail(e);
    }
}
void Controller::nextLessonChapter() {
    if (lesson_.isEmpty())
        return;
    try {
        if (guessing_) {
            lessonFound_ += guessFound_;
            lessonAsked_ += guessAsked_;
            guessFound_ = guessAsked_ = 0;
        }
        const bool first = lessonIndex_ < 0;
        while (++lessonIndex_ < lesson_.size()) {
            auto chapter = db_->load(lesson_[lessonIndex_]);
            const auto orientation = QString::fromStdString(chapter.tags["Orientation"]).toLower();
            const bool whiteStarts = chapter.boardAt(0).sideToMove() == chess::Color::WHITE;
            const bool white = orientation == "white" ? true : orientation == "black" ? false : whiteStarts;
            // Rien à trouver de ce côté : le chapitre est sauté plutôt que d'arrêter la leçon.
            if (int(chapter.mainline().size()) - 1 < (white == whiteStarts ? 1 : 2))
                continue;
            lessonAdvancing_ = true;
            // Le premier chapitre ouvre un onglet ; les suivants le remplacent, pour que la
            // leçon n'en ouvre pas un par chapitre.
            if (first)
                replaceGame(std::move(chapter), lesson_[lessonIndex_]);
            else {
                if (trainingActive())
                    finishTraining();
                adoptGame(std::move(chapter), lesson_[lessonIndex_]);
            }
            startGuessing(white);
            lessonAdvancing_ = false;
            return;
        }
        // La leçon est finie : le bilan de tous ses chapitres.
        const int found = lessonFound_, asked = lessonAsked_;
        lessonAdvancing_ = true;
        finishTraining();
        lessonAdvancing_ = false;
        lesson_.clear();
        refresh();
        emit message(counted(tr("Leçon terminée : %1 coup(s) trouvé(s) sur %2.").arg(found).arg(asked)));
    } catch (const std::exception &e) {
        lessonAdvancing_ = false;
        lesson_.clear();
        fail(e);
    }
}
void Controller::startGuessing(bool white) {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        if (trainingActive())
            finishTraining();
        QStringList line;
        for (int n = 0; !game_.nodes[n].children.empty();) {
            n = game_.nodes[n].children.front();
            line << qs(game_.nodes[n].uci);
        }
        const bool whiteStarts = game_.boardAt(0).sideToMove() == chess::Color::WHITE;
        // Le camp choisi doit avoir au moins un coup à chercher.
        require(line.size() >= (white == whiteStarts ? 1 : 2),
                "Cette étude n’a pas de coups à deviner pour ce camp.");
        checkpoint();
        beforeTraining_ = game_;
        beforeNode_ = node_;
        beforeId_ = gameId_;
        beforeDirty_ = dirty_;
        beforeFlipped_ = flipped_;
        cancelReview();
        stopPlaying();
        const auto tags = game_.tags;
        game_ = t64::Game(game_.nodes[0].fen, game_.chess960);
        game_.tags = tags;
        node_ = 0;
        selected_ = -1;
        solution_ = line;
        solutionIndex_ = 0;
        guessing_ = true;
        guessFound_ = guessAsked_ = 0;
        trainingComplete_ = trainingFailed_ = false;
        trainingMistake_.clear();
        flipped_ = !white;
        game_.nodes[0].comment = beforeTraining_.nodes[0].comment;
        if (white != whiteStarts) {
            node_ = game_.play(node_, solution_[0].toStdString());
            copyGuessComment(node_, 0);
            solutionIndex_ = 1;
        }
        forgetEngineLines();
        emit engineChanged();
        refresh();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
// Un code QR en image PNG plutôt qu'en SVG : le SVG demande le greffon d'images de Qt Svg,
// absent de certaines installations, et le code restait alors blanc.
QString Controller::qrImage(const QString &text) {
    const auto grid = t64::qrModules(text.toStdString());
    if (grid.empty())
        return {};
    constexpr int scale = 8;
    const int side = int(grid.size());
    QImage image(side * scale, side * scale, QImage::Format_Grayscale8);
    for (int y = 0; y < side * scale; ++y) {
        auto *line = image.scanLine(y);
        for (int x = 0; x < side * scale; ++x)
            line[x] = grid[size_t(y / scale)][size_t(x / scale)] ? 0 : 255;
    }
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return "data:image/png;base64," + png.toBase64();
}
QVariantMap Controller::positionQr() const {
    const auto url = qs(t64::lichessAnalysisUrl(game_.nodes[node_].fen, game_.chess960));
    return {{"url", url}, {"image", qrImage(url)}};
}
void Controller::setMoveTitle(const QString &title) {
    if (trainingActive() || node_ == 0)
        return;
    remember();
    static const QRegularExpression marker("\\s*\\[%title\\s+[^\\]]*\\]");
    auto comment = qs(game_.nodes[node_].comment);
    comment.remove(marker);
    // Les crochets fermeraient la commande ou en ouvriraient une : ils deviennent des
    // parenthèses.
    const auto clean = QString(title).replace('[', '(').replace(']', ')').simplified().left(200);
    if (!clean.isEmpty())
        comment = "[%title " + clean + "] " + comment;
    game_.nodes[node_].comment = comment.trimmed().toStdString();
    refresh(true);
}
void Controller::toggleDiagram() {
    if (trainingActive() || node_ == 0)
        return;
    remember();
    auto &nags = game_.nodes[node_].nags;
    if (const auto found = std::find(nags.begin(), nags.end(), t64::diagramNag); found != nags.end())
        nags.erase(found);
    else
        nags.push_back(t64::diagramNag);
    refresh(true);
}
void Controller::toggleQuestion() {
    if (trainingActive() || node_ == 0)
        return;
    remember();
    static const QRegularExpression marker("\\s*\\[%tqu\\s+[^\\]]*\\]");
    auto comment = qs(game_.nodes[node_].comment);
    if (comment.contains(marker))
        comment.remove(marker);
    else
        comment += " [%tqu 1]";
    game_.nodes[node_].comment = comment.trimmed().toStdString();
    refresh(true);
}
// Joue le coup à trouver, puis ceux qui suivent jusqu'à la prochaine question, chacun avec
// son commentaire : celui d'avant une question en est souvent l'énoncé.
void Controller::advanceQuestions() {
    const auto line = beforeTraining_.mainline();
    const auto playNext = [&] {
        node_ = game_.play(node_, solution_[solutionIndex_].toStdString());
        const auto &original = beforeTraining_.nodes[line[solutionIndex_ + 1]];
        static const QRegularExpression marker("\\s*\\[%tqu\\s+[^\\]]*\\]");
        game_.nodes[node_].comment = qs(original.comment).remove(marker).trimmed().toStdString();
        game_.nodes[node_].nags = original.nags;
        ++solutionIndex_;
    };
    const auto isQuestion = [&](int index) {
        return qs(beforeTraining_.nodes[line[index + 1]].comment).contains("[%tqu");
    };
    if (solutionIndex_ < solution_.size() && questionTries_ > 0)
        playNext(); // le coup qui vient d'être cherché
    questionTries_ = hintsUsed_ = 0;
    while (solutionIndex_ < solution_.size() && !isQuestion(solutionIndex_))
        playNext();
    trainingComplete_ = solutionIndex_ >= solution_.size();
    question_.reset();
    if (!trainingComplete_)
        question_ = t64::trainingQuestion(beforeTraining_.nodes[line[solutionIndex_ + 1]].comment,
                                          solution_[solutionIndex_].toStdString());
    if (!trainingComplete_)
        flipped_ = game_.boardAt(node_).sideToMove() == chess::Color::BLACK;
    selected_ = -1;
    refresh();
    if (trainingComplete_)
        keepLessonScore();
    if (trainingComplete_)
        emit message(counted(tr("Questions terminées : %1 point(s) sur %2 (%3 %).")
                         .arg(guessFound_)
                         .arg(guessAsked_)
                         .arg(guessAsked_ ? guessFound_ * 100 / guessAsked_ : 0)));
}
// La page HTML d'une étude, dans la langue de l'interface : elle part chez des élèves.
std::string Controller::studyPage(const t64::Game &game) const {
    const QHash<QString, QString> words{
        {"Étude", tr("Étude")}, {"Début", tr("Début")}, {"Coup précédent", tr("Coup précédent")},
        {"Coup suivant", tr("Coup suivant")}, {"Fin", tr("Fin")}, {"Retourner", tr("Retourner")},
        {"Indice", tr("Indice")}, {"Voir la réponse", tr("Voir la réponse")},
        {"Étude exportée de Trait64 — flèches ← → pour parcourir, clic sur un coup pour y aller ; à une "
         "question, cliquez la pièce puis sa case.",
         tr("Étude exportée de Trait64 — flèches ← → pour parcourir, clic sur un coup pour y aller ; à une "
            "question, cliquez la pièce puis sa case.")},
        {"Trouvez le meilleur coup.", tr("Trouvez le meilleur coup.")},
        {"Score : %1 / %2", tr("Score : %1 / %2")}, {"Bonne réponse.", tr("Bonne réponse.")},
        {"L’étude continue par %1.", tr("L’étude continue par %1.")},
        {"Réfutation : %1.", tr("Réfutation : %1.")}, {"Ce n’est pas ce coup.", tr("Ce n’est pas ce coup.")},
        {"Encore %1 essai(s).", counted(tr("Encore %1 essai(s)."))},
        {"Le coup à trouver était %1.", tr("Le coup à trouver était %1.")},
        {"La pièce à jouer est en %1.", tr("La pièce à jouer est en %1.")},
        {"Réponse : %1.", tr("Réponse : %1.")},
        {"Position finale sur Lichess", tr("Position finale sur Lichess")}, {"ouvrir", tr("ouvrir")}};
    const auto language = t64::UiTranslator::resolve(settings_.value("language", "auto").toString());
    return t64::studyHtml(
        game, [&](const std::string &text) { return words.value(qs(text), qs(text)).toStdString(); },
        language.toStdString(), [&](const std::string &san) { return moveText(san).toStdString(); });
}

QString Controller::questionMistake(const QString &uci) const {
    if (!question_)
        return {};
    // L'explication de l'entraîneur d'abord, sinon le commentaire de la variante de l'étude
    // qui commence par ce coup ; puis la réponse que donne cette variante.
    QString why;
    for (const auto &answer : question_->answers)
        if (answer.points == 0 && QString::fromStdString(answer.uci) == uci && !answer.feedback.empty())
            why = QString::fromStdString(answer.feedback).simplified();
    const auto &parent = beforeTraining_.nodes[beforeTraining_.mainline()[solutionIndex_]];
    for (int child : parent.children) {
        const auto &node = beforeTraining_.nodes[child];
        if (qs(node.uci) != uci)
            continue;
        if (why.isEmpty())
            why = t64::withoutMarkers(qs(node.comment)).simplified();
        static const QRegularExpression closed("[.!?…]$");
        if (!why.isEmpty() && !why.contains(closed))
            why += '.';
        if (!node.children.empty())
            why += (why.isEmpty() ? "" : " ") +
                   tr("Réfutation : %1.").arg(moveText(beforeTraining_.nodes[node.children.front()].san));
        break;
    }
    return why;
}
void Controller::questionHint() {
    if (!questions_ || trainingComplete_ || !question_ || solutionIndex_ >= solution_.size())
        return;
    if (hintsUsed_ < int(question_->hints.size())) {
        ++hintsUsed_;
        refresh();
        return;
    }
    // Plus d'indice écrit : la case de la pièce à jouer.
    if (hintsUsed_ == int(question_->hints.size())) {
        ++hintsUsed_;
        refresh();
    }
    emit message(tr("La pièce à jouer est en %1.").arg(solution_[solutionIndex_].left(2)));
}
QVariantMap Controller::questionEditor() const {
    if (node_ == 0 || trainingActive())
        return {};
    const auto &node = game_.nodes[node_];
    const auto question = t64::trainingQuestion(node.comment, node.uci);
    QVariantMap out{{"marked", question.has_value()}, {"move", qs(node.san)}};
    const t64::TrainingAnswer *own = nullptr;
    if (question)
        for (const auto &answer : question->answers)
            if (answer.uci == node.uci)
                own = &answer;
    out["text"] = question ? QString::fromStdString(question->text) : QString();
    out["hint1"] = question && !question->hints.empty() ? QString::fromStdString(question->hints[0]) : QString();
    out["hint2"] = question && question->hints.size() > 1 ? QString::fromStdString(question->hints[1]) : QString();
    out["points"] = own ? own->points : 3;
    out["feedback"] = own ? QString::fromStdString(own->feedback) : QString();
    // Les autres coups de la position : ceux que l'entraîneur a écrits en variante.
    QVariantList others;
    for (int child : game_.nodes[node.parent].children) {
        if (child == node_)
            continue;
        const auto &other = game_.nodes[child];
        QVariantMap row{{"uci", qs(other.uci)}, {"san", qs(other.san)}, {"accepted", false}, {"points", 3},
                        {"feedback", QString()}};
        if (question)
            for (const auto &answer : question->answers)
                if (answer.uci == other.uci)
                    row = QVariantMap{{"uci", qs(other.uci)},
                                      {"san", qs(other.san)},
                                      {"accepted", answer.points > 0},
                                      {"points", answer.points > 0 ? answer.points : 3},
                                      {"feedback", QString::fromStdString(answer.feedback)}};
        others << row;
    }
    out["others"] = others;
    return out;
}
void Controller::setQuestion(const QVariantMap &edited) {
    if (trainingActive() || node_ == 0)
        return;
    remember();
    auto &node = game_.nodes[node_];
    std::optional<t64::TrainingQuestion> question;
    if (edited.value("marked").toBool()) {
        question.emplace();
        question->text = edited.value("text").toString().simplified().toStdString();
        for (const char *key : {"hint1", "hint2"})
            if (const auto hint = edited.value(key).toString().simplified(); !hint.isEmpty())
                question->hints.push_back(hint.toStdString());
        question->answers.push_back({node.uci, edited.value("feedback").toString().simplified().toStdString(),
                                     std::clamp(edited.value("points", 3).toInt(), 1, 99)});
        for (const auto &row : edited.value("others").toList()) {
            const auto other = row.toMap();
            const auto feedback = other.value("feedback").toString().simplified().toStdString();
            if (other.value("accepted").toBool())
                question->answers.push_back({other.value("uci").toString().toStdString(), feedback,
                                             std::clamp(other.value("points", 3).toInt(), 1, 99)});
            else if (!feedback.empty())
                question->answers.push_back({other.value("uci").toString().toStdString(), feedback, 0});
        }
    }
    node.comment = t64::withTrainingQuestion(node.comment, question, node.uci);
    refresh(true);
}
void Controller::startQuestions() {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        if (trainingActive())
            finishTraining();
        QStringList line;
        bool any = false;
        for (int n = 0; !game_.nodes[n].children.empty();) {
            n = game_.nodes[n].children.front();
            line << qs(game_.nodes[n].uci);
            any = any || qs(game_.nodes[n].comment).contains("[%tqu");
        }
        require(any, "Cette étude n’a pas de question d’entraînement : marquez d’abord un coup à trouver.");
        checkpoint();
        beforeTraining_ = game_;
        beforeNode_ = node_;
        beforeId_ = gameId_;
        beforeDirty_ = dirty_;
        beforeFlipped_ = flipped_;
        cancelReview();
        stopPlaying();
        const auto tags = game_.tags;
        game_ = t64::Game(game_.nodes[0].fen, game_.chess960);
        game_.tags = tags;
        game_.nodes[0].comment = beforeTraining_.nodes[0].comment;
        node_ = 0;
        solution_ = line;
        solutionIndex_ = 0;
        guessing_ = questions_ = true;
        guessFound_ = guessAsked_ = 0;
        questionTries_ = 0;
        trainingComplete_ = trainingFailed_ = false;
        trainingMistake_.clear();
        forgetEngineLines();
        emit engineChanged();
        advanceQuestions();
        emit showAnalysis();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::revealCard() {
    if (!trainingActive() || trainingComplete_ || seriesStrict())
        return;
    if (guessing_) {
        // Montrer revient à ne pas avoir trouvé : le coup est compté manqué, puis joué.
        move("0000");
        return;
    }
    trainingFailed_ = true;
    if (!repertoireExercise_.isEmpty()) {
        revealRepertoireAnswer();
        return;
    }
    QStringList san;
    auto g = game_;
    int n = node_;
    for (int i = solutionIndex_; i < solution_.size(); ++i) {
        n = g.play(n, solution_[i].toStdString());
        san << qs(g.nodes[n].san);
    }
    emit message(tr("Solution : ") + san.join(' '));
}
void Controller::revealRepertoireAnswer() {
    QStringList answers;
    for (const auto &answer : repertoireExercise_.value("answers").toList())
        answers << answer.toMap()["san"].toString();
    emit message(tr("Réponses préparées : ") + answers.join(", "));
}
void Controller::retryTraining() {
    trainingMistake_.clear();
    refresh();
}
void Controller::continueTraining() {
    if (!trainingActive() || trainingComplete_ || guessing_ || !repertoireExercise_.isEmpty() ||
        solutionIndex_ >= solution_.size())
        return;
    trainingFailed_ = true;
    move(solution_[solutionIndex_]);
}
void Controller::finishTraining() {
    trainingMistake_.clear();
    studiedLesson_.clear();
    if (rushActive())
        endRush(tr("Course arrêtée."));
    if (sprint_.value("active").toBool())
        endSprint(tr("Course arrêtée."));
    if (seriesActive())
        leaveSeries();
    // Arrêter l'entraînement arrête la leçon ; passer au chapitre suivant, non.
    if (!lessonAdvancing_)
        lesson_.clear();
    if (!trainingActive())
        return;
    game_ = beforeTraining_;
    node_ = beforeNode_;
    gameId_ = beforeId_;
    dirty_ = beforeDirty_;
    flipped_ = beforeFlipped_;
    cardId_ = 0;
    guessing_ = questions_ = false;
    puzzleId_ = 0;
    puzzle_.clear();
    repertoireExercise_.clear();
    trainingComplete_ = false;
    selected_ = -1;
    refresh();
}
void Controller::deleteCard(qint64 id) {
    try {
        require(!busy_, "Traitement en cours.");
        if (cardId_ == id)
            finishTraining();
        db_->deleteCard(id);
        refreshLibrary();
    } catch (const std::exception &e) {
        fail(e);
    }
}
void Controller::loadExamples() {
    QFile f(":/assets/demo.pgn");
    if (f.open(QIODevice::ReadOnly))
        importBytes(f.readAll());
}
void Controller::verifyDatabase() {
    try {
        require(!busy_, "Attendez la fin du traitement.");
        const auto path = db_->path();
        const auto canceled = cancelTask_;
        canceled->store(false);
        auto future = QtConcurrent::run([path, canceled] {
            ImportResult r;
            r.operation = "verify";
            try {
                t64::Database database(path);
                r.detail = database.integrity(canceled);
            } catch (const std::exception &e) {
                r.error = QString::fromUtf8(e.what());
            }
            r.canceled = canceled->load();
            return r;
        });
        busy_ = verifying_ = true;
        taskProgress_->store(0);
        taskPoll_.start();
        importer_.setFuture(future);
        emit busyChanged();
    } catch (const std::exception &e) {
        fail(e);
    }
}

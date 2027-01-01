// SPDX-License-Identifier: AGPL-3.0-or-later
// Les leçons livrées avec le logiciel : 50 parties commentées par Capablanca et Tarrasch, où
// l'on cherche les coups qui comptent, et un parcours de 36 finales, à lire puis à jouer.
#include "controller.h"
#include "move_notation.h"
#include "training.h"
#include "ui_translator.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>
#include <stdexcept>

namespace {
// Le fichier ne se lit qu'une fois, à la première ouverture.
const QVariantMap &lessonFile() {
    static const QVariantMap content = [] {
        QFile file(":/assets/lessons/lessons.json");
        return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object().toVariantMap()
                                              : QVariantMap();
    }();
    return content;
}

QVariantMap lessonOf(const QString &id) {
    for (const auto *part : {"games", "endgames"})
        for (const auto &each : lessonFile()[part].toList())
            if (each.toMap()["id"].toString() == id)
                return each.toMap();
    throw std::runtime_error("Leçon introuvable.");
}

// Français, anglais ou portugais ; les autres langues lisent l'anglais.
QVariantMap wording(const QVariantMap &lesson, const QString &language) {
    return lesson[lesson.contains(language) ? language : QString("en")].toMap();
}

t64::Game parsed(const QVariantMap &words, const QString &fen = {}) {
    auto pgn = words["pgn"].toString();
    if (!fen.isEmpty())
        pgn = "[SetUp \"1\"]\n[FEN \"" + fen + "\"]\n\n" + pgn + " *";
    auto games = t64::parsePgn(pgn.toStdString(), 1);
    if (games.empty())
        throw std::runtime_error("Leçon illisible.");
    return std::move(games.front());
}

// Les commentaires d'époque, traduits, prennent la place des originaux dans la même partie.
QVariantMap withNotes(QVariantMap words, const QStringList &notes, int notation) {
    static const QRegularExpression comment("\\{[^}]*\\}");
    const auto pgn = words["pgn"].toString();
    QString text;
    qsizetype from = 0;
    auto found = comment.globalMatch(pgn);
    for (const auto &note : notes) {
        if (!found.hasNext())
            break;
        const auto old = found.next();
        text += pgn.mid(from, old.capturedStart() - from) + '{' + t64::displayMoves(note, notation) + '}';
        from = old.capturedEnd();
    }
    words["pgn"] = text + pgn.mid(from);
    return words;
}
} // namespace

QString Controller::lessonLanguage() const {
    return t64::UiTranslator::resolve(settings_.value("language", "auto").toString());
}

QVariantMap Controller::lessonCatalogue() const {
    const auto language = lessonLanguage();
    const auto scores = settings_.value("lessonScores").toMap();
    const auto results = endgameResults();
    QVariantMap catalogue;
    for (const auto *part : {"games", "endgames"}) {
        QVariantList list;
        for (const auto &each : lessonFile()[part].toList()) {
            const auto lesson = each.toMap();
            const auto words = wording(lesson, language);
            const auto id = lesson["id"].toString();
            list << QVariantMap{{"id", id},
                                {"title", words["title"]},
                                {"part", words["part"]},
                                {"theme", words["theme"]},
                                {"score", scores.value(id, -1)},
                                {"wins", results["course:" + id].toMap()["wins"].toInt()}};
        }
        catalogue[part] = list;
    }
    return catalogue;
}

QVariantMap Controller::lessonText(const QString &id) const {
    try {
        const auto lesson = lessonOf(id);
        const auto words = wording(lesson, lessonLanguage());
        QVariantMap text{{"id", id}, {"source", lesson["source"]}, {"url", lesson["url"]}};
        for (const auto *key : {"title", "theme", "intro", "summary", "part"})
            text[key] = words[key];
        if (lesson.contains("fen")) {
            text["fen"] = lesson["fen"];
            text["white"] = lesson["white"];
            text["goal"] = lesson["goal"];
        } else {
            text["questions"] = lesson["questions"].toList().size();
            text["players"] = QString("%1 – %2, %3 %4 · %5")
                                  .arg(lesson["white"].toString(), lesson["black"].toString(),
                                       lesson["event"].toString(), lesson["year"].toString(), lesson["result"].toString());
        }
        return text;
    } catch (const std::exception &) {
        return {};
    }
}

void Controller::openLesson(const QString &id, bool questions) {
    try {
        const auto lesson = lessonOf(id);
        const auto language = lessonLanguage();
        const auto words = wording(lesson, language);
        auto game = lesson.contains("fen")
                        ? parsed(words, lesson["fen"].toString())
                        : parsed(words.contains("pgn")
                                     ? words
                                     : withNotes(wording(lesson, "en"), words["notes"].toStringList(), frenchNotation()));
        if (lesson.contains("fen")) {
            game.tags["White"] = words["title"].toString().toStdString();
            game.tags["Event"] = words["part"].toString().toStdString();
        } else {
            game.tags["White"] = lesson["white"].toString().toStdString();
            game.tags["Black"] = lesson["black"].toString().toStdString();
            game.tags["Event"] = lesson["event"].toString().toStdString();
            game.tags["Date"] = lesson["year"].toString().toStdString() + ".??.??";
            game.tags["Result"] = lesson["result"].toString().toStdString();
            game.tags["Annotator"] = lesson["annotator"].toString().toStdString();
        }
        const auto intro = words["intro"].toString().toStdString();
        auto &first = game.nodes[0].comment;
        first = first.empty() ? intro : intro + "\n\n" + first;
        const auto line = game.mainline();
        if (!lesson.contains("fen")) {
            const auto asked = words["ask"].toList();
            const auto marked = lesson["questions"].toList();
            for (int i = 0; i < marked.size(); ++i) {
                const auto mark = marked[i].toMap();
                const int ply = mark["ply"].toInt();
                if (ply < 1 || ply >= int(line.size()))
                    continue;
                auto &node = game.nodes[line[ply]];
                const auto &board = game.boardOf(node.parent);
                t64::TrainingQuestion question;
                question.text = asked.value(i).toString().toStdString();
                for (const auto &best : mark["best"].toList()) {
                    const auto move = chess::uci::parseSan(board, best.toString().toStdString());
                    question.answers.push_back({chess::uci::moveToUci(move), "", 3});
                }
                const bool played = question.answers.empty() ||
                                    std::any_of(question.answers.begin(), question.answers.end(),
                                                [&](const auto &answer) { return answer.uci == node.uci; });
                if (!played)
                    question.answers.push_back(
                        {node.uci, tr("C’est le coup de la partie, mais le commentateur en préfère un autre.").toStdString(), 1});
                node.comment = t64::withTrainingQuestion(node.comment, question, node.uci);
            }
            // Le bilan se lit au dernier coup.
            auto &last = game.nodes[line.back()].comment;
            last += (last.empty() ? "" : "\n\n") + words["summary"].toString().toStdString();
        }
        replaceGame(std::move(game));
        emit showAnalysis();
        if (questions) {
            startQuestions();
            studiedLesson_ = trainingActive() ? id : QString();
        }
    } catch (const std::exception &e) {
        fail(e);
    }
}

void Controller::playLesson(const QString &id) {
    try {
        const auto lesson = lessonOf(id);
        startEndgame("course:" + id, lesson["fen"].toString(), lesson["white"].toBool(),
                     lesson["goal"] == "draw" ? "hold" : "win", 0);
    } catch (const std::exception &e) {
        fail(e);
    }
}

// Appelé quand la dernière question d'une leçon a reçu sa réponse : le meilleur score reste.
void Controller::keepLessonScore() {
    if (studiedLesson_.isEmpty())
        return;
    const int score = guessAsked_ ? int(guessFound_ * 100 / guessAsked_) : 0;
    auto scores = settings_.value("lessonScores").toMap();
    scores[studiedLesson_] = std::max(score, scores.value(studiedLesson_, 0).toInt());
    settings_.setValue("lessonScores", scores);
    studiedLesson_.clear();
    if (childMode())
        giveStars(score >= 80 ? 3 : score >= 50 ? 2 : 1);
    emit lessonsChanged();
}

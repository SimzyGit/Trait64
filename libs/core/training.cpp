// SPDX-License-Identifier: AGPL-3.0-or-later
#include "training.h"
#include <algorithm>
#include <charconv>
#include <regex>

namespace t64 {
namespace {
const std::regex &marker() {
    static const std::regex pattern(R"(\s*\[%tqu\s+([^\]]*)\])");
    return pattern;
}
bool isMove(const std::string &token) {
    static const std::regex move("[a-h][1-8][a-h][1-8][qrbn]?");
    return std::regex_match(token, move);
}
// Une chaîne entre guillemets : ni guillemet droit, ni crochet, ni saut de ligne,
// qui casseraient la marque en PGN.
std::string quoted(std::string text) {
    std::replace(text.begin(), text.end(), '"', '\'');
    std::replace(text.begin(), text.end(), '[', '(');
    std::replace(text.begin(), text.end(), ']', ')');
    std::replace(text.begin(), text.end(), '\n', ' ');
    return '"' + text + '"';
}
} // namespace

std::optional<TrainingQuestion> trainingQuestion(const std::string &comment, const std::string &uci) {
    std::smatch found;
    if (!std::regex_search(comment, found, marker()))
        return std::nullopt;
    // Les jetons : des chaînes entre guillemets ou des nombres, séparés par des virgules.
    std::vector<std::string> tokens;
    static const std::regex token(R"re("([^"]*)"|(-?\d+))re");
    const std::string body = found[1];
    for (auto it = std::sregex_iterator(body.begin(), body.end(), token); it != std::sregex_iterator(); ++it)
        tokens.push_back((*it)[1].matched ? (*it)[1].str() : (*it)[2].str());
    TrainingQuestion question;
    // Le premier bloc de langue seulement : ChessBase en écrit un par langue, à la suite.
    if (tokens.size() >= 4 && !isMove(tokens[0])) {
        question.text = tokens[1];
        for (size_t i = 2; i < 4; ++i)
            if (!tokens[i].empty())
                question.hints.push_back(tokens[i]);
        for (size_t i = 4; i + 2 < tokens.size() && isMove(tokens[i]); i += 3) {
            const auto &digits = tokens[i + 2];
            int points = 0;
            std::from_chars(digits.data(), digits.data() + digits.size(), points);
            question.answers.push_back({tokens[i], tokens[i + 1], std::clamp(points, 0, 99)});
        }
    }
    int best = 0;
    for (const auto &answer : question.answers)
        best = std::max(best, answer.points);
    const auto own = std::find_if(question.answers.begin(), question.answers.end(),
                                  [&](const TrainingAnswer &a) { return a.uci == uci; });
    if (own == question.answers.end())
        question.answers.insert(question.answers.begin(), {uci, "", best ? best : 3});
    else if (own->points == 0)
        own->points = best ? best : 3;
    return question;
}

std::string withTrainingQuestion(const std::string &comment, const std::optional<TrainingQuestion> &question,
                                 const std::string &uci) {
    auto out = std::regex_replace(comment, marker(), "");
    out.erase(0, out.find_first_not_of(' '));
    if (!question)
        return out;
    std::string mark;
    const bool plain = question->text.empty() && question->hints.empty() && question->answers.size() <= 1 &&
                       (question->answers.empty() ||
                        (question->answers[0].uci == uci && question->answers[0].feedback.empty() &&
                         question->answers[0].points == 3));
    if (plain) {
        mark = "[%tqu 1]";
    } else {
        mark = "[%tqu \"fr\"," + quoted(question->text);
        for (size_t i = 0; i < 2; ++i)
            mark += "," + quoted(i < question->hints.size() ? question->hints[i] : "");
        auto answers = question->answers;
        if (std::none_of(answers.begin(), answers.end(), [&](const TrainingAnswer &a) { return a.uci == uci; }))
            answers.insert(answers.begin(), {uci, "", 3});
        for (const auto &answer : answers)
            if (isMove(answer.uci))
                mark += "," + quoted(answer.uci) + "," + quoted(answer.feedback) + "," +
                        std::to_string(std::clamp(answer.points, 0, 99));
        mark += "]";
    }
    return out.empty() ? mark : out + " " + mark;
}
} // namespace t64

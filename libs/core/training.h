// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <optional>
#include <string>
#include <vector>

namespace t64 {
// Les questions d'entraînement, posées dans le commentaire du coup à trouver, au format
// que ChessBase écrit en PGN :
//   [%tqu "fr","Énoncé","Indice 1","Indice 2","e2e4","Bravo !",3,"d2d4","Aussi juste",2]
// la langue, l'énoncé, deux indices, puis chaque réponse : le coup, ce qu'on dit à l'élève
// qui le joue et ses points. Une réponse à 0 point est une erreur prévue, avec son
// explication. « [%tqu 1] » marque le coup seul : la réponse est le coup joué, pour 3 points.
struct TrainingAnswer {
    std::string uci, feedback;
    int points = 3;
};
struct TrainingQuestion {
    std::string text;
    std::vector<std::string> hints;
    std::vector<TrainingAnswer> answers;
};
// La question du commentaire, s'il y en a une ; `uci`, le coup à trouver, en est toujours
// une bonne réponse.
std::optional<TrainingQuestion> trainingQuestion(const std::string &comment, const std::string &uci);
// Le commentaire, avec `question` à la place de l'ancienne marque, ou sans marque.
std::string withTrainingQuestion(const std::string &comment, const std::optional<TrainingQuestion> &question,
                                 const std::string &uci);
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
// FSRS, le planificateur de révisions d'Anki (Jarrett Ye, « Free Spaced Repetition Scheduler »,
// version 5, paramètres par défaut) : la mémoire d'une carte tient en deux nombres, sa
// stabilité — les jours au bout desquels il reste 90 % de chances de s'en souvenir — et sa
// difficulté. L'intervalle suivant vise la probabilité de rappel choisie.
#pragma once

namespace t64::fsrs {
struct Memory {
    double stability = 0; // jours ; 0 : carte jamais vue
    double difficulty = 0; // de 1 à 10
};
enum Grade { Again = 1, Hard, Good, Easy };
// La mémoire après une révision, `elapsed` jours après la précédente.
Memory review(const Memory &before, double elapsed, Grade grade);
// La probabilité de se souvenir encore, `elapsed` jours après la dernière révision.
double recall(const Memory &memory, double elapsed);
// Dans combien de jours cette probabilité tombera à `wanted` (entre 0,7 et 0,97) : de 1 à 3650.
int interval(const Memory &memory, double wanted);
// Une carte planifiée par l'ancienne règle : son intervalle vaut stabilité, et la part de ses
// échecs dit sa difficulté.
Memory inherited(int interval, int reviews, int successes);
} // namespace t64::fsrs

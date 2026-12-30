// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

namespace t64 {

// Mémoire vive installée, en mégaoctets, ou 0 si le système ne la révèle pas.
long long installedMemoryMb();

// Ce qu'un moteur prend à cette machine. Light laisse l'ordinateur presque libre ; Balanced,
// la valeur de départ, la moitié des cœurs ; Full, tout sauf un cœur.
enum class EngineShare { Light, Balanced, Full };
int recommendedThreads(EngineShare effort = EngineShare::Balanced);
int recommendedHashMb(EngineShare effort = EngineShare::Balanced);
// Ce que Trait64 proposait avant de lever ses plafonds : un huitième de la mémoire,
// 4 Go au plus. Sert seulement à reconnaître un réglage jamais touché.
int legacyHashMb();

// Les cœurs que Trait64 s'accorde en tout, moteurs et calculs de fond ensemble : le réglage
// « Effort de l'ordinateur ». Équilibré tant que personne n'a rien dit.
void setWorkShare(int threads);
int workShare();
// Le fil appelant passe après les autres programmes, et ne revient plus en arrière : pour les
// fils qui ne servent qu'à calculer.
void yieldToOthers();

// Lecteurs PGN en parallèle. Même raisonnement, mais la lecture sature le disque bien
// avant le processeur : au-delà de huit, on n'y gagne plus rien.
int recommendedImportWorkers();

} // namespace t64

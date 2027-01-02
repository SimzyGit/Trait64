// SPDX-License-Identifier: AGPL-3.0-or-later
// Ce que valent, en moyenne, les joueurs d'un niveau donné : précision par phase, fautes,
// domaines de jeu. Mesuré une fois sur des parties publiques de Lichess déjà analysées
// (juin 2024, données CC0), avec le calcul même du bilan, puis embarqué : rien n'est demandé
// au réseau, rien n'y est envoyé.
#pragma once
#include <array>

namespace t64 {
inline constexpr int lowestPeer = 800, highestPeer = 2400, peerStep = 200;
inline constexpr std::array peerKeys{"all", "opening", "middlegame", "endgame", "blunders", "mistakes", "tactics", "strategy", "conversion", "defense", "endings", "pressure", "pressureErrors", "calmErrors"};
// Dans l'ordre de peerKeys ; entre deux paliers, la droite qui les joint.
std::array<double, peerKeys.size()> peersAt(bool rapid, int elo);
} // namespace t64

// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include "chess.hpp"
#include <string>

namespace t64 {
// Phrase lue à voix haute pour un coup noté en SAN : « Cavalier prend f3, échec ».
// Langues : fr, en, es, de, it, pt, nl ; toute autre retombe sur l'anglais.
std::string spokenMove(const std::string &san, const std::string &language);
// Coup légal (UCI) que désigne une phrase reconnue (« cavalier f3 », « bishop takes c6 »),
// ou une chaîne vide si la phrase ne désigne aucun coup ou en désigne plusieurs.
std::string moveFromSpeech(const chess::Board &board, const std::string &text, const std::string &language,
                           bool chess960 = false);
// Mots attendus par la reconnaissance vocale (grammaire Vosk, tableau JSON) : se limiter
// au vocabulaire des échecs rend un petit modèle bien plus fiable.
std::string speechGrammar(const std::string &language);
} // namespace t64

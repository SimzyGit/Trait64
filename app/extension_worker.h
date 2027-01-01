// SPDX-License-Identifier: AGPL-3.0-or-later
// Une extension tourne dans un autre processus : le même programme, lancé avec ce seul argument.
// Il lit le script et la partie sur son entrée, écrit la réponse sur sa sortie, et s'arrête de
// lui-même s'il prend trop de mémoire.
#pragma once
#include <cstring>
namespace t64 {
inline constexpr char extensionFlag[] = "--extension-worker";
inline bool isExtensionWorker(int argc, char **argv) { return argc == 2 && !std::strcmp(argv[1], extensionFlag); }
int extensionWorker(int argc, char **argv);
} // namespace t64

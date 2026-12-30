// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once
#include <stdexcept>
#include <string>

namespace t64 {
// Une condition sans laquelle on ne continue pas. Le texte est du C, du C++ ou du Qt ; il
// remonte jusqu'à la fenêtre, qui l'affiche dans la langue choisie.
template <class Text> void require(bool ok, const Text &why) {
    if (ok)
        return;
    if constexpr (requires { why.toStdString(); })
        throw std::runtime_error(why.toStdString());
    else
        throw std::runtime_error(std::string(why));
}
} // namespace t64

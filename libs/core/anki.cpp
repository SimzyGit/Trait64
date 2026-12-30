// SPDX-License-Identifier: AGPL-3.0-or-later
#include "anki.h"
#include <set>
#include <sstream>

namespace t64 {
namespace {
// Une tabulation ou un retour à la ligne couperait la carte en deux.
std::string html(const std::string &text) {
    std::string out;
    for (const char c : text)
        out += c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '\n' || c == '\t' || c == '\r' ? " " : std::string(1, c);
    return out;
}
// L'échiquier en tableau : ni image à joindre, ni police à installer, sur ordinateur et téléphone.
std::string board(const std::string &fen, bool white) {
    static const std::string kinds = "kqrbnp";
    static const char *const figures[] = {"♚", "♛", "♜", "♝", "♞", "♟"};
    std::vector<std::string> cells;
    for (const char c : fen.substr(0, fen.find(' '))) {
        if (c >= '1' && c <= '8')
            cells.insert(cells.end(), size_t(c - '0'), "");
        else if (const auto kind = kinds.find(char(c | 32)); c != '/' && kind != std::string::npos)
            cells.push_back(std::string("<span style='color:") + (c < 'a' ? "#fff;text-shadow:0 0 2px #000,0 0 2px #000" : "#000") + "'>" +
                            figures[kind] + "&#xfe0e;</span>");
    }
    if (cells.size() != 64)
        return html(fen);
    std::string out = "<table style='border-collapse:collapse;margin:auto;font-size:28px;line-height:36px;text-align:center'>";
    for (size_t row = 0; row < 8; ++row) {
        out += "<tr>";
        for (size_t column = 0; column < 8; ++column)
            out += std::string("<td style='width:36px;height:36px;padding:0;background:") +
                   ((row + column) % 2 ? "#8aa1b1" : "#dfe5e8") + "'>" + cells[white ? row * 8 + column : 63 - row * 8 - column] + "</td>";
        out += "</tr>";
    }
    return out + "</table>";
}
} // namespace

std::string ankiCards(const Game &repertoire, bool white, const std::string &deck) {
    std::ostringstream out;
    out << "#separator:tab\n#html:true\n#guid column:1\n#deck:" << html(deck) << "\n#notetype:Basic\n";
    std::set<std::string> seen;
    for (const auto &node : repertoire.nodes) {
        const auto turn = node.fen.find(' ');
        if (node.children.empty() || (node.fen[turn + 1] == 'w') != white)
            continue;
        const auto position = node.fen.substr(0, node.fen.find(' ', node.fen.find(' ', turn + 1) + 1));
        if (!seen.insert(position).second)
            continue; // une transposition, déjà en carte
        // L'identifiant suit la position et le camp : Anki reconnaît la carte d'un export à l'autre.
        out << "t64-" << (white ? "w" : "b") << std::hex << node.hash << std::dec << '\t' << board(node.fen, white);
        if (!node.san.empty())
            out << "<p>" << (white ? "… " : "") << html(node.san) << "</p>";
        out << '\t';
        for (size_t i = 0; i < node.children.size(); ++i) {
            const auto &move = repertoire.nodes[size_t(node.children[i])];
            out << (i ? "<br>" : "<b>") << html(move.san) << (i ? "" : "</b>");
            if (!move.comment.empty())
                out << "<br>" << html(move.comment);
        }
        out << '\n';
    }
    return out.str();
}
} // namespace t64

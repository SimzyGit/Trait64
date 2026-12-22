// SPDX-License-Identifier: AGPL-3.0-or-later
#include "scoresheet.h"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <unordered_set>

namespace t64 {
namespace {
constexpr size_t beamWidth = 60;
constexpr double wildcard = .15, lookalike = .35, other = 1, missing = .8, unreadable = .9;

// Les signes que l'on confond à la main.
bool alike(char a, char b) {
    static constexpr std::string_view pairs[] = {"17", "1l", "4h", "5s", "6b", "8b", "38", "9g", "2z", "0o", "ad",
                                                 "ce", "ft", "gq", "uv", "49", "56", "68", "35", "ao", "bh", "7t"};
    a = char(std::tolower(a)), b = char(std::tolower(b));
    return a == b || std::ranges::any_of(pairs, [&](auto p) { return (a == p[0] && b == p[1]) || (a == p[1] && b == p[0]); });
}
// Les initiales de chaque pièce dans les six langues, en majuscules.
std::string_view letters(char piece) {
    switch (piece) {
    case 'N': return "NCSP";
    case 'B': return "BFLA";
    case 'R': return "RT";
    case 'Q': return "QD";
    case 'K': return "KR";
    }
    return {};
}
std::string bare(const std::string &text) {
    std::string out;
    for (const char c : text)
        if (c == '0')
            out += 'O';
        else if (std::isalnum(static_cast<unsigned char>(c)) || c == '?')
            if (c != 'x')
                out += c;
    return out;
}
double swap(char written, char meant, bool first) {
    if (written == '?')
        return wildcard;
    if (const auto known = letters(meant); !known.empty() && (first || std::isupper(static_cast<unsigned char>(meant)))) {
        const char upper = char(std::toupper(static_cast<unsigned char>(written)));
        // Une minuscule de colonne en tête reste possible, un peu moins vraisemblable.
        if (known.find(upper) != std::string_view::npos)
            return (known[0] == upper || upper == written ? 0 : .1) + (upper == written ? 0 : .1);
        return other;
    }
    return written == meant ? 0 : alike(written, meant) ? lookalike : other;
}
// La distance entre ce qui est écrit et un coup, les deux sans prise ni échec.
double distance(const std::string &written, const std::string &meant) {
    double row[12], previous[12];
    const size_t m = std::min<size_t>(meant.size(), 11);
    for (size_t j = 0; j <= m; ++j)
        previous[j] = missing * double(j);
    for (size_t i = 1; i <= written.size(); ++i) {
        row[0] = missing * double(i);
        for (size_t j = 1; j <= m; ++j)
            row[j] = std::min({previous[j - 1] + swap(written[i - 1], meant[j - 1], j == 1), previous[j] + missing, row[j - 1] + missing});
        std::copy(row, row + m + 1, previous);
    }
    return previous[m];
}
struct Candidate {
    chess::Move move;
    std::string san;
    double cost;
};
std::vector<Candidate> candidates(const chess::Board &board, const std::string &written) {
    chess::Movelist moves;
    chess::movegen::legalmoves(moves, board);
    std::vector<Candidate> out;
    out.reserve(size_t(moves.size()));
    const bool blank = written.empty() || std::ranges::all_of(written, [](char c) { return c == '?'; });
    for (const auto &move : moves) {
        auto san = chess::uci::moveToSan(board, move);
        // Rien d'écrit : à égalité, un pas du roi est le coup le moins vraisemblable.
        const double cost = blank ? unreadable + (san[0] == 'K' ? .05 : 0) : distance(written, bare(san));
        out.push_back({move, std::move(san), cost});
    }
    std::ranges::stable_sort(out, {}, &Candidate::cost);
    return out;
}
struct Path {
    chess::Board board;
    double cost = 0;
    int parent = -1;
    std::string uci, san;
    double step = 0;
};
} // namespace

std::vector<std::string> sheetCells(const std::string &text) {
    std::vector<std::string> cells;
    std::istringstream input(text);
    for (std::string word; input >> word && cells.size() < 600;) {
        // « 12.Cf3 », « 12. », « 12… » : le numéro s'en va, ce qui est collé reste.
        size_t digits = 0;
        while (digits < word.size() && std::isdigit(static_cast<unsigned char>(word[digits])))
            ++digits;
        if (digits && (digits == word.size() || word[digits] == '.' || word[digits] == ')')) {
            word.erase(0, digits);
            while (!word.empty() && (word[0] == '.' || word[0] == ')'))
                word.erase(0, 1);
            if (word.empty())
                continue;
        }
        if (word == "..." || word == "…")
            word = "??";
        static const std::unordered_set<std::string> ends{"1-0", "0-1", "1/2-1/2", "½-½", "*", "|", "-"};
        if (!ends.contains(word))
            cells.push_back(word);
    }
    return cells;
}

Scoresheet decodeScoresheet(const std::vector<std::string> &cells) {
    std::vector<std::vector<Path>> layers(1);
    layers[0].push_back({chess::Board(), 0, -1, {}, {}, 0});
    for (const auto &cell : cells) {
        const auto written = bare(cell).substr(0, 10);
        std::vector<Path> next;
        const auto &from = layers.back();
        for (int i = 0; i < int(from.size()); ++i) {
            const auto found = candidates(from[size_t(i)].board, written);
            // Une case illisible les garde tous ; sinon les huit plus proches suffisent.
            const size_t keep = !found.empty() && found.front().cost >= unreadable ? found.size() : std::min<size_t>(8, found.size());
            for (size_t k = 0; k < keep; ++k) {
                if (found[k].cost > 2.5)
                    break;
                Path path{from[size_t(i)].board, from[size_t(i)].cost + found[k].cost, i,
                          chess::uci::moveToUci(found[k].move), found[k].san, found[k].cost};
                path.board.makeMove(found[k].move);
                next.push_back(std::move(path));
            }
        }
        if (next.empty())
            break;
        std::ranges::stable_sort(next, {}, &Path::cost);
        // Deux chemins vers la même position : seul le plus vraisemblable compte.
        std::unordered_set<std::uint64_t> seen;
        std::erase_if(next, [&](const Path &path) { return !seen.insert(path.board.hash()).second; });
        if (next.size() > beamWidth)
            next.erase(next.begin() + beamWidth, next.end());
        layers.push_back(std::move(next));
    }
    Scoresheet result;
    result.unread = cells.size() - (layers.size() - 1);
    int at = 0;
    for (size_t ply = layers.size() - 1; ply > 0; --ply) {
        const auto &path = layers[ply][size_t(at)];
        SheetMove move{cells[ply - 1], path.uci, path.san, path.step, {}};
        for (const auto &found : candidates(layers[ply - 1][size_t(path.parent)].board, bare(cells[ply - 1]).substr(0, 10)))
            if (found.san != path.san && move.others.size() < 5)
                move.others.push_back({found.san, found.cost});
        result.moves.push_back(std::move(move));
        at = path.parent;
    }
    std::ranges::reverse(result.moves);
    return result;
}
} // namespace t64

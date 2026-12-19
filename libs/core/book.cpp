// SPDX-License-Identifier: AGPL-3.0-or-later
#include "book.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <regex>
#include <array>
#include <sstream>

namespace t64 {
namespace {

// Figurines et points de suspension ramenés à l'ASCII que lit l'analyse des coups.
std::string normalized(std::string text) {
    static const std::pair<const char *, const char *> swaps[] = {
        {"♔", "K"}, {"♚", "K"}, {"♕", "Q"}, {"♛", "Q"}, {"♖", "R"}, {"♜", "R"}, {"♗", "B"},
        {"♝", "B"}, {"♘", "N"}, {"♞", "N"}, {"…", "..."}, {"–", "-"}, {"\xC2\xA0", " "}};
    for (const auto &[from, to] : swaps)
        for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + std::strlen(to)))
            text.replace(at, std::strlen(from), to);
    return text;
}

// Profondeur d'un nœud en demi-coups depuis la position initiale, lue dans sa FEN.
int depthOf(const Game &game, int node) {
    const auto &board = game.boardOf(node);
    return int(board.fullMoveNumber() - 1) * 2 + (board.sideToMove() == chess::Color::BLACK ? 1 : 0);
}

int nagOf(const std::string &mark) {
    static const std::pair<const char *, int> nags[] = {{"!", 1}, {"?", 2}, {"!!", 3}, {"??", 4}, {"!?", 5}, {"?!", 6}};
    for (const auto &[text, value] : nags)
        if (mark == text)
            return value;
    return 0;
}

// Les lettres françaises (Cavalier, Fou, Tour, Dame, Roi) en anglais. Ne sert qu'en
// second essai : « R » est une tour en anglais et un roi en français.
std::string fromFrench(std::string san) {
    auto swap = [](char c) {
        switch (c) {
        case 'C': return 'N';
        case 'F': return 'B';
        case 'T': return 'R';
        case 'D': return 'Q';
        case 'R': return 'K';
        default: return c;
        }
    };
    if (!san.empty() && std::isupper(static_cast<unsigned char>(san.front())) && san.front() != 'O')
        san.front() = swap(san.front());
    if (const auto eq = san.find('='); eq != std::string::npos && eq + 1 < san.size())
        san[eq + 1] = swap(san[eq + 1]);
    return san;
}

struct Reader {
    Game game;
    int cursor = 0;
    std::vector<int> stack; // curseurs mis de côté à chaque parenthèse ouverte
    std::string pending;    // texte lu depuis le dernier coup
    bool inSequence = false;

    void flush() {
        auto text = pending;
        pending.clear();
        while (!text.empty() && text.back() == ' ')
            text.pop_back();
        if (text.empty())
            return;
        auto &comment = game.nodes[size_t(cursor)].comment;
        // Un commentaire de livre peut tenir des pages : on en garde le début.
        if (comment.size() >= 1500)
            return;
        if (!comment.empty())
            comment += ' ';
        comment += text.substr(0, 1500 - std::min<size_t>(1500, comment.size()));
    }

    // Joue `san` depuis `parent`, en anglais puis en français. -1 si l'échiquier refuse.
    int tryPlay(int parent, const std::string &san) {
        for (const auto &candidate : {san, fromFrench(san)}) {
            try {
                return game.playSan(parent, candidate);
            } catch (const std::exception &) {
                // Pas ce coup-là ici : l'autre notation, ou ce n'était pas un coup.
            }
        }
        return -1;
    }

    // Le parent d'un coup numéroté : l'ancêtre du curseur à la bonne profondeur, sinon le
    // nœud de la ligne principale à cette profondeur (une suite qui reprend après une
    // variante écrite dans un autre paragraphe).
    std::vector<int> parentsFor(int ply) const {
        std::vector<int> found;
        int node = cursor;
        while (node > 0 && depthOf(game, node) > ply)
            node = game.nodes[size_t(node)].parent;
        if (depthOf(game, node) == ply)
            found.push_back(node);
        node = 0;
        while (depthOf(game, node) < ply && !game.nodes[size_t(node)].children.empty())
            node = game.nodes[size_t(node)].children.front();
        if (depthOf(game, node) == ply && (found.empty() || found.front() != node))
            found.push_back(node);
        return found;
    }

    void word(std::string raw) {
        static const std::regex numbered(R"(^(\d{1,3})(\.{1,3})(.*)$)");
        static const std::regex san(
            R"(^([KQRBNCFTD]?[a-h]?[1-8]?[x:]?[a-h][1-8](?:=?[QRBNCFTD])?|[O0]-[O0](?:-[O0])?)([+#])?([!?]{1,2})?$)");
        // Parenthèses : une variante s'ouvre au curseur et le rend en se fermant.
        size_t opened = 0;
        while (!raw.empty() && (raw.front() == '(' || raw.front() == '[')) {
            raw.erase(0, 1);
            ++opened;
        }
        size_t closed = 0;
        while (!raw.empty() && std::string(")],;:").find(raw.back()) != std::string::npos) {
            closed += raw.back() == ')' || raw.back() == ']';
            raw.pop_back();
        }
        // Un point final de phrase colle au dernier coup (« Fb4. ») ; celui d'un numéro de
        // coup (« 12. ») reste, sans lettre devant lui.
        if (raw.size() > 1 && raw.back() == '.' && raw[raw.size() - 2] != '.' &&
            std::any_of(raw.begin(), raw.end(), [](char c) { return std::isalpha(static_cast<unsigned char>(c)); }))
            raw.pop_back();
        for (size_t i = 0; i < opened; ++i)
            stack.push_back(cursor);
        std::smatch parts;
        int ply = -1;
        std::string move = raw;
        if (std::regex_match(raw, parts, numbered)) {
            const int number = std::stoi(parts[1]);
            ply = (number - 1) * 2 + (parts[2].length() >= 2 ? 1 : 0);
            move = parts[3];
        }
        bool played = false;
        if (!move.empty() && std::regex_match(move, parts, san) && (ply >= 0 || inSequence)) {
            std::string body = parts[1];
            if (!body.empty() && body.front() == '0')
                std::replace(body.begin(), body.end(), '0', 'O');
            std::replace(body.begin(), body.end(), ':', 'x');
            const auto parents = ply >= 0 ? parentsFor(ply) : std::vector<int>{cursor};
            for (const int parent : parents) {
                const int child = tryPlay(parent, body + std::string(parts[2]));
                if (child < 0)
                    continue;
                // Le texte lu jusqu'ici commente le coup d'avant, pas celui-ci.
                flush();
                cursor = child;
                if (const int nag = nagOf(parts[3]); nag > 0) {
                    auto &nags = game.nodes[size_t(child)].nags;
                    if (std::find(nags.begin(), nags.end(), nag) == nags.end())
                        nags.push_back(nag);
                }
                played = true;
                break;
            }
        } else if (ply >= 0 && move.empty()) {
            // « 12. » seul : le coup suit au mot suivant.
            inSequence = true;
            return;
        }
        inSequence = played;
        if (!played && !raw.empty())
            pending += raw + ' ';
        for (size_t i = 0; i < closed && !stack.empty(); ++i) {
            flush();
            cursor = stack.back();
            stack.pop_back();
        }
    }

    void paragraph(const std::string &text) {
        size_t at = 0;
        while (at < text.size()) {
            const auto start = text.find_first_not_of(" \t\r\n", at);
            if (start == std::string::npos)
                break;
            auto end = text.find_first_of(" \t\r\n", start);
            if (end == std::string::npos)
                end = text.size();
            word(text.substr(start, end - start));
            at = end;
        }
        flush();
        inSequence = false;
        stack.clear();
    }
};

} // namespace

std::vector<Game> gamesFromBook(const std::vector<BookSection> &sections, const std::string &bookTitle) {
    std::vector<Game> games;
    for (const auto &section : sections) {
        Reader reader;
        const auto text = normalized(section.text);
        // Paragraphes : séparés par une ligne vide.
        size_t at = 0;
        while (at < text.size()) {
            auto end = text.find("\n\n", at);
            if (end == std::string::npos)
                end = text.size();
            reader.paragraph(text.substr(at, end - at));
            at = end + 2;
        }
        if (reader.game.nodes.size() < 2)
            continue;
        auto &game = reader.game;
        game.tags["Event"] = section.title.empty() ? bookTitle : section.title;
        game.tags["Site"] = bookTitle;
        game.tags["White"] = game.tags["Black"] = "?";
        game.tags["Result"] = "*";
        games.push_back(std::move(game));
    }
    return games;
}

Game gameFromMoves(const std::string &text, std::string &error) {
    Game game;
    error.clear();
    int cursor = 0, ply = 0;
    std::string token;
    const auto moves = normalized(text);
    std::istringstream words(moves);
    static const std::regex number(R"(^\d{1,3}\.+)"), french(R"((^|[\s.])[CFTD][a-hx1-8])");
    // Une feuille en français se lit d'abord en français : « Rf1 » y est un coup de roi,
    // pas de tour. Les lettres C, F, T et D ne laissent aucun doute.
    const bool isFrench = std::regex_search(moves, french);
    while (words >> token) {
        token = std::regex_replace(token, number, "");
        while (!token.empty() && std::strchr("!?+#", token.back()))
            token.pop_back();
        if (token.empty() || token == "1-0" || token == "0-1" || token == "1/2-1/2" || token == "½-½" ||
            token == "*" || token == "e.p." || token == "ep")
            continue;
        if (token == "0-0" || token == "o-o")
            token = "O-O";
        else if (token == "0-0-0" || token == "o-o-o")
            token = "O-O-O";
        int next = -1;
        const auto translated = fromFrench(token);
        for (const auto &candidate : isFrench ? std::array{translated, token} : std::array{token, translated}) {
            try {
                next = game.playSan(cursor, candidate);
                break;
            } catch (const std::exception &) {
            }
        }
        if (next < 0) {
            error = std::to_string(ply / 2 + 1) + (ply % 2 ? "... " : ". ") + token;
            return game;
        }
        cursor = next;
        ++ply;
    }
    if (!ply)
        error = "-";
    return game;
}
} // namespace t64

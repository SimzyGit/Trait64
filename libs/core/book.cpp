// SPDX-License-Identifier: AGPL-3.0-or-later
#include "book.h"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdlib>
#include <map>
#include <iterator>
#include <regex>
#include <array>
#include <sstream>
#include <string_view>
#include <utility>

namespace t64 {
namespace {

// Figurines et points de suspension ramenés à l'ASCII que lit l'analyse des coups.
std::string normalized(std::string text) {
    static const std::pair<const char *, const char *> swaps[] = {
        {"♔", "K"}, {"♚", "K"}, {"♕", "Q"}, {"♛", "Q"}, {"♖", "R"}, {"♜", "R"}, {"♗", "B"},
        {"♝", "B"}, {"♘", "N"}, {"♞", "N"}, {"…", "..."}, {"–", "-"}, {"×", "x"}, {"\xC2\xA0", " "}};
    if (std::none_of(text.begin(), text.end(), [](char c) { return c & 0x80; }))
        return text;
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

// Roi, dame, tour, fou, cavalier selon la langue du livre ; l'anglais et le français d'abord,
// qui l'emportent quand le texte ne permet pas de trancher.
constexpr std::string_view kPieces = "KQRBN";
using Letters = std::array<std::string_view, 5>;
constexpr Letters kLetters[] = {
    {"K", "Q", "R", "B", "N"},   {"R", "D", "T", "F", "C"}, {"K", "D", "T", "L", "S"}, // en, fr, de
    {"R", "D", "T", "A", "C"},   {"K", "D", "T", "L", "P"}, {"R", "D", "T", "B", "C"}, // es et it, nl, pt
    {"K", "H", "W", "G", "S"},   {"Кр", "Ф", "Л", "С", "К"}, {"K", "D", "V", "S", "J"}, // pl, ru, cs
    {"Ρ", "Β", "Π", "Α", "Ι"},   {"R", "D", "T", "N", "C"},                            // el, ro
};

bool isFile(char c) { return c >= 'a' && c <= 'h'; }
bool isRank(char c) { return c >= '1' && c <= '8'; }

// Un mot qui a la forme d'un coup, quelle que soit l'écriture de la pièce.
struct Written {
    std::string piece;           // tel qu'écrit, vide pour un pion ou un roque
    std::string origin, square;  // « g1 », « g », « 1 » ou rien ; la case d'arrivée
    std::string promotion, mark; // tel qu'écrit ; ! ? et leurs suites
    bool capture = false;
    int castle = 0; // 2 : petit roque, 3 : grand
};
bool readMove(std::string word, Written &out) {
    while (!word.empty() && (word.back() == '!' || word.back() == '?'))
        out.mark.insert(out.mark.begin(), word.back()), word.pop_back();
    while (!word.empty() && (word.back() == '+' || word.back() == '#'))
        word.pop_back();
    if (word.empty() || out.mark.size() > 2)
        return false;
    if (word[0] == 'O' || word[0] == '0' || word[0] == 'o') {
        for (auto &c : word)
            c = c == '-' ? '-' : c == '0' || c == 'o' || c == 'O' ? 'O' : '?';
        out.castle = word == "O-O" ? 2 : word == "O-O-O" ? 3 : 0;
        return out.castle != 0;
    }
    // Le corps ASCII : tout ce qui suit la pièce, elle-même au plus deux lettres.
    size_t from = 0;
    if (!isFile(word[0])) {
        const auto next = [&](size_t i) {
            ++i;
            while (i < word.size() && (word[i] & 0xC0) == 0x80)
                ++i;
            return i;
        };
        from = next(0);
        if (word.compare(0, 4, "Кр") == 0)
            from = 4;
        out.piece = word.substr(0, from);
        if (std::isdigit(static_cast<unsigned char>(word[0])))
            return false;
    }
    std::string squares;
    size_t i = from;
    for (; i < word.size(); ++i) {
        const char c = word[i];
        if (isFile(c) || isRank(c))
            squares += c;
        else if (c == 'x' || c == ':')
            out.capture = true;
        else if (c != '-')
            break;
        if (squares.size() >= 2 && isRank(squares.back()) && isFile(squares[squares.size() - 2]) &&
            (i + 1 >= word.size() || !(isFile(word[i + 1]) || word[i + 1] == 'x' || word[i + 1] == ':' || word[i + 1] == '-'))) {
            ++i;
            break;
        }
    }
    if (squares.size() < 2 || squares.size() > 4 || !isRank(squares.back()) || !isFile(squares[squares.size() - 2]))
        return false;
    out.square = squares.substr(squares.size() - 2);
    out.origin = squares.substr(0, squares.size() - 2);
    if (i < word.size() && word[i] == '=')
        ++i;
    out.promotion = word.substr(i);
    // Rien d'autre qu'une pièce derrière la case, et seulement pour un pion qui arrive au bout.
    return out.promotion.empty() ||
           (out.piece.empty() && out.promotion.size() <= 4 && (out.square[1] == '8' || out.square[1] == '1'));
}

// La langue des coups, d'après les lettres écrites devant une case dans tout le texte.
const Letters *lettersOf(const std::string &text) {
    std::map<std::string, int, std::less<>> seen;
    for (size_t i = 1; i + 1 < text.size(); ++i) {
        if (!isFile(text[i]) || !isRank(text[i + 1]))
            continue;
        size_t at = i;
        if (text[at - 1] == 'x' || text[at - 1] == ':' || text[at - 1] == '-')
            --at;
        if (at >= 2 && isFile(text[at - 1]) && !std::islower(static_cast<unsigned char>(text[at - 2])))
            --at;
        if (at == 0)
            continue;
        size_t start = at - 1;
        while (start > 0 && (text[start] & 0xC0) == 0x80)
            --start;
        auto letter = text.substr(start, at - start);
        if (letter == "р" && start >= 2)
            letter = "Кр";
        if (std::isupper(static_cast<unsigned char>(letter[0])) || (letter[0] & 0x80))
            ++seen[letter];
    }
    const Letters *best = &kLetters[0];
    int most = 0;
    for (const auto &letters : kLetters) {
        int count = 0;
        for (const auto letter : letters)
            if (const auto it = seen.find(letter); it != seen.end())
                count += it->second;
        if (count > most)
            most = count, best = &letters;
    }
    return best;
}

struct Reader {
    Game game;
    const Letters *letters = &kLetters[0];
    int cursor = 0;
    std::vector<int> stack; // curseurs mis de côté à chaque parenthèse ouverte
    std::string pending;    // texte lu depuis le dernier coup
    bool inSequence = false;
    int bare = 0; // « 12 Cf3 » : un numéro sans point, au mot précédent
    size_t target = std::string::npos; // l'octet dont on cherche le coup
    int targetNode = -1, played = 0;
    // Les signes d'une police de figurines, et la pièce que les coups possibles leur donnent.
    std::map<std::string, std::array<int, 5>, std::less<>> glyphs;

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
        size_t keep = std::min<size_t>(text.size(), 1500 - std::min<size_t>(1500, comment.size()));
        while (keep > 0 && keep < text.size() && (text[keep] & 0xC0) == 0x80)
            --keep;
        comment += text.substr(0, keep);
    }

    int attempt(int parent, char piece, const Written &move) {
        std::string promotion;
        if (!move.promotion.empty()) {
            const char promoted = pieceFor(move.promotion, *letters);
            if (!promoted || promoted == 'K')
                return -1;
            promotion = promoted;
        }
        try {
            if (move.castle)
                return game.playSan(parent, move.castle == 2 ? "O-O" : "O-O-O");
            // « e2-e4 » : la case de départ d'un pion n'a pas d'écriture abrégée.
            if (!piece && move.origin.size() == 2) {
                std::string uci = move.origin + move.square + promotion;
                std::transform(uci.begin(), uci.end(), uci.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                return game.play(parent, uci);
            }
            const std::string head = (piece ? std::string(1, piece) : std::string()) + move.origin;
            const std::string tail = move.square + (promotion.empty() ? "" : "=" + promotion);
            // Beaucoup de livres écrivent « ed5 » ou « Cd5 » pour une prise.
            for (const bool capture : {move.capture, !move.capture}) {
                try {
                    return game.playSan(parent, head + (capture ? "x" : "") + tail);
                } catch (const std::exception &) {
                    if (!piece && move.origin.empty())
                        break;
                }
            }
        } catch (const std::exception &) {
        }
        return -1;
    }
    static char pieceFor(const std::string &written, const Letters &letters) {
        for (size_t i = 0; i < 5; ++i)
            if (written == letters[i])
                return kPieces[i];
        return 0;
    }
    // Les pièces qui peuvent aller là : un signe inconnu en désigne une.
    std::string candidates(int parent, const Written &move) const {
        const auto &board = game.boardOf(parent);
        chess::Movelist moves;
        chess::movegen::legalmoves(moves, board);
        std::string out;
        for (const auto &m : moves) {
            if (m.typeOf() == chess::Move::CASTLING || std::string(m.to()) != move.square)
                continue;
            if (!move.origin.empty() && std::string(m.from()).find(move.origin) == std::string::npos)
                continue;
            if (move.capture && !board.isCapture(m))
                continue;
            static constexpr char types[] = "PNBRQK";
            const char type = types[int(board.at(m.from()).type())];
            if (type != 'P' && out.find(type) == std::string::npos)
                out += type;
        }
        return out;
    }

    // Joue le coup depuis `parent` dans la langue du livre, puis en anglais et en français.
    // -1 si l'échiquier refuse.
    int tryPlay(int parent, const Written &move) {
        if (move.piece.empty())
            return attempt(parent, 0, move);
        std::string tried;
        for (const auto *set : {letters, &kLetters[0], &kLetters[1]}) {
            const char piece = pieceFor(move.piece, *set);
            if (!piece || tried.find(piece) != std::string::npos)
                continue;
            tried += piece;
            if (const int child = attempt(parent, piece, move); child >= 0)
                return child;
        }
        if (!tried.empty() || std::isalpha(static_cast<unsigned char>(move.piece[0])))
            return -1;
        // Le même signe a déjà désigné une pièce ; sinon, ce n'est pas celle d'un autre signe,
        // et une tour est plus probable qu'une dame ou qu'un roi.
        auto &votes = glyphs[move.piece];
        const auto taken = [&](size_t piece) {
            return std::any_of(glyphs.begin(), glyphs.end(),
                               [&](const auto &other) { return &other.second != &votes && other.second[piece] >= 2; });
        };
        const auto possible = candidates(parent, move);
        size_t choice = kPieces.size();
        for (const char piece : std::string_view("BNRQK"))
            if (const auto i = kPieces.find(piece); possible.find(piece) != std::string::npos && !taken(i) &&
                                                    (choice == kPieces.size() || votes[i] > votes[choice]))
                choice = i;
        // Une pièce déjà bien établie ne change pas de nature pour un coup mal lu.
        const int known = *std::max_element(votes.begin(), votes.end());
        if (choice == kPieces.size() || (known >= 3 && votes[choice] * 3 < known))
            return -1;
        const int child = attempt(parent, kPieces[choice], move);
        if (child >= 0 && possible.size() == 1)
            ++votes[choice];
        return child;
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

    void word(std::string raw, size_t at) {
        const bool targeted = target >= at && target < at + raw.size();
        raw = normalized(std::move(raw));
        // Parenthèses : une variante s'ouvre au curseur et le rend en se fermant.
        size_t opened = 0;
        while (!raw.empty() && (raw.front() == '(' || raw.front() == '[')) {
            raw.erase(0, 1);
            ++opened;
        }
        size_t closed = 0;
        while (!raw.empty() && std::string_view(")],;:").find(raw.back()) != std::string_view::npos) {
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
        int ply = -1;
        std::string move = raw;
        const int before = std::exchange(bare, 0);
        // Beaucoup d'éditeurs anglais écrivent « 12 Nf3 Nc6 » et « 12...Nc6 » en deux mots.
        if (!raw.empty() && raw.size() <= 3 && !closed && raw.find_first_not_of("0123456789") == std::string::npos) {
            bare = std::atoi(raw.c_str());
            pending += raw + ' ';
            return;
        }
        if (before && raw.starts_with("..")) {
            move = raw.substr(std::min(raw.find_first_not_of('.'), raw.size()));
            ply = (before - 1) * 2 + 1;
            if (move.empty()) {
                bare = -before; // les points sont seuls, le coup suit
                return;
            }
        } else if (before) {
            Written shape;
            if (readMove(raw, shape))
                ply = (std::abs(before) - 1) * 2 + (before < 0 ? 1 : 0);
        }
        const size_t numeral = before ? std::to_string(std::abs(before)).size() + 1 : 0;
        if (const auto [number, dots] = numberOf(raw); number > 0) {
            ply = (number - 1) * 2 + (dots >= 2 ? 1 : 0);
            move = raw.substr(raw.find('.') + dots);
        }
        bool found = false;
        Written written;
        if (!move.empty() && (ply >= 0 || inSequence) && readMove(move, written)) {
            const auto parents = ply >= 0 ? parentsFor(ply) : std::vector<int>{cursor};
            for (const int parent : parents) {
                const int child = tryPlay(parent, written);
                if (child < 0)
                    continue;
                // Le texte lu jusqu'ici commente le coup d'avant, pas celui-ci ; son numéro
                // n'en fait pas partie.
                if (numeral && pending.size() >= numeral)
                    pending.resize(pending.size() - numeral);
                flush();
                cursor = child;
                if (const int nag = nagOf(written.mark); nag > 0) {
                    auto &nags = game.nodes[size_t(child)].nags;
                    if (std::find(nags.begin(), nags.end(), nag) == nags.end())
                        nags.push_back(nag);
                }
                found = true;
                ++played;
                if (targeted)
                    targetNode = child;
                break;
            }
        } else if (ply >= 0 && move.empty()) {
            // « 12. » seul : le coup suit au mot suivant.
            inSequence = true;
            return;
        }
        inSequence = found;
        if (!found && !raw.empty())
            pending += raw + ' ';
        for (size_t i = 0; i < closed && !stack.empty(); ++i) {
            flush();
            cursor = stack.back();
            stack.pop_back();
        }
    }
    // « 12. », « 12... » : le numéro et le nombre de points, ou zéro.
    static std::pair<int, size_t> numberOf(std::string_view raw) {
        size_t digits = 0, dots = 0;
        int number = 0;
        while (digits < raw.size() && digits < 4 && raw[digits] >= '0' && raw[digits] <= '9')
            number = number * 10 + (raw[digits++] - '0');
        while (digits + dots < raw.size() && dots < 4 && raw[digits + dots] == '.')
            ++dots;
        return digits >= 1 && digits <= 3 && dots >= 1 && dots <= 3 ? std::pair{number, dots} : std::pair{0, size_t(0)};
    }

    void paragraph(const std::string &text, size_t from, size_t to) {
        size_t at = from;
        while (at < to) {
            while (at < to && blankAt(text, at))
                at += blankAt(text, at);
            size_t end = at;
            while (end < to && !blankAt(text, end))
                ++end;
            if (end > at)
                word(text.substr(at, end - at), at);
            at = end;
        }
        flush();
        inSequence = false;
        stack.clear();
    }
    // Paragraphes : séparés par une ligne vide.
    void read(const std::string &text, size_t from, size_t to) {
        while (from < to) {
            const auto end = std::min(text.find("\n\n", from), to);
            paragraph(text, from, end);
            from = end + 2;
        }
    }
    // Le nombre d'octets de l'espace à cet endroit, l'insécable compris ; 0 sinon.
    static size_t blankAt(const std::string &text, size_t at) {
        const char c = text[at];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f')
            return 1;
        return c == '\xC2' && at + 1 < text.size() && text[at + 1] == '\xA0' ? 2 : 0;
    }
};

// Le numéro de coup écrit à cet endroit, s'il y en a un en début de mot.
std::pair<int, size_t> numberAt(const std::string &text, size_t at) {
    if (text[at] < '0' || text[at] > '9' ||
        (at > 0 && text[at - 1] != '(' && text[at - 1] != '[' && !Reader::blankAt(text, at - 1) &&
         !(at > 1 && Reader::blankAt(text, at - 2) == 2)))
        return {0, 0};
    const auto word = normalized(text.substr(at, 24));
    const auto found = Reader::numberOf(word);
    // « 12 Cf3 » ou « 12 ...Cf6 » : sans point, un nombre n'est un numéro que devant un coup.
    if (const auto digits = word.find_first_not_of("0123456789"); !found.first && digits != std::string::npos && digits <= 3 && word[digits] == ' ') {
        const auto start = word.find_first_not_of(". ", digits);
        if (start == std::string::npos)
            return {0, 0};
        const bool black = word.find('.', digits) < start;
        Written shape;
        auto next = word.substr(start, word.find_first_of(" \r\n\t", start) - start);
        while (!next.empty() && std::string_view(").,;:").find(next.back()) != std::string_view::npos)
            next.pop_back();
        return readMove(next, shape) ? std::pair{std::atoi(word.c_str()), size_t(black ? 3 : 1)} : std::pair{0, size_t(0)};
    }
    // « 1.5 » ou « 12.05.1998 » n'annoncent pas un coup.
    const auto next = word.find_first_not_of("0123456789.");
    if (found.first > 0 && next != std::string::npos && next > std::to_string(found.first).size() + found.second)
        return {0, 0};
    return found;
}

// Un diagramme ne donne que les pièces : le trait et le numéro viennent du texte, les
// roques sont supposés possibles quand le roi et la tour sont chez eux.
std::string fenOf(const std::string &placement, int number, bool black) {
    std::array<std::string, 8> ranks;
    std::istringstream in(placement);
    for (auto &rank : ranks)
        if (!std::getline(in, rank, '/'))
            return {};
    const auto expand = [](const std::string &rank) {
        std::string out;
        for (const char c : rank)
            isRank(c) ? out.append(size_t(c - '0'), '.') : out.append(1, c);
        return out;
    };
    const auto top = expand(ranks[0]), bottom = expand(ranks[7]);
    if (top.size() != 8 || bottom.size() != 8)
        return {};
    std::string castling;
    if (bottom[4] == 'K')
        castling += std::string(bottom[7] == 'R' ? "K" : "") + (bottom[0] == 'R' ? "Q" : "");
    if (top[4] == 'k')
        castling += std::string(top[7] == 'r' ? "k" : "") + (top[0] == 'r' ? "q" : "");
    return placement + (black ? " b " : " w ") + (castling.empty() ? "-" : castling) + " - 0 " + std::to_string(number);
}
bool startFrom(Reader &reader, const std::string &placement, std::pair<int, size_t> number) {
    try {
        reader.game = Game(fenOf(placement, number.first, number.second >= 2));
        const auto &board = reader.game.boardOf(0);
        return !board.isAttacked(board.kingSq(~board.sideToMove()), board.sideToMove());
    } catch (const std::exception &) {
        return false;
    }
}

// La fin de la partie qui commence ici : après son résultat, ou la fin du texte. Un résultat
// cité en passant ne compte pas : les coups reprennent alors ailleurs qu'au premier.
std::pair<size_t, std::string> gameEnd(const std::string &text, size_t from) {
    static const std::pair<std::string_view, const char *> results[] = {
        {"1-0", "1-0"}, {"0-1", "0-1"}, {"1/2-1/2", "1/2-1/2"}, {"½-½", "1/2-1/2"}, {"1–0", "1-0"}, {"0–1", "0-1"}, {"½–½", "1/2-1/2"}};
    // Le numéro du prochain coup vraiment écrit : « 12. Kasparov – Karpov » n'en est pas un.
    const auto nextNumber = [&](size_t at) {
        for (; at < text.size(); ++at) {
            const auto [number, dots] = numberAt(text, at);
            if (!number)
                continue;
            const auto word = normalized(text.substr(at, 32));
            const auto start = word.find_first_not_of("0123456789. ");
            Written shape;
            if (start != std::string::npos && readMove(word.substr(start, word.find_first_of(" ,;)", start) - start), shape))
                return dots == 1 ? number : -number;
        }
        return 0;
    };
    bool begun = false;
    for (size_t at = from; at < text.size(); ++at) {
        if (at > from && !Reader::blankAt(text, at - 1) && text[at - 1] != '\xA0')
            continue;
        const auto [number, dots] = numberAt(text, at);
        begun = begun || (number == 1 && dots == 1);
        if (!begun)
            continue;
        for (const auto &[written, result] : results) {
            const size_t end = at + written.size();
            if (text.compare(at, written.size(), written) == 0 &&
                (end >= text.size() || Reader::blankAt(text, end) || text[end] == '.' || text[end] == ')'))
                if (const int next = nextNumber(end); next == 1 || !next)
                    return {next ? end : text.size(), result};
        }
    }
    return {text.size(), {}};
}
// « Kasparov – Karpov, Moscou 1985 » : la dernière ligne de ce genre avant le premier coup.
std::pair<std::string, std::string> playersBefore(const std::string &text, size_t from) {
    size_t first = from;
    while (first < text.size() && numberAt(text, first) != std::pair{1, size_t(1)})
        ++first;
    const auto header = normalized(text.substr(first > from + 160 ? first - 160 : from, std::min<size_t>(160, first - from)));
    const auto dash = header.rfind(" - ");
    if (dash == std::string::npos)
        return {};
    // Le nom : les mots à majuscule collés au tiret, trois au plus.
    const auto names = [](std::vector<std::string> words, bool backwards) {
        if (backwards)
            std::reverse(words.begin(), words.end());
        std::vector<std::string> kept;
        for (const auto &word : words) {
            const auto c = static_cast<unsigned char>(word[0]);
            if (kept.size() == 3 || !(std::isupper(c) || c & 0x80))
                break;
            const bool last = std::string_view(",.(:").find(word.back()) != std::string_view::npos;
            if (backwards && last && word.back() != '.' && !kept.empty())
                break;
            kept.push_back(last && word.size() > 2 ? word.substr(0, word.size() - 1) : word);
            if (!backwards && last)
                break;
        }
        if (backwards)
            std::reverse(kept.begin(), kept.end());
        std::string out;
        for (const auto &word : kept)
            out += (out.empty() ? "" : " ") + word;
        return out;
    };
    const auto split = [](const std::string &part) {
        std::istringstream in(part);
        return std::vector<std::string>(std::istream_iterator<std::string>(in), {});
    };
    return {names(split(header.substr(0, dash)), true), names(split(header.substr(dash + 3)), false)};
}

} // namespace

PrintedMove moveInBook(const std::string &text, size_t at, const std::string &placement) {
    if (at >= text.size() || Reader::blankAt(text, at))
        return {};
    const auto *letters = lettersOf(normalized(text));
    // Les départs possibles, du plus proche au plus lointain.
    std::vector<size_t> firsts, numbered;
    size_t next = text.size();
    const size_t near = at > 6000 ? at - 6000 : 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const auto [number, dots] = numberAt(text, i);
        if (!number)
            continue;
        if (i <= at && i >= near)
            numbered.push_back(i);
        if (number == 1 && dots == 1 && (i == 0 || (text[i - 1] != '(' && text[i - 1] != '['))) {
            if (i > at) {
                next = i;
                break;
            }
            firsts.push_back(i);
        }
    }
    PrintedMove best;
    if (!placement.empty()) {
        int most = 0;
        size_t start = 0;
        if (numbered.size() > 80)
            numbered.erase(numbered.begin(), numbered.end() - 80);
        for (const auto from : numbered) {
            Reader reader;
            reader.letters = letters;
            reader.target = at;
            if (!startFrom(reader, placement, numberAt(text, from)))
                continue;
            // Jusqu'à la fin du mot cherché : la suite ne sert qu'une fois le départ connu.
            size_t end = at;
            while (end < text.size() && !Reader::blankAt(text, end))
                ++end;
            reader.read(text, from, end);
            if (reader.targetNode < 0 || reader.played <= most)
                continue;
            most = reader.played;
            start = from;
        }
        if (most) {
            Reader reader;
            reader.letters = letters;
            reader.target = at;
            startFrom(reader, placement, numberAt(text, start));
            reader.read(text, start, std::min(text.size(), at + 6000));
            best.game = std::move(reader.game), best.node = reader.targetNode;
            return best;
        }
    }
    for (size_t i = 0; i < std::min<size_t>(firsts.size(), 4); ++i) {
        Reader reader;
        reader.letters = letters;
        reader.target = at;
        reader.read(text, firsts[firsts.size() - 1 - i], next);
        if (reader.targetNode >= 0) {
            best.game = std::move(reader.game), best.node = reader.targetNode;
            break;
        }
    }
    return best;
}

PrintedMove solutionOf(const std::string &placement, const std::string &textAfter) {
    const auto *letters = lettersOf(normalized(textAfter));
    const size_t end = std::min<size_t>(textAfter.size(), 6000);
    PrintedMove best;
    int most = 0, tries = 0;
    for (size_t i = 0; i < std::min<size_t>(end, 3000) && tries < 24; ++i) {
        const auto number = numberAt(textAfter, i);
        if (!number.first)
            continue;
        ++tries;
        Reader reader;
        reader.letters = letters;
        if (!startFrom(reader, placement, number))
            continue;
        reader.read(textAfter, i, end);
        const auto &children = reader.game.nodes[0].children;
        if (children.empty() || reader.played <= most)
            continue;
        most = reader.played;
        best.game = std::move(reader.game);
        best.node = best.game.nodes[0].children.front();
        // Trois coups d'affilée ne tombent pas juste par hasard : c'est cette suite-là.
        if (most >= 3)
            break;
    }
    return best;
}

std::vector<Game> gamesFromBook(const std::vector<BookSection> &sections, const std::string &bookTitle) {
    std::vector<Game> games;
    // La langue et la police sont celles du livre, pas du chapitre.
    std::string sample;
    for (const auto &section : sections)
        if (sample.size() < 400000)
            sample += section.text + ' ';
    const auto *letters = lettersOf(normalized(sample));
    decltype(Reader::glyphs) glyphs;
    for (const auto &section : sections) {
        const auto &text = section.text;
        for (size_t from = 0; from < text.size();) {
            // Une partie complète s'arrête à son résultat : la suivante ne s'y mélange pas.
            const auto [end, result] = gameEnd(text, from);
            Reader reader;
            reader.letters = letters;
            reader.glyphs = std::move(glyphs);
            reader.read(text, from, end);
            glyphs = std::move(reader.glyphs);
            const auto start = std::exchange(from, end);
            if (reader.game.nodes.size() < 2)
                continue;
            auto &game = reader.game;
            game.tags["Event"] = section.title.empty() ? bookTitle : section.title;
            game.tags["Site"] = bookTitle;
            const auto [white, black] = result.empty() ? std::pair<std::string, std::string>{} : playersBefore(text, start);
            game.tags["White"] = white.empty() ? "?" : white;
            game.tags["Black"] = black.empty() ? "?" : black;
            game.tags["Result"] = result.empty() ? "*" : result;
            games.push_back(std::move(game));
        }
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
